; Для сектора в один градус заранее трассируются начало, середина и конец.
; Старый и новый отрезки меняются между нотами. Фон восстанавливается после выстрела.
beamEffect:
    ld (launchY),a
    ex de,hl
    ld (launchX),hl
    call aimMagnitude
    ld l,a
    ld h,0
    add hl,hl
    ld (rayAngle),hl
    ld de,1
    cp 135
    jp nz,.stride
    dec de
    dec de
.stride:
    ex de,hl
    ld (rayStride),hl
    ld a,(angleIndex)
    or a
    jp m,.left
    cp 18
    ld a,023h                  ; INC HL, шаг по X.
    jp nc,.direction
.left:
    ld a,02Bh                  ; DEC HL.
.direction:
    ld (traceRay.xStep),a
    xor a
    ld (beamHit),a
    ld a,(launchY)
    ld (beamTop),a
    ld (beamBottom),a
    ld hl,beamEnds
    ld (beamCursor),hl
    ld b,3
.trace:
    push bc
    call traceRay
    ld hl,(pixelX)
    ex de,hl
    ld hl,(beamCursor)
    ld (hl),e
    inc hl
    ld (hl),d
    inc hl
    ld a,(pixelY)
    ld (hl),a
    inc hl
    ld (beamCursor),hl
    ld hl,beamTop
    cp (hl)
    jp nc,.bottom
    ld (hl),a
.bottom:
    ld hl,beamBottom
    cp (hl)
    jp c,.next
    ld (hl),a
.next:
    ld hl,(rayStride)
    ex de,hl
    ld hl,(rayAngle)
    add hl,de
    ld (rayAngle),hl
    pop bc
    dec b
    jp nz,.trace
    ld a,(sceneTheme)
    cp 2
    ld b,12
    ld a,SPARK_RED
    jp c,.ink
    ld b,10
    IF HAS_COLOR_BG
    ld a,0A0h
    ELSE
    ld a,090h
    ENDIF
.ink:
    ld hl,beamColor
    ld (hl),b
    SKIP8 .beamReady
    ld hl,skyInk
    or (hl)
.beamReady:
    ld (beamLine.ink+1),a
    ld hl,beamEnds
    ld (beamCursor),hl
    call beamLine
    call satelliteSound
.hold:
    call frameBegin
    call frameWait
    call beamLine
    ; Граница по X может определяться любым из трёх столкновений.
    ld hl,(launchX)
    xor a
    call pixelAddress
    ld b,h
    ld c,h
    ld de,beamEnds
    ld a,3
.bounds:
    push af
    ld a,(de)
    ld l,a
    inc de
    ld a,(de)
    ld h,a
    inc de
    inc de
    push de
    xor a
    call pixelAddress
    pop de
    ld a,h
    cp b
    jp nc,.right
    ld b,a
.right:
    cp c
    jp c,.recorded
    ld c,a
.recorded:
    pop af
    dec a
    jp nz,.bounds
    ld h,b
    ld d,c
    ld a,(beamTop)
    ld b,a
    ld a,(beamBottom)
    ld c,a
    call paintRect
    call drawTank
    call swapTanks
    call drawTank
    call swapTanks
    ld a,(beamHit)
    or a
    ret z
    ld hl,(beamHitX)
    ex de,hl
    ld a,(beamHitY)
    ld hl,beamBlast
    jp runEffect

; Сохранить огибающую звука при смене видимой линии.
beamAdvance:
    push hl
    call beamLine
    ld hl,(beamCursor)
    inc hl
    inc hl
    inc hl
    ld (beamCursor),hl
    call beamLine
    pop hl
    ret
beamLine:
.ink: ld a,0
    SET_INK
    ld hl,(beamCursor)
    ld e,(hl)
    inc hl
    ld d,(hl)
    inc hl
    ld c,(hl)
    ld a,(launchY)
    ld b,a
    ld hl,(launchX)
    jp lineXor

; Шаг вдоль ведущей оси — один пиксель. Накопитель дроби второй оси имеет
; восемь разрядов. Угол хранится в половинах градуса от зенита, 0..270.
traceRay:
    ld hl,(rayAngle)
    ld de,-180
    add hl,de
    jp nc,.above
    ld a,180
    sub l
    ld l,a
    ld a,03Ch                  ; INC A, луч направлен вниз.
    jp .dy
.above:
    ld hl,(rayAngle)
    ld a,03Dh                  ; DEC A.
.dy:
    ld (.yStep),a
    ld a,l
    cp 90
    ld b,0
    jp c,.steep
    inc b
    cpl
    add a,181
.steep:
    ld l,a
    ld h,0
    ld de,beamSlope
    add hl,de
    ld a,(hl)
    ld (.slope+1),a
    ; Диагональ требует переноса на каждом шаге.
    ld hl,(rayAngle)
    ld a,l
    cp 90
    jp z,.diagonal
    ld a,h
    or a
    jp z,.rounded
    ld a,l
    cp 14                      ; 270 полуградусов.
    jp nz,.rounded
.diagonal:
    ld a,1
    jp .setForce
.rounded:
    xor a
.setForce:
    ld (.force+1),a
    ld a,b
    ld (.major+1),a
    ld hl,(launchX)
    ld (pixelX),hl
    ld a,(launchY)
    ld (pixelY),a
    ld a,128
.next:
.slope: add a,0
    push af
    ld a,0
    adc a,0
.force: or 0
    ld c,a
.major: ld a,0
    ld b,a
    or c
    ld hl,(pixelX)
    jp z,.vertical
.xStep: inc hl
    ld a,h
    cp HIGH SCREEN_WIDTH
    jp c,.vertical
    jp nz,.edge
    ld a,l
    cp LOW SCREEN_WIDTH
    jp nc,.edge
.vertical:
    ld a,b
    xor 1
    or c
    ld a,(pixelY)
    jp z,.sample
.yStep: dec a
    cp HUD_END
    jp c,.edge
.sample:
    ld (pixelX),hl
    ld (pixelY),a
    call testGround
    or a
    jp nz,.hit
    pop af
    jp .next
.edge:
    pop af
    ret
.hit:
    pop af
    ld hl,(pixelX)
    ld a,(pixelY)
    call pixelAddress
    ld c,a
    ld d,h
    ld b,l
    ld hl,otherTank
    call testGround.tank
    ld a,2
    jp nz,.rank
    dec a
.rank:
    ld hl,beamHit
    cp (hl)
    ret c
    ret z
    ld (hl),a
    ld hl,(pixelX)
    ld (beamHitX),hl
    ld a,(pixelY)
    ld (beamHitY),a
    ret
rayAngle: DW 0
rayStride: DW 0
beamEnds: DS 9
beamCursor: DW 0
beamHit: DB 0
beamHitX: DW 0
beamHitY: DB 0
beamTop: DB 0
beamBottom: DB 0
