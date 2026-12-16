;----------------------------------------------------------------------------
; вход: сохранённая таблица на экране, ЧД в (115,cursorY), таймер свободен.
; выход: переход к игре через takeTimer с восстановленным полем сил.
;        Меняются регистры и флаги.
;----------------------------------------------------------------------------
flyScores:
    call scanText
    ld a,e
    ld (titlePlot.count+1),a
    ld (flyMove.count+1),a
    ld a,90h
    ld (titlePlot.column+1),a
    ; Поворот направлен внутрь экрана даже у крайних строк.
    ld a,(cursorY)
    ld (flyMove.y+1),a
    cp 128
    ld a,092h                   ; SUB D
    jp c,.turn
    ld a,082h                   ; ADD A,D
.turn:
    ld (flyMove.turnX),a
    xor 11h                     ; ADD A,E либо SUB E
    ld (flyMove.turnY),a
    ; Знаковое смещение, округлённое до 1/8.
    ld hl,8700h
.lookup:
    ld a,l
    cp 80h
    ccf
    rra
    add a,2
    DUP 2
        cp 80h
        ccf
        rra
    EDUP
    ld (hl),a
    inc l
    jp nz,.lookup
    call clearScreen
    call flyDraw
flyFrame:
    call flyMove
    call titleErase
    call flyDraw
    ld a,(TITLE_OLD+1)
    or a
    jp nz,flyFrame
    ld hl,TITLE_X
.clear:
    ld (hl),0
    inc hl
    ld a,h
    cp 88h
    jp nz,.clear
    jp takeTimer

;----------------------------------------------------------------------------
; вход: первые .small точек из строк таблицы имеют размер 1×1. Остальные
;       взяты из заголовка 2×2. Ноль в .small означает 256 мелких точек.
; выход: экран и список стирания, затем общий вывод крупных точек заставки.
;        Меняются AF, BC, DE, HL.
;----------------------------------------------------------------------------
flyDraw:
    call drawStars
    call drawRing
    ld a,0F0h
    ld (IO_COLOR),a
    ld de,TITLE_OLD
    ld c,0
.loop:
    ld h,high TITLE_Y+1
    ld l,c
    ld a,(hl)
    or a
    jp z,.next
    ld (de),a
    inc de
    ld b,a
    ld h,high TITLE_X+1
    ld a,(hl)
    ld l,a
    rrca
    rrca
    rrca
    and 31
    add a,10h                   ; Экран 9000h со снятым старшим битом.
    ld (de),a
    inc de
    or 80h
    ld h,a
    ld a,l
    and 7
    ld l,b
    push de
    call plotPixel
    pop de
.next:
    inc c
    ld a,c
.small:
    cp 0
    jp nz,.loop
    ld a,(titlePlot.count+1)
    cp c
    jp z,titlePlot.finish
    jp titlePlot.loop

;----------------------------------------------------------------------------
; вход: видимые биты текста на экране. Берём строки от имени вверх и вниз,
;       исключаем курсор и подсказки. Вверху в круг попадают и буквы заголовка.
; выход: E — количество точек (0 означает 256). Меняются AF, BC, DE, HL.
;----------------------------------------------------------------------------
scanText:
    xor a
    ld (flyDraw.small+1),a
    ld de,0
.loop:
    ld a,(cursorY)
    add a,d
    jp c,.above
    call scanRow
    ret c
.above:
    ld a,d
    or a
    jp z,.next
    ld a,(cursorY)
    sub d
    jp c,.next
    call scanRow
    ret c
.next:
    inc d
    ld a,d
    cp 125
    jp c,.loop
    ld a,e
    ld (flyDraw.small+1),a
    ; В заголовке каждая точка 2×2 становится одной частицей.
    ld bc,scoreTitle
.heading:
    ld hl,SCORE_DOTS
    add hl,bc
    ld a,(cursorY)
    sub (hl)
    cp 125
    jp nc,.nextDot
    ld d,(hl)
    call scanLimit
    ld a,(bc)
    add a,64
    jp c,.nextDot
    cp (hl)
    jp nc,.nextDot
    ld h,high TITLE_X+1
    ld l,e
    ld (hl),a
    ld h,high TITLE_Y+1
    ld (hl),d
    inc e
    ret z
.nextDot:
    inc bc
    ld a,c
    cp low (scoreTitle+SCORE_DOTS)
    jp nz,.heading
    ret

;----------------------------------------------------------------------------
; вход: A — модуль разности по Y, 0..124.
; выход: HL — адрес правой границы круга. AF, BC и DE сохранены.
;----------------------------------------------------------------------------
scanLimit:
    ld hl,radius
    push de
    ld e,a
    ld d,0
    add hl,de
    pop de
    ret

;----------------------------------------------------------------------------
; вход: A — строка экрана, D — удаление от центра, E — число точек.
; выход: E увеличено на число найденных пикселей, CY при заполнении
;        всех 256 мест. D сохранён. Меняются AF, BC, HL.
;----------------------------------------------------------------------------
scanRow:
    sub 40
    cp 169
    ret nc
    add a,40
    ld c,a
    ld a,d
    call scanLimit
    ld a,(hl)
    ld (.right+1),a
    ld l,c
    ld h,0A1h
    ld b,136
.column:
    ld a,(hl)
    or a
    jp z,.blank
    ld c,a
.bit:
    ld a,c
    add a,a
    ld c,a
    jp nc,.skip
    push hl
    ld a,l
    ld l,e
    ld h,high TITLE_X+1
    ld (hl),b
    inc h
    inc h
    ld (hl),a
    pop hl
    inc e
    scf
    ret z
.skip:
    inc b
    ld a,b
    and 7
    jp nz,.check
    inc h
    jp .check
.blank:
    ld a,b
    add a,8
    ld b,a
    inc h
.check:
    ld a,b
    dec a
.right:
    cp 0
    ret nc
    ld a,b
    and 7
    jp z,.column
    jp .bit
radius:
    INCBIN "../../bin/blackhole/radius.bin"

;----------------------------------------------------------------------------
; вход: абсолютные координаты точек, таблица сдвига в 8700h.
; выход: сжатие с поворотом на каждом шаге, Y=0 при захвате.
;        Меняются AF, BC, DE, HL.
;----------------------------------------------------------------------------
flyMove:
    ld c,0
.loop:
    ld h,high TITLE_Y+1
    ld l,c
    ld a,(hl)
    or a
    jp z,.next
.y:
    sub 0
    ld l,a
    ld h,87h
    ld d,(hl)
    ld h,high TITLE_X+1
    ld l,c
    ld a,(hl)
    sub 115
    ld l,a
    ld h,87h
    ld e,(hl)
    ld l,c
    ld a,d
    or e
    jp z,.gone
    ld h,high TITLE_X+1
    ld a,(hl)
    sub e
.turnX:
    sub d
    ld (hl),a
    ld h,high TITLE_Y+1
    ld a,(hl)
    sub d
.turnY:
    add a,e
    ld (hl),a
    jp .next
.gone:
    ld h,high TITLE_Y+1
    ld (hl),0
.next:
    inc c
    ld a,c
.count:
    cp 0
    jp nz,.loop
    ret
