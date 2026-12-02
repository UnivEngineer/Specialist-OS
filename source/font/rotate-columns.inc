; Keep both glyph codes in L/C for the eight rows of one screen column.
; Position the two fragments before the final rotation to merge them in A.
    MACRO ROTATE_COLUMN_BYTE offset,inverse
    ld a,(bc)
    IF offset == 0
    ; Put the right glyph's high two bits above the six left-glyph bits.
    and 30h
    add a,a
    add a,a
    or (hl)
    rlca
    rlca
    ELSE
    rrca
    rrca
    IF offset == 1
    ; The left glyph wraps around the four middle bits of the right glyph.
    xor (hl)
    and 0C3h
    xor (hl)
    rrca
    rrca
    ELSE
    and 0C0h
    or (hl)
    ENDIF
    ENDIF
    IFNDEF FONT_ROTATE_SHARED
    IF inverse
    cpl
    ENDIF
    ld (de),a
    ENDIF
    ENDM

    MACRO GLYPH_COLUMN offset,mask,inverse,up,hp,bp
    ld hl,(codes+offset)
    IF offset == 0
    ld c,h
    ELSE
    ld c,l
    ld l,h
    ENDIF
    IFDEF FONT_ROTATE_SHARED
    ld h,FONT_RASTER_ADDR/256+up*(FONT_ROWS-1)
    ld b,h
    DUP FONT_ROWS,n
    ROTATE_COLUMN_BYTE offset,inverse
    IF n == 0
hp:
    ENDIF
    IF n == 1
bp:
    ENDIF
    nop                          ; Установщик полярности заменяет на CPL.
    ld (de),a
    IF n < FONT_ROWS-1
    COLUMN_STEP up
    ENDIF
    EDUP
    ELSE
    ; Down steps after writing and leaves E below the last row. Up steps
    ; before writing and leaves E on the top row for the next column.
    ld h,FONT_RASTER_ADDR/256+up*FONT_ROWS
    ld b,h
.rows:
    DUP 4
    IF up
    COLUMN_STEP up
    ENDIF
    ROTATE_COLUMN_BYTE offset,inverse
    IF !up
    COLUMN_STEP up
    ENDIF
    EDUP
    ld a,h
    cp FONT_RASTER_ADDR/256+FONT_ROWS*(1-up)
    jp nz,.rows
    ENDIF
    ENDM
