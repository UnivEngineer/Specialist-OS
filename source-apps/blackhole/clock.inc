;----------------------------------------------------------------------------
; вход: нет ВИ53 или он недоступен, непоследний кадр. collect.before — число тел в начале
;       кадра, от 1 до BH_N. Стек игры в основном ОЗУ.
; выход: примерный период 50 мс при 2 МГц. По 40 шагов на очко премии.
;        Изменены elapsed, timeBonus и AF, B, HL.
;----------------------------------------------------------------------------
softwareFrame:
    ld hl,elapsed
    inc (hl)
    ld a,(hl)
    cp 40
    jp c,.wait
    ld (hl),0
    ld hl,timeBonus
    ld a,(hl)
    or a
    jp z,.wait
    dec (hl)
.wait:
    ld a,(collect.before+1)
    cp PRECISE_MAX+1
    jp nc,.cloud
    ; Точный шаг для одного, двух или трёх оставшихся тел.
    dec a
    ld b,115
    jp z,.fine
    dec a
    ld b,100
    jp z,.fine
    ld b,42
.fine:
    ld a,b
    jp pauseSlices
.cloud:
    ; Каждое выбывшее тело уменьшает работу примерно на 1600 тактов.
    ld b,a
    ld a,BH_N
    sub b
    add a,a
    add a,a
    inc a
    inc a
    IF BH_N == 40
    ld b,a
    ld a,(starBytes)
    or a
    ld a,b
    jp z,pauseSlices
    ; За каждую отсутствующую звезду сокращается расчёт влияния на планеты.
    ld a,(escape.star+1)
    cp 2
    ld a,b
    jp z,pauseSlices
    add a,35
    ENDIF

;----------------------------------------------------------------------------
; вход: A — число интервалов программной задержки 0..255, стек игры.
; выход: пауза по 397 тактов на интервал. Меняются AF, B.
;----------------------------------------------------------------------------
pauseSlices:
    or a
    ret z
.slice:
    ld b,25
.loop:
    dec b
    jp nz,.loop
    dec a
    jp nz,.slice
    ret
