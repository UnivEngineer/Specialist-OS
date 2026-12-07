;----------------------------------------------------------------------------
; MXOS. Страница диалога из текущего каталога DOS. Панели и индексы NC целы.
; вход и выход: NC_PICK_PAGE в sdk/asm/abi/filepick.inc. AF/BC/DE/HL рабочие.
; Временные плоскости radix используются только внутри синхронного вызова.
;----------------------------------------------------------------------------
ncPickRecords = ncBankQueue-512
    ASSERT ncPickRecords+255*FILE_INFO+1 < ncBankCursor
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
    ex de,hl
    ld (ncPickOffset),hl
    ld a,c
    ld (ncSortMode),a
    ld a,DIR_OP_GET
    MXOS_CALL_REGS MXOS_DOS_DIRECTORY
    ret c
    ld a,d
    or e
    ld bc,0
    jp z,.list
    inc bc
.list:
    push bc
    ld hl,ncPickRecords
    ld de,255
    ld a,DIR_OP_LIST
    MXOS_CALL_REGS MXOS_DOS_DIRECTORY
    pop bc
    ret c
    ld a,e
    sub c
    ld e,a
    ld a,d
    sbc a,b
    or a
    scf
    ret nz                       ; Большой каталог обслужит потоковый обход DLL.
    ld a,e
    ld (ncSortCount),a
    ld b,a
    ld hl,ncPickIndex
    ld (ncSortBase),hl
    ld c,0
    or a
    jp z,.done
.index:
    ld (hl),c
    inc hl
    inc c
    dec b
    jp nz,.index
    ld a,(ncSortMode)
    or a
    jp z,.page
    ld hl,ncPickRecords
    ld (ncSortRecords),hl
    call ncRadixPrepare
    call ncRadixSort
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
    ld h,high ncPickIndex
    ld de,ncPickRows
.row:
    push bc
    push hl
    ld l,(hl)
    ld h,0
    DUP 4
        add hl,hl
    EDUP
    ld bc,ncPickRecords
    add hl,bc
    IF NC_FILE_COLORS
    call ncFileColor
    ELSE
    ld a,COLOR_FILE
    ENDIF
    ld c,a
    ld b,FILE_INFO-1
.copy:
    ld a,(hl)
    ld (de),a
    inc hl
    inc de
    dec b
    jp nz,.copy
    ld a,c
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
    ld a,(ncSortCount)
    ld c,a
    ld b,0
    xor a
    ret
ncPickOffset: DW 0
ncPickLimit:  DB 0
ncPickCopy:   MEM_COPY_REQUEST 0,ncPickRows,1,0,FILEPICK_ROWS*FILE_INFO
