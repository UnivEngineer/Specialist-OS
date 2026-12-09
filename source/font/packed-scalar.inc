; HL — экран, DE — строка глифа. B задаёт маску записываемых пикселей.
    MODULE packedScalar
    ex de,hl
    ld e,c
page0_0: ld d,0
    ld b,0FCh
    jp z,column
    dec a
page2_0: ld d,0
    ld b,03Fh
    jp z,column
    dec a
    jp nz,phase6
page1_0: ld d,0
    ld b,0Fh
    push hl
    call column
    pop hl
    inc h
page2_1: ld d,0
    ld b,0C0h
    jp column
phase6:
page0_1: ld d,0
    ld b,3
    push hl
    call column
    pop hl
    inc h
page1_1: ld d,0
    ld b,0F0h
column:
    call profile_inverseByte
    or a
    jp nz,columnInverse
    MACRO PACKED_PIXEL inverse
    ld a,(de)
    xor (hl)
    and b
    xor (hl)
    IF inverse
    xor b
    ENDIF
    ld (hl),a
    ENDM
    MACRO PACKED_SCALAR_COLUMN inverse
    DUP FONT_ROWS-1
        PACKED_PIXEL inverse
        inc d
        FONT_STEP_SCREEN hl,l
    EDUP
    PACKED_PIXEL inverse
    ret
    ENDM
    PACKED_SCALAR_COLUMN 0
columnInverse:
    PACKED_SCALAR_COLUMN 1
    ENDMODULE
