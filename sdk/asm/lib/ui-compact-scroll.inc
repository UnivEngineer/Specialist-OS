; MXOS. HL = UI_SCROLLBAR. X,Y задают начало зазора в рамке,
; length >= 6, horizontal = 0/1. Цвет задаёт клиент. AF/BC/DE/HL рабочие.
uiDrawCompactScroll:
    ld (uiCompactObject),hl
    ld de,UI_SCROLLBAR.length
    add hl,de
    ld c,(hl)
    ld b,0
    xor a
    call uiCompactPaint
    ld hl,(uiCompactObject)
    ld de,UI_SCROLLBAR.length
    add hl,de
    ld a,(hl)
    sub UI_COMPACT_THUMB
    push af
    inc hl
    inc hl
    inc hl
    ld e,(hl)
    inc hl
    ld d,(hl)
    push de
    inc hl
    ld e,(hl)
    inc hl
    ld d,(hl)
    inc hl
    ld c,(hl)
    inc hl
    ld b,(hl)
    pop hl
    pop af
    call uiCompactPosition
    ret c
    ld bc,0FF00h+UI_COMPACT_THUMB
uiCompactPaint:
    push bc
    ld hl,(uiCompactObject)
    ld e,(hl)
    inc hl
    ld d,(hl)
    inc hl
    ld b,(hl)
    inc hl
    inc hl
    push af
    ld a,(hl)
    inc hl
    ld l,(hl)
    ld h,a
    pop af
    dec l
    ex de,hl
    jp z,uiCompactHorizontal
    add a,b
    ld e,c
    ld c,d                      ; Ширина, сохранённая перед EX.
    ld d,a
    ld b,0
    ld a,c
    cp 8
    jp nz,uiCompactRect
    pop af
    and UI_COMPACT_THUMB_MASK
    or UI_COMPACT_FRAME_MASK
    jp uiFillRectPixels
uiCompactHorizontal:
    push bc
    ld b,0
    ld c,a
    add hl,bc
    pop bc
    ld e,d                      ; Высота горизонтального движка.
    ld d,b
    ld b,0
    pop af
    or a
    jp nz,uiFillRectPixels
    ; Стереть выступы и зазор, сохранив две горизонтальные линии рамки.
    ld a,e
    dec a
    ld e,1
    jp z,uiFillRectPixels        ; Однопиксельная дорожка в зазоре.
    rrca                        ; Число пар строк перед последней строкой.
.clearRow:
    push af
    push hl
    push bc
    push de
    xor a
    call uiFillRectPixels
    pop de
    pop bc
    pop hl
    pop af
    inc d
    inc d
    dec a
    jp nz,.clearRow
    jp uiFillRectPixels
uiCompactRect:
    pop af
    jp uiFillRectPixels
uiCompactObject: DW 0
