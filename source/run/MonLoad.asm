    INCLUDE "../common/system.inc"
    INCLUDE "../mem/abi.inc"
    INCLUDE "adapter-request.inc"
    INCLUDE "../bootstrap/monitor-abi.inc"

MON_LOAD_STAGE = BOOT_MON_RESUME
MON_LOAD_ARGS  = MON_LOAD_STAGE+020h
MON_LOAD_JUMP  = BOOT_MON_GAME_MAP
MON_LOAD_STACK = MON_LOAD_STAGE+0200h
; Один физический блок C:. Арена также вмещает ранее установленный ВГ93 после Reset.
MON_LOAD_CHUNK = 256

    MACRO MON_GET_DE address
        push hl
        ld hl,(address)
        ex de,hl
        pop hl
    ENDM
    MACRO MON_GET_BC address
        push hl
        ld hl,(address)
        ld b,h
        ld c,l
        pop hl
    ENDM

    IFNDEF MON_LOAD_ORIGIN
MON_LOAD_ORIGIN = 0
    ENDIF
    ORG MON_LOAD_ORIGIN
    RELOCATE_START
monImage:
;----------------------------------------------------------------------------
; MXOS
; Установить сменный монитор и передать ему управление из банка DOS.
; Вход: HL указывает на MON_LOAD в MAIN. Встроенные курсоры открыты;
;       курсор игры стоит перед телом, курсор монитора — в начале.
; Выход: CF=1 и A=ошибка при отказе до первой записи в MAIN. После
;       начала загрузки ошибки ведут к перезагрузке, успех — к JP монитора.
;----------------------------------------------------------------------------
monLoad:
    di
    ld (monFetch+MEM_COPY_REQUEST.sourceOffset),hl
    ld hl,monFetch
    call mx_memcpyFar
    ret c
    call monPrepare
    ret c
    xor a
    ld (monWritten),a
    ld h,a
    ld l,a
    ld (monSum),hl
    ld hl,(monRequest+MON_LOAD.load)
    ld (monTransfer+MEM_COPY_REQUEST.destinationOffset),hl
    ld hl,(monRequest+MON_LOAD.length)
    ld (monLeft),hl
    ld a,h
    or l
    jp z,monCommit

monLoadChunk:
    ld de,MON_LOAD_CHUNK
    call monCompare
    jp nc,.useChunk
    ld d,h
    ld e,l
.useChunk:
    ex de,hl
    ld (monTransfer+MEM_COPY_REQUEST.count),hl
    ex de,hl
    call monSubtract
    ld (monLeft),hl

    ld b,d
    ld c,e
    ld hl,monRequest+MON_LOAD.game
    ld de,monBuffer
    call monReadExact
    jp c,monFailure
    call monChecksum
    ld hl,(monLeft)
    ld a,h
    or l
    call z,monVerifyGame
    jp c,monFailure
    ld hl,monTransfer
    call mx_memcpyFar
    jp c,monFailure
    ld a,1
    ld (monWritten),a
    ld hl,(monTransfer+MEM_COPY_REQUEST.destinationOffset)
    MON_GET_DE monTransfer+MEM_COPY_REQUEST.count
    add hl,de
    ld (monTransfer+MEM_COPY_REQUEST.destinationOffset),hl
    ld hl,(monLeft)
    ld a,h
    or l
    jp nz,monLoadChunk
    ld hl,monRequest+MON_LOAD.game
    ld a,FILE_OP_CLOSE
    MXOS_CALL_REGS MXOS_DOS_FILEHANDLE
    jp c,monFailure

monCommit:
    ld hl,monRequest+MON_LOAD.kernel
    ld a,FILE_OP_CLOSE
    MXOS_CALL_REGS MXOS_DOS_FILEHANDLE
    jp c,monFailure
    ld a,(monRequest+MON_LOAD.mode)
    ld (monStageMode),a
    ld hl,(monRequest+MON_LOAD.entry)
    ld (monMapBody+1-monMap+monMapImage),hl
    ld a,(monRequest+MON_LOAD.hardware)
    or a
    jp z,.entry
    ld (monMapMode+1-monMap+monMapImage),a
    ld a,(monRequest+MON_LOAD.profile)
    cp 1
    ld a,IMAGE_OPTION_HW_MX
    jp nz,.defaultMap
    ld a,IMAGE_OPTION_HW_STD
.defaultMap:
    ld hl,monRequest+MON_LOAD.hardware
    cp (hl)
    ld hl,(monRequest+MON_LOAD.entry)
    jp z,.entry
    ld hl,monMap
.entry:
    ld (monStageEntry),hl
    ld hl,(monFooter)
    ld (monStageFooter),hl
    ld a,(monRequest+MON_LOAD.profile)
    ld hl,0C800h
    cp 3
    jp nz,.returnReady
    ld hl,0C000h
.returnReady:
    ld (monStageReturn),hl
    ld hl,monStageTransfer
    call mx_memcpyFar
    jp c,monFailure
    ld a,1
    ld (monWritten),a
    ld hl,monArgsTransfer
    call mx_memcpyFar
    jp c,monFailure
    ld a,(monRequest+MON_LOAD.hardware)
    or a
    jp z,.window
    ld hl,monMapTransfer
    call mx_memcpyFar
    jp c,monFailure
.window:
    ld hl,monWindowImage
    ld bc,monWindowEnd-monWindowImage
    ld a,(monUseRom)
    or a
    jp z,.copyWindow
    ld hl,monRomWindowImage
    ld bc,monRomWindowEnd-monRomWindowImage
.copyWindow:
    ld de,BANK_WINDOW
    call monCopy
    ld hl,monKernel
    ld a,(monUseRom)
    or a
    jp z,.launch
    ld hl,(monRomSource)
    ld a,(monRomBank)
.launch:
    ld de,0C000h
    MON_GET_BC monKernelSize
    jp BANK_WINDOW

;----------------------------------------------------------------------------
; MXOS
; Прочитать и проверить образ до записи игры в MAIN.
; Вход: локальная копия запроса заполнена. Выход: CF/A по контракту monLoad,
;       при успехе готовы локальный образ, его размер и адрес JP в MAIN.
;----------------------------------------------------------------------------
monPrepare:
    ld a,(monRequest+MON_LOAD.mode)
    cp 3
    jp nc,monBad
    ld hl,(monRequest+MON_LOAD.length)
    ld a,h
    or l
    ld a,(monRequest+MON_LOAD.mode)
    jp z,.shell
    or a
    jp z,monBad
    MON_GET_DE monRequest+MON_LOAD.load
    add hl,de
    jp c,monBad
    ld de,0C001h
    call monCompare
    jp nc,monBad
    jp .kernel
.shell:
    or a
    jp nz,monBad
.kernel:
    ld hl,(monRequest+MON_LOAD.kernel+FILE_DESCRIPTOR.size+2)
    ld a,h
    or l
    jp nz,monBad
    ld hl,(monRequest+MON_LOAD.kernel+FILE_DESCRIPTOR.size)
    ld de,MON_ADAPTER_MAX+1
    call monCompare
    jp nc,monBad
    ld de,9
    call monCompare
    jp c,monBad
    ld (monKernelSize),hl
    ld de,0C000h-3
    add hl,de
    ld (monFooter),hl
    xor a
    ld (monUseRom),a
    call monRomLocate
    jp c,.bufferKernel
    ld a,1
    ld (monUseRom),a
    ld hl,monBuffer
    jp .checkFooter
.bufferKernel:
    MON_GET_BC monKernelSize
    ld hl,monRequest+MON_LOAD.kernel
    ld de,monKernel
    call monReadExact
    ret c
    ld hl,(monKernelSize)
    ld de,monKernel-8
    add hl,de
.checkFooter:
    ld a,(hl)
    cp 'M'
    jp nz,monBad
    inc hl
    ld a,(hl)
    cp 'X'
    jp nz,monBad
    inc hl
    ld a,(hl)
    cp 'M'
    jp nz,monBad
    inc hl
    ld a,(hl)
    cp 1
    jp nz,monBad
    inc hl
    ld a,(monRequest+MON_LOAD.profile)
    cp (hl)
    jp nz,monBad
    inc hl
    ld a,(hl)
    cp 0C3h
    jp nz,monBad
    inc hl
    ld e,(hl)
    inc hl
    ld d,(hl)
    ld a,d
    cp 0C0h
    jp c,monBad
    ld hl,(monFooter)
    dec hl
    dec hl
    dec hl
    dec hl
    dec hl
    call monCompare
    jp c,monBad
    jp z,monBad
    or a
    ret

;----------------------------------------------------------------------------
; MXOS
; Прочитать ровно BC байт в локальный буфер DE из FILE_HANDLE по HL.
; Возвращает CF/A ошибки DOS или BAD_IMAGE при коротком чтении.
;----------------------------------------------------------------------------
monReadExact:
    push hl
    push bc
    ld bc,FH_BUFFER
    add hl,bc
    ld (hl),e
    inc hl
    ld (hl),d
    inc hl
    ASSERT FH_COUNT == FH_BUFFER+2
    pop bc
    pop de
    ld (hl),c
    inc hl
    ld (hl),b
    push bc
    push hl
    ex de,hl
    ld a,FILE_OP_READ
    MXOS_CALL_REGS MXOS_DOS_FILEHANDLE
    pop hl
    pop bc
    ret c
    ld d,(hl)
    dec hl
    ld e,(hl)
    ld h,b
    ld l,c
    call monCompare
    ret z
monBad:
    ld a,DOS_ERR_BAD_IMAGE
    scf
    ret

; Штатная сумма Monitor-2. Последний байт всего тела влияет только на C.
monChecksum:
    ld hl,(monSum)
    ld b,h
    ld c,l
    ld hl,(monTransfer+MEM_COPY_REQUEST.count)
    ex de,hl
    ld hl,monBuffer
.loop:
    dec de
    ld a,d
    or e
    jp nz,.both
    push hl
    ld hl,(monLeft)
    ld a,h
    or l
    pop hl
    jp nz,.both
    ld a,(hl)
    add a,c
    ld c,a
    jp .save
.both:
    ld a,(hl)
    add a,c
    ld c,a
    ld a,b
    adc a,(hl)
    ld b,a
    inc hl
    ld a,d
    or e
    jp nz,.loop
.save:
    ld h,b
    ld l,c
    ld (monSum),hl
    ret

monVerifyGame:
    ld a,(monRequest+MON_LOAD.rks)
    or a
    jp z,.verify
    ld hl,monRequest+MON_LOAD.game
    ld de,monRequest+MON_LOAD.checksum
    ld bc,2
    call monReadExact
    ret c
.verify:
    ld hl,(monSum)
    MON_GET_DE monRequest+MON_LOAD.checksum
    call monCompare
    ret z
    jp monBad

monFailure:
    ld b,a
    ld a,(monWritten)
    or a
    ld a,b
    jp z,.return
    ld hl,monResetImage
    ld de,BANK_WINDOW
    ld bc,monResetEnd-monResetImage
    call monCopy
    jp BANK_WINDOW
.return:
    scf
    ret

monCompare:
    ld a,h
    cp d
    ret nz
    ld a,l
    cp e
    ret

monSubtract:
    ld a,l
    sub e
    ld l,a
    ld a,h
    sbc a,d
    ld h,a
    ret

monCopy:
    ld a,(hl)
    ld (de),a
    inc hl
    inc de
    dec bc
    ld a,b
    or c
    jp nz,monCopy
    ret

; Обе страницы видят только это окно во время копирования ядра.
monWindowImage:
    xor a
    ld (IO_PAGE_RAMD),a
    ld a,(hl)
    ld (IO_PAGE_RAM),a
    ld (de),a
    inc hl
    inc de
    dec bc
    ld a,b
    or c
    jp nz,BANK_WINDOW
    jp MON_LOAD_STAGE
monWindowEnd:
    ASSERT monWindowEnd-monWindowImage <= 32

; Выбрать банк 0 и войти в Bootstrap. Стек DOS больше не используется.
monRomWindowImage:
    ld d,a
    xor a
    ld (IO_PAGE_ROM),a
    ld a,d
    jp BOOT_MON_ENTRY
monRomWindowEnd:
    ASSERT monRomWindowEnd-monRomWindowImage <= 32

monResetImage:
    xor a
    ld (IO_PAGE_ROM),a
    jp 0
monResetEnd:

monStageImage:
    ld sp,MON_LOAD_STACK
    DB 001h                     ; LD BC, возврат из игры
monStageReturn: DW 0
    push bc
    DB 03Eh                     ; LD A, режим
monStageMode: DB 0
    DB 021h                     ; LD HL, вход игры
monStageEntry: DW 0
    ld de,MON_LOAD_ARGS
    DB 0C3h                     ; JP по адресу последней команды файла
monStageFooter: DW 0
monStageEnd:
    ASSERT MON_LOAD_STAGE+monStageEnd-monStageImage <= MON_LOAD_ARGS
    ASSERT MON_LOAD_ARGS+128 <= MON_LOAD_STACK
    ASSERT 0C000h+MON_ADAPTER_MAX <= MON_LOAD_STAGE

; Адаптер закончил инициализацию. Сохраняем DE и стек игры, меняем только
; карту аппаратуры и режим ВВ55, после чего записываем настоящий вход в HL.
monMapImage:
    DISP MON_LOAD_JUMP
monMap:
monMapMode:
    ld a,0
    cp IMAGE_OPTION_HW_STD
    jp z,monMapStd
    xor a
    ld (IO_PAGE_RAM-0800h),a
    ld (IO_PAGE_RAM),a
    ld a,082h
    ld (IO_KEYB_MODE),a
    ld a,0F0h
    ld (IO_COLOR),a
    jp monMapBody
monMapStd:
    ld a,00Ah
    ld (IO_KEYB_MODE),a
    ld a,3
    ld (IO_PAGE_STD),a
    ld (IO_MX2_STD-0800h),a
    ld a,082h
    ld (0F803h),a
    xor a
    ld (0F802h),a
monMapBody:
    ld hl,0
    jp (hl)
monMapEnd:
    ASSERT MON_LOAD_ARGS+128 <= MON_LOAD_JUMP
    ASSERT $ <= BOOT_MON_STACK-32
    ENT

monFetch:         DB 0
                  DW 0
                  DB 1
                  DW monRequest,MON_LOAD
monTransfer:      DB 1
                  DW monBuffer
                  DB 0
                  DW 0,0
monStageTransfer: DB 1
                  DW monStageImage
                  DB 0
                  DW MON_LOAD_STAGE,monStageEnd-monStageImage
monArgsTransfer:  DB 1
                  DW monRequest+MON_LOAD.args
                  DB 0
                  DW MON_LOAD_ARGS,128
monMapTransfer:   DB 1
                  DW monMapImage
                  DB 0
                  DW MON_LOAD_JUMP,monMapEnd-monMap
monKernelSize:    DW 0
monFooter:        DW 0
monLeft:          DW 0
monSum:           DW 0
monWritten:       DB 0
monUseRom:        DB 0
monRequest:       DS MON_LOAD,0
    INCLUDE "monload-rom.inc"
monEnd:
; При файловой загрузке разовая проверка ПЗУ уже закончена. Её память
; переходит образу ядра. MONLOAD устанавливается заново для каждой команды.
monKernel = monRomLocate
monBuffer = monKernel+MON_ADAPTER_MAX
    ASSERT monEnd <= monBuffer
    RELOCATE_END
IMAGE_FLAGS      = IMAGE_FLAG_DRIVER
IMAGE_MEM_BEGIN  = 0
    ASSERT MON_LOAD_CHUNK <= 512
IMAGE_BSS_SIZE   = monBuffer+512-monEnd
IMAGE_MEM_END    = monEnd-monImage+IMAGE_BSS_SIZE
IMAGE_BODY_SIZE  = monEnd-monImage
IMAGE_RELOC_KIND = 0
IMAGE_ALIGN_LOG2 = 0
    RELOCATE_TABLE monImage
    END
