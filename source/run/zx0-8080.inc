; Декодер ZX0 для 8080, Иван Городецкий, версия 4, 23.02.2021.
; По декодеру ZX0 для Z80, Einar Saukas. Условия в zx0-LICENSE.txt.
; HL — начало потока ZX0 v1, BC — начало распакованного буфера.
; При конце BC указывает за распакованными данными, остальные регистры рабочие.
packInflate:
    ld de,0FFFFh
    push de
    inc de
    ld a,080h
.literals:
    call .gamma
    call packInflateCopy
    add a,a
    jp c,.offset
    call .gamma
.repeat:
    ex (sp),hl
    push hl
    add hl,bc
    call packInflateCopy
    pop hl
    ex (sp),hl
    add a,a
    jp nc,.literals
.offset:
    call .gamma
    ld d,a
    pop af
    xor a
    sub e
    ret z
    ld e,d
    ld d,a
    ld a,e
    push bc
    ld b,a
    ld a,d
    rra
    ld d,a
    ld a,(hl)
    rra
    ld e,a
    ld a,b
    pop bc
    inc hl
    push de
    ld de,1
    call nc,.moreBits
    inc de
    jp .repeat
.gamma:
    inc e
.nextBit:
    add a,a
    jp nz,.bitReady
    ld a,(hl)
    inc hl
    rla
.bitReady:
    ret c
.moreBits:
    ex de,hl
    add hl,hl
    ex de,hl
    add a,a
    jp nc,.nextBit
    inc e
    jp .nextBit

packInflateCopy:
    push af
    call packCopy
    pop af
    ret
packCopy:
    ld a,(hl)
    ld (bc),a
    inc hl
    inc bc
    dec de
    ld a,d
    or e
    jp nz,packCopy
    ret
