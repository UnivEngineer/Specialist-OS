; HL=X, D=базовая линия, BC=ширина в пикселях, A=высота глифа.
; Инверсный фон с одним пикселем сверху и снизу. Цвет задан до вызова.
; AF/BC/DE/HL разрушены.
uiInputFieldPixels:
    ld e,a
    ld a,d
    sub e
    ld d,a
    inc e
    inc e
    ld a,0FFh
    jp uiFillRectPixels
