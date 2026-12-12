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
    ld a,e
    rrca
    rrca
    rrca
    and 31
    add a,h
    add a,SCREEN_FIRST_PAGE
    ld h,a
    ld a,e
    and 7
    add a,LOW xMasks
    ld e,a
    ld d,HIGH xMasks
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
    IF !HAS_COLOR_BG
    ld hl,circleRows           ; Отдельный вызов также очищает видимый контур STD.
    jp circleSelect
    ENDIF
maskCircle:
    ld hl,circleRows
    ld b,a
    ld a,(circleY)
    sub b
    jp c,.ready
    cp HUD_END
    jp c,.ready
    ld a,(circleY)
    add a,b
    jp c,.ready
    ld hl,maskRows             ; При заливке видимый байт запишет animationRing.
.ready:
    ld a,b
circleSelect:
    ld (circleSelect.row1+1),hl
    ld (circleSelect.row2+1),hl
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
.noise: ld a,0
    or a
    call nz,nukePulse
    ld b,(hl)
    ld a,b
    cp 255
    ret z
    push hl
.row1: call circleRows
    ld a,b
    cp c
    jp z,.diagonal
    ld b,c
    ld c,a
.row2: call circleRows
    ld c,b
.diagonal:
    pop hl
    inc hl
    inc c
    jp .next

; Для целиком видимых по Y колец один поиск страницы и маски на две строки.
maskRows:
    ld a,MAX_RADIUS
    sub b
    ld e,a
    ld d,HIGH circlePages
    push bc
    ld a,(circleY)
    sub c
    ld b,a
    add a,c
    add a,c
    ld c,a
    call .pair
    ld a,2*MAX_RADIUS
    sub e
    ld e,a
    call .pair
    pop bc
    ret
.pair:
    ld a,(de)
    or a
    ret z
    ld h,a
    inc d
    ld l,b
    ld a,(de)
    and (hl)
    ld (hl),a
    ld l,c
    ld a,(de)
    and (hl)
    ld (hl),a
    dec d
    ret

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
    ld a,h
    or a                       ; Нулевая страница отмечает точки за экраном.
    ret z
    ld a,(de)
    and (hl)
    ld (hl),a
    IF !HAS_COLOR_BG
    ld a,h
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
    or a
    jp nz,.radius
    ld hl,0FF00h               ; Октант точки и её ширины содержат 0 и конец.
    ld (wideWidths),hl
    ld (wideOctant),hl
    ld hl,wideOctant
    ret
.radius:
    ld b,a
    ld c,0
    inc a
    ld e,a
    ld d,HIGH wideWidths
    ld a,255
    ld (de),a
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
    ld d,HIGH wideWidths
    ld (de),a
    ld e,b
    ld a,c
    ld (de),a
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

    INCLUDE "rim.inc"
drawRing = animationRing

; Стираем теми же круглыми сечениями. Для общего краевого байта отдельно
; определяем маску ещё светящейся части, затем возвращаем атрибут пейзажа.
finishRings:
    ld a,(ringRadius)
    call makeOctant
    ld hl,wideWidths
    ld de,fullWidths
.copy:
    ld a,(hl)
    ld (de),a
    inc hl
    inc de
    inc a
    jp nz,.copy
    ld hl,animationRing.restoreBounds
    ld (animationRing.boundsHook+1),hl
    ld hl,eraseFlashByte
    ld (blastPlot+1),hl
    ld a,(flashKind)
    cp 15
    ld a,1
    jp nz,.mode
    inc a
.mode:
    ld (eraseMode),a
    dec a
    ld a,(ringRadius)
    jp nz,.nuke
    ld a,(ringRadius)
    cp 40
    ld a,1
    jp c,.stride
    ld a,4
.stride:
    ld (eraseStride),a
    xor a
.outward:
    push af
    IF !HAS_COLOR_BG
    call nextFlashPhase
    ENDIF
    call eraseBand
    call redrawAffected
.outerStep:
    pop af
    ld hl,ringRadius
    cp (hl)
    jp z,.done
    ld hl,eraseStride
    add a,(hl)
    ld hl,ringRadius
    cp (hl)
    jp c,.outward
    ld a,(hl)
    jp .outward
.nuke:
    ld hl,eraseStride
    ld (hl),4
.inward:
    push af
    IF !HAS_COLOR_BG
    call nextFlashPhase
    ENDIF
    call eraseBand
    call redrawAffected
.innerStep:
    pop af
    or a
    jp z,.done
    ld hl,eraseStride
    sub (hl)
    jp nc,.inward
    xor a
    jp .inward
.done:
    xor a
    ld (eraseMode),a
    ld hl,animationRing.boundsReady
    ld (animationRing.boundsHook+1),hl
    ld hl,blastByte
    ld (blastPlot+1),hl
    ret

eraseBand:
    push af
    ld b,a
    ld hl,eraseStride
    sub (hl)
    jp nc,.inner
    xor a
    ld hl,prevWidth
    inc b
.zero:
    ld (hl),a
    inc hl
    dec b
    jp nz,.zero
    ld a,255
    ld (eraseInner),a
    jp .center
.inner:
    ld (eraseInner),a
    ld hl,eraseMode
    ld a,(hl)
    dec a
    jp nz,.buildInner
    ; После вывода предыдущего кольца prevWidth уже содержит его полуширины.
.last: ld a,0
    inc a
    ld e,a
    ld d,0
    ld hl,prevWidth
    add hl,de
    ex de,hl
    jp .tail
.buildInner:
    ld a,(eraseInner)
    call makeOctant
    ld hl,wideWidths
    ld de,prevWidth
.copy:
    ld a,(hl)
    cp 255
    jp z,.tail
    ld (de),a
    inc hl
    inc de
    jp .copy
.tail:
    ld a,(eraseStride)
    ld b,a
    xor a
.pad:
    ld (de),a
    inc de
    dec b
    jp nz,.pad
.center:
    pop af
    ld (.last+1),a
    or a
    jp nz,.octant
    ld hl,prevWidth
    ld (hl),0
    ld hl,rim0
    jp animationRing.widths
.octant:
    call makeOctant
    ld hl,wideWidths
    jp animationRing.widths

; C=смещение строки, L=полуширина предыдущего кольца.
eraseBounds:
    push hl
    ld a,(eraseMode)
    dec a
    jp nz,.inner
    ld b,0
    ld hl,fullWidths
    add hl,bc
    ld a,(hl)
    jp .bounds
.inner:
    ld a,(eraseInner)
    cp 255
    jp z,.empty
    cp c
    ld a,l
    jp nc,.bounds
.empty:
    ld a,255
    ld (remainLeft),a
    pop hl
    ret
.bounds:
    add a,a
    ld e,a
    ld d,HIGH rimLeft
    ld a,(de)
    ld (remainLeft),a
    inc e
    ld a,(de)
    ld (remainLM),a
    inc d
    ld a,(de)
    ld (remainRM),a
    dec e
    ld a,(de)
    ld (remainRight),a
    pop hl
    ret
eraseFlashByte:
    ld e,a
    ld a,(remainLeft)
    cp h
    jp z,.left
    jp nc,paintByte
    xor a
    jp .right
.left:
    ld a,(remainLM)
.right:
    ld d,a
    ld a,(remainRight)
    cp h
    jp c,paintByte
    jp nz,.mask
    ld a,(remainRM)
    or d
    ld d,a
.mask:
    ld a,(eraseMode)
    dec a
    ld a,d
    jp nz,.plot
    ld a,e
    cpl
    or d
.plot:
sceneFlashByte:
    cp 255
    jp z,paintByte
    IF !HAS_COLOR_BG
    jp blastByte.restoring
    ELSE
    ; Третий цвет в одном байте не помещается. Если видны и земля, и небо,
    ; сохраняем атрибут пейзажа и биты за пределами вспышки.
    ld d,a
    ld a,h
    add a,MASK_OFFSET
    ld h,a
    ld a,(hl)
    and d
    push af
    ld a,h
    sub MASK_OFFSET
    ld h,a
    pop af
    jp z,.flash
    cp d
    jp z,.flash
    push bc
    push de
    call sceneSample
    ld b,a
    ld a,e
    SET_INK
    pop de
    ld a,d
    and b
    ld (hl),a
    pop bc
    ret
.flash:
    ld a,d
    jp blastByte
    ENDIF
eraseMode: DB 0
eraseInner: DB 0
eraseStride: DB 1
remainLeft: DB 0
remainRight: DB 0
remainLM: DB 0
remainRM: DB 0
