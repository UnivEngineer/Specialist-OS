;----------------------------------------------------------------------------
; MXOS
; Нарисовать четыре глифа 6×10 в трёх полных экранных байтах на строку.
; вход: MAIN, HL = четыре проверенных кода, X кратен 4 и не превышает 180.
; выход: HL = продолжение, курсор продвинут на 12 единиц с переносом при
; достижении правого края. AF/BC/DE и рабочие операнды ядра меняются.
;----------------------------------------------------------------------------
rfQuad:
    MACRO RF_GLYPH target,expand
    ld a,(hl)
    inc hl
    IF RF_PRE
    ld (target),a
    ELSE
    push hl
    ld h,high rfRaster
    ld l,a
    ld de,target
    call expand
    pop hl
    ENDIF
    ENDM
    RF_GLYPH rfGlyph0,rfExpand0
    RF_GLYPH rfGlyph1,rfExpand4
    RF_GLYPH rfGlyph2,rfExpand6
    RF_GLYPH rfGlyph3,rfExpand0
    push hl
    ld hl,(mon2_vars.cursorY)
    ld a,l
    sub 8
    ld l,a
    ld a,h
    rrca
    rrca
    add a,high MX_SCREEN_BASE
    ld h,a
    ld (rfScreen),hl
    ; В каждой колонке HL и DE идут по двум глифам, BC — по экрану.
    IF !RF_PRE
    MACRO RF_POINTER glyph,plane
    ld hl,glyph
    ENDM
    ENDIF
    ; DE — левый глиф, HL — правый. Для упакованных поворотов выражение
    ; ((левый XOR правый) AND маска_левого) XOR правый собирает байт
    ; без временного регистра и без обращения к видеопамяти.
    MACRO RF_ROWS col,inverse
    DUP 10,i
    ld a,(de)
    IF RF_PRE == 2
    or (hl)
    ELSE
    IF col == 0
    add a,a
    add a,a
    ENDIF
    xor (hl)
    IF col == 0
    and 0FCh
    ELSEIF col == 1
    and 0F0h
    ELSE
    and 0C0h
    ENDIF
    xor (hl)
    ENDIF
    IF inverse
    cpl
    ENDIF
    ld (bc),a
    IF i != 9
    inc bc
    IF RF_PRE
    inc d
    inc h
    ELSE
    inc de
    inc hl
    ENDIF
    ENDIF
    EDUP
    ENDM
    MACRO RF_COLUMN col,left,right,lp,rp,inverted,done
    RF_POINTER left,lp
    ex de,hl
    RF_POINTER right,rp
    push hl
    ld hl,(rfScreen)
    DUP col
    inc h
    EDUP
    ld b,h
    ld c,l
    pop hl
    ld a,(mon2_vars.inverse)
    or a
    jp nz,inverted
    RF_ROWS col,0
    jp done
inverted:
    RF_ROWS col,1
done:
    ENDM
    IF RF_PRE == 2
    RF_COLUMN 0,rfGlyph0,rfGlyph1,0,1,rfInverse0,rfDone0
    RF_COLUMN 1,rfGlyph1,rfGlyph2,2,3,rfInverse1,rfDone1
    RF_COLUMN 2,rfGlyph2,rfGlyph3,4,5,rfInverse2,rfDone2
    ELSE
    RF_COLUMN 0,rfGlyph0,rfGlyph1,0,1,rfInverse0,rfDone0
    RF_COLUMN 1,rfGlyph1,rfGlyph2,1,2,rfInverse1,rfDone1
    RF_COLUMN 2,rfGlyph2,rfGlyph3,2,0,rfInverse2,rfDone2
    ENDIF
    ld a,(mon2_vars.cursorX)
    add a,12
    ld (mon2_vars.cursorX),a
    cp 192
    ld hl,(mon2_vars.cursorY)
    call nc,biosEngineNewLine
    pop hl
    ret
rfScreen: DW 0
    IF RF_PRE
rfGlyph0: DB 0
rfGlyph1: DB 0
rfGlyph2: DB 0
rfGlyph3: DB 0
    ELSE
rfGlyph0: DS 10
rfGlyph1: DS 10
rfGlyph2: DS 10
rfGlyph3: DS 10
; HL указывает на код в первой странице растра, DE — на десять байтов
; текущей четвёрки. Обе краевые строки уже подготовлены при сборке.
    MACRO RF_EXPAND name,shift
name:
    DUP 10,i
    ld a,(hl)
    IF shift == 4
    DUP 4
    rlca
    EDUP
    ELSEIF shift == 6
    rrca
    rrca
    ENDIF
    ld (de),a
    IF i != 9
    inc de
    inc h
    ENDIF
    EDUP
    ret
    ENDM
    RF_EXPAND rfExpand0,0
    RF_EXPAND rfExpand4,4
    RF_EXPAND rfExpand6,6
    ENDIF
