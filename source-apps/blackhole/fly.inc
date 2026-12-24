; Буферы координат, скоростей и кэша общие для двух заставок.
TITLE_COUNT = 138
PROMPT_COLS = 22
TITLE_FIELD = 4000h
TITLE_VX    = 6000h
TITLE_VY    = 6200h
TITLE_X     = 6400h
TITLE_Y     = 6600h
FLOW_ADDR   = 6800h
FLOW_BITS   = 6A00h
TITLE_COL   = 6B00h
TITLE_MASK  = 6C00h
TEXT_COPY   = 7000h
FLOW_COL    = 8000h
DISK_PULL   = 8200h
DISK_MASS   = 64
FLOW_LIMIT  = 256
FLOW_STRIDE = 101
RING_SHADOW = 3000h
PAIR_KEEP   = 3000h
PAIR_COUNT  = 3200h
PAIR_ODD    = 3300h
FLOW_MASK   = 3400h
    ASSERT TITLE_FIELD+8192 <= TITLE_VX && TITLE_MASK+256 <= TEXT_COPY
    ASSERT TEXT_COPY+16*256 <= FLOW_COL && FLOW_COL+512 <= DISK_PULL
    ASSERT DISK_PULL+512 <= ringBits && 8*10+SCORE_DOTS <= FLOW_LIMIT
    ASSERT RING_SHADOW == PAIR_KEEP && RING_SHADOW+1024 <= FLOW_MASK
    ASSERT PAIR_ODD+256 <= FLOW_MASK && FLOW_MASK+512 <= BH_ROWS
    ASSERT FLOW_LIMIT == 256 && (FLOW_STRIDE & 1)

;----------------------------------------------------------------------------
; вход: MAIN, таблица рекордов на экране, ВИ53 свободен, поле diskField
;       готово. Положение ЧД в cursorY. Имя уже подтверждено.
; выход: после отдельного нажатия новая карта. Меняются AF, BC, DE, HL.
;----------------------------------------------------------------------------
flyScores:
    ld h,high FIELD
.clear:
    ld l,216
.line:
    ld (hl),0
    inc l
    jp nz,.line
    inc h
    ld a,h
    cp high MX_SCREEN_END
    jp nz,.clear
    ld a,82h
    ld (KEY_MODE),a
    xor a
    ld (KEY_A),a
    ld (KEY_C),a
    ld (released),a
    call pairText
    jp c,resumeGame
    call protectRing
    ld a,(cursorY)
    ld (addPoint.cy+1),a
    or a
    rra
    xor 80h
    ld (flowAddress.cy+1),a
    call scanText
    jp c,resumeGame
    dec a
    ld (stream.last+1),a
    ld hl,stream.next
    ld a,(trimPending)
    or a
    jp z,.start
    ld hl,stream.trim
.start:
    ld (stream.after+1),hl
flyFrame:
    call sweep
    jp c,resumeGame
    jp flyFrame

;----------------------------------------------------------------------------
; вход: после выбора пробелом или выхода из диска. ВИ53 свободен.
; выход: после отпускания клавиш восстановлено поле, переход к takeTimer.
;        Меняются AF, BC, DE, HL.
;----------------------------------------------------------------------------
resumeGame:
    call titleRelease
    call gameField
    call prepareRows
    jp takeTimer

;----------------------------------------------------------------------------
; вход: заголовок на экране, в TEXT_COPY сокращённый растр десяти строк.
;       Центр в (115,cursorY), режим клавиатуры 82h.
; выход: A — число точек (0 означает 256), CY при новой клавише.
;        Меняются AF, BC, DE, HL.
;----------------------------------------------------------------------------
scanText:
    ld c,0
    ld hl,scoreTitle
.heading:
    push hl
    ld a,(hl)
    ld de,SCORE_DOTS
    add hl,de
    ld l,(hl)
    push af
    call letterAddress
    pop af
    call addPoint
    pop hl
    inc hl
    ld a,l
    cp low (scoreTitle+SCORE_DOTS)
    jp nz,.heading
    ; Шаг 17 по кольцу из 160 строк чередует имена и срезы букв.
    ld l,47
.row:
    call animationKey
    ret c
    ld a,l
    sub 47
    and 8
    jp nz,.advance
    ld h,high TEXT_COPY
.column:
    ld a,(hl)
    or a
    jp z,.blank
    ld a,h
    sub high TEXT_COPY-9
    add a,a
    add a,a
    add a,a
    ld d,a
    ld e,80h
.bit:
    ld a,(hl)
    and e
    jp z,.shift
    push de
    ld a,h
    add a,0A1h-high TEXT_COPY
    ld h,a
    ld a,d
    ld d,1
    call addPoint
    ld a,h
    sub 0A1h-high TEXT_COPY
    ld h,a
    pop de
.shift:
    inc d
    ld a,e
    rrca
    ld e,a
    jp nc,.bit
.blank:
    inc h
    ld a,h
    cp high TEXT_COPY+16
    jp c,.column
.advance:
    ld a,l
    add a,17
    cp 207
    jp c,.same
    sub 160
.same:
    ld l,a
    cp 47
    jp nz,.row
    ld a,c
    or a
    ret

;----------------------------------------------------------------------------
; вход: MAIN, C — свободная позиция, HL — адрес VRAM, E — маска точки,
;       A — X минус 64. Координата ЧД в .cy. Стек игры.
; выход: в массиве координаты относительно центра в 9.7, начальные скорости
;        и исходные маска с адресом. C увеличен, меняются AF, B, DE.
;----------------------------------------------------------------------------
addPoint:
    push hl
    ld d,a
    ld a,l
    ld b,h
    ld h,high FLOW_ADDR
    ld l,c
    ld (hl),a
    inc h
    ld (hl),b
    inc h
    ld (hl),e
    ld h,high TITLE_Y
.cy:
    sub 0
    rra
    ld b,a
    ld a,0
    rra
    ld (hl),a
    inc h
    ld a,b
    xor 80h
    ld (hl),a
    ld h,high TITLE_X
    ld a,d
    sub 115-64
    rra
    ld d,a
    ld a,0
    rra
    ld (hl),a
    inc h
    ld a,d
    xor 80h
    ld (hl),a
    ; R ≈ max(|X|,|Y|)+min(|X|,|Y|)/2 в единицах двух пикселей.
    ld a,b
    call .abs
    ld e,a
    ld a,d
    call .abs
    cp e
    jp c,.short
    ld l,a
    ld a,e
    ld e,l
.short:
    or a
    rra
    add a,e
    ld l,a
    ld h,0
    push de
    ld de,diskRates
    add hl,de
    pop de
    ; Часть точек движется медленнее круговой скорости.
    ld e,(hl)
    ld a,c
    and 7
    cp 4
    jp z,.radial
    and 3
    cp 1
    jp z,.half
    cp 2
    jp nz,.speed
    ld a,e
    or a
    rra
    rra
    and 3Fh
    ld l,a
    ld a,e
    sub l
    ld e,a
    jp .speed
.radial:
    ld a,e
    or a
    rra
    rra
    and 3Fh
    ld e,a
.half:
    ld a,e
    or a
    rra
    ld e,a
.speed:
    ld a,d
    push bc
    ld b,high TITLE_VY
    call .velocity
    pop bc
    xor a
    sub b
    ld b,high TITLE_VX
    call .velocity
    pop hl
    inc c
    ret
.abs:
    or a
    ret p
    cpl
    inc a
    ret
.velocity:
    ; Знаковая проекция A × беззнаковая угловая скорость E.
    ld d,0
    ld hl,0
    push af
    call .abs
    DUP 8
        add hl,hl
        add a,a
        jp nc,$+4
        add hl,de
    EDUP
    pop af
    or a
    jp p,.store
    call negate
.store:
    ld a,l
    ld l,c
    ld d,h
    ld h,b
    ld (hl),a
    inc h
    ld (hl),d
    ret
