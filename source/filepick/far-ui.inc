;----------------------------------------------------------------------------
; MXOS. Вертикальный участок видеопамяти MAIN для примитивов окон и кнопок.
; вход: HL=адрес экрана, A=высота (1..PICK_HEIGHT). При чтении нужны прежние
; биты краёв прямоугольника, при полной записи достаточно подготовить приёмник.
; выход: HL=буфер в DOS до uiUnmapColumn. BC/DE сохранены.
;----------------------------------------------------------------------------
uiMapReadColumn:
    call uiMapWriteColumn
    ld hl,pickReadColumn
    call mx_memcpyFar
    ld hl,column
    ret
uiMapWriteColumn:
    ld (pickReadColumn+1),hl
    ld (pickWriteColumn+4),hl
    ld (pickReadColumn+6),a
    ld (pickWriteColumn+6),a
    ld hl,column
    ret
;----------------------------------------------------------------------------
; MXOS. Передать готовый столбец в MAIN. Вход: пара запросов уже настроена.
; Выход: адрес и длина прежние, AF/BC/DE/HL сохранены.
;----------------------------------------------------------------------------
uiUnmapColumn:
    push af
    push hl
    ld hl,pickWriteColumn
    call mx_memcpyFar
    pop hl
    pop af
    ret
pickReadColumn:  MEM_COPY_REQUEST 0,0,1,column,0
pickWriteColumn: MEM_COPY_REQUEST 1,column,0,0,0
    DEFINE UI_FAR_COLUMN
    DEFINE UI_MODAL_BORDER
    DEFINE UI_NO_TOOLBAR
    DEFINE UI_PIXEL_RECT
    DEFINE UI_IMPLEMENTATION
    INCLUDE "../../sdk/asm/lib/ui.inc"
