; HL — остаток строки ProfileRAMFOS после кодировки. Вернуть HL на путь.
parseRfPath:
    ld a,(hl)
    cp '-'
    jp nz,.path
    ld de,.keep
    ld b,7
.next:
    ld a,(hl)
    and 0DFh
    ld c,a
    ld a,(de)
    and 0DFh
    cp c
    jp nz,imageError
    inc de
    inc hl
    dec b
    jp nz,.next
    ld a,(hl)
    cp ' '
    jp z,.skip
    cp 9
    jp nz,imageError
.skip:
    inc hl
    ld a,(hl)
    cp ' '
    jp z,.skip
    cp 9
    jp z,.skip
    ld a,1
    ld (keepRF),a
.path:
    ld a,(hl)
    or a
    jp z,imageError
    ret
.keep: DB '-KEEPRF'
keepRF: DB 0
