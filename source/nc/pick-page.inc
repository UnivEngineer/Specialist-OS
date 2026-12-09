;----------------------------------------------------------------------------
; MXOS. Страница модального FilePick из общего пула каталогов NC.
; вход и выход: NC_PICK_PAGE в sdk/asm/abi/filepick.inc. AF/BC/DE/HL рабочие.
; Временные плоскости radix используются только внутри синхронного вызова.
;----------------------------------------------------------------------------
    ASSERT FILE_CACHE_CAPACITY == FILEPICK_LIST_LIMIT
ncPickService:
    push af
    ld a,(ncPickParked)
    or a
    jp z,.unavailable
    pop af
    cp NC_PICK_PAGE
    jp z,ncPickPage
    cp NC_PICK_DEFAULT
    jp z,ncPickDefault
    cp NC_PICK_FORM_RESUME
    jp z,ncPickFormResume
    call ncPickFormTest
    jp z,ncPickFormStart
    ld a,DOS_ERR_ARGUMENT
    scf
    ret
.unavailable:
    pop af
    ld a,MEM_ERROR_ACTIVE
    scf
    ret
; Проверить группу вызовов формы, сохранив A и аргументы FilePick.
; вход: A=операция NC; выход: Z=1 для NC_PICK_FORM..NC_PICK_FORM+15.
ncPickFormTest:
    push bc
    ld b,a
    and 0F0h
    cp NC_PICK_FORM
    ld a,b
    pop bc
    ret

; Вход и выход по ABI FilePick. Бит 3 поднимается обратно в бит FILEPICK_GRAY.
ncPickFormStart:
    and 0Fh
    cp 8
    jp c,NcFilePick.entry
    xor FILEPICK_GRAY|8
    jp NcFilePick.entry
ncPickFormResume:
    ld a,FILEPICK_GFX_RESUME
    jp NcFilePick.entry

ncPickDefault:
    ld a,(ncDefaultSort)
    or a
    ret
ncPickPage:
    ld a,b
    dec a
    cp FILEPICK_ROWS
    ccf
    ret c
    inc a
    ld (ncPickLimit),a
    ld (ncPickCopy+MEM_COPY_REQUEST.destinationOffset),hl
    ld a,d
    ld (ncPickCopy+MEM_COPY_REQUEST.destinationBank),a
    ld d,0
    ex de,hl
    ld (ncPickOffset),hl
    ld a,c
    and 07Fh
    ld (ncPickMode),a
    ld a,c
    or a
    jp p,.cached
    xor a
    ld (ncPickColorsReady),a
    ; Клиент мог записать файлы после остановки интерфейса NC.
    call ncBankCheckEpoch
    ld e,0
    MXOS_CALL_REGS MXOS_DOS_FILE_GET_SET_DRIVE
    ld (ncCatalogDrive),a
    ld a,DIR_OP_GET
    MXOS_CALL_REGS MXOS_DOS_DIRECTORY
    ret c
    ex de,hl
    ld (ncCatalogDirectory),hl
    ld a,0FFh
    ld (ncPickSlot),a
    call ncCatalogFind
    jp c,.read
    ld a,c
    ld (ncCatalogChoice),a
    ld (ncPickSlot),a
    call ncCatalogEntry
    ld a,(hl)
    or a
    jp z,.read
    call ncCatalogTouch
    jp .select
.read:
    ld hl,(ncCatalogDirectory)
    ld a,h
    or l
    ld bc,0
    jp z,.list
    inc bc
.list:
    push bc
    ld hl,ncCatalogStage
    ld de,FILEPICK_LIST_LIMIT
    ld a,DIR_OP_LIST
    MXOS_CALL_REGS MXOS_DOS_DIRECTORY
    pop bc
    ret c
    ld a,e
    sub c
    ld e,a
    ld a,d
    sbc a,b
    ld d,a
    push de
    or a
    ld a,e
    jp z,.storeCount
    ld a,FILEPICK_LIST_LIMIT
.storeCount:
    push af
    ld a,(ncPickSlot)
    cp 0FFh
    jp nz,.existingSlot
    call ncCatalogNew
    jp .prepare
.existingSlot:
    call ncCatalogDiscardMatched
.prepare:
    call ncCatalogPrepare
    pop af
    call ncArenaPublish
    pop de
    ld a,d
    or a
    jp z,.select
    push de
    ld a,(ncCatalogChoice)
    call ncCatalogEntry
    ld de,CATALOG_OVERFLOW
    add hl,de
    ld (hl),1
    ld a,(ncCatalogChoice)
    call ncCatalogTotalAddress
    pop de
    ld (hl),e
    inc hl
    ld (hl),d
.select:
    ld a,(ncCatalogChoice)
    ld (ncPickSlot),a
.cached:
    ld a,(ncPickSlot)
    cp NC_CATALOG_SLOTS
    ccf
    ret c
    call ncCatalogEntry
    ld a,(hl)
    or a
    scf
    ret z
    push hl
    ld a,(ncPickSlot)
    call ncCatalogBase
    ld (ncSortRecords),hl
    pop hl
    ld de,4
    add hl,de
    ld a,(hl)
    ld (ncSortCount),a
    inc hl
    ld (ncPickSlotSort),hl
    ld a,(ncPickSlot)
    call ncCatalogIndexBase
    ld (ncPickPackedIndex),hl
    ld a,(ncPickColorsReady)
    or a
    jp nz,.checkSort
    inc a
    ld (ncPickColorsReady),a
    ld hl,(ncSortRecords)
    ld de,ncPickColors
    ld a,(ncSortCount)
    ld b,a
    or a
    jp z,.checkSort
.colors:
    IF NC_FILE_COLORS
    call ncFileColor
    ELSE
    ld a,COLOR_FILE
    ENDIF
    ld (de),a
    inc de
    push de
    ld de,FILE_INFO
    add hl,de
    pop de
    dec b
    jp nz,.colors
.checkSort:
    ld hl,(ncPickSlotSort)
    ld a,(ncPickMode)
    cp (hl)
    jp z,.page
    ld (hl),a
    ld (ncSortMode),a
    ld a,(ncSortCount)
    ld b,a
    ld hl,ncPickIndex
    ld (ncSortBase),hl
    ld c,0
    or a
    jp z,.indexEnd
.index:
    ld (hl),c
    inc hl
    inc c
    dec b
    jp nz,.index
.indexEnd:
    ld (hl),0FFh
    ld a,(ncSortMode)
    or a
    jp z,.storeIndex
    call ncRadixPrepare
    call ncRadixSort
.storeIndex:
    ld hl,(ncPickPackedIndex)
    ld b,h
    ld c,l
    ld hl,ncPickIndex
    call ncCatalogIndexEnd
    call mon2_memcpy_bc_hl
.page:
    ld hl,(ncPickOffset)
    ld a,h
    or a
    jp nz,.done
    ld a,(ncSortCount)
    sub l
    jp c,.done
    jp z,.done
    ld b,a
    ld a,(ncPickLimit)
    cp b
    jp c,.length
    ld a,b
.length:
    ld b,a
    push hl
    ld l,a
    ld h,0
    DUP 4
        add hl,hl
    EDUP
    ld (ncPickCopy+6),hl
    pop hl
    ex de,hl
    ld hl,(ncPickPackedIndex)
    add hl,de
    ld de,ncPickRows
.row:
    push bc
    push hl
    ld l,(hl)
    ld h,high ncPickColors
    ld a,(hl)
    push af
    ld h,0
    DUP 4
        add hl,hl
    EDUP
    push de
    ex de,hl
    ld hl,(ncSortRecords)
    add hl,de
    pop de
    ld b,FILE_INFO-1
.copy:
    ld a,(hl)
    ld (de),a
    inc hl
    inc de
    dec b
    jp nz,.copy
    pop af
    ld (de),a
    inc de
    pop hl
    inc hl
    pop bc
    dec b
    jp nz,.row
    ld a,(ncBankNumber)
    ld (ncPickCopy),a
    ld hl,ncPickCopy
    call mx_memcpyFar
    ret c
.done:
    ld a,(ncPickSlot)
    call ncCatalogEntry
    ld de,CATALOG_OVERFLOW
    add hl,de
    ld a,(hl)
    or a
    jp z,.fits
    ld a,(ncPickSlot)
    call ncCatalogTotalAddress
    ld c,(hl)
    inc hl
    ld b,(hl)
    xor a
    ret
.fits:
    ld a,(ncSortCount)
    ld c,a
    ld b,0
    xor a
    ret
ncPickMode:   DB 0
ncPickParked: DB 0
ncPickSlot:   DB 0FFh
ncPickColorsReady: DB 0
ncPickSlotSort:    DW 0
ncPickPackedIndex: DW 0
ncPickOffset: DW 0
ncPickLimit:  DB 0
ncPickCopy:   MEM_COPY_REQUEST 0,ncPickRows,1,0,FILEPICK_ROWS*FILE_INFO
