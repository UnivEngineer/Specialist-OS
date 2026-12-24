FLOW_VOLUME = 50
FLOW_FILM   = 2
    ASSERT FLOW_FILM == 2 && FLOW_VOLUME > FLOW_FILM && FLOW_VOLUME <= 120

; Разлив от точки попадания. Вход: DE=X, A=Y. Сначала жидкость смачивает
; соседние столбцы и заполняет впадины, затем горит над их поверхностью.
; Выход: грунт выжжен под разливом, танки проверены. Все регистры меняются.
flowEffect:
    ld (circleY),a
    ex de,hl
    ld (impactX),hl
    ld a,FLOW_VOLUME/FLOW_FILM  ; Дальше бюджет не позволит смочить ни одного столбца.
    ld (ringRadius),a
    call openCrater
    ld a,4
    ld (ringRadius),a
    call flowHits
    ld a,(firstPage)
    call pageLeftX
    ld (flowStart),hl
    ld a,(impactX)
    sub l
    inc a
    ld (flowLeft),a
    ld (flowRight),a
    ld a,(firstPage)
    ld b,a
    ld a,(lastPage)
    sub b
    inc a
    add a,a
    add a,a
    add a,a
    ld (flowWidth),a
    ld b,a
    ld c,1
.floor:
    call surfaceHeight
    push hl
    ld h,HIGH flowLevel
    ld l,c
    ld (hl),a
    dec h
    jp nc,.solid
    xor a
.solid:
    ld (hl),a
    pop hl
    inc hl
    inc c
    dec b
    jp nz,.floor
    ld h,HIGH flowFloor
    ld l,c
    ld (hl),0
    ld l,0
    ld (hl),0
    inc h
    ld (hl),255                 ; За краем нет стенки, способной удержать лужу.
    ld l,c
    ld (hl),255
    ld a,(flowLeft)
    ld l,a
    dec h
    ld a,(hl)
    cp HUD_END+5+FLOW_FILM
    jp c,tanksFall
    push af
    push hl
    call groundImpact
    pop hl
    pop af
    inc h
    sub FLOW_FILM
    ld (hl),a
    ld a,FLOW_VOLUME-FLOW_FILM
    ld (flowRemaining),a
    xor a
    ld (flowPhase),a
    ld hl,lineBits
.clear:
    ld (hl),a
    inc h
    ld (hl),a
    dec h
    inc l
    jp nz,.clear
.batch:
    ld b,2                     ; Две порции за кадр, по одному или два пикселя.
.fill:
    push bc
    call flowSpread
    pop bc
    jp c,.drained
    or a
    jp z,.draw
    dec b
    jp nz,.fill
    jp .draw
.drained:
    xor a
.draw:
    push af
    call frameBegin
    call flowDraw
.pooled:
    call frameWait
    call fuseStep
    jp nz,.continue
    pop af
    jp cookOff
.continue:
    pop af
    or a
    jp nz,.batch
    ld b,10
.fire:
    push bc
    call frameBegin
    ld hl,flowPhase
    inc (hl)
    call flowDraw
.lit:
    call napalmHiss
    pop bc
    dec b
    jp nz,.fire
    ld hl,(flowStart)
    ld (impactX),hl
    ld a,(flowWidth)
    ld b,a
    ld c,1
.burn:
    ld l,c
    ld h,HIGH flowLevel
    ld a,(hl)
    ld h,HIGH flowFloor
    cp (hl)
    jp nc,.next
    push bc
    ld (circleY),a
    push hl
    call flowHits
    pop hl
    ld a,(hl)
    ld hl,(impactX)
    call pixelAddress
    cpl
    ld c,a
    ld a,h
    add a,MASK_OFFSET
    ld h,a
    ld b,3
.cut:
    ld a,(hl)
    and c
    ld (hl),a
    inc l
    jp z,.cutDone
    dec b
    jp nz,.cut
.cutDone:
    pop bc
.next:
    ld hl,(impactX)
    inc hl
    ld (impactX),hl
    inc c
    dec b
    jp nz,.burn
    ld a,(lastPage)
    ld d,a
    ld a,(firstPage)
    ld h,a
    ld bc,HUD_END*256+255
    call paintRect
    jp tanksFall

; Вход: flowLeft..flowRight — смоченный интервал, flowRemaining > 0.
; Выход: новая полоса стоит два пикселя, подъём уровня в чаше — один.
; CF=1, если жидкость дошла до стока с обеих сторон. Регистры меняются.
flowSpread:
    ld a,(flowRight)
    inc a
    ld c,a
    ld a,(flowLeft)
    ld l,a
    ld h,HIGH flowLevel
    dec l
    ld b,(hl)
    ld d,0
.scan:
    inc l
    ld a,(hl)
    cp b
    jp z,.next
    jp c,.rise
    ld d,l                      ; Y вырос: дошли до новой нижней точки.
    jp .next
.rise:
    ld a,d
    or a
    jp nz,.pool                 ; После спуска и площадки начался подъём.
.next:
    ld b,(hl)
    ld a,l
    cp c
    jp nz,.scan
    ld hl,(flowLeft)            ; При нечётной ширине сначала пробуем левый край.
    ld a,h
    xor l
    rrca
    jp c,.rightFirst
    call .left
    ret nc
    jp .right
.rightFirst:
    call .right
    ret nc
.left:
    ld hl,flowLeft
    ld a,(hl)
    dec a
    jp .coat
.right:
    ld hl,flowRight
    ld a,(hl)
    inc a
.coat:
    ld e,a
    ld d,HIGH flowFloor
    ld a,(de)
    cp HUD_END+5+FLOW_FILM
    ret c                       ; Дно отсутствует либо примыкает к панели.
    ld a,(flowRemaining)
    cp FLOW_FILM
    ld d,(hl)
    jp c,.pool                  ; Последний пиксель остаётся в смоченном столбце.
    ld (hl),e
    ld l,e
    ld h,HIGH flowLevel
    dec (hl)
    dec a
    jp .unit
.pool:
    ld l,d
    ld h,HIGH flowLevel
    ld a,(hl)
    cp HUD_END+6                ; Над жидкостью остаётся место для пяти пикселей огня.
    ret c
    ld a,(flowRemaining)
.unit:
    dec (hl)
    dec a
    ld (flowRemaining),a
    or a
    ret

; Сначала набираем в двух рабочих страницах жидкость и языки огня одной
; экранной полосы, затем записываем целый байт с одним цветовым атрибутом.
flowDraw:
    ld c,1
    ld a,(firstPage)
.strip:
    ld (.page+1),a
    ld a,255
    ld (.top+1),a
    xor a
    ld (.bottom+1),a
    ld b,128
.column:
    ld h,HIGH flowFloor
    ld l,c
    ld a,(hl)
    ld d,a
    ld h,HIGH flowLevel
    ld a,(hl)
    cp d
    jp nc,.advance
    ld e,a
    ld a,(.bottom+1)
    cp d
    jp nc,.liquid
    ld a,d
    ld (.bottom+1),a
.liquid:
    ld h,HIGH lineBits
    ld l,e
.red:
    ld a,(hl)
    or b
    ld (hl),a
    inc l
    ld a,l
    cp d
    jp nz,.red
    ld a,(flowPhase)
    or a
    jp z,.extent
    add a,c
    rrca
    xor c
    and 3
    add a,2
    ld d,a
    ld l,e
    inc h
.flame:
    dec l
    ld a,(hl)
    or b
    ld (hl),a
    dec d
    jp nz,.flame
    ld a,e
    sub 5                      ; Короткий язык снимает прошлый длинный.
    ld e,a
.extent:
    ld a,(.top+1)
    cp e
    jp c,.advance
    ld a,e
    ld (.top+1),a
.advance:
    inc c
    ld a,b
    rrca
    ld b,a
    jp nc,.column
.page: ld h,0
.top: ld l,0
.bottom: ld a,0
    cp l
    jp c,.nextStrip
    ld b,a
.row:
    push hl
    ld h,HIGH lineBits
    ld d,(hl)
    ld (hl),0
    inc h
    ld e,(hl)
    ld (hl),0
    pop hl
    call flowByte
    inc l
    ld a,l
    cp b
    jp c,.row
.nextStrip:
    ld a,(lastPage)
    cp h
    ret z
    ld a,h
    inc a
    jp .strip

; HL=экран, D=красная жидкость, E=жёлтый огонь. BC/HL сохраняются.
flowByte:
    ld a,d
    or e
    jp z,paintByte
    SKIP8 .edge
    inc a
    jp nz,.edge
    ld a,SPARK_YELLOW | BLAST_BG
    SET_INK
    ld (hl),e
    ret
.edge:
    push bc
    ld b,SPARK_RED
    ld a,e
    or a
    jp z,.selected
    ld a,d
    or a
    jp z,.yellow
    ld a,l                     ; В смешанном байте чередуем цвета по строкам.
    rrca
    jp c,.selected
.yellow:
    ld b,SPARK_YELLOW
    ld d,e
.selected:
    SKIP8 .flame8
    push hl
    ld a,h
    add a,MASK_OFFSET
    ld h,a
    ld a,(hl)
    pop hl
    or d
    inc a
    jp nz,.sky
    call sceneAttr
    and 0F0h
    ld c,a
    ld a,b
    DUP 4
    rrca
    EDUP
    or c
    SET_INK
    ld a,d
    cpl
    jp .store
.sky:
    ld a,(skyInk)
    or b
    jp .flame8End
.flame8:
    ld a,b
.flame8End:
    SET_INK
    ld a,d
.store:
    ld (hl),a
    pop bc
    ret
