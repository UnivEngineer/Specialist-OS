printChar_c9:
    ; The next stop is a multiple of four cells, measured in 2px units.
    ld a,(FONT_ENGINE_HEADER+5)
    add a,a
    ld c,a
    inc h
    jp z,printChar_c0A          ; X=FFh находится за правой границей.
    xor a
printCharTabNext:
    add a,c
    cp 192
    jp nc,printChar_c0A
    cp h
    jp c,printCharTabNext
    jp saveVCursorHA
