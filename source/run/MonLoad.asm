    INCLUDE "../common/system.inc"
    INCLUDE "../mem/abi.inc"
    INCLUDE "adapter-request.inc"
    INCLUDE "../bootstrap/monitor-abi.inc"

MON_LOAD_STAGE = BOOT_MON_RESUME
MON_LOAD_ARGS  = MON_LOAD_STAGE+020h
MON_LOAD_JUMP  = BOOT_MON_GAME_MAP
MON_LOAD_STACK = MON_LOAD_STAGE+0200h
MON_ROM_BLOCK  = 256
MON_LOAD_CHUNK = 512      ; Сектор дискеты или два блока flash.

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
; вход: HL указывает на MON_LOAD в MAIN после BOOT_TAKEOVER. RUN проверил
;   хвост MXM и адрес JP. Оба курсора открыты только для чтения, курсор игры
;   (если есть) стоит перед телом, курсор монитора — в начале.
; выход: CF=1 и A=ошибка при отказе до первой записи в MAIN. После начала
;   загрузки ошибки ведут к перезагрузке, успех — к JP монитора. Регистры
;   рабочие, запрос в MAIN действителен только до начала загрузки.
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
    ld hl,(monRequest+MON_LOAD.length)
    ld a,h
    or l
    jp z,.kernel
    MON_GET_DE monRequest+MON_LOAD.load
    ld bc,monRequest+MON_LOAD.game
    call monStream
    jp c,monFailure
.kernel:
    ld a,(monUseRom)
    or a
    jp nz,.rom
    ; До первой записи в BIOS завершаем отложенную запись, в том числе
    ; через драйвер C: в MAIN. Дальше DOS только читает один открытый файл.
    MXOS_CALL_REGS MXOS_DOS_FLUSH_VOLUME
    jp c,monFailure
    ld hl,(monKernelSize)
    ld de,0C000h
    ld bc,monRequest+MON_LOAD.kernel
    call monStream
    jp monCommit
.rom:
    ld hl,monRequest+MON_LOAD.kernel
    call monClose
monCommit:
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
    ld a,(monUseRom)
    or a
    jp z,BANK_WINDOW
    ld hl,(monRomSource)
    MON_GET_BC monKernelSize
    ld a,(monRomBank)
    jp BANK_WINDOW

;----------------------------------------------------------------------------
; MXOS
; Перенести тело игры или адаптер в MAIN и закрыть курсор при успехе.
; вход: HL — длина в байтах > 0, DE — начало в MAIN, BC — FILE_HANDLE в DOS.
;   Игра целиком ниже C000h, проверенный адаптер начинается с C000h.
;   Для игры monSum=0. Транспорт MEM и стек DOS не пересекаются с приёмником.
; выход: CF=0 после закрытия, CF=1 и A=ошибка DOS или суммы. monWritten=1
;   после первой записи в MAIN. После ошибки вызывающий вызывает monFailure.
;   monBuffer, monTransfer, monLeft и регистры рабочие.
;----------------------------------------------------------------------------
monStream:
    push bc
    ld (monLeft),hl
    ex de,hl
    ld (monTransfer+MEM_COPY_REQUEST.destinationOffset),hl
    ex de,hl
.next:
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
    pop hl
    push hl
    ld de,monBuffer
    call monReadExact
    jp c,.done
    ld a,(monTransfer+MEM_COPY_REQUEST.destinationOffset+1)
    cp 0C0h
    jp nc,.copy
    call monChecksum
    ld hl,(monLeft)
    ld a,h
    or l
    call z,monVerifyGame
    jp c,.done
.copy:
    ld hl,monTransfer
    call mx_memcpyFar
    jp c,.done
    ld a,1
    ld (monWritten),a
    ld hl,(monTransfer+MEM_COPY_REQUEST.destinationOffset)
    MON_GET_DE monTransfer+MEM_COPY_REQUEST.count
    add hl,de
    ld (monTransfer+MEM_COPY_REQUEST.destinationOffset),hl
    ld hl,(monLeft)
    ld a,h
    or l
    jp nz,.next
.done:
    pop hl
    ret c
;----------------------------------------------------------------------------
; MXOS
; Закрыть курсор чтения в банке DOS.
; вход: HL — открытый FILE_HANDLE. Выход: CF=0 при успехе, CF=1 и A=ошибка
;   DOS при отказе. AF, BC, DE и HL не сохраняются.
;----------------------------------------------------------------------------
monClose:
    ld a,FILE_OP_CLOSE
    MXOS_CALL_REGS MXOS_DOS_FILEHANDLE
    ret

;----------------------------------------------------------------------------
; MXOS
; Проверить диапазон игры и подготовить монитор до первой записи в MAIN.
; вход: monRequest в банке DOS заполнен, курсор ядра стоит в начале файла.
;   Регистровых аргументов нет.
; выход: CF=0, monStageFooter задаёт адрес JP в MAIN. При monUseRom=1
;   готовы monRomBank и monRomSource, иначе требуется чтение через DOS.
;   Курсоры не сдвинуты. CF=1, A=ошибка проверки. AF, BC, DE и HL рабочие.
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
    ld de,0C000h-3
    add hl,de
    ld (monStageFooter),hl
    call monRomLocate
    ; CF=1 означает файловый путь, CF=0 — прямой перенос из ПЗУ.
    sbc a,a
    inc a
    ld (monUseRom),a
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

; В файловом режиме ядро уже в MAIN. Выходим из DOS без обращения к стеку.
monWindowImage:
    xor a
    ld (IO_PAGE_RAM),a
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
monLeft:          DW 0
monSum:           DW 0
monWritten:       DB 0
monUseRom:        DB 0
monRomBank:       DB 0
monRomSource:     DW 0
    INCLUDE "monload-rom.inc"
monEnd:
; Проверка ПЗУ выполняется один раз. После неё для чтения игры и монитора
; расширяем буфер вниз за счёт уже отработавшего кода monRomLocate.
; Выбранные банк и адрес находятся перед ним и нужны вплоть до BANK_WINDOW.
monRomBuffer     = monEnd
monRequest       = monRomBuffer+MON_ROM_BLOCK
monKernelSize    = monRequest+MON_LOAD.kernel+FILE_DESCRIPTOR.size
monBuffer        = monRequest-MON_LOAD_CHUNK
    RELOCATE_END
    ASSERT monBuffer >= monRomLocate
    ASSERT MON_ROM_BLOCK >= DISK_INFO
    ASSERT MON_LOAD_STACK <= BIOS_BANK_STACK_BOTTOM
IMAGE_FLAGS      = IMAGE_FLAG_DRIVER
IMAGE_MEM_BEGIN  = 0
IMAGE_BSS_SIZE   = MON_ROM_BLOCK+MON_LOAD
IMAGE_MEM_END    = monEnd-monImage+IMAGE_BSS_SIZE
IMAGE_BODY_SIZE  = monEnd-monImage
IMAGE_RELOC_KIND = 0
IMAGE_ALIGN_LOG2 = 0
    RELOCATE_TABLE monImage
    END
