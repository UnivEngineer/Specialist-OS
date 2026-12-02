;----------------------------------------------------------------------------
; MXOS
; Вывести глиф C из десятистрочных плоскостей в MAIN. У одиночного глифа
; экранные байты частичные, поэтому каждый столбец проходит с собственной
; маской. Вход и выход совпадают со scalar в RAMFNT.asm.
;----------------------------------------------------------------------------
    ld a,c
    ld (rfScalarGlyph),a
    ld hl,(mon2_vars.cursorY)
    ld a,h
    cp 190
    call nc,biosEngineNewLine
    ld hl,(mon2_vars.cursorY)
    ld a,h
    add a,3
    ld (mon2_vars.cursorX),a
    ld a,l
    sub 8
    ld l,a
    ld a,h
    ld c,a
    rrca
    rrca
    and 03Fh
    add a,high MX_SCREEN_BASE
    ld h,a
    ld (rfScalarScreen),hl
    ld a,(mon2_vars.inverse)
    ld b,a
    ld a,c
    and 3
    jp z,rfPhase0
    dec a
    jp z,rfPhase1
    dec a
    jp z,rfPhase2
    ; Записать десять строк одного экранного столбца. B хранит инверсию.
    MACRO RF_SINGLE plane,mask,right,writer,last
    RF_POINTER rfScalarGlyph,plane
    ex de,hl
    ld hl,(rfScalarScreen)
    IF right
    inc h
    ENDIF
    ld c,mask
    IF last
    jp writer
    ELSE
    call writer
    ENDIF
    ENDM
    RF_SINGLE 1,003h,0,rfWriteRows,0
    IF RF_PRE == 1
    RF_SINGLE 1,0F0h,1,rfWriteRows,1
    ELSE
    RF_SINGLE 2,0F0h,1,rfWriteRows,1
    ENDIF
rfPhase2:
    IF RF_PRE == 1
    RF_SINGLE 2,00Fh,0,rfWriteRows,0
    RF_SINGLE 2,0C0h,1,rfWriteRows,1
    ELSE
    RF_SINGLE 3,00Fh,0,rfWriteRows,0
    RF_SINGLE 4,0C0h,1,rfWriteRows,1
    ENDIF
rfPhase1:
    IF RF_PRE == 1
    RF_SINGLE 0,03Fh,0,rfWriteRows,1
    ELSE
    RF_SINGLE 5,03Fh,0,rfWriteRows,1
    ENDIF
rfPhase0:
    IF RF_PRE == 1
    RF_SINGLE 0,0FCh,0,rfWriteShifted,1
    ELSE
    RF_SINGLE 0,0FCh,0,rfWriteRows,1
    ENDIF
    MACRO RF_SCALAR_ROWS shift
    DUP 10,i
    ld a,(de)
    IF shift
    add a,a
    add a,a
    ENDIF
    xor b
    xor (hl)
    and c
    xor (hl)
    ld (hl),a
    IF i != 9
    inc d
    inc hl
    ENDIF
    EDUP
    ret
    ENDM
rfWriteRows:
    RF_SCALAR_ROWS 0
    IF RF_PRE == 1
rfWriteShifted:
    RF_SCALAR_ROWS 1
    ENDIF
rfScalarGlyph:  DB 0
rfScalarScreen: DW 0
