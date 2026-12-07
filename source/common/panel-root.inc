;----------------------------------------------------------------------------
; MXOS. Виртуальный корень файловой панели NC или FILEPICK.
; Вход panelRootDrives: HL = буфер для восьми FILE_INFO, DE = 8 байт
; временной памяти в текущем банке. Зарегистрированные диски перечисляются
; в порядке DOS без смены тома. На выходе HL = число строк, CF/A = ошибка.
; panelRootParent — готовая запись для начала корневого каталога тома.
; У каждой строки в последнем байте цвет каталога. AF/BC/DE/HL рабочие.
;----------------------------------------------------------------------------
panelRootDrives:
    push hl
    ex de,hl
    push hl
    ld bc,8
    MXOS_CALL_REGS MXOS_DOS_FILE_GET_DRIVES
    pop de
    pop hl
    ret c
    ld c,b
    ld a,b
    or a
    jp z,.done
.row:
    push bc
    ld a,(de)
    inc de
    push de
    add a,'A'
    ld (hl),a
    inc hl
    ld (hl),':'
    inc hl
    ld de,panelRootParent+2
    ld b,FILE_INFO-2
.tail:
    ld a,(de)
    ld (hl),a
    inc de
    inc hl
    dec b
    jp nz,.tail
    pop de
    pop bc
    dec b
    jp nz,.row
.done:
    ld l,c
    ld h,0
    xor a
    ret
panelRootParent:
    DB "..         ",010h,0,0,0,071h
    ASSERT $-panelRootParent == FILE_INFO

; Вход: HL = смещение в панели с "..", B = вместимость страницы.
; Выход: HL и B для перечисления FAT, A = число добавленных строк (0/1).
panelRootWindow:
    ld a,h
    or l
    jp z,.first
    dec hl
    xor a
    ret
.first:
    dec b
    inc a
    ret

; Вход: L = видимый индекс, A = число добавленных строк, DE = массив FILE_INFO.
; Выход: HL = адрес записи FAT или виртуального родителя. AF/HL рабочие.
panelRootRow:
    or a
    jp z,.index
    ld a,l
    or a
    ld hl,panelRootParent
    ret z
    dec a
    ld l,a
.index:
    ld h,0
    DUP 4
        add hl,hl
    EDUP
    add hl,de
    ret

; Вход: A = номер диска DOS. Выход: том выбран в корне, DE = прежний каталог
; этого тома, CF/A = ошибка. Вызывающий код восстанавливает диск при ошибке.
panelRootOpenDrive:
    ld e,1
    MXOS_CALL_REGS MXOS_DOS_FILE_SELECT_DRIVE
    ret c
    ld a,DIR_OP_GET
    MXOS_CALL_REGS MXOS_DOS_DIRECTORY
    ret c
    push de
    ld de,0
    ld a,DIR_OP_SET
    MXOS_CALL_REGS MXOS_DOS_DIRECTORY
    pop de
    ret
