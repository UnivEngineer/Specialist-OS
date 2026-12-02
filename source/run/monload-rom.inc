;----------------------------------------------------------------------------
; MXOS
; Подтвердить линейный физический диапазон открытого монитора на системном C:.
; вход:
;   monRequest.kernel открыт в начале файла, monKernelSize проверен.
; выход:
;   CF=0: monRomBank, monRomSource — банк и адрес начала файла, monBuffer
;   содержит последние 8 байт. CF=1: использовать обычное чтение FILEHANDLE.
;   Позиция открытого файла и текущий диск сохранены. Регистры рабочие.
;----------------------------------------------------------------------------
    ASSERT MON_LOAD_CHUNK >= 256
    ASSERT MON_ADAPTER_MAX <= 08000h
monRomLocate:
    ld a,(monRequest+MON_LOAD.kernel+FH_DRIVE)
    cp SYSTEM_DRIVE
    jp nz,monRomUnsupported
    ld hl,(monRequest+MON_LOAD.kernel+FILE_DESCRIPTOR.firstClusterHi)
    ld a,h
    or l
    jp nz,monRomUnsupported
    ld e,0
    MXOS_CALL_REGS MXOS_DOS_FILE_GET_SET_DRIVE
    push af
    ld a,SYSTEM_DRIVE
    ld e,1
    MXOS_CALL_REGS MXOS_DOS_FILE_GET_SET_DRIVE
    call nc,monRomProbe
    pop de
    push af
    ld a,d
    ld e,1
    MXOS_CALL_REGS MXOS_DOS_FILE_GET_SET_DRIVE
    jp c,monRomRestoreFailed
    pop af
    ret
monRomRestoreFailed:
    pop af
monRomUnsupported:
    scf
    ret

monRomProbe:
    ld b,0FFh
    ld hl,0
    MXOS_CALL_REGS MXOS_DOS_RAW_IO
    ret c
    ld a,c
    and DISK_CAP_READ
    jp z,monRomUnsupported
    ld a,b
    cp DISK_TECH_MX_SYSTEM_ROM
    jp z,.known
    cp DISK_TECH_MX_SYSTEM_FLASH
    jp nz,monRomUnsupported
.known:
    ; Сырые чтения FAT должны видеть сброшенный файловый кэш.
    MXOS_CALL_REGS MXOS_DOS_FLUSH_VOLUME
    ret c
    ld b,3
    ld hl,0
    MXOS_CALL_REGS MXOS_DOS_RAW_IO
    ret c
    ld a,b
    or c
    jp nz,monRomUnsupported
    ex de,hl
    ld (monRomCapacity),hl
    ex de,hl
    ; Локальный DOS возвращает указатель DISK_INFO в HL.
    ld de,monBuffer
    ld bc,DISK_INFO
    call monCopy
    ld a,(monBuffer+DISK_INFO.isValid)
    cp DISK_VALID
    jp nz,monRomUnsupported
    ld hl,(monBuffer+DISK_INFO.sectorShift)
    ld de,00808h               ; MXOS-256 использует 16-битные ячейки FAT.
    call monCompare
    jp nz,monRomUnsupported
    ld hl,(monBuffer+DISK_INFO.sectorsPerCluster)
    ld de,1
    call monCompare
    jp nz,monRomUnsupported

    ld hl,(monBuffer+DISK_INFO.resSectors)
    ld (monRomFatBase),hl
    ld hl,(monKernelSize)
    dec hl
    inc h
    ld a,h
    ld (monRomBlocks),a
    ld e,a
    ld d,0
    ld hl,(monRequest+MON_LOAD.kernel+FILE_DESCRIPTOR.firstCluster)
    dec hl
    dec hl
    add hl,de
    jp c,monRomUnsupported
    ex de,hl
    ld hl,(monBuffer+DISK_INFO.dataClusters)
    call monCompare
    jp c,monRomUnsupported
    ld hl,(monRequest+MON_LOAD.kernel+FILE_DESCRIPTOR.firstCluster)
    dec hl
    dec hl
    MON_GET_DE monBuffer+DISK_INFO.dataStartSector
    add hl,de
    jp c,monRomUnsupported
    ld (monRomLba),hl
    MON_GET_DE monRomCapacity
    call monRomMap
    ret c
    ld de,0
    ld hl,monBuffer
    call monRomReadBlock
    ret c
    ld hl,(monBuffer+BOOT_MON_SIGNATURE)
    ld de,BOOT_MON_MAGIC_LO
    call monCompare
    jp nz,monRomUnsupported
    ld hl,(monBuffer+BOOT_MON_SIGNATURE+2)
    ld de,BOOT_MON_MAGIC_HI
    call monCompare
    jp nz,monRomUnsupported

    ld hl,0FFFFh
    ld (monRomFatLoaded),hl
    ld hl,(monRequest+MON_LOAD.kernel+FILE_DESCRIPTOR.firstCluster)
monRomFatNext:
    push hl
    ld a,l
    add a,a
    ld a,h
    rla
    ld e,a
    ld d,0
    ld hl,(monRomFatBase)
    add hl,de
    ex de,hl
    ld hl,(monRomFatLoaded)
    call monCompare
    jp z,.ready
    ex de,hl
    ld (monRomFatLoaded),hl
    ex de,hl
    ld hl,monBuffer
    call monRomReadBlock
    jp c,monRomFatError
.ready:
    pop de
    ld a,e
    add a,a
    ld l,a
    ld h,0
    ld bc,monBuffer
    add hl,bc
    ld c,(hl)
    inc hl
    ld b,(hl)
    ld hl,monRomBlocks
    dec (hl)
    jp z,.last
    inc de
    ld h,b
    ld l,c
    call monCompare
    jp nz,monRomUnsupported
    jp monRomFatNext
.last:
    ld a,b
    cp 0FFh
    jp nz,monRomUnsupported
    ld a,c
    cp 0F8h
    jp c,monRomUnsupported
    jp monRomReadFooter
monRomFatError:
    pop hl
    scf
    ret

;----------------------------------------------------------------------------
; MXOS
; Преобразовать непрерывный диапазон FAT в параметры службы Bootstrap.
; вход: HL — начальный LBA, DE — ёмкость в блоках по 256 байт,
;   monKernelSize — ненулевая длина, monRomBlocks — её округление до блоков.
; выход: CF=0, monRomBank и monRomSource готовы. CF=1 вне физического окна.
;   AF/BC/DE/HL рабочие. Конец диапазона считается исключающим.
;----------------------------------------------------------------------------
monRomMap:
    push hl
    ld a,(monRomBlocks)
    ld c,a
    ld b,0
    add hl,bc
    jp c,.invalid
    ex de,hl
    call monCompare
    jp c,.invalid
    ex de,hl
    pop hl
    ld a,d
    or a
    jp nz,.paged
    ld a,e
    cp 128
    jp z,.linear
    cp 192
    jp nz,monRomUnsupported
.linear:
    xor a
.source:
    ld h,l
    ld l,0
    ld (monRomBank),a
    ld (monRomSource),hl
    ret                         ; CF=0
.paged:
    ld a,e
    or a
    jp nz,monRomUnsupported
    ld a,d
    cp 1
    jp nz,.mmx
    ld h,l
    ld l,0
    ld (monRomSource),hl
    MON_GET_DE monKernelSize
    add hl,de
    jp c,monRomUnsupported
    ld de,0FFFCh
    ex de,hl
    call monCompare
    ret c
    ld a,BOOT_MON_MX2
    ld (monRomBank),a
    ret
.mmx:
    cp 2
    jp z,.bank
    cp 4
    jp z,.bank
    cp 8
    jp nz,monRomUnsupported
.bank:
    ld a,l
    and 07Fh
    add a,c
    cp 081h
    jp nc,monRomUnsupported
    ld a,l
    add a,a
    ld a,h
    rla
    ld b,a
    ld a,l
    and 07Fh
    ld l,a
    ld a,b
    jp .source
.invalid:
    pop hl
    jp monRomUnsupported

; Хвост может начинаться в предпоследнем физическом блоке.
monRomReadFooter:
    ld hl,(monKernelSize)
    ld de,0FFF8h
    add hl,de
    ld a,l
    push af
    ld e,h
    ld d,0
    ld hl,(monRomLba)
    add hl,de
    ex de,hl
    ld hl,monBuffer
    push de
    call monRomReadBlock
    pop de
    pop bc
    ret c
    ld a,b
    cp 249
    jp c,.footer
    inc de
    ld hl,monBuffer+256
    push bc
    call monRomReadBlock
    pop bc
    ret c
.footer:
    ld l,b
    ld h,0
    ld de,monBuffer
    add hl,de
    ld bc,8
    jp monCopy

monRomReadBlock:
    ld b,2
    MXOS_CALL_REGS MXOS_DOS_RAW_IO
    ret

monRomBank:      DB 0
monRomSource:    DW 0
monRomBlocks:    DB 0
monRomLba:       DW 0
monRomCapacity:  DW 0
monRomFatBase:   DW 0
monRomFatLoaded: DW 0
