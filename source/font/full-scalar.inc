; HL — глиф, DE — экран, B — маска сохранения фона.
    MODULE scalarPre
    ld l,c
    jp z,phase0
    dec a
    ld h,FONT_RASTER_ADDR >> 8
    ld b,0C0h
    jp z,column
    dec a
    jp nz,phase6
left4: ld h,0
    ld bc,0F03Fh                ; Маски фона левого и правого столбцов.
    jp split
phase6: ld h,0
    ld bc,0FC0Fh
split:
    push de
    push bc
    call column
    pop bc
    pop de
    inc d
    inc h                      ; За последней строкой слева лежит первая справа.
    ld b,c
    jp column
phase0: ld h,0
    ld b,3
column:
    ld a,(mon2_vars.inverse)
    or a
    jp nz,columnInverse
columnNormal:
    DUP FONT_ROWS-1
        ld a,(de)
        and b
        or (hl)
        ld (de),a
        inc h
        FONT_STEP_SCREEN de,e
    EDUP
    ld a,(de)
    and b
    or (hl)
    ld (de),a
    ret
columnInverse:
    ; XOR только в области глифа. C свободен, маска второго столбца
    ; задаётся вызывающим непосредственно после возврата из первого столбца.
    ld a,b
    cpl
    ld c,a
    DUP FONT_ROWS-1
        ld a,(de)
        and b
        or (hl)
        xor c
        ld (de),a
        inc h
        FONT_STEP_SCREEN de,e
    EDUP
    ld a,(de)
    and b
    or (hl)
    xor c
    ld (de),a
    ret
    ENDMODULE
