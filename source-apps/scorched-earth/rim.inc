; Границы видимого диска по полуширине. В каждой паре байтов лежат
; номер полосы и маска точек снаружи круга. Ширина 0 также допустима.
prepareRimColumns:
    ld (.radius+1),a
    ld c,0
.next:
    ld a,MAX_RADIUS
    sub c
    ld l,a
    ld h,HIGH circlePages
    ld a,(hl)
    ld b,a
    inc h
    ld a,(hl)
    inc a
    add a,a
    ld d,a
    ld a,b
    cp HIGH circleSink
    jp z,.clipLeft
    sub MASK_OFFSET
    ld b,a
    jp .left
.clipLeft:
    ld b,SCREEN_FIRST_PAGE
    ld d,0
.left:
    ld a,c
    add a,a
    ld e,a
    ld h,HIGH rimLeft
    ld l,e
    ld (hl),b
    inc l
    ld (hl),d
    ld h,HIGH circlePages
    ld a,MAX_RADIUS
    add a,c
    ld l,a
    ld b,(hl)
    inc h
    ld a,(hl)
    cpl
    dec a
    ld d,a
    ld a,b
    cp HIGH circleSink
    jp z,.clipRight
    sub MASK_OFFSET
    ld b,a
    jp .right
.clipRight:
    ld b,SCREEN_END_PAGE-1
    ld d,0
.right:
    ld h,HIGH rimRight
    ld l,e
    ld (hl),b
    inc l
    ld (hl),d
    ld a,c
.radius: cp 0
    ret z
    inc c
    jp .next

; Подготовить края вспышки. circleCenter сразу адресует постоянную маску.
; HL=X, A=Y, B=конечный радиус. Все регистры меняются.
prepareRings:
    push bc
    call circleCenter
    pop bc
    push bc
    ld a,b
    ld (ringRadius),a
    call prepareRimColumns
    pop bc
    inc b
    ld hl,prevWidth
.clear:
    ld (hl),0
    inc hl
    dec b
    jp nz,.clear
    ret

; A=радиус. Новые обе кромки, прежние кромки и байты между ними
; пересчитываются по логическому растру. Готовая середина остаётся на экране.
animationRing:
    push af
    call maskCircle
    pop af
    cp TABLE_RADIUS+1
    ld hl,wideWidths
    jp nc,.widths
    add a,a
    ld e,a
    ld d,0
    ld hl,rimTable
    add hl,de
    ld e,(hl)
    inc hl
    ld d,(hl)
    ex de,hl
.widths:
    ld de,prevWidth
    ld c,0
.row:
.noise: ld a,0
    or a
    call nz,nukePulse
    ld a,(hl)
    cp 255
    ret z
    push hl
    push de
    push bc
    ld b,a
    ld a,(de)
    ld l,a
.boundsHook: jp .boundsReady
.restoreBounds:
    push bc
    push de
    call eraseBounds
    pop de
    pop bc
.boundsReady:
    ld a,b
    ld (de),a
    add a,a
    ld e,a
    ld d,HIGH rimLeft
    ld a,(de)
    ld (leftPage),a
    inc e
    ld a,(de)
    ld (leftMask),a
    dec e
    inc d
    ld a,(de)
    ld (rightPage),a
    inc e
    ld a,(de)
    ld (rightMask),a
    ld a,l
    add a,a
    ld e,a
    ld a,(de)
    ld (oldRight),a
    dec d
    ld a,(de)
    ld (oldLeft),a
    ld a,(circleY)
    add a,c
    call nc,blastRow
    pop bc
    ld a,c
    or a
    jp z,.next
    push bc
    ld a,(circleY)
    sub c
    call nc,blastRow
    pop bc
.next:
    pop de
    pop hl
    inc hl
    inc de
    inc c
    jp .row

blastRow:
    cp HUD_END
    ret c
    ld l,a
    ld a,(rightPage)
    ld b,a
    ld a,(leftPage)
    ld h,a
    cp b
    ld a,(leftMask)
    jp nz,.left
    ld d,a
    ld a,(rightMask)
    or d
    jp blastPlot
.left:
    call blastPlot
.next:
    ld a,(oldLeft)
    cp h
    jp nz,.step
    ld a,(oldRight)
    cp h
    jp z,.step
    ld h,a
    jp .check
.step:
    inc h
.check:
    ld a,b
    cp h
    ld a,(rightMask)
    jp z,blastPlot
    xor a
    call blastPlot
    jp .next

blastPlot: jp blastByte

; A=маска снаружи диска, HL=экран. Внутри диска фон красный. В краевом
; байте два доступных цвета: сохраняем фон неба или основной цвет пейзажа.
; Входной BC и HL сохранены, AF/DE меняются.
blastByte:
    IF HAS_COLOR_BG
    ld d,a
    ld a,h
    add a,MASK_OFFSET
    ld h,a
    ld e,(hl)
    sub MASK_OFFSET
    ld h,a
    ld a,d
    or a
    jp z,.inside
    ; Снаружи круга приоритет у неба, чтобы край оставался круглым.
    ld a,e
    cpl
    and d
    jp z,.earth
    ld a,(skyInk)
    ld e,d
    rlca
    rlca
    rlca
    rlca
    jp .ink
.inside:
    ld a,e
    or a
    jp z,.ink
.earth:
    call ringTileInk
.ink:
    and 0F0h
.tint: or 12
    SET_INK
.write:
    ld (hl),e
    ret
    ELSE
    ; Снаружи нового кольца уже находится фон предыдущего кадра.
    or a
    jp z,.inside
    ld d,a
    and (hl)
    ld e,a
    ld a,d
    cpl
    or e
    ld e,a
    and d
    jp z,.tint
    ld a,(flashPhase)
    xor l
    rrca
    jp c,.tint
    call ringTileInk
    jp .color
.inside:
    ld e,255
    jp .tint
.restoring:
    or a
    jp z,.inside
    ld d,a
    push bc
    push de
    call sceneSample
    ld c,e
    pop de
    and d
    ld b,a
    ld a,d
    cpl
    or b
    ld e,a
    ld a,b
    or a
    ld a,c
    pop bc
    jp z,.tint
    ld d,a
    ld a,(flashPhase)
    xor l
    rrca
    ld a,d
    jp nc,.color
.tint:
    ld a,(flashColor)
    cp 15
    ld a,SPARK_WHITE
    jp z,.color
    ld a,(flashColor)
    cp 10
    ld a,SPARK_GREEN
    jp z,.color
    ld a,(flashColor)
    cp 12
    ld a,SPARK_RED
    jp z,.color
    ld a,SPARK_YELLOW
.color:
    SET_INK
.write:
    ld (hl),e
    ret

nextFlashPhase:
    push hl
    ld hl,flashPhase
    inc (hl)
    pop hl
    ret
flashPhase: DB 0
    ENDIF

leftPage:       DB 0
rightPage:      DB 0
leftMask:       DB 0
rightMask:      DB 0
oldLeft:        DB 0
oldRight:       DB 0
