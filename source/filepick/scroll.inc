;----------------------------------------------------------------------------
; MXOS. Начать сдвиг с сохранённым на экране выделением, как в NC.
; вход: A=число сдвигаемых записей. Выход: pickScrollRows задан, черновик
; пути сброшен. AF/BC/DE/HL сохранены. Пакет уже сброшен перед чтением ключа.
;----------------------------------------------------------------------------
prepareBitmapScroll:
    ld (pickScrollRows),a
    push af
    xor a
    ld (editing),a
    pop af
    ret

;----------------------------------------------------------------------------
; MXOS. Прокрутить растр и вывести появившиеся имена.
; вход: pickScrollRows=шаг (0 при смене каталога/порядка), direction=1 или 2,
; pageRows и choice обновлены. Выход CF=1 при готовом списке, иначе полная
; перерисовка у вызывающего. AF/BC/DE/HL разрушены.
;----------------------------------------------------------------------------
scrollEntries:
    xor a
    ld hl,pickScrollRows
    ld b,(hl)
    ld (hl),a
    or b
    ret z
    ld a,(visibleLines)
    cp b
    jp c,.redraw
    ld a,b
    ld (pickExposed),a
    ld a,(pageSize)
    ld hl,paintedRows
    cp (hl)
    jp nz,.redraw
    ld hl,rows
    cp (hl)
    jp nz,.redraw
    ld hl,(pickView)
    ld a,(direction)
    ld b,a
    ld a,(pickExposed)
    ld de,pickBitmapCopy
    call panelViewScroll
    ld a,(direction)
    dec a
    ld c,0
    jp nz,.newRows
    ld a,(rows)
    ld hl,pickExposed
    sub (hl)
    ld c,a
.newRows:
    ld a,(choice)
    cp c
    ld b,0
    jp nz,.draw
    inc b
.draw:
    ld a,c
    push bc
    call drawRow
    pop bc
    inc c
    ld hl,pickExposed
    dec (hl)
    jp nz,.newRows
    scf
    ret
.redraw:
    or a
    ret

; HL/BC=источник/приёмник VRAM, D=ширина в байтах, E=высота в пикселях.
; Подготовить тот же пакет цветов, который NC передаёт UI_GFX. Цвет
; берём по видимым ячейкам новой страницы, выбор рисуется отдельно.
; BC/DE/HL сохранены. AF рабочие.
pickBitmapCopy:
    ld a,e
    or a
    ret z
    push bc
    push de
    push hl
    ld (pickCopySource),hl
    ld h,b
    ld l,c
    ld (pickCopyDest),hl
    ld a,d
    ld (pickCopyWidth),a
    ld a,e
    ld (pickCopyHeight),a
    call pickSlotAtAddress
    ld c,a
    ld a,(pickCopyHeight)
    call pickPixelRows
    ld b,a
    ld (pickCopyRows),a
    ld de,pickCopyColors
.color:
    push bc
    push de
    ld a,c
    call rowAt
    ld de,FILE_INFO-1
    add hl,de
    ld a,(hl)
    call panelColor
    pop de
    ld (de),a
    inc de
    pop bc
    inc c
    dec b
    jp nz,.color
    ld a,(pickCopyRows)
    add a,pickCopyColors-pickCopySource
    ld c,a
    ld hl,pickCopySource
    ld a,GFX_COPY_COLORS
    call gfxQueue
    pop hl
    pop de
    pop bc
    ret

; HL=начало ячейки в VRAM. A=индекс новой видимой записи.
pickSlotAtAddress:
    ex de,hl
    ld hl,(pickView)
    jp panelViewSlotAt

; A=кратная 10 высота или индекс Y. Выход A=A/10, B разрушен.
pickPixelRows:
    ld b,0
.row:
    sub PICK_ROW_STEP
    jp c,.ready
    inc b
    jp .row
.ready:
    ld a,b
    ret

pickScrollRows:   DB 0
pickExposed:      DB 0
pickCopyRows:     DB 0
