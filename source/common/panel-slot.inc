; A — индекс ячейки в списке по колонкам. DE — координаты BIOS, BC/HL сохранены.
PANEL_SLOT_NAME:
    ld de,PANEL_SLOT_XY
.column:
    IFDEF PANEL_SLOT_DYNAMIC
    push hl
    ld hl,visibleLines
    cp (hl)
    pop hl
    ELSE
    cp PANEL_SLOT_LINES
    ENDIF
    jp c,.row
    IFDEF PANEL_SLOT_DYNAMIC
    push hl
    ld hl,visibleLines
    sub (hl)
    pop hl
    ELSE
    sub PANEL_SLOT_LINES
    ENDIF
    push af
    ld a,(PANEL_SLOT_STEP)
    add a,d
    ld d,a
    pop af
    jp .column
.row:
    push bc
    IF PANEL_SLOT_HEIGHT == 9
    ld c,a
    add a,a
    ELSE
    ASSERT PANEL_SLOT_HEIGHT == 10
    add a,a
    ld c,a
    ENDIF
    add a,a
    add a,a
    add a,c
    add a,e
    ld e,a
    pop bc
    ret

    UNDEFINE PANEL_SLOT_NAME
    UNDEFINE PANEL_SLOT_XY
    UNDEFINE PANEL_SLOT_LINES
    UNDEFINE PANEL_SLOT_HEIGHT
    UNDEFINE PANEL_SLOT_STEP
