; Автономная MX-сессия для исторического EXE с телом в рабочей области RUN.
; Исходный файл остаётся открытым до окончания всех трёх частей загрузки.
    INCLUDE "../mem/abi.inc"
MX_BOOT_COLLISION = MX_SCREEN_BASE-RAMFOS_BRIDGE
MX_BOOT_HANDLE    = RAMFOS_BRIDGE+0100h
MX_BOOT_LOADER    = MX_BOOT_HANDLE+FILE_HANDLE
MX_BOOT_STACK     = 08F30h ; SP архивного MX Monitor-2 при входе в программу.

;----------------------------------------------------------------------------
; MXOS
; Подготовить тело автономного EXE и закончить обращения к DOS до перезаписи
; стека и переменных MAIN. Выделение EXEC принадлежит RUN до Reset.
; вход: runHandle открыт за заголовком v2, appLoad/appSize/appMemoryEnd проверены
; на переполнение, MAIN заявлена. Загружаемое тело пересекает 8C00h.
; выход: JP к завершающему загрузчику. При отказе до записи нижней MAIN —
; обычный возврат RUN с ошибкой и освобождением EXEC. Все регистры рабочие.
;----------------------------------------------------------------------------
mxBootPrepare:
    ld a,(runHandle+FILE_DESCRIPTOR.ext)
    and 0DFh
    cp 'E'
    jp nz,badImage
    ld a,(rksHeader+5)
    or a
    jp nz,badImage
    ld a,(rksHeader+IMAGE_MONITOR_BYTES)
    or a
    jp nz,badImage
    ld hl,(appMemoryEnd)
    ld de,MX_SCREEN_END
    call mon2_cmp_hl_de
    jp c,.low
    jp nz,badImage
.low:
    ld a,MEM_OP_BOOT_TAKEOVER
    MXOS_CALL_REGS MXOS_DOS_MEMORY
    jp c,badImage
    ld hl,RAMFOS_BRIDGE
    GET_DE appLoad
    call runMath.sub_hl_de
    jp c,badImage
    ld a,h
    or l
    jp z,badImage
    ld (mxBootPrefixLength),hl
    ld de,IMAGE_HEADER_SIZE
    add hl,de
    ld (mxBootSplitOffset),hl
    ld hl,(appLoad)
    GET_DE appSize
    add hl,de
    dec hl
    ld (mxBootCommitImage+mxBootLast-mxBootCommit+1),hl
    inc hl
    ld de,MX_SCREEN_BASE
    call mon2_cmp_hl_de
    jp c,.endInLow
    call runMath.sub_hl_de
    ld (mxBootVideoCount),hl
    ld hl,MX_SCREEN_BASE
.endInLow:
    ld de,RAMFOS_BRIDGE
    call runMath.sub_hl_de
    jp c,badImage
    ld a,h
    or l
    jp z,badImage
    ld (mxBootPacket+MEM_COPY_REQUEST.count),hl
    ld (mxBootStageImage+mxBootCommitCount-mxBootStage+1),hl
    ld b,MEM_ALLOC_ANY
    ld a,MEM_OP_ALLOC
    MXOS_CALL_REGS MXOS_DOS_MEMORY
    jp c,mxBootNoBuffer
    ld (mxBootPacket+MEM_COPY_REQUEST.destinationOffset),hl
    ld (mxBootStageImage+mxBootCommitSource-mxBootStage+1),hl
    ld a,b
    ld (mxBootPacket+MEM_COPY_REQUEST.destinationBank),a
    dec a
    ld (mxBootWindowImage+mxBootBank-mxBootWindow+1),a
    ld hl,(mxBootSplitOffset)
    call mxBootSeek
    jp c,mxBootReject
    ld hl,(mxBootPacket+MEM_COPY_REQUEST.count)
    ld b,h
    ld c,l
    ld hl,mxBootBuffer
    call mxBootRead
    jp c,mxBootReject
    ld hl,mxBootPacket
    call mx_memcpyFar
    jp c,mxBootReject
    ld hl,(mxBootVideoCount)
    ld a,h
    or l
    jp z,.rewind
    ld b,h
    ld c,l
    ld hl,MX_SCREEN_BASE
    call mxBootRead
    jp c,mxBootReject
.rewind:
    ld hl,IMAGE_HEADER_SIZE
    call mxBootSeek
    jp c,mxBootReject
    ld hl,(appLoad)
    ld (runHandle+FH_BUFFER),hl
    ld (mxBootCommitImage+mxBootFirst-mxBootCommit+1),hl
    ld hl,(mxBootPrefixLength)
    ld (runHandle+FH_COUNT),hl
    ld (mxBootStageImage+mxBootPrefixCount-mxBootStage+1),hl
    ld hl,(appEntry)
    ld (mxBootCommitImage+mxBootEntry-mxBootCommit+1),hl
    ld hl,(rksHeader+12)
    ld (mxBootCommitImage+mxBootChecksum-mxBootCommit+1),hl
    ld a,(callerDrive)
    ld (mxBootStageImage+mxBootDrive-mxBootStage+1),a
    ld hl,runHandle
    ld de,MX_BOOT_HANDLE
    ld bc,FILE_HANDLE
    call copyBytes
    ld hl,mxBootStageImage
    ld de,MX_BOOT_LOADER
    ld bc,mxBootStageEnd-mxBootStage
    call copyBytes
    jp MX_BOOT_LOADER

; HL — смещение от начала EXE. Сохраняет открытый курсор в runHandle, CF из DOS.
mxBootSeek:
    ld (runHandle+FH_SEEK),hl
    ld hl,0
    ld (runHandle+FH_SEEK+2),hl
    xor a
    ld (runHandle+FH_ORIGIN),a
    ld hl,runHandle
    ld a,FILE_OP_SEEK
    MXOS_CALL_REGS MXOS_DOS_FILEHANDLE
    ret

; HL — буфер MAIN, BC — точная длина. CF при ошибке DOS или коротком чтении.
mxBootRead:
    push bc
    call rksRead
    pop de
    ret c
    ld h,b
    ld l,c
    call mon2_cmp_hl_de
    ret z
    scf
    ret

mxBootReject:
    ld hl,(mxBootPacket+MEM_COPY_REQUEST.destinationOffset)
    ld a,(mxBootPacket+MEM_COPY_REQUEST.destinationBank)
    ld b,a
    ld a,MEM_OP_FREE
    MXOS_CALL_REGS MXOS_DOS_MEMORY
    jp badImage
mxBootNoBuffer:
    ld hl,mxBootBufferError
    jp error

mxBootPrefixLength: DW 0
mxBootSplitOffset:  DW 0
mxBootVideoCount:  DW 0
mxBootPacket:      DB 0
                   DW mxBootBuffer
                   DB 0
                   DW 0,0
mxBootBufferError: DB 10,"MXBOOT needs EXEC scratch RAM",0
mxBootBuffer:      BLOCK MX_BOOT_COLLISION,0
    ASSERT $ <= RAMFOS_BRIDGE

; Последний DOS-цикл. После него BIOS_TEMP_BUFFER и BANK_WINDOW свободны до
; Reset. Заменяем таблицу транспорта только после завершения всех вызовов.
mxBootStageImage:
    DISP MX_BOOT_LOADER
mxBootStage:
    ld hl,MX_BOOT_HANDLE
    ld a,FILE_OP_READ
    MXOS_CALL_REGS MXOS_DOS_FILEHANDLE
    jp c,mxBootReset
    ld hl,(MX_BOOT_HANDLE+FH_COUNT)
mxBootPrefixCount:
    ld de,0
    call mon2_cmp_hl_de
    jp nz,mxBootReset
    ld hl,MX_BOOT_HANDLE
    ld a,FILE_OP_CLOSE
    MXOS_CALL_REGS MXOS_DOS_FILEHANDLE
    jp c,mxBootReset
mxBootDrive:
    ld a,0
    ld e,1
    MXOS_CALL_REGS MXOS_DOS_FILE_GET_SET_DRIVE
    jp c,mxBootReset
    di
    ld hl,mxBootCommitInStage
    ld de,mxBootCommitInStage+mxBootCommitEnd-mxBootCommit
    ld bc,BIOS_TEMP_BUFFER
    call mon2_memcpy_bc_hl
    ld hl,mxBootWindowInStage
    ld de,mxBootWindowInStage+mxBootWindowEnd-mxBootWindow
    ld bc,BANK_WINDOW
    call mon2_memcpy_bc_hl
mxBootCommitSource:
    ld hl,0
    ld de,RAMFOS_BRIDGE
mxBootCommitCount:
    ld bc,0
    jp BANK_WINDOW
mxBootReset:
    xor a
    ld (IO_PAGE_ROM),a
    jp 0

    ENT
mxBootCommitImage:
    DISP BIOS_TEMP_BUFFER
mxBootCommit:
    ld sp,BIOS_TEMP_BUFFER_END
mxBootFirst:
    ld hl,0
mxBootLast:
    ld de,0
    call bios_calcCS
mxBootChecksum:
    ld hl,0
    ld d,b
    ld e,c
    call mon2_cmp_hl_de
    jp nz,mxBootCommitReset
    ld a,COLOR_BIOS
    ld (IO_COLOR),a
    ld a,082h
    ld (IO_KEYB_MODE),a
    ld sp,MX_BOOT_STACK
mxBootEntry:
    jp 0
mxBootCommitReset:
    xor a
    ld (IO_PAGE_ROM),a
    jp 0
mxBootCommitEnd:
    ASSERT $+8 <= BIOS_TEMP_BUFFER_END
    ENT

; Общее окно доступно в MAIN и EXEC. Запись FFFCh выбирает MAIN, значение
; порту не нужно. Если BC>0, перенос не пользуется кодом и стеком получателя.
mxBootWindowImage:
    DISP BANK_WINDOW
mxBootWindow:
mxBootBank:
    ld a,0
    ld (IO_PAGE_RAMD),a
    ld a,(hl)
    ld (IO_PAGE_RAM),a
    ld (de),a
    inc hl
    inc de
    dec bc
    ld a,b
    or c
    jp nz,mxBootWindow
    jp mxBootCommit
mxBootWindowEnd:
    ASSERT $ <= BANK_WINDOW+32
    ENT

mxBootCommitInStage = MX_BOOT_LOADER+mxBootCommitImage-mxBootStageImage
mxBootWindowInStage = MX_BOOT_LOADER+mxBootWindowImage-mxBootStageImage
mxBootStageEnd      = MX_BOOT_LOADER+$-mxBootStageImage
    ASSERT mxBootStageEnd <= RAMFOS_CONTEXT_END
