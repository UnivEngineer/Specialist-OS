;----------------------------------------------------------------------------
; MXOS
;
; Обновить геометрию NC и временное состояние интерфейса при входе или возврате.
;
; вход:
;   В FNT1 +5 находится ширина знака в пикселях, в +6 высота. Регистровых параметров нет.
;
; выход:
;   Геометрия, палитра строк и кэши ввода сброшены для установленного шрифта.
;   Шаг строки BIOS равен 10, X курсора задан в полупикселях. Старый запрос статуса
;   сброшен. AF, BC, DE, HL и флаги разрушены.
;----------------------------------------------------------------------------
ncLayoutInit:
    ld hl,vars.rowColors
    ld b,6*P_FILE_LIST_H
    ld a,COLOR_FILE
ncRowColorsInit:
    ld (hl),a
    inc hl
    dec b
    jp nz,ncRowColorsInit
    xor a
    IF NC_TOOLBAR_SNAPSHOTS >= 1
    ld (ncToolbarValid),a
    ENDIF
    IF NC_TOOLBAR_SNAPSHOTS == 2
    ld (ncToolbarValid+1),a
    ENDIF
    ld (ncCommandEditResume),a
    ld (ncCharText+1),a
    ld (ncCommandCursorKept),a
    ld (ncStatusInput),a
    ld (ncStatusPending),a
    ld a,(FONT_ENGINE_HEADER+6)
    ld (ncGlyphHeight),a
    ld a,(FONT_ENGINE_HEADER+5)
    ld hl,ncLayout6
    cp 4
    jp z,ncLayoutNarrow
    cp 8
    jp nz,ncLayoutCopy
    ld hl,ncLayout8
    jp ncLayoutCopy
ncLayoutNarrow:
    ld hl,ncLayout4
ncLayoutCopy:
    ld de,ncFontWidth
    ld b,ncLayoutEnd-ncFontWidth
ncLayoutByte:
    ld a,(hl)
    ld (de),a
    inc hl
    inc de
    dec b
    jp nz,ncLayoutByte
    jp ncDriveGlyphPadding
; Ширина шрифта, колонки, шаг X/2, байты ячейки, ёмкость, ширины строк
; заголовка, статуса, приглашения, ввода, ошибки, разделители и пара RECT.
ncLayout4: DB 4,3,32,6,P_FILE_LIST_H*3,44,43,94,36,40
    DW ncDividers4,ncView4
ncLayout8: DB 8,1,88,22,P_FILE_LIST_H,22,22,46,18,20
    DW ncDividers8,ncView8
ncLayout6: DB 6,2,48,10,FILE_LIST_SIZE,28,29,62,24,26
    DW g_fileDividers,ncView6
ncFontWidth:        DB 6
ncColumns:          DB 2
ncColumnStep:       DB 48
ncCellBytes:        DB 10
ncVisibleCount:     DB FILE_LIST_SIZE
ncHeaderChars:      DB 28
ncStatusChars:      DB 29
ncCommandChars:     DB 62
ncInputChars:       DB 24
ncErrorChars:       DB 26
ncDividers:         DW g_fileDividers
ncViewPair:         DW ncView6
ncLayoutEnd:
ncGlyphHeight:      DB 8
ncDrivePadLeft:     DB 1
ncDrivePadRight:    DB 0

; 4/6px glyphs have one empty left column. For RAW8 use the actual A..H
; glyphs, so shifting the 8px font's blank column needs no NC code change.
ncDriveGlyphPadding:
    IF NC_BANKED
    ld a,(ncGfxResult+16)
    ld (ncDrivePadLeft),a
    ld a,(ncGfxResult+17)
    ld (ncDrivePadRight),a
    ret
    ELSE
    ld a,1
    ld (ncDrivePadLeft),a
    xor a
    ld (ncDrivePadRight),a
    ld a,(ncFontWidth)
    cp 8
    ret nz
    ld hl,FONT_ADDR+'A'
    ld b,8
    ld c,0
ncDrivePaddingRow:
    push hl
    ld d,8
ncDrivePaddingGlyph:
    ld a,(hl)
    or c
    ld c,a
    inc l
    dec d
    jp nz,ncDrivePaddingGlyph
    pop hl
    inc h
    dec b
    jp nz,ncDrivePaddingRow
    ld a,c
    or a
    ret z
    xor a
    ld (ncDrivePadLeft),a
    ld a,c
    or a
    jp m,ncDrivePaddingRight
    ld a,1
    ld (ncDrivePadLeft),a
ncDrivePaddingRight:
    ld a,c
    and 1
    ret nz
    ld a,1
    ld (ncDrivePadRight),a
    ret

    ENDIF

; A=characters -> half-pixels, BC/DE/HL preserved.
ncTextAdvance:
    push bc
    ld b,a
    ld a,(ncFontWidth)
    rrca
    ld c,a
    xor a
ncTextAdvanceLoop:
    add a,b
    dec c
    jp nz,ncTextAdvanceLoop
    pop bc
    ret
; A=character count, L=baseline -> centered on screen. BC/DE preserved.
ncCenterLine:
    call ncTextAdvance
    or a
    rra
    cpl
    add a,97
    add a,2
    and 0FCh
    ld h,a
    ld (mx_cursorY),hl
    ret
ncSubVisible:
    push hl
    ld hl,ncVisibleCount
    sub (hl)
    pop hl
    ret
ncDrawFileDividers:
    ld hl,(ncDividers)
    jp draw
ncDividers4:
    G_LINE 0,4,208,184
    G_VLINE 0,64,7,201
    G_VLINE 0,128,7,201
    DB 0
ncDividers8:
    G_LINE 0,4,208,184
    DB 0

; NC выбирает один из двух RECT по активной панели. Набор зависит от шрифта.
    MACRO NC_PANEL_PAIR cols,pitch,cell
    PANEL_VIEW (SCROLL_LEFT<<8)+SCROLL_TOP,(cols-1)*pitch+cell,SCROLL_HEIGHT,P_FILE_LIST_H,cols,pitch,cell,10
    PANEL_VIEW ((SCROLL_LEFT+24)<<8)+SCROLL_TOP,(cols-1)*pitch+cell,SCROLL_HEIGHT,P_FILE_LIST_H,cols,pitch,cell,10
    ENDM
ncView4: NC_PANEL_PAIR 3,8,6
ncView6: NC_PANEL_PAIR 2,12,10
ncView8: NC_PANEL_PAIR 1,22,22

; Входов нет; HL=PANEL_VIEW активной панели, BC/DE сохранены, AF рабочие.
ncActiveView:
    ld hl,(ncViewPair)
    ld a,(state.activePanel)
    or a
    ret z
    push de
    ld de,PANEL_VIEW
    add hl,de
    pop de
    ret

; A=ячейка; DE=координаты относительно панели для старых вызовов вывода.
; BC/HL сохранены, AF рабочие.
ncSlotPosition:
    call ncAbsoluteSlotPosition
    ld a,(state.activePanel)
    or a
    ret z
    ld a,d
    sub 96
    ld d,a
    ret

; A=ячейка; DE=абсолютные координаты BIOS, BC/HL сохранены, AF рабочие.
ncAbsoluteSlotPosition:
    push hl
    push af
    call ncActiveView
    pop af
    call panelViewSlotPosition
    pop hl
    ret

; Вход A=номер ячейки; выход HL=абсолютный адрес её верха в VRAM.
; BC сохранён. DE/AF рабочие.
ncSlotVideoAddress:
    call ncAbsoluteSlotPosition
    ld a,d
    rrca
    rrca
    add a,high MX_SCREEN_BASE
    ld h,a
    ld a,e
    sub 8
    ld l,a
    ret

; Non-6px layouts use complete indexed rows; 6px retains bitmap scrolling.
; Empty slots are erased too, so a shrinking directory cannot leave old names.
ncPrintAdaptiveList:
    ld a,(ncVisibleCount)
    ld b,a
    ld c,0
    ld hl,(vars.fileListPtr)
ncAdaptiveSlot:
    ld a,c
    call ncSlotPosition
    push bc
    push hl
    push de
    ex de,hl
    call setCursorPosPanel
    call ncClearCell
    pop de
    pop hl
    ld a,(hl)
    cp 0FFh
    jp z,ncAdaptiveEmpty
    call printPanelFile
    inc hl
ncAdaptiveEmpty:
    pop bc
    inc c
    dec b
    jp nz,ncAdaptiveSlot
    ret
; Erase one aligned cell at current BIOS position, including line spacing.
ncClearCell:
    ld hl,(mx_cursorY)
    ld a,h
    rrca
    rrca
    add a,090h
    ld h,a
    ld a,l
    sub 8
    ld l,a
    ld a,(ncCellBytes)
    ld b,a
    IF NC_BANKED
    ld c,10
    xor a
    jp uiFillRectBytes
    ELSE
ncClearCellColumn:
    push hl
    ld c,10
    xor a
ncClearCellPixel:
    ld (hl),a
    inc l
    dec c
    jp nz,ncClearCellPixel
    pop hl
    inc h
    dec b
    jp nz,ncClearCellColumn
    ret
    ENDIF
