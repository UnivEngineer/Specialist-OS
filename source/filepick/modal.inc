; Геометрия окна и кнопок FilePick в обеих высотах.
PICK_BUTTON_Y = PICK_Y+PICK_HEIGHT-PICK_BTN_END-11
PICK_WARNING_COLOR = 0C1h

;----------------------------------------------------------------------------
; MXOS. Открыть модальное окно со штатными кнопками.
; вход: framePalette, manual и fontStep. Подложка уже сохранена клиентом.
; выход: окно в MAIN либо в очереди UI_GFX. AF/BC/DE/HL рабочие.
;----------------------------------------------------------------------------
pickOpenModal:
    ld a,(framePalette)
    call pickSetColor
    IFDEF PICK_RF_ONLY
    call pickBorderColor
    call pickSetColor
    jp rfDrawFrame
    ELSE
    ld hl,(pickModalLayout)
    ld de,pickSortButton-pickModal+UI_BUTTON.normal
    add hl,de
    ld de,UI_BUTTON
    ld (hl),a
    add hl,de
    ld (hl),a
    add hl,de
    ld (hl),a
    ld de,-UI_BUTTON.normal
    add hl,de
    ex de,hl
    ld a,(manual)
    cp FILEPICK_SAVE
    ld hl,openLabel
    jp nz,.font
    ld hl,saveLabel
.font:
    ld a,(fontStep)
    cp 4
    jp nz,.buttons
    ld a,(manual)
    cp FILEPICK_SAVE
    ld hl,openLabel8
    jp nz,.buttons
    ld hl,saveLabel8
.buttons:
    ex de,hl
    ld (hl),e
    inc hl
    ld (hl),d
    call pickBorderColor
    call pickSetColor
    ld a,(fontStep)
    add a,a
    ld hl,(pickModalLayout)
    call uiModalOpen
    ld hl,(pickTableList)
    ld c,(hl)
    inc hl
    IFDEF PICK_GFX
    ld a,GFX_DRAW
    jp gfxQueue
    ELSE
    xor a
    jp uiDraw
    ENDIF

pickModal:
    UI_MODAL_SIZED_BEGIN PICK_BYTES*8,PICK_BODY_HEIGHT,1,3
pickSortButton:
    UI_MODAL_SIZED_ROW 0,64+80+80+2*UI_MODAL_BUTTON_GAP
    UI_MODAL_NEXT_BUTTON sortLabel,64,0
    UI_MODAL_NEXT_BUTTON cancelLabel,80,0
    UI_MODAL_NEXT_BUTTON openLabel,80,0
    UI_MODAL_END

PICK_LEFT_4 = ((48-FILEPICK_WIDTH_4)/2)*8
PICK_LEFT_8 = (384-FILEPICK_WIDTH_8*8)/2
PICK_TOP_8  = (256-PICK_HEIGHT)/2
    IFDEF PICK_LITE
PICK_PITCH4 = (FILEPICK_WIDTH_4/2)*8
PICK_PITCH3 = FILEPICK_WIDTH_6*8/2
PICK_COLS4  = 2
PICK_COLS3  = 2
PICK_RULE4  = -1
    ELSE
PICK_PITCH4 = 7*8             ; Шесть байтов имени и отдельный байт разделителя.
PICK_PITCH3 = 11*8
PICK_COLS4  = 4
PICK_COLS3  = 3
PICK_RULE4  = 3
    ASSERT 8+3*PICK_PITCH4+12*4 <= (FILEPICK_WIDTH_4-1)*8
    ENDIF
pickModal4:
    UI_MODAL_SIZED_BEGIN FILEPICK_WIDTH_4*8,PICK_BODY_HEIGHT,1,3
pickSortButton4:
    UI_MODAL_SIZED_ROW 0,48+64+64+2*UI_MODAL_BUTTON_GAP
    UI_MODAL_NEXT_BUTTON sortLabel,48,0
    UI_MODAL_NEXT_BUTTON cancelLabel,64,0
    UI_MODAL_NEXT_BUTTON openLabel,64,0
    UI_MODAL_END
pickModal8:
    UI_MODAL_SIZED_BEGIN FILEPICK_WIDTH_8*8,PICK_BODY_HEIGHT,1,3
pickSortButton8:
    UI_MODAL_SIZED_ROW 0,3*64+2*UI_MODAL_BUTTON_GAP
    UI_MODAL_NEXT_BUTTON sortLabel8,64,0
    UI_MODAL_NEXT_BUTTON cancelLabel8,64,0
    UI_MODAL_NEXT_BUTTON openLabel8,64,0
    UI_MODAL_END
    ASSERT pickSortButton4-pickModal4 == pickSortButton-pickModal && pickSortButton8-pickModal8 == pickSortButton-pickModal

; В списке перед объектами хранится размер одной команды GFX_DRAW.
    MACRO PICK_TABLE cols,pitch,tableLeft,tableTop,tableWidth,divider
    DB 6+5*(cols-1)+1
    G_LINE 80h,tableLeft+4,tableTop+PICK_TABLE_Y+PICK_TABLE_HEIGHT,tableWidth-8
    DUP cols-1,i
        G_VLINE 80h,tableLeft+pitch*(i+1)+divider,tableTop+UI_MODAL_TITLE_RULE+1,PICK_TABLE_Y+PICK_TABLE_HEIGHT-UI_MODAL_TITLE_RULE-1
    EDUP
    DB 0
    ENDM
PICK_PITCH2 = FILEPICK_WIDTH_8*8/2
    ASSERT (PICK_PITCH3 & 7) == 0 && 8+12*6 <= PICK_PITCH3-8
    ASSERT (PICK_PITCH2 & 7) == 0 && 8+12*8 <= PICK_PITCH2-8
pickGrid4: PICK_TABLE PICK_COLS4,PICK_PITCH4,PICK_LEFT_4,PICK_Y,FILEPICK_WIDTH_4*8,PICK_RULE4
pickGrid3: PICK_TABLE PICK_COLS3,PICK_PITCH3,PICK_LEFT,PICK_Y,PICK_BYTES*8,-1
pickGrid2: PICK_TABLE 2,PICK_PITCH2,PICK_LEFT_8,PICK_TOP_8,FILEPICK_WIDTH_8*8,-1
pickInitLayout:
    sub 2
    DUP 2
        add a,a
    EDUP
    ld e,a
    add a,a
    add a,e                     ; Запись из 12 байт.
    ld e,a
    ld d,0
    ld hl,pickLayouts
    add hl,de
    ld a,(hl)
    ld (columnStep),a
    inc hl
    ld a,(hl)
    ld (pageSize),a
    inc hl
    ld a,(hl)
    ld (pickVideo+1),a
    inc hl
    ld a,(hl)
    ld (pickWidth),a
    inc hl
    ld e,(hl)
    inc hl
    ld d,(hl)
    inc hl
    ex de,hl
    ld (pickTableList),hl
    ex de,hl
    ld e,(hl)
    inc hl
    ld d,(hl)
    ex de,hl
    ld (pickModalLayout),hl
    ex de,hl
    inc hl
    ld a,(hl)
    ld (frameTop),a
    ld (pickVideo),a
    inc hl
    ld a,(hl)
    ld (frameHeight),a
    inc hl
    ld a,(hl)
    inc hl
    ld h,(hl)
    ld l,a
    ld (pickView),hl
    ret
pickView: DW pickView6
pickVideo: DW PICK_VIDEO
pickWidth: DB PICK_BYTES
pickTableList: DW 0
pickModalLayout: DW 0
pickLayouts:
    DB PICK_PITCH4/2,PICK_LINES*PICK_COLS4,90h+PICK_LEFT_4/8,FILEPICK_WIDTH_4
    DW pickGrid4,pickModal4
    DB PICK_Y,PICK_HEIGHT
    DW pickView4
    DB PICK_PITCH3/2,PICK_LINES*PICK_COLS3,high PICK_VIDEO,PICK_BYTES
    DW pickGrid3,pickModal
    DB PICK_Y,PICK_HEIGHT
    DW pickView6
    DB PICK_PITCH2/2,PICK_LINES*2,90h+PICK_LEFT_8/8,FILEPICK_WIDTH_8
    DW pickGrid2,pickModal8
    DB PICK_TOP_8,PICK_HEIGHT
    DW pickView8
    MACRO PICK_PANEL_VIEW panelX,panelY,cols,pitch,font
    PANEL_VIEW ((90h+panelX/8+1)<<8)+panelY+PICK_TABLE_Y,(cols-1)*pitch/8+12*font/8,PICK_TABLE_HEIGHT,PICK_LINES,cols,pitch/8,12*font/8,PICK_ROW_STEP
    ENDM
pickView4: PICK_PANEL_VIEW PICK_LEFT_4,PICK_Y,PICK_COLS4,PICK_PITCH4,4
pickView6: PICK_PANEL_VIEW PICK_LEFT,PICK_Y,PICK_COLS3,PICK_PITCH3,6
pickView8: PICK_PANEL_VIEW PICK_LEFT_8,PICK_TOP_8,2,PICK_PITCH2,8
    ENDIF

;----------------------------------------------------------------------------
; MXOS. Напечатать заголовок или сообщение поверх прежнего текста.
; вход: HL=ASCIIZ, помещающаяся в pathCells. Выход: AF/BC/DE/HL рабочие.
;----------------------------------------------------------------------------
pickModalTitle:
    ex de,hl
    call pathTail
    ld a,(pathCells)
    sub b
    or a
    rra
    ld c,a
    ld hl,column
    or a
    jp z,.text
.pad:
    ld (hl),' '
    inc hl
    dec c
    jp nz,.pad
.text:
    ld a,(pathCells)
    add a,b
    inc a
    or a
    rra
    ld b,a
    call fillPathCells
    IFDEF PICK_RF_ONLY
    ld a,(textX)
    ld h,a
    ld l,PICK_Y+PICK_TITLE_Y
    call pickBorderColor
    jp textAtColor
    ELSE
    ex de,hl
    jp uiModalTitle
    ENDIF

;----------------------------------------------------------------------------
; MXOS. Вывести дорожку с движком, сохраняя обе линии внешней рамки.
; вход: frameHeight, frameThumb и биты направления в frameScroll.
; выход: обновлён один экранный столбец. AF/BC/DE/HL рабочие.
;----------------------------------------------------------------------------
pickPanelTrack:
    call pickBorderColor
    call pickSetColor
    ld a,(frameThumb)
    sub PICK_TABLE_Y
    ld e,a
    ld a,(frameScroll)
    or a
    ld a,e
    jp nz,.thumb
    ld a,0FFh
.thumb:
    ld hl,column
    ld c,PICK_TABLE_HEIGHT
    call uiCompactFrameColumn
    IFNDEF PICK_RF_ONLY
    ld hl,(pickVideo)
    ld a,(pickWidth)
    add a,h
    dec a
    ld h,a
    ld a,(frameTop)
    add a,PICK_TABLE_Y
    ld l,a
    ENDIF
    IFDEF PICK_GFX
    ld (gfxHL),hl
    ld hl,256+PICK_TABLE_HEIGHT
    ld (gfxBC),hl
    ld c,l
    ld hl,column
    ld a,GFX_TILE_COLUMN
    jp gfxQueue
    ELSE
    IFNDEF PICK_RF_ONLY
    ld (trackCopy+MEM_COPY_REQUEST.destinationOffset),hl
    ENDIF
    ld hl,trackCopy
    jp mx_memcpyFar
trackCopy: MEM_COPY_REQUEST 1,column,0,PICK_VIDEO+(PICK_BYTES-1)*256+PICK_TABLE_Y,PICK_TABLE_HEIGHT
    ENDIF
; Цвет двойной рамки и крайнего столбца с дорожкой. Фон текущей темы сохранён.
pickBorderColor:
    ld a,(pickTruncated)
    or a
    ld a,(framePalette)
    ret z
    ld a,PICK_WARNING_COLOR
    jp panelColor
pickFillTrack:
    ld (hl),a
    inc hl
    dec c
    jp nz,pickFillTrack
    ret

    IFDEF PICK_RF_ONLY
pickSetColor:
    ld (IO_COLOR),a
    ret
    INCLUDE "rf-frame.inc"
    ELSE
    IFDEF PICK_RESIDENT
uiModalOpen       = @uiModalOpen
uiModalTitle      = @uiModalTitle
uiModalFocusIndex = @uiModalFocusIndex
uiModalFocusKey   = @uiModalFocusKey
uiFocusButtonAt   = @uiFocusButtonAt
uiSelectButton    = @uiSelectButton

; MXOS. Выделить кнопку при переходе из поля пути.
; Вход: A=индекс кнопки, C=число кнопок, общая форма уже открыта.
; Выход: линейная навигация активна, AF/BC/DE/HL рабочие.
uiModalFocusLinear:
    ld (uiModalFocusIndex),a
    ld a,c
    ld (@uiFocusCount),a
    ld a,UI_FOCUS_LINEAR
    ld (@uiModalFocusMode),a
    ld a,(uiModalFocusIndex)
    call uiFocusButtonAt
    ld a,1
    jp uiSelectButton
    ELSE
    DEFINE UI_BUTTON_FULL_PAINT
    DEFINE UI_BUTTON_COLOR pickSetColor
    DEFINE UI_BUTTON_CURSOR pickModalCursor
    DEFINE UI_BUTTON_PRINT pickModalPrint
    DEFINE mx_setCursorPos pickModalCursor
    DEFINE FONT_ENGINE_RAWZ pickModalPrint
    INCLUDE "../../sdk/asm/lib/ui-text-align.inc"
    INCLUDE "../../sdk/asm/lib/ui-button.inc"
    DEFINE UI_MODAL_FOCUS
    DEFINE UI_MODAL_FOCUS_LINEAR_ONLY
    INCLUDE "../../sdk/asm/lib/ui-modal.inc"
    UNDEFINE mx_setCursorPos
    UNDEFINE FONT_ENGINE_RAWZ
    ENDIF

    IFDEF PICK_GFX
pickSetColor:
    ld (gfxColor),a
    ret
pickModalCursor:
    ld (gfxCursor),hl
    ret
pickModalPrint:
    ld a,(gfxColor)
    jp gfxText
uiDraw:
    ; uiModalOpen передаёт список объектов перед первым дескриптором кнопки.
    ld c,pickSortButton-pickModal-7
    ld a,GFX_DRAW
    jp gfxQueue
uiFillRectPixels:
    ld (gfxAF+1),a
    ld a,GFX_FILL
    jp pickQueueRect
    IFDEF PICK_RESIDENT
pickRecolorButton:
    ld a,GFX_RECOLOR
    jp pickQueueRect
    ENDIF
uiFrameRectPixels:
    ld (gfxAF+1),a
    ld a,GFX_FRAME
pickQueueRect:
    ld (gfxHL),hl
    ex de,hl
    ld (gfxDE),hl
    ld h,b
    ld l,c
    ld (gfxBC),hl
    ld c,0
    jp gfxQueue
    INCLUDE "../../sdk/asm/lib/ui-input-field.inc"
    ELSE
pickSetColor:
    ld (IO_COLOR),a
    ret
pickModalCursor = mx_setCursorPos
pickModalPrint:
    MXOS_CALL_REGS MXOS_BIOS_PRINT_STRING_RAW_Z
    ret
    INCLUDE "far-ui.inc"
    ENDIF
    ENDIF
