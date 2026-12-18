;----------------------------------------------------------------------------
; вход: MAIN, таблицы колонок и масок свободны. Параметров нет.
; выход: для (X−115+256) в 9.7 получаем колонку по старшему байту
;        и старшему биту дробной части. За левым краем колонка нулевая.
;        Ещё две страницы содержат маски 1×1 и 2×2. Меняются AF, BC, DE, HL.
;----------------------------------------------------------------------------
flowPixels:
    ld l,0
.loop:
    ld h,high FLOW_COL
    ld a,l
    sub 71
    call .column
    inc h
    ld a,l
    sub 70
    call .column
    ld a,l
    add a,3
    and 7
    add a,low pixelBits
    ld e,a
    ld d,high pixelBits
    ld a,(de)
    ld h,high FLOW_MASK
    ld (hl),a
    inc h
    ld e,a
    or a
    rra
    or e
    ld (hl),a
    inc l
    jp nz,.loop
    ret
.column:
    ld (hl),0
    ret c
    rrca
    rrca
    and 3Fh
    add a,high FIELD
    ld (hl),a
    ret

;----------------------------------------------------------------------------
; вход: MAIN, C — номер живой точки, координаты относительно ЧД в 9.7.
;       Верхний байт смещения Y записан в .cy. Таблицы flowPixels готовы.
; выход: HL — адрес VRAM или H=0 вне экрана. E — маска видимой точки.
;        Меняются AF, B, DE, HL. C сохранён.
;----------------------------------------------------------------------------
flowAddress:
    ld l,c
    ld h,high TITLE_Y
    ld a,(hl)
    add a,128
    ld b,a
    inc h
    ld a,(hl)
.cy:
    adc a,0
    jp m,.out
    ld e,a
    ld a,b
    add a,a
    ld a,e
    rla
    ld b,a
    ld h,high TITLE_X
    ld a,(hl)
    add a,a
    inc h
    ld l,(hl)
    ld h,high FLOW_COL
    jp nc,.even
    inc h
.even:
    ld d,(hl)
    ld a,l
    rla
    ld l,a
    ld h,high FLOW_MASK
    ld a,c
    cp SCORE_DOTS
    jp nc,.mask
    inc h
.mask:
    ld e,(hl)
    ld h,d
    ld l,b
    ret
.out:
    ld h,0
    ret

;----------------------------------------------------------------------------
; вход: MAIN, стек игры. До 256 точек, последняя позиция в stream.last.
;       Поле и кэш экранных позиций готовы, режим клавиатуры 82h.
; выход: пройден весь список или CY при нажатии. Изменены масса, скорости,
;        позиции, маски, цвет и VRAM. Меняются AF, BC, DE, HL.
;----------------------------------------------------------------------------
sweep:
    call animateRing
    call scaleDisk
    ld c,0
stream:
    ld h,high TITLE_Y+1
    ld l,c
    ld a,(hl)
    or a
    jp z,.next
    ld e,a
    ld h,high TITLE_X+1
    ld d,(hl)
    call diskStep
    ld a,(hl)
    or a
    jp z,.gone
    call flowAddress
    jp .paint
.gone:
    ld h,0
.paint:
    push hl
    ld b,e
    ld a,c
    cp SCORE_DOTS
    ld d,2
    jp c,.letter
    dec d
    ld a,WHITE
    ld (INK_PORT),a
    jp .old
.letter:
    call letterColor
.old:
    ld h,high FLOW_BITS
    ld l,c
    ld e,(hl)
    ld (hl),b
    dec h
    ld a,(hl)
    dec h
    ld l,(hl)
    ld h,a
    push de
    call xorDot
    pop de
    pop hl
    ld e,b
    ld b,h
    ld a,l
    ld h,high FLOW_ADDR
    ld l,c
    ld (hl),a
    inc h
    ld (hl),b
    ld h,b
    ld l,a
    call xorDot
.after:
    jp .next
.trim:
    ; После переноса первой точки стираем пиксели прореженного текста.
    ld hl,.next
    ld (.after+1),hl
    call trimText
    ret c
    ld c,0
.next:
    ld a,c
    add a,FLOW_STRIDE
    ld c,a
    and 15
    jp nz,.valid
.poll:
    call animationKey
    ret c
    ld a,c
    or a
    ret z
.valid:
    ld a,c
.last:
    cp 0
    jp c,stream
    jp z,stream
    jp .next

;----------------------------------------------------------------------------
; вход: HL — адрес VRAM, A — номер бита 0..7.
; выход: E — маска точки 2×2, D=2. Меняются AF, BC и HL сохранены.
;----------------------------------------------------------------------------
wideMask:
    add a,a
    add a,low dotBits
    ld e,a
    ld d,high dotBits
    ld a,(de)
    ld e,a
    ld d,2
    ret

;----------------------------------------------------------------------------
; вход: MAIN, ЧД уже выведена по oldRing, стек игры. Скорости заставки
;       перенесены либо таблицы прореживания HIGH SCORES уже свободны.
; выход: в RING_SHADOW четыре страницы масок занятых ЧД байтов до конца
;        анимации. AF, BC, DE, HL меняются.
;----------------------------------------------------------------------------
protectRing:
    ld a,0FFh
    ld (ringPhase),a
    ld hl,(oldRing)
    ld a,h
    ld (xorColumn.base+1),a
    ld d,high RING_SHADOW
    ld b,4
.column:
    ld e,0
    xor a
.zero:
    ld (de),a
    inc e
    jp nz,.zero
    ld e,l
    push hl
    ld c,18
.row:
    ld a,(hl)
    ld (de),a
    inc l
    inc e
    dec c
    jp nz,.row
    pop hl
    inc h
    inc d
    dec b
    jp nz,.column
    ret

;----------------------------------------------------------------------------
; вход: HL — адрес VRAM или ноль, E — маска, D — сторона 1 или 2.
;       Цвет уже задан. Нулевая база xorColumn отключает защиту кольца.
; выход: точка наложена или снята через XOR. Байт с пикселями ЧД
;        не трогаем, чтобы сохранить его цвет. BC сохранён. AF, DE, HL меняются.
;----------------------------------------------------------------------------
xorDot:
    ld a,h
    or a
    ret z
xorColumn:
    ld a,h
.base:
    sub 0
    cp 4
    jp c,.guard
    ld a,e
    xor (hl)
    ld (hl),a
    dec d
    ret z
    inc l
    jp z,.last
    ld a,e
    xor (hl)
    ld (hl),a
.last:
    dec l
.next:
    dec e
    ret nz
    ld a,h
    cp high MX_SCREEN_END-1
    ret z
    inc h
    ld e,80h
    ld d,2
    jp xorColumn
.guard:
    add a,high RING_SHADOW
    call .guarded
    dec d
    ret z
    inc l
    jp z,.last
    ; В A остался номер теневой страницы первой строки.
    call .guarded
    jp .last
.guarded:
    push hl
    ld h,a
    ld a,(hl)
    or a
    ld a,h
    pop hl
    ret nz
    push af
    ld a,e
    xor (hl)
    ld (hl),a
    pop af
    ret
