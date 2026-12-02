; HL — аргумент ASCIIZ. Для -KOI7 и -KOI8 вернуть A=FFh или 00h, CF=0.
parseEncoding:
    ld de,.prefix
    ld b,4
.next:
    ld a,(hl)
    and 0DFh
    ld c,a
    ld a,(de)
    and 0DFh
    cp c
    scf
    ret nz
    inc hl
    inc de
    dec b
    jp nz,.next
    ld a,(hl)
    sub '7'
    cp 2
    ccf
    ret c
    dec a
    ld c,a
    inc hl
    ld a,(hl)
    or a
    jp z,.ready
.space:
    cp ' '
    jp z,.skip
    cp 9
    scf
    ret nz
.skip:
    inc hl
    ld a,(hl)
    cp ' '
    jp z,.space
    cp 9
    jp z,.space
.ready:
    ld a,c
    or a
    ret
.prefix: DB '-KOI'
