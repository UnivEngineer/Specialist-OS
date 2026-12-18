    IF IS_RF
;----------------------------------------------------------------------------
; вход: RAMFOS, MAIN, ВИ53 доступен по адресам MX, параметров нет.
; выход: канал 1 делит 2 МГц на 100, канал 2 считает с частотой 20 кГц.
;        Звук канала 0 отключён. clockActive ненулевой при движении
;        счётчика, иначе игра использует программные паузы. Меняются AF, B, E, HL.
;----------------------------------------------------------------------------
startClock:
    ld a,36h
    ld (IO_PIT_CONTROL),a
    ld a,74h
    ld (IO_PIT_CONTROL),a
    ld a,100
    ld (IO_PIT_CH1),a
    xor a
    ld (IO_PIT_CH1),a
    ld a,0B4h
    ld (IO_PIT_CONTROL),a
    xor a
    ld (IO_PIT_CH2),a
    ld (IO_PIT_CH2),a
    call readClock
    ld e,l
    ld b,0
.probe:
    call readClock
    ld a,l
    sub e
    jp nz,.done
    dec b
    jp nz,.probe
.done:
    ld (clockActive),a
    ret
clockActive: db 0

;----------------------------------------------------------------------------
; вход: RAMFOS, канал 2 в режиме чтения двух байтов, параметров нет.
; выход: HL — защёлкнутый отсчёт канала 2. Меняется A, BC, DE и флаги сохранены.
;----------------------------------------------------------------------------
readClock:
    ld a,80h
    ld (IO_PIT_CONTROL),a
    ld a,(IO_PIT_CH2)
    ld l,a
    ld a,(IO_PIT_CH2)
    ld h,a
    ret
    ENDIF
;----------------------------------------------------------------------------
; вход: STD или RAMFOS без ВИ53, непоследний кадр. collect.before — число тел в начале
;       кадра, от 1 до 40. Стек игры в основном ОЗУ.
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
