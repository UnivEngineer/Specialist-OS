    INCLUDE "../common/catalog-colors.inc"

; Absolute screen address of a cell -> HL=software palette entry.
; BC/DE destroyed. Three columns reserved per panel; ascending column, then Y.
ncRowColorAt:
    ld a,h
    sub SCROLL_LEFT
    ld c,0
    cp 24
    jp c,ncRowColorPanel
    sub 24
    ld c,3*P_FILE_LIST_H
ncRowColorPanel:
    ld d,a
    ld a,(ncColumnStep)
    rrca
    rrca
    ld e,a
    ld a,d
ncRowColorColumn:
    sub e
    jp c,ncRowColorY
    ld d,a
    ld a,c
    add a,P_FILE_LIST_H
    ld c,a
    ld a,d
    jp ncRowColorColumn
ncRowColorY:
    ld a,l
    sub SCROLL_TOP
ncRowColorRow:
    sub 10
    jp c,ncRowColorReady
    inc c
    jp ncRowColorRow
ncRowColorReady:
    ld b,0
    ld hl,vars.rowColors
    add hl,bc
    ret

; HL=record, DE=relative BIOS coordinates. Store the normal color even when
; a retained cursor is printed inversely. BC/DE/HL preserved.
ncPaintFileColor:
    push hl
    push de
    push bc
    call ncFileColor
    push af
    ld a,d
    rrca
    rrca
    add a,090h
    ld h,a
    ld a,e
    sub 8
    ld l,a
    call activePanelPos
    call ncRowColorAt
    pop af
    ld (hl),a
    ld b,a
    ld a,(ncCurrentColor)
    cp COLOR_CURSOR
    jp z,ncPaintColorReady
    ld a,b
ncPaintColorReady:
    call ncSetColor
    pop bc
    pop de
    pop hl
    ret

; HL/BC=absolute source/destination, DE=width/height, as uiCopyTextRect.
; Colors are captured before any table or bitmap writes by the common API.
    IF NC_BITMAP_SCROLL
ncCopyColoredText:
    ld (ncColorCopyRequest),hl
    push hl
    ld h,b
    ld l,c
    ld (ncColorCopyRequest+2),hl
    pop hl
    ld a,d
    ld (ncColorCopyRequest+4),a
    ld a,e
    ld (ncColorCopyRequest+5),a
    push bc
    call ncRowColorAt
    ld (ncColorCopyRequest+6),hl
    pop hl
    call ncRowColorAt
    ld (ncColorCopyRequest+8),hl
    ld hl,ncColorCopyRequest
    call uiCopyTextRectColors
    ld (ncCurrentColor),a
    ret
ncColorCopyRequest: DS 10,0
    ENDIF
