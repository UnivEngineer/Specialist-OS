;---------------------------------------------------------------------------
; Точка. Вход HL=X (0..383), A=Y (0..255). Выход HL=VRAM, A=маска.
; DE и флаги меняются, BC сохранён. pointXor также инвертирует этот пиксель.
;---------------------------------------------------------------------------
pixelAddress:
    ld e,l
    ld l,a
    ld a,h
    rrca
    rrca
    rrca
    ld h,a
    ld d,HIGH xPages
    ld a,(de)
    add a,h
    ld h,a
    dec d
    ld a,(de)
    ret
pointXor:
    call pixelAddress
    xor (hl)
    ld (hl),a
    ret

;---------------------------------------------------------------------------
; Линия Брезенхема с обоими концами, XOR. HL=X0, DE=X1, B=Y0, C=Y1.
; Оба конца внутри экрана. AF/BC/DE/HL меняются. Записывает параметры
; в собственный код MAIN. Маска остаётся в C на всём протяжении отрезка.
;---------------------------------------------------------------------------
lineXor:
    ld a,h
    cp d
    jp nz,.ordered
    ld a,l
    cp e
.ordered:
    jp c,.start
    jp z,.start
    ex de,hl
    ld a,b
    ld b,c
    ld c,a
.start:
    ld a,b
    cp c
    jp z,horizontalXor
    ld a,h
    cp d
    jp nz,.slanted
    ld a,l
    cp e
    jp z,verticalXor
.slanted:
    push hl
    ld a,e
    sub l
    ld l,a
    ld a,d
    sbc a,h
    ld h,a
    ld a,c
    sub b
    ld e,02Ch                  ; INC L.
    jp nc,.dy
    cpl
    inc a
    ld e,02Dh                  ; DEC L.
.dy:
    ld c,a
    ld a,e
    ld (.yBoth),a
    ld (.yOnly),a
    ld (.yWide),a
    ld a,h
    or a
    jp nz,.longLine
    ld a,l
    cp c
    jp nc,.shallow
    ld a,l
    ld l,c
    ld de,.yOnly
    jp .setup
.shallow:
    ld a,c
    ld de,.xStep
.setup:
    ld (.minor+1),a
    ex de,hl
    ld (.single+1),hl
    ex de,hl
    ld e,l                     ; E=major, D=ошибка. Оба помещаются в байт.
    ld a,l
    or a
    rra
    ld d,a
    pop hl
    push de
    ld a,b
    call pixelAddress
    ld c,a
    pop de
    ld b,e
.loop:
    ld a,c
    xor (hl)
    ld (hl),a
    ld a,d
.minor: sub 0
    ld d,a
.single: jp nc,.xStep
    add a,e
    ld d,a
.yBoth: inc l
.xStep:
    ld a,c
    rrca
    ld c,a
    jp nc,.advance
    inc h
.advance:
    dec b
    jp nz,.loop
.end:
    ld a,c
    xor (hl)
    ld (hl),a
    ret
.yOnly: inc l
    jp .advance

.longLine:
    ; При длине 256..383 ведущая ось всегда X. Первый проход на L шагов
    ; (0 означает 256); второй на 256 нужен только при ненулевом остатке.
    ld a,c
    ld (.wideMinor+1),a
    ld a,l
    ld (.wideLow+1),a
    ld c,a
    or a
    ld a,0
    jp z,.extraReady
    inc a
.extraReady:
    ld (.extra+1),a
    ld a,h
    or a
    rra
    ld d,a
    ld a,l
    rra
    ld e,a
    pop hl
    push de
    ld a,b
    call pixelAddress
    ld b,c
    ld c,a
    pop de
.wideLoop:
    ld a,c
    xor (hl)
    ld (hl),a
    ld a,e
.wideMinor: sub 0
    ld e,a
    ld a,d
    sbc a,0
    ld d,a
    jp nc,.wideX
    ld a,e
.wideLow: add a,0
    ld e,a
    ld a,d
    adc a,1                    ; Старший байт длины всегда равен 1.
    ld d,a
.yWide: inc l
.wideX:
    ld a,c
    rrca
    ld c,a
    jp nc,.wideNext
    inc h
.wideNext:
    dec b
    jp nz,.wideLoop
.extra: ld a,0
    or a
    jp z,.end
    xor a
    ld (.extra+1),a
    jp .wideLoop

; Горизонталь: HL=X0 <= DE=X1, B=Y. Один XOR на краях, CPL целых байтов.
; Выход: результат в VRAM, AF/BC/DE/HL меняются.
horizontalXor:
    push hl
    ex de,hl
    ld a,b
    call pixelAddress
    dec a
    cpl
    ld c,a
    ld d,h
    pop hl
    push de
    ld a,b
    call pixelAddress
    pop de
    ld b,a
    dec a
    or b
    ld b,a
    ld a,h
    cp d
    ld a,b
    jp z,.last
    xor (hl)
    ld (hl),a
.next:
    inc h
    ld a,h
    cp d
    jp z,.endByte
    ld a,(hl)
    cpl
    ld (hl),a
    jp .next
.endByte:
    ld a,0FFh
.last:
    and c
    xor (hl)
    ld (hl),a
    ret

; Вертикаль: HL=X, B=Y0, C=Y1. Маска постоянна, длина 256 кодируется нулём.
; Выход: результат в VRAM, AF/BC/DE/HL меняются.
verticalXor:
    ld a,b
    cp c
    jp c,.ordered
    ld b,c
    ld c,a
.ordered:
    ld a,b
    call pixelAddress
    ld e,a
    ld a,c
    sub b
    inc a
    ld b,a
.next:
    ld a,e
    xor (hl)
    ld (hl),a
    inc l
    dec b
    jp nz,.next
    ret

;---------------------------------------------------------------------------
; Подготовить центр серии окружностей. HL=X, A=Y внутри игрового поля.
; Вход B=наибольший радиус серии (0..MAX_RADIUS). Заполняет только нужные
; страницы и маски для ±B; вне экрана запись направляется в закрытый буфер.
; Все регистры меняются.
;---------------------------------------------------------------------------
circleCenter:
    ld (circleY),a
    ld a,MAX_RADIUS+1
    add a,b
    ld (.limit+1),a
    ld a,MAX_RADIUS
    sub b
    ld c,a
    ld a,l
    sub b
    ld l,a
    ld a,h
    sbc a,0
    ld h,a
    ld b,HIGH circlePages
.next:
    push hl
    ld a,h
    cp HIGH SCREEN_WIDTH
    jp c,.inside
    jp nz,.outside
    ld a,l
    cp LOW SCREEN_WIDTH
    jp nc,.outside
.inside:
    xor a
    call pixelAddress
    cpl
    ld e,a
    ld a,h
    add a,MASK_OFFSET
    jp .save
.outside:
    ld a,HIGH circleSink
    ld e,0FFh
.save:
    ld (bc),a
    inc b
    ld a,e
    ld (bc),a
    dec b
    inc c
    pop hl
    inc hl
    ld a,c
.limit:
    cp 0
    jp nz,.next
    ret

;---------------------------------------------------------------------------
; Очистить однопиксельную окружность. A=радиус 0..MAX_RADIUS, центр готов.
; Таблица хранит один октант, одинаковые осевые/диагональные точки пропускаются.
; Отсечение по Y защищает верхний индикатор. Все регистры меняются.
;---------------------------------------------------------------------------
circleClear:
    cp TABLE_RADIUS+1
    jp c,.table
    call makeOctant
    jp .draw
.table:
    add a,a
    ld e,a
    ld d,0
    ld hl,circleTable
    add hl,de
    ld e,(hl)
    inc hl
    ld d,(hl)
    ex de,hl
.draw:
    ld c,0
.next:
    ld b,(hl)
    ld a,b
    cp 255
    ret z
    push hl
    call circleRows
    ld a,b
    cp c
    jp z,.diagonal
    ld b,c
    ld c,a
    call circleRows
    ld c,b
.diagonal:
    pop hl
    inc hl
    inc c
    jp .next

; Вход B=|dx|, C=|dy|. Очистить зеркальные точки. BC сохранён, AF/DE/HL меняются.
circleRows:
    ld a,(circleY)
    add a,c
    call nc,circlePair
    ld a,c
    or a
    ret z
    ld a,(circleY)
    sub c
    ret c
circlePair:
    cp HUD_END
    ret c
    ld l,a
    ld d,HIGH circlePages
    ld a,MAX_RADIUS
    add a,b
    ld e,a
    ld a,(de)
    ld h,a
    call clearRingBit
    ld a,b
    or a
    ret z
    dec d
    ld a,MAX_RADIUS
    sub b
    ld e,a
    ld a,(de)
    ld h,a
clearRingBit:
    inc d
    ld a,(de)
    and (hl)
    ld (hl),a
    IF !HAS_COLOR_BG
    ld a,h
    cp HIGH circleSink
    ret z
    sub MASK_OFFSET
    ld h,a
    ld a,(de)
    cpl
    and (hl)
    ret z                      ; Уже чёрный пиксель не требует записи в VRAM.
    call ringTileInk
    SET_INK
    ld a,(de)
    and (hl)
    ld (hl),a
    ENDIF
    ret

; Для больших окружностей на лету строит один октант и ширины строк по тому
; же целочисленному алгоритму, что и сборщик малых таблиц. Вход A=радиус.
; Выход HL=wideOctant с терминатором 255. AF/BC/DE меняются.
makeOctant:
    ld b,a
    ld c,0
    IF HAS_COLOR_BG
    inc a
    ld e,a
    ld d,HIGH wideWidths
    ld a,255
    ld (de),a
    ENDIF
    ld a,1
    sub b
    ld l,a
    sbc a,a
    ld h,a                     ; HL = 1 - радиус.
.next:
    ld d,HIGH wideOctant
    ld e,c
    ld a,b
    ld (de),a
    IF HAS_COLOR_BG
    ld d,HIGH wideWidths
    ld (de),a
    ld e,b
    ld a,c
    ld (de),a
    ENDIF
    inc c
    ld a,h
    or a
    ld a,c
    jp m,.delta
    dec b
    sub b
.delta:
    ld e,a
    add a,a
    sbc a,a
    ld d,a
    ex de,hl
    add hl,hl
    inc hl
    add hl,de
    ld a,b
    cp c
    jp nc,.next
    ld d,HIGH wideOctant
    ld e,c
    ld a,255
    ld (de),a
    ld hl,wideOctant
    ret

; Графика взрыва. prepareRings: HL=X, A=Y, B=радиус всей серии.
; drawRing: A=очередной радиус. finishRings возвращает временные биты неба.
; Все регистры меняются. Записи в экран во время серии принадлежат эффекту.
    IF HAS_COLOR_BG
    INCLUDE "rim.inc"

drawRing = animationRing
    ELSE
prepareRings = circleCenter
drawRing     = circleClear
    ENDIF

; Вернуть пейзаж из маски и рисунков после временной вспышки.
finishRings:
    ld a,(firstPage)
    ld h,a
    ld a,(lastPage)
    ld d,a
    ld a,(topRow)
    ld b,a
    ld a,(lastRow)
    ld c,a
    jp paintRect
