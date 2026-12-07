uiToolbar:
    ld de,090F7h
; D — первый столбец VRAM, E — верхняя строка (0..247).
uiToolbarAt:
    ld a,d
    ld (toolbarNativeColumn),a
    ld a,e
    ld (toolbarNativeY),a
    ld a,b
    ld (toolbarNativeKeyColor),a
    ld a,c
    ld (toolbarNativeLabelColor),a
    IFDEF UI_TOOLBAR_DOS
    ld (toolbarList),hl
    call mx_getCursorPos
    push hl
    ld hl,mx_vars.inverse
    ld b,0
    ld a,MEM_OP_GET16
    call mx_memory
    push de
    ld hl,(toolbarList)
    ELSE
    ex de,hl
    ld hl,(mx_cursorY)
    push hl
    ld hl,(mx_vars.inverse)
    push hl
    ex de,hl
    ENDIF
toolbarNativeField:
    ld a,(hl)
    inc hl
    or a
    jp z,toolbarNativeCapture
    ld (toolbarNativeFieldSpec),a
    and 7Fh
    ld (toolbarNativeFieldWidth),a
    ld b,a
    push hl
    ; Fill complete field with the final background and attribute.
    call toolbarNativeColor
    IFDEF UI_TOOLBAR_DOS
    ld a,(toolbarNativeFieldWidth)
    ld b,a
toolbarDosFill:
    ld a,(toolbarNativeColumn)
    add a,b
    dec a
    ld h,a
    ld a,(toolbarNativeY)
    ld l,a
    ld (toolbarCopy+4),hl
    ld hl,toolbarCopy
    call mx_memcpyFar
    dec b
    jp nz,toolbarDosFill
    ELSE
    ld a,(toolbarNativeColumn)
    ld h,a
toolbarNativeFillColumn:
    ld a,(toolbarNativeY)
    ld l,a
    ld c,9
    ld a,(mx_vars.inverse)
toolbarNativeFillRow:
    ld (hl),a
    inc l
    dec c
    jp nz,toolbarNativeFillRow
    inc h
    dec b
    jp nz,toolbarNativeFillColumn
    ENDIF
    pop hl
    push hl
    ld b,0
toolbarNativeLength:
    ld a,(hl)
    or a
    jp z,toolbarNativeMeasured
    inc b
    inc hl
    jp toolbarNativeLength
toolbarNativeMeasured:
    ld a,b
    call toolbarNativeAdvance
    ld c,a
    ld a,(toolbarNativeFieldWidth)
    add a,a
    add a,a
    sub c
    rra
    ld c,a
    ld a,(toolbarNativeColumn)
    sub 90h
    add a,a
    add a,a
    add a,c
    ; Snap origin to the engine's 4/8-pixel cell; 6px accepts any X.
    ld h,a
    call toolbarNativeGlyphWidth
    cp 6
    ld a,h
    jp z,toolbarNativeXReady
    and 0FEh
    ld h,a
    call toolbarNativeGlyphWidth
    cp 4
    ld a,h
    jp z,toolbarNativeXReady
    and 0FCh
toolbarNativeXReady:
    ld h,a
    ld a,(toolbarNativeY)
    IFDEF UI_TOOLBAR_DOS
    add a,7                   ; RAW пишет также строку после базовой линии.
    ld l,a
    call mx_setCursorPos
    ELSE
    add a,8
    ld l,a
    ld (mx_cursorY),hl
    ENDIF
    pop hl
    ; A toolbar is a bitmap row, not a console stream. The FNT1 scalar entry
    ; draws a glyph and advances X without the console's post-glyph newline.
    ; In particular a full final field at Y=255 must never scroll the screen.
    call toolbarNativeText
    inc hl
    ld a,(toolbarNativeFieldWidth)
    ld b,a
    ld a,(toolbarNativeColumn)
    add a,b
    ld (toolbarNativeColumn),a
    jp toolbarNativeField
toolbarNativeColor:
    ld a,(toolbarNativeFieldSpec)
    and 80h
    ld a,(toolbarNativeKeyColor)
    ld de,0
    jp z,toolbarNativeSetColor
    ld a,(toolbarNativeLabelColor)
    dec de
toolbarNativeSetColor:
    ld (IO_COLOR),a
    IFDEF UI_TOOLBAR_DOS
    push hl
    ld a,e
    ld hl,toolbarFillBytes
    ld b,9
toolbarDosPattern:
    ld (hl),a
    inc hl
    dec b
    jp nz,toolbarDosPattern
    ld hl,mx_vars.inverse
    ld b,0
    ld a,MEM_OP_PUT16
    call mx_memory
    pop hl
    ELSE
    push hl
    ex de,hl
    ld (mx_vars.inverse),hl
    pop hl
    ENDIF
    ret
toolbarNativeCapture:
    IFDEF UI_TOOLBAR_DOS
    pop de
    ld hl,mx_vars.inverse
    ld b,0
    ld a,MEM_OP_PUT16
    call mx_memory
    pop hl
    call mx_setCursorPos
    ELSE
    pop hl
    ld (mx_vars.inverse),hl
    pop hl
    ld (mx_cursorY),hl
    ENDIF
    ret
toolbarNativeText:
    ld a,(hl)
    or a
    ret z
    IFDEF UI_TOOLBAR_DOS
    call mx_printCharRaw
    ELSE
    ld c,a
    push hl
    ld hl,(bios_upper.charGen)
    call FONT_ENGINE_SCALAR
    pop hl
    ENDIF
    inc hl
    jp toolbarNativeText
toolbarNativeAdvance:
    ld b,a
    call toolbarNativeGlyphWidth
    or a
    rra
    ld c,a
    xor a
    inc b
toolbarNativeMultiply:
    dec b
    ret z
    add a,c
    jp toolbarNativeMultiply
toolbarNativeColumn:        DB 0
toolbarNativeY:             DB 0
toolbarNativeFieldSpec:     DB 0
toolbarNativeFieldWidth:    DB 0
toolbarNativeKeyColor:      DB 0
toolbarNativeLabelColor:    DB 0
toolbarNativeGlyphWidth:
    IFDEF UI_TOOLBAR_DOS
    ld a,(fontStep)
    add a,a
    ELSE
    ld a,(FONT_ENGINE_HEADER+5)
    ENDIF
    ret
    IFDEF UI_TOOLBAR_DOS
toolbarList:       DW 0
toolbarCopy:       MEM_COPY_REQUEST 1,toolbarFillBytes,0,0,9
toolbarFillBytes:  DS 9,0
    ENDIF
