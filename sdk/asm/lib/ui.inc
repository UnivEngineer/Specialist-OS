; Локальная UI-библиотека для программы MAIN или DLL MAIN.
; Сначала INCLUDE для макросов. В секции кода DEFINE UI_IMPLEMENTATION
; и повторный INCLUDE включают процедуры и рабочие данные ровно один раз.
; DEFINE UI_PIXEL_RECT adds uiFillRectPixels/uiInverseRectPixels/uiFrameRectPixels; see
; ui-pixel-rect.inc for pixel coordinates, masks and register contracts.
; DEFINE UI_BYTE_RECT adds uiFillRectBytes/uiFrameRectBytes/uiRecolorRectBytes. Existing uiDraw,
; uiInverseRect and uiCopyRect remain the fast byte-aligned window path.
; DEFINE UI_TEXT_RECT adds uiCopyTextRect for 8-of-10 text-cell scrolling.
; DEFINE UI_TEXT_RECT_COLORS additionally enables a per-row palette copy;
; requires UI_TEXT_RECT. Descriptor and stack/overlap contracts: UI.md.
; DEFINE UI_BITMAP adds raw and software-palette bitmap save/restore.
; UI_MODAL_BEGIN/BUTTON/ROW/END declare shared button dialogs; include
; ui-modal.inc after ui-text-align.inc and ui-button.inc for their rendering.
; All public contracts and examples: UI.md. No application state is required.
    IFNDEF UI_DEFINITIONS
    DEFINE UI_DEFINITIONS
    INCLUDE "../hardware/spec_mx.inc"
    INCLUDE "../formats/font.inc"
    INCLUDE "ui-modal-metrics.inc"
; Формат списков объектов uiDraw. Координаты в пикселях.
; A: бит 7 — абсолютный X; иначе добавляется смещение из ABI-входа A.
; Список заканчивается одним нулевым байтом.
    MACRO G_WINDOW A,X,Y,W,H
        DB A|2, Y, 90h+(X>>3), H-6, (W>>3)-2
    ENDM
    MACRO G_MODAL_WINDOW arga,argx,argy,argw,argh
        DB arga|12h, argy, 90h+(argx>>3), argh-6, (argw>>3)-2
    ENDM
UI_COMPACT_THUMB       = 6
UI_COMPACT_FRAME_MASK  = 00Ah   ; Две линии правой рамки.
UI_COMPACT_THUMB_MASK  = 01Fh   ; Движок выступает на пиксель с каждой стороны.
    STRUCT UI_SCROLLBAR
x               DW 0
y               DB 0
length          DB 0
thickness       DB 0
horizontal      DB 0
total           DW 0
visible         DW 0
position        DW 0
    ENDS
uiNoticeTop    = 112
uiNoticeHeight = 32
    MACRO UI_MODAL_NOTICE
        DB 131,120,0,0,0
        DW 0
        G_MODAL_WINDOW 80h,128,uiNoticeTop,128,uiNoticeHeight
        DB 0
    ENDM
    STRUCT UI_BUTTON
text            DW 0
left            DB 0    ; X/2
width           DB 0    ; Width/2
top             DB 0
height          DB UI_MODAL_BUTTON_HEIGHT
font            DB 6
selected        DB 0
normal          DB 007h
focused         DB 003h
    ENDS
    MACRO G_LINE arga,argx,argy,argw
        DB arga|1, argy, 90h+(argx>>3), (((argx&7)+argw+7)>>3)-2, 0FFh>>(argx&7), (0FF00h>>((argw+argx)&7)) & 0FFh
    ENDM
    MACRO G_VLINE arga,argx,argy,argh
        DB arga|3, argy, 90h+(argx>>3), argh, 80h>>(argx&7)
    ENDM

; Shared centered modal style. BEGIN, row-major BUTTONs, END: clients specify
; body height and a grid only. Coordinates, spacing and borders are private.
    MACRO UI_MODAL_BEGIN argBodyHeight,argRowCount,argColCount
    DEFINE UI_M_LEFT 64
    DEFINE UI_M_WIDTH 256
    DEFINE UI_M_COMPACT 0
    UI_MODAL_CORE argBodyHeight,argRowCount,argColCount,1,argRowCount*argColCount
    ENDM
    ; Кнопки заданной ширины с общими вертикальными и горизонтальными отступами.
    MACRO UI_MODAL_SIZED_BEGIN argWidth,argBodyHeight,argRowCount,argButtonCount
    ASSERT (argWidth & 7) == 0 && argWidth <= 384
    DEFINE UI_M_LEFT (((384-argWidth)/16)*8)
    DEFINE UI_M_WIDTH argWidth
    DEFINE UI_M_COMPACT 0
    UI_MODAL_CORE argBodyHeight,argRowCount,argButtonCount,1,argButtonCount
uiModalNextLeft DEFL UI_M_LEFT+UI_MODAL_BUTTON_GAP
uiModalNextRow  DEFL 0
    ENDM
    MACRO UI_MODAL_SIZED_ROW argRow,argContentWidth
    ASSERT argRow < UI_M_ROWS && ((UI_M_WIDTH-(argContentWidth)) & 7) == 0
    ASSERT (argContentWidth)+16 <= UI_M_WIDTH
uiModalNextLeft DEFL UI_M_LEFT+((UI_M_WIDTH-(argContentWidth))/16)*8
uiModalNextRow  DEFL argRow
    ENDM
    MACRO UI_MODAL_NEXT_BUTTON argCaption,argWidth,argSelected
    ASSERT (argWidth & 7) == 0 && uiModalNextLeft+argWidth+8 <= UI_M_LEFT+UI_M_WIDTH
    UI_BUTTON argCaption,uiModalNextLeft/2,argWidth/2,UI_M_TOP+UI_M_BUTTON_Y+UI_MODAL_BUTTON_STEP*uiModalNextRow,UI_MODAL_BUTTON_HEIGHT,6,argSelected
uiModalNextLeft DEFL uiModalNextLeft+argWidth+UI_MODAL_BUTTON_GAP
    ENDM
    MACRO UI_MODAL_COMPACT_BEGIN argBodyHeight,argRowCount,argColCount
    DEFINE UI_M_LEFT 24
    DEFINE UI_M_WIDTH 144
    DEFINE UI_M_COMPACT 1
    UI_MODAL_CORE argBodyHeight,argRowCount,argColCount,1,argRowCount*argColCount
    ENDM
    MACRO UI_MODAL_BUTTONS_BEGIN argRowCount,argColCount
    DEFINE UI_M_LEFT 64
    DEFINE UI_M_WIDTH 256
    DEFINE UI_M_COMPACT 0
    UI_MODAL_CORE 0,argRowCount,argColCount,0,argRowCount*argColCount
    ENDM
    MACRO UI_MODAL_COMPACT_BUTTONS_BEGIN argRowCount,argColCount
    DEFINE UI_M_LEFT 24
    DEFINE UI_M_WIDTH 144
    DEFINE UI_M_COMPACT 1
    UI_MODAL_CORE 0,argRowCount,argColCount,0,argRowCount*argColCount
    ENDM
    MACRO UI_MODAL_CORE argBodyHeight,argRowCount,argColCount,argHasBody,argButtonCount
    ASSERT argColCount >= 1 && argColCount <= 4 && argRowCount >= 1
    DEFINE UI_M_BUTTON_Y (UI_MODAL_BODY_TOP+argBodyHeight+UI_MODAL_BODY_GAP*argHasBody)
    DEFINE UI_M_ROWS argRowCount
    DEFINE UI_M_COLS argColCount
    DEFINE UI_M_GRID_COLS argColCount
    DEFINE UI_M_HEIGHT (UI_M_BUTTON_Y+UI_MODAL_BUTTON_HEIGHT+UI_MODAL_BOTTOM_GAP+UI_MODAL_BUTTON_STEP*(argRowCount-1))
    ASSERT argBodyHeight >= 0 && UI_M_HEIGHT <= 256
    DEFINE UI_M_TOP ((256-UI_M_HEIGHT)/2)
    DB UI_M_TOP+UI_MODAL_TITLE_BASELINE,UI_M_TOP+UI_MODAL_BODY_TOP,argBodyHeight,UI_M_TOP+UI_M_BUTTON_Y,argButtonCount
    DW $+14+6*argHasBody
    G_MODAL_WINDOW 80h,UI_M_LEFT,UI_M_TOP,UI_M_WIDTH,UI_M_HEIGHT
    G_LINE 80h,UI_M_LEFT+4,UI_M_TOP+UI_MODAL_TITLE_RULE,UI_M_WIDTH-8
    IF argHasBody
    G_LINE 80h,UI_M_LEFT+4,UI_M_TOP+UI_M_BUTTON_Y-UI_MODAL_RULE_GAP,UI_M_WIDTH-8
    ENDIF
    DB 0
    ENDM
    MACRO UI_MODAL_BUTTON argCaption,argRowIndex,argColIndex,argSelected
    ASSERT argRowIndex < UI_M_ROWS && argColIndex < UI_M_COLS
    IF UI_M_COMPACT
    IF UI_M_GRID_COLS == 1
    UI_BUTTON argCaption,32,32,UI_M_TOP+UI_M_BUTTON_Y+UI_MODAL_BUTTON_STEP*argRowIndex,UI_MODAL_BUTTON_HEIGHT,6,argSelected
    ELSE
    IF UI_M_GRID_COLS == 2
    UI_BUTTON argCaption,20+32*argColIndex+16*(2-UI_M_COLS),24,UI_M_TOP+UI_M_BUTTON_Y+UI_MODAL_BUTTON_STEP*argRowIndex,UI_MODAL_BUTTON_HEIGHT,6,argSelected
    ELSE
    IF UI_M_GRID_COLS == 3
    IF UI_M_COLS == 2
    ; Center two 32px buttons on byte boundaries with a 16px gap.
    UI_BUTTON argCaption,28+24*argColIndex,16,UI_M_TOP+UI_M_BUTTON_Y+UI_MODAL_BUTTON_STEP*argRowIndex,UI_MODAL_BUTTON_HEIGHT,6,argSelected
    ELSE
    UI_BUTTON argCaption,20+20*argColIndex+10*(3-UI_M_COLS),16,UI_M_TOP+UI_M_BUTTON_Y+UI_MODAL_BUTTON_STEP*argRowIndex,UI_MODAL_BUTTON_HEIGHT,6,argSelected
    ENDIF
    ELSE
    UI_BUTTON argCaption,20+16*argColIndex+8*(4-UI_M_COLS),8,UI_M_TOP+UI_M_BUTTON_Y+UI_MODAL_BUTTON_STEP*argRowIndex,UI_MODAL_BUTTON_HEIGHT,6,argSelected
    ENDIF
    ENDIF
    ENDIF
    ELSE
    IF UI_M_COLS == 1
    UI_BUTTON argCaption,68,56,UI_M_TOP+UI_M_BUTTON_Y+UI_MODAL_BUTTON_STEP*argRowIndex,UI_MODAL_BUTTON_HEIGHT,6,argSelected
    ELSE
    IF UI_M_COLS == 2
    UI_BUTTON argCaption,36+64*argColIndex,56,UI_M_TOP+UI_M_BUTTON_Y+UI_MODAL_BUTTON_STEP*argRowIndex,UI_MODAL_BUTTON_HEIGHT,6,argSelected
    ELSE
    IF UI_M_COLS == 3
    UI_BUTTON argCaption,(UI_M_LEFT+UI_MODAL_BUTTON_GAP+(64+UI_MODAL_BUTTON_GAP)*argColIndex)/2,32,UI_M_TOP+UI_M_BUTTON_Y+UI_MODAL_BUTTON_STEP*argRowIndex,UI_MODAL_BUTTON_HEIGHT,6,argSelected
    ELSE
    UI_BUTTON argCaption,44+28*argColIndex,20,UI_M_TOP+UI_M_BUTTON_Y+UI_MODAL_BUTTON_STEP*argRowIndex,UI_MODAL_BUTTON_HEIGHT,6,argSelected
    ENDIF
    ENDIF
    ENDIF
    ENDIF
    ENDM
    MACRO UI_MODAL_ROW argColumnCount
    ASSERT argColumnCount >= 1 && argColumnCount <= 4
    UNDEFINE UI_M_COLS
    DEFINE UI_M_COLS argColumnCount
    ENDM
    MACRO UI_MODAL_END
    UNDEFINE UI_M_BUTTON_Y
    UNDEFINE UI_M_ROWS
    UNDEFINE UI_M_COLS
    UNDEFINE UI_M_GRID_COLS
    UNDEFINE UI_M_HEIGHT
    UNDEFINE UI_M_TOP
    UNDEFINE UI_M_LEFT
    UNDEFINE UI_M_WIDTH
    UNDEFINE UI_M_COMPACT
    ENDM

; Поле тулбара: ширина 1..48 экранных байта, ASCII-текст до нуля.
; F=0 — клавиша, F=80h — инверсная подпись; сумма ширин строки — 48.
    MACRO UI_TOOLBAR_FIELD W,F,TEXT
        ASSERT W >= 1 && W <= 48
        ASSERT F == 0 || F == 080h
        DB W|F,TEXT,0
    ENDM

    ENDIF

    IFDEF UI_IMPLEMENTATION
    IFNDEF UI_CODE_INCLUDED
    DEFINE UI_CODE_INCLUDED

; ABI: HL = список объектов, A = смещение X (0..47 байт).
; Бит 7 команды запрещает смещение. Разрушает AF/BC/DE/HL и флаги.
; Нереентерабельно: смещение хранится в операнде ADD.
;----------------------------------------------------------------------------
; MXOS DOS: графические окна
; Рисование окошек
;
; 2013-12-18 Дизассемблировано vinxru
;----------------------------------------------------------------------------

uiDraw:
            ; A — смещение относительных объектов в байтах экрана.
            ld    (uiDrawOffset+1), a
uiDrawLoop:       ; Читаем 5 байт из hl в a, hl, c, b.
            ; При этом de = hl+5
            ld    a, (hl)
            inc   hl
            ld    e, (hl)
            inc   hl
            ld    d, (hl)
            inc   hl
            ld    c, (hl)
            inc   hl
            ld    b, (hl)
            inc   hl
            ex    de, hl

            ; Если a=0 (первый байт), то выйти
            and   a
            ret z

            ; Если бит 7 сброшен, прибавляем явное смещение X из ABI.
            jp M, uiDrawAbsolute
            push  af
            ld    a, h
uiDrawOffset:
            add   0
            ld    h, a
            pop   af
uiDrawAbsolute:
    IFDEF UI_MODAL_BORDER
            ld (uiDrawKind),a
    ENDIF

            ; Если a&0xF==3, то заполнить c байт памяти байтом b
            and   0Fh
            cp    3
            jp z, uiDrawFill

            ; Если a&0xF==1, то нарисовать веритикальную линию
            ; b-первый байт, c-средняя длина, *de++ - последний байт
            cp    1
            jp z, uiDrawLine

            ; Нарисовать окно
    IFDEF UI_MODAL_BORDER
            ld a,(uiDrawKind)
            and 10h
            jp z,uiDrawPlainWindow
            call uiDrawModalWindow
            jp uiDrawNext
uiDrawPlainWindow:
    ENDIF
            call  uiDrawWindow

uiDrawNext:  ; hl=de и следующий цикл
            ex    de, hl
            jp    uiDrawLoop

; ---------------------------------------------------------------------------
; Заполнить c байт памяти байтом b

uiDrawFill:
    IFDEF UI_FAR_COLUMN
            ld a,c
            call uiMapWriteColumn
            ld a,b
            call uiFillColumn
            call uiUnmapColumn
    ELSE
            ld    a, b
            call  uiFillColumn
    ENDIF
            jp    uiDrawNext

; ---------------------------------------------------------------------------
; Линия hl-адрес, b-первый байт, c-средняя длина, *de++ - последний байт

uiDrawLine:
    IFDEF UI_FAR_COLUMN
            ld a,b
            call uiFarLineByte
            inc h
uiFarLineMiddle:
            ld a,0FFh
            call uiFarLineByte
            inc h
            dec c
            jp nz,uiFarLineMiddle
            ld a,(de)
            inc de
            call uiFarLineByte
            jp uiDrawNext
uiFarLineByte:
            push hl
            push af
            ld a,1
            call uiMapReadColumn
            pop af
            or (hl)
            ld (hl),a
            call uiUnmapColumn
            pop hl
            ret
    ELSE
            ; *hl++ |= b
            ld    a, b
            or    (hl)
            ld    (hl), a
            inc   h

uiDrawLineLoop:
            ld    (hl), 0FFh
            inc   h
            dec   c
            jp nz, uiDrawLineLoop

            ; hl |= *de++
            ld    a, (de)
            inc   de
            or    (hl)
            ld    (hl), a

            jp    uiDrawNext
    ENDIF

; ---------------------------------------------------------------------------
; Рисуем окно (b=ширина-2, с=высота-6)

    IFDEF UI_MODAL_BORDER
uiDrawKind:         DB 0
uiWindowPadding:    DB 0
uiDrawModalWindow:
            ld a,2
            jp uiDrawWindowPadding
    ENDIF
uiDrawWindow:
    IFDEF UI_MODAL_BORDER
            xor a
uiDrawWindowPadding:
            ld (uiWindowPadding),a
    ENDIF
            ; Если h - 90h + b >= 0x2F, то есть X + b + 2 > ширина экрана, то выйти
            ld    a, h
            sub   90h
            add   a, b
            cp    2Fh
            ret nc

            ; Сохранить регистры
            push  hl
            push  bc
            push  de
    IFDEF UI_MODAL_BORDER
            ld a,(uiWindowPadding)
            add a,a
            ld e,a
            ld a,c
            sub e
            ld c,a
    ENDIF

            ; Линия
            ld    de, uiWindowPattern
            call  uiDrawColumn

            ; Повтор b раз
uiDrawWindow_2:
            push  de
            call  uiDrawColumn
            dec   b
            jp z, uiDrawWindow_3
            pop   de
            jp    uiDrawWindow_2

; ---------------------------------------------------------------------------

uiDrawWindow_3:
            pop   af

            ; Линия
            call  uiDrawColumn

            ; Восстановить регистры и выйти
            pop   de
            pop   bc
            pop   hl
            ret

; ---------------------------------------------------------------------------
; Вертикальная линия. Задается три верхних байта, заполнитель и три нижних

uiDrawColumn:    ; Сохраняем регистры
            push  bc
            push  hl

            ; Копируем 3 байта (сверху-вниз)
    IFDEF UI_MODAL_BORDER
    IFDEF UI_FAR_COLUMN
            ld a,c
            add a,6
            push hl
            ld hl,uiWindowPadding
            add a,(hl)
            add a,(hl)
            pop hl
            call uiMapWriteColumn
    ENDIF
            call uiWindowPad
    ENDIF
            call  uiCopyThree

            ; 4 ый байт повторяем С-раз (сверху-вниз)
            ld    a, (de)
            call  uiFillColumn
            inc   de

            ; Копируем 3 байта (сверху-вниз)
            call  uiCopyThree
    IFDEF UI_MODAL_BORDER
            call uiWindowPad
    ENDIF
    IFDEF UI_FAR_COLUMN
            call uiUnmapColumn
    ENDIF

            ; Восстаналиваем регистры
            pop   hl
            pop   bc

            ; Вправо
            inc   h
            ret


;----------------------------------------------------------------------------
; MXOS DOS
; Копирвоание 3-х байт из адреса de в адрес hl
;
; 2013-12-18 Дизассемблировано vinxru
;----------------------------------------------------------------------------

    IFDEF UI_MODAL_BORDER
uiWindowPad:
        ld a,(uiWindowPadding)
        or a
        ret z
        ld (hl),0
        inc hl
        ld (hl),0
        inc hl
        ret
    ENDIF
uiCopyThree:
        ld    a, (de)
        ld    (hl), a
        inc   hl
        inc   de

        ld    a, (de)
        ld    (hl), a
        inc   hl
        inc   de

        ld    a, (de)
        ld    (hl), a
        inc   hl
        inc   de

        ret

;----------------------------------------------------------------------------
; MXOS DOS
; Заполнение памяти по адресу hl байтом a длинной c
;
; 2013-12-18 Дизассемблировано vinxru
;----------------------------------------------------------------------------

uiFillColumn:
        ld      (hl), a
        inc     hl
        dec     c
        jp nz,  uiFillColumn
        ret

uiWindowPattern:   DB 01111111b            ; Верхний левый угол
            DB 01000000b
            DB 01011111b
            DB 01010000b            ; Левый край
            DB 01011111b            ; Нижний левый угол
            DB 01000000b
            DB 01111111b

            DB 11111111b            ; Верх окна
            DB 00000000b
            DB 11111111b

            DB 00000000b            ; Содержимое окна

            DB 11111111b            ; Низ окна
            DB 00000000b
            DB 11111111b

            DB 11111110b            ; Правый верхний угол
            DB 00000010b
            DB 11111010b
            DB 00001010b            ; Правая граница
            DB 11111010b            ; Правый нижний угол
            DB 00000010b
            DB 11111110b


; ABI: HL = экранный адрес, B = ширина в байтах, C = высота (1..255).
; Размеры ненулевые; область полностью внутри экрана.
; DE сохраняется; AF/BC/HL и флаги разрушаются. Цвет задаёт вызывающий.
uiInverseRect:
            push    de
            ld      e,c
uiInverseLoop_x:
            ld      c,e
            push    hl
uiInverseLoop_y:
            ld      a,(hl)
            cpl
            ld      (hl),a
            inc     hl
            dec     c
            jp nz,  uiInverseLoop_y
            pop     hl
            inc     h
            dec     b
            jp nz,  uiInverseLoop_x
            pop     de
            ret

; HL=список полей [ширина в байтах | bit7 подписи, ASCIIZ], 0 завершает.
; B/C=цвет клавиш/подписей. Поле 1..4 байта, ASCII-текст помещается целиком.
; Высота 9. uiToolbar рисует при Y=247, uiToolbarAt принимает D=столбец VRAM и E=Y.
; Координаты и инверсия BIOS не меняются.
; AF/BC/DE/HL разрушены; нереентерабельно, как прочие графические службы.
; Каждый экранный байт сразу получает окончательные битмап и атрибут.
    IFNDEF UI_NO_TOOLBAR
    INCLUDE "ui-toolbar.inc"
    ENDIF ; UI_NO_TOOLBAR

    IFDEF UI_BIOS_COPY_RECT
uiCopyRect = biosUiCopyRect
    ELSE
    INCLUDE "ui-copy-rect.inc"
    ENDIF

    IFDEF UI_PIXEL_RECT
        INCLUDE "ui-pixel-rect.inc"
    ENDIF
    IFDEF UI_BYTE_RECT
        INCLUDE "ui-byte-rect.inc"
    ENDIF
    IFDEF UI_BITMAP
        INCLUDE "ui-bitmap.inc"
    ENDIF
    IFDEF UI_TEXT_RECT
        INCLUDE "ui-text-rect.inc"
    ENDIF
    IFDEF UI_TEXT_RECT_COLORS
        INCLUDE "ui-text-colors.inc"
    ENDIF
    IFDEF UI_SCROLL_BAR
        INCLUDE "ui-scrollbar.inc"
    ENDIF

    ENDIF
    ENDIF
