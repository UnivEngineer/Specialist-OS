;----------------------------------------------------------------------------
; MXOS. Перенести видимые ячейки между строками и колонками файловой панели.
; вход: HL=адрес начала первой колонки, A=число колонок, B=1 вперёд/2 назад,
; C=шаг колонок в байтах, D=ширина имени в байтах, E=высота сдвига в пикселях,
; panelBitmapHeight=высота колонки. Сдвиг не больше одной колонки.
; PANEL_BITMAP_COPY получает HL/BC=источник/приёмник, D/E=ширина/высота,
; сохраняет BC/DE/HL и обрабатывает нулевую высоту как пустой перенос.
; выход: AF/BC/DE/HL разрушены. Вызывающий рисует новые ячейки и курсор.
;----------------------------------------------------------------------------
panelScrollColumns:
    ld (panelBitmapCount),a
    ld a,c
    ld (panelBitmapPitch),a
    ld a,d
    ld (panelBitmapWidth),a
    ld a,e
    ld (panelBitmapShift),a
    ld a,(panelBitmapHeight)
    sub e
    ld (panelBitmapRemain),a
    ld a,l
    ld (panelBitmapTop),a
    dec b
    jp z,.forward
    ld a,(panelBitmapCount)
    dec a
    jp z,.backward
    ld b,a
.lastColumn:
    ld a,h
    add a,c
    ld h,a
    dec b
    jp nz,.lastColumn
.backward:
    ld a,(panelBitmapTop)
    ld l,a
    ld b,h
    ld a,(panelBitmapShift)
    add a,l
    ld c,a
    call panelBitmapSameColumn
    ret z
    ld a,(panelBitmapPitch)
    ld c,a
    ld a,h
    sub c
    ld h,a
    ld a,(panelBitmapTop)
    ld c,a
    ld a,(panelBitmapRemain)
    add a,c
    ld l,a
    call panelBitmapAcross
    jp .backward
.forward:
    ld a,(panelBitmapTop)
    ld c,a
    ld b,h
    ld a,(panelBitmapShift)
    add a,c
    ld l,a
    call panelBitmapSameColumn
    ret z
    ld a,(panelBitmapPitch)
    add a,h
    ld h,a
    ld a,(panelBitmapTop)
    ld l,a
    ld a,(panelBitmapRemain)
    add a,l
    ld c,a
    call panelBitmapAcross
    jp .forward

panelBitmapSameColumn:
    ld a,(panelBitmapRemain)
    ld e,a
    ld a,(panelBitmapWidth)
    ld d,a
    call PANEL_BITMAP_COPY
    ld hl,panelBitmapCount
    dec (hl)
    ; Колбэк сохраняет координаты, следующий перенос берёт тот же столбец.
    ld h,b
    ret
panelBitmapAcross:
    ld a,(panelBitmapShift)
    ld e,a
    jp PANEL_BITMAP_COPY

panelBitmapHeight: DB 0
panelBitmapCount:  DB 0
panelBitmapPitch:  DB 0
panelBitmapWidth:  DB 0
panelBitmapTop:    DB 0
panelBitmapShift:  DB 0
panelBitmapRemain: DB 0
    UNDEFINE PANEL_BITMAP_COPY
