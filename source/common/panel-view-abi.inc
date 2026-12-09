; Экранный прямоугольник файловой таблицы и раскладка ячеек внутри него.
; origin — адрес верхнего левого байта VRAM, ширины и шаг X — в байтах,
; высота и шаг Y — в пикселях. Базовая линия первой строки на 8 px ниже верха.
; Ячейки идут сверху вниз, затем слева направо. Имя не выходит за границы RECT.
    IFNDEF MXOS_PANEL_VIEW
    DEFINE MXOS_PANEL_VIEW
    STRUCT PANEL_VIEW
origin     DW 0
width      DB 0
height     DB 0
lines      DB 0
columns    DB 0
pitch      DB 0
cellWidth  DB 0
lineHeight DB 0
    ENDS
    ENDIF
