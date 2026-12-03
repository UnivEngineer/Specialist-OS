unpack:
    ld b,000h
    jp token
match_short:
    xor (hl)
    push de
    inc hl
    ld e,(hl)
    jp m,distance_long
distance_short:
    ld d,0FFh
    add a,003h
    cp 012h
    jp nc,length_extra
match_count:
    ld c,a
match_copy:
    inc hl
    ex (sp),hl
    ex de,hl
    add hl,de
    ld a,(hl)
    inc hl
    ld (de),a
    inc de
    dec bc
    ld a,(hl)
    inc hl
    ld (de),a
    inc de
    dec bc
    call copy_bytes
    pop hl
token:
    ld a,(hl)
    and 070h
    jp z,match_short
    cp 070h
    jp z,literal_long
    rrca
    rrca
    rrca
    rrca
    ld c,a
    ld b,(hl)
    inc hl
literal_byte:
    ld a,(hl)
    ld (de),a
    inc hl
    inc de
    dec c
    jp nz,literal_byte
    push de
    ld e,(hl)
    ld a,08Fh
    and b
    ld b,000h
    jp p,distance_short
distance_long:
    inc hl
    ld d,(hl)
    add a,083h
    cp 012h
    jp c,match_count
length_extra:
    inc hl
    add a,(hl)
    jp nc,match_count
    ld b,a
    inc hl
    ld c,(hl)
    jp nz,match_copy
    inc hl
    ld b,(hl)
    ld a,b
    or c
    jp nz,match_copy
    pop de
    ret
literal_long:
    xor (hl)
    push af
    ld a,007h
    inc hl
    add a,(hl)
    jp c,literal_word
    ld c,a
literal_copy:
    inc hl
    call copy_bytes
    pop af
    push de
    ld e,(hl)
    jp p,distance_short
    jp distance_long
literal_word:
    ld b,a
    inc hl
    ld c,(hl)
    jp nz,literal_copy
    inc hl
    ld b,(hl)
    jp literal_copy
copy_bytes:
    xor a
    or b
    jp z,copy_small
    rra
    ld b,a
    ld a,c
    rra
    ld c,a
    inc bc
    jp c,copy_odd
    dec bc
copy_pair:
    ld a,(hl)
    ld (de),a
    inc hl
    inc de
copy_odd:
    ld a,(hl)
    ld (de),a
    inc hl
    inc de
    dec bc
    ld a,b
    or c
    jp nz,copy_pair
    ret
copy_small:
    or c
    rra
    ld c,a
    inc c
    jp c,copy_small_odd
    dec c
copy_small_pair:
    ld a,(hl)
    ld (de),a
    inc hl
    inc de
copy_small_odd:
    ld a,(hl)
    ld (de),a
    inc hl
    inc de
    dec c
    jp nz,copy_small_pair
    ret
