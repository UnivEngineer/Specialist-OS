;----------------------------------------------------------------------------
; MXOS. Обработать смену канонического каталога панели.
; Вход: HL=новый путь, DE=старый, BC=история (счётчик и MAX_PATH/2
; смещений), A=первый видимый индекс старого каталога. Пути ASCIIZ.
; Выход: CF=1 при подъёме на один уровень, DE=имя покинутой папки,
; A=сохранённое начало страницы (0 без истории). Остальные регистры рабочие.
;----------------------------------------------------------------------------
panelDirectoryChange:
    push bc
    push af
    push de
    push hl
    call panelChildLeaf
    jp c,.up
    jp z,.same
    pop de
    pop hl
    call panelChildLeaf
    pop bc
    ld a,b
    pop hl
    jp nc,.clear
    ld e,(hl)
    push af
    ld a,e
    cp MAX_PATH/2
    jp c,.room
    ld e,0
    ld (hl),e
.room:
    pop af
    ld d,0
    inc (hl)
    inc hl
    add hl,de
    ld (hl),a
    or a
    ret
.clear:
    ld (hl),0
    ret
.same:
    pop hl
    pop de
    pop af
    pop bc
    xor a
    ret
.up:
    pop hl
    pop hl
    pop af
    pop hl
    ld a,(hl)
    or a
    jp z,.ready
    ld c,a
    ld b,0
    dec (hl)
    add hl,bc
    ld a,(hl)
.ready:
    scf
    ret

; HL=предполагаемый родитель, DE=потомок. CF=1 и DE=имя только
; для непосредственного потомка. При CF=0 флаг Z отмечает совпадение путей.
panelChildLeaf:
    ld a,(hl)
    or a
    jp z,.no
.prefix:
    ld a,(hl)
    or a
    jp z,.separator
    call ncStrings.upperCase
    ld b,a
    ld a,(de)
    call ncStrings.upperCase
    cp b
    jp nz,.no
    inc hl
    inc de
    jp .prefix
.separator:
    ld a,(de)
    or a
    ret z
    dec hl
    ld a,(hl)
    cp 05Ch
    jp z,.leaf
    ld a,(de)
    cp 05Ch
    jp nz,.no
    inc de
.leaf:
    ld a,(de)
    or a
    ret z
    ld h,d
    ld l,e
    ld b,13
.check:
    ld a,(hl)
    or a
    jp z,.found
    cp 05Ch
    jp z,.no
    inc hl
    dec b
    jp nz,.check
.no:
    xor a
    inc a
    ret
.found:
    scf
    ret

; HL=FILE_INFO, DE=искомое имя ASCIIZ, BC=буфер 13 байт, A=маска атрибута
; (0 для любой записи). ZF=1 при совпадении имени и атрибута. Регистры рабочие.
panelEntryMatches:
    or a
    jp z,.name
    push hl
    push de
    ld de,FILE_INFO.attrib
    add hl,de
    and (hl)
    pop de
    pop hl
    jp nz,.name
    inc a
    ret
.name:
    push de
    ld d,b
    ld e,c
    call compactName
    ld h,b
    ld l,c
    pop de
.compare:
    ld a,(de)
    call ncStrings.upperCase
    ld b,a
    ld a,(hl)
    call ncStrings.upperCase
    cp b
    ret nz
    inc hl
    inc de
    or a
    jp nz,.compare
    ret
