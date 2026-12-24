; Внутренний вход клиента: C=диск, B=1/2/4/5, DE=блок, HL=буфер этой страницы.
; CF/A=ошибка, BC/DE/HL сохраняются. DOS проверяет геометрию и владение.
; Для C: BIOS регистрирует локальный физический обработчик в MEM_LOCAL_SYSTEM.
    ORG_PAD LOCAL_BLOCK_ENTRY
localBlock:
    ld a,b
    cp 5
    jp z,bankLocalChecked
    ld a,c
    cp SYSTEM_DRIVE
    jp z,localSystemBlock
    cp RAM_DRIVE
    jp z,localRamBlock
    cp EXTERNAL_DRIVE
    jp nz,bankLocalBlockBad
    jp LOCAL_DRIVER_ADDR
localSystemBlock:
    ld a,(bankPage)
    or a
    jp nz,MEM_IO_SYSTEM
    ld a,c                ; BIOS blockIO принимает номер системного диска в A.
    push hl
    ld hl,(MEM_LOCAL_SYSTEM)
    ex (sp),hl
    ret
localRamBlock:
    push bc
    ld a,(bankPage)
    ld c,a
    ld a,1
    call memRamSpan
    pop bc
    ret

; MXOS. Копировать A секторов в пределах физической страницы RAM-диска.
; B=1 запись, иначе чтение, C=FAR клиента, DE=LBA, HL=буфер.
; DOS проверила диапазоны. BC/DE/HL сохранены, CF/A как у CPM32.
memRamSpan:
    ASSERT memRamSpan == MEM_RAM_SPAN
    call bankQueueBefore
    push bc
    push de
    push hl
    push hl
    ld h,a
    ld l,0
    ld (bankCopyRequest+6),hl
    ld a,d
    inc a
    cp RAMDISK_LINEAR_PAGES+1
    jp c,.mapped
    ld a,(bankPageCount)
    sub d
    add a,RAMDISK_LINEAR_PAGES-1
.mapped:
    ld h,a
    ld l,0FDh
    push hl
    ld d,e
    ld e,0
    ld a,c
    call bankCopyPair
    dec b
    ; Для чтения меняем местами и пары селекторов, и адреса.
    jp z,.pairs
    ex (sp),hl
.pairs:
    ld (BANK_COPY_SETUP_SOURCE),hl
    pop hl
    ld (BANK_COPY_SETUP_DEST),hl
    pop hl
    jp copyRamAddresses
localDriverKind: DB 0
    ASSERT $ <= MEM_LOCAL_CHECKED
    DS MEM_LOCAL_CHECKED-$,0
memLocalChecked: DW 0
