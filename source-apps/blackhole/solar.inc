solarRest: dw 0
    IF BH_N == 40
;----------------------------------------------------------------------------
; вход: координаты и скорости 10.6. Первые одно или два тела — звёзды.
;       Дыра движется независимо. Удалённые тела нулевые. Стек игры в MAIN.
; выход: шаг в поле дыры и живых звёзд. Массы малых тел добавляются к ЧД
;        с переносом остатка между шагами. Меняются AF, BC, DE, HL.
;----------------------------------------------------------------------------
solarStep:
    ld hl,(solarRest)
    ex de,hl
    ld hl,(holeMass)
    add hl,de
    ld de,-STAR_MASS
    ld b,-1
.scale:
    inc b
    add hl,de
    jp c,.scale
    ld de,STAR_MASS
    add hl,de
    ld (solarRest),hl
    ld a,b
    ld (.factor+1),a
    call prepareSuns
    ld bc,BH_N*256+1
.loop:
    ld h,high BH_X
    ld l,c
    ld a,(hl)
    or a
    jp z,.next
    ld a,(PLAYER_Y+1)
    ld e,a
    ld a,(PLAYER_X+1)
    ld d,a
    call solarPull
.factor:
    ld a,1
    dec a
    jp z,.star
    ld h,d
    ld l,e
.multiple:
    push af
    ld a,d
    add a,h
    ld d,a
    ld a,e
    add a,l
    ld e,a
    pop af
    dec a
    jp nz,.multiple
.star:
    call stellarPull
.move:
    push de
    ld a,d
    ld h,high BH_VX
    call solarAxis
    pop de
    ld a,e
    ld h,high BH_VY
    call solarAxis
.next:
    inc c
    inc c
    dec b
    jp nz,.loop
    ret

    ; Для пары звёзд округляем координаты источника до ближайшего
    ; узла сетки. Первой звезде передаётся обратный импульс второй.
    MACRO STAR_SOURCE source, dest
        ld hl,(source)
        add hl,de
        ld a,h
        ld (dest+1),a
    ENDM

;----------------------------------------------------------------------------
; вход: MAIN, starBytes = 2 или 4, начальные позиции шага. Стек игры.
; выход: центры живых звёзд в stellarPull до следующего шага. У двойной
;        звезды обновлены скорости обеих компонент. Меняются AF, BC, DE, HL.
;----------------------------------------------------------------------------
prepareSuns:
    ld de,0
    ld a,(starBytes)
    cp 4
    jp nz,.single
    ld e,128
.single:
    STAR_SOURCE BH_X, stellarPull.x1
    STAR_SOURCE BH_Y, stellarPull.y1
    ld a,e
    or a
    jp nz,.pair
    ld (stellarPull.x2+1),a
    ret
.pair:
    STAR_SOURCE BH_Y+2, stellarPull.y2
    STAR_SOURCE BH_X+2, stellarPull.x2
    or a
    ret z
    ld a,(stellarPull.x1+1)
    or a
    ret z
    ld d,a
    ld a,(stellarPull.y1+1)
    ld e,a
    ld c,3
    call solarPull
    push de
    ld a,d
    call .pairX
    pop de
    ld a,e
    ld b,high BH_VY
    jp .pairAxis
.pairX:
    ld b,high BH_VX
.pairAxis:
    ld c,3
    ld h,b
    push af
    call solarAxisImpulse
    pop af
    cpl
    inc a
    ld c,1
    ld h,b
    jp solarAxisImpulse

;----------------------------------------------------------------------------
; вход: C — нечётное смещение цели, DE — внешний импульс. prepareSuns
;       зафиксировала источники до движения. Стек игры в MAIN.
; выход: в DE добавлено притяжение каждой живой звезды к малому телу.
;        Для самих звёзд DE не меняется. Меняются AF, HL, BC сохранён.
;----------------------------------------------------------------------------
stellarPull:
    ld a,(starBytes)
    cp c
    ret nc
.x1:
    ld a,0
    or a
    jp z,.companion
    push de
    ld d,a
.y1:
    ld e,0
    call solarPull
    pop hl
    ld a,d
    add a,h
    ld d,a
    ld a,e
    add a,l
    ld e,a
.companion:
.x2:
    ld a,0
    or a
    ret z
    push de
    ld d,a
.y2:
    ld e,0
    call solarPull
    pop hl
    ld a,d
    add a,h
    ld d,a
    ld a,e
    add a,l
    ld e,a
    ret
    ENDIF

;----------------------------------------------------------------------------
; вход: D,E — старшие байты координат источника, C — нечётный индекс цели.
; выход: D,E — ускорения X,Y в 1/64 пикселя за кадр. AF и HL меняются,
;        BC сохранён. Размер ячейки четыре пикселя. Источник на границе ячеек.
;----------------------------------------------------------------------------
solarPull:
    ld h,high BH_X
    ld l,c
    ld a,(hl)
    sub d
    ld d,a
    jp nc,.east
    cpl
.east:
    cp 20
    jp nc,.far
    add a,a
    ld (.column+1),a
    inc h
    ld a,(hl)
    sub e
    ld e,a
    jp nc,.south
    cpl
.south:
    cp 20
    jp nc,.far
    ; Адрес строки вместе со старшим байтом хранится в таблице.
    add a,a
    add a,low solarRows
    ld l,a
    ld h,high solarRows
    ld a,(hl)
.column:
    add a,0
    inc l
    ld h,(hl)
    ld l,a
    jp nc,.ready
    inc h
.ready:
    ld a,d
    or a
    ld a,(hl)
    jp m,.positiveX
    cpl
    inc a
.positiveX:
    ld d,a
    inc hl
    ld a,e
    or a
    ld a,(hl)
    jp m,.positiveY
    cpl
    inc a
.positiveY:
    ld e,a
    ret
.far:
    ld de,0
    ret

    ALIGN 64
solarRows:
    DUP 20, row
        dw solarField+40*row
    EDUP
    ASSERT high solarRows == high ($-1)

;----------------------------------------------------------------------------
; вход: A — знаковое ускорение, H — страница скорости, C — нечётное смещение.
; выход: обновлены скорость и координата. Меняются AF, DE, HL.
;----------------------------------------------------------------------------
solarAxis:
    ld e,a
    add a,a
    sbc a,a
    ld d,a
    ld l,c
    dec l
    ld a,(hl)
    add a,e
    ld (hl),a
    ld e,a
    inc l
    ld a,(hl)
    adc a,d
    ld (hl),a
    ld d,a
    dec h
    dec h
    dec l
    ld a,(hl)
    add a,e
    ld (hl),a
    inc l
    ld a,(hl)
    adc a,d
    ld (hl),a
    ret

;----------------------------------------------------------------------------
; вход: A — знаковое ускорение, H — страница скорости, C — нечётное смещение.
; выход: изменена только скорость. Меняются AF, DE, HL.
;----------------------------------------------------------------------------
solarAxisImpulse:
    ld l,c
    dec l
    ld e,a
    add a,a
    sbc a,a
    ld d,a
    ld a,(hl)
    add a,e
    ld (hl),a
    inc l
    ld a,(hl)
    adc a,d
    ld (hl),a
    ret
