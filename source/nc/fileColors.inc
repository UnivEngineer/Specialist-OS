    INCLUDE "../common/catalog-colors.inc"

; MXOS. HL=абсолютный адрес ячейки активной панели.
; Выход: HL=адрес её цвета, AF/BC/DE рабочие.
ncRowColorAt:
    ex de,hl
    call ncActiveView
    call panelViewSlotAt
    ld b,a
    ld a,(state.activePanel)
    or a
    ld a,b
    jp z,.color
    add a,3*P_FILE_LIST_H
.color:
    ld e,a
    ld d,0
    ld hl,vars.rowColors
    add hl,de
    ret

; HL=запись, курсор установлен на ячейку. Сохраняет обычный цвет даже
; при выводе активного выделения. BC/DE/HL сохранены.
ncPaintFileColor:
    push hl
    push de
    push bc
    call ncFileColor
    push af
    ld hl,(mx_cursorY)
    ld a,h
    rrca
    rrca
    add a,high MX_SCREEN_BASE
    ld h,a
    ld a,l
    sub 8
    ld l,a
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
    ENDIF
