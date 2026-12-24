; До четырёх траекторий и пяти вспышек живут в одном кадровом цикле.
; Страница таблицы одиночного взрыва свободна до завершения залпа.
FX_SIZE = 7                    ; X(2), Y, прежний и новый радиусы, предел, спад.

; MXOS. Детонация РСЗО. Вход: DE=X, A=Y погибшего танка.
; Выход: четыре независимых полёта обработаны до конца, AF/BC/DE/HL меняются.
rocketBurst:
    call setLaunch
    ld a,ROCKET_BURST
    call beginVolley
    ld hl,0
    jp seedPieces

ROCKET_BURST = 10

; Случайная боковая скорость от −32 до +31 в единицах физики снаряда.
; Вход: seed. Выход: speedX и seed обновлены, AF/HL меняются.
rocketTurn:
    call random
    and 63
    sub 32
    ld l,a
    sbc a,a
    ld h,a
    ld (speedX),hl
    ret

salvoEffect:
    call shotInit
    ld a,8
    call beginVolley
    ld hl,0
    jp seedPieces

splitFromTank:
    call setLaunch
    ld hl,0
    ld (speedX),hl
    ld hl,-12
    ld (speedY),hl
    ld a,6
    jp splitPieces

; При раскрытии замедляем обе составляющие, сохраняя направление центра группы.
splitFlight:
    ld hl,(speedY)
    call dampSpeed
    ld (speedY),hl
    ld a,l
    call .magnitude
    push af
    ld hl,(speedX)
    call dampSpeed
    ld (speedX),hl
    ld a,l
    call .magnitude
    ld b,a
    pop af
    cp b
    jp nc,.spread
    ld a,b
.spread:
    ; При малой скорости сближаем направления. На вершине остаётся слабое раскрытие.
    rrca
    rrca
    and 63
    cp 6
    jp c,.minimum
    ld a,6
.minimum:
    or a
    jp nz,splitPieces
    inc a
    jp splitPieces
.magnitude:
    or a
    ret p
    cpl
    inc a
    ret

splitPieces:
    push af
    ld a,WPN_CLUSTER
    call beginVolley
    pop af
    ld e,a
    ld d,0
    xor a
    sub e
    ld l,a
    ld h,255
    push de
    ex de,hl
    ld hl,(speedX)
    add hl,de
    ld (speedX),hl
    pop hl
    jp seedPieces

scatterEffect:
    push af
    push de
    ld a,WPN_SCATTER
    call beginVolley
    pop de
    pop af
    push de
    push af
    ld b,6
    call newFlash
    pop af
    pop hl
    ld b,a
    call surfaceHeight
    cp b
    jp c,.surface
    ld a,b
.surface:
    dec a
    ex de,hl
    call setLaunch
    ld hl,-9
    ld (speedX),hl
    ld hl,-8
    ld (speedY),hl
    ld hl,6
    jp seedPieces

beginVolley:
    ld (groupKind),a
    cp WPN_CLUSTER
    ld a,3
    jp z,.count
    inc a
.count:
    ld (pieceCount),a
    ld a,255
    ld (groupLeft),a
    xor a
    ld (groupRight),a
    ld (groupBottom),a
    ld (effectCount),a
    ld (salvoClock),a
clearVolleyRows:
    ld l,SCREEN_FIRST_PAGE
.clear:
    ld h,HIGH lineDirty
    ld (hl),0
    ld h,HIGH lineBits
    ld (hl),0
    inc l
    ld a,l
    cp SCREEN_END_PAGE
    jp nz,.clear
    ret

seedPieces:
    ld (.stride+1),hl
    ld de,flightSlots
    ld a,(pieceCount)
    ld b,a
    ld c,1
.seed:
    ld a,(groupKind)
    cp ROCKET_BURST
    jp nz,.copy
    call rocketTurn
    call random
    and 15
    sub 36
    ld l,a
    ld h,255
    ld (speedY),hl
.copy:
    push bc
    ld hl,shotX
    call copyFlight
    pop bc
    ld a,(groupKind)
    cp 8
    ld a,c
    jp z,.delay
    xor a
.delay:
    ld (de),a
    inc de
    xor a
    ld (de),a
    inc de
    inc de
    inc de
    inc de
    inc de
    ld a,c
    add a,6
    ld c,a
    ld hl,(speedX)
    push de
.stride: ld de,0
    add hl,de
    pop de
    ld (speedX),hl
    ld a,(groupKind)
    cp WPN_SCATTER
    jp nz,.next
    ld a,b
    cp 2
    ld hl,-12
    jp nz,.rise
    ld hl,-8
.rise:
    ld (speedY),hl
.next:
    dec b
    jp nz,.seed
.frame:
    call frameBegin
    xor a
    ld (piecesFlying),a
    ld a,(deployNoise)
    ld (groupNoise),a
    xor a
    ld (deployNoise),a
    inc a
    ld (frameCost),a
    ld hl,flightSlots
    ld a,(pieceCount)
    ld b,a
.piece:
    push bc
    push hl
    ld de,shotX
    call copyFlight
    ld a,(hl)
    cp 255
    jp z,.skip
    or a
    jp z,.active
    dec (hl)
    jp nz,.flying
.launch:
    ld a,40
    ld (groupNoise),a
.active:
    ld a,(frameCost)
    add a,5
    ld (frameCost),a
    push hl
    ld a,(groupKind)
    cp ROCKET_BURST
    jp nz,.advance
    call random
    and 7
    call z,rocketTurn
.advance:
    call shotAdvance
    pop hl
    or a
    jp z,.flying
    ld (hl),255
    cp 1
    jp nz,.skip
    ld hl,(impactX)
    ex de,hl
    ld a,(circleY)
    ld b,12
    call newFlash
    jp .skip
.flying:
    ld a,1
    ld (piecesFlying),a
.skip:
    pop de
    ld hl,shotX
    call copyFlight
    ld hl,6
    add hl,de
    pop bc
    dec b
    jp nz,.piece
    call updateFlashes
    call renderFlashes
    call drawDeployment
    ld hl,flightSlots
    ld a,(pieceCount)
    ld b,a
.show:
    push bc
    ld de,shotX
    call copyFlight
    ld a,(hl)
    inc hl
    or a
    jp nz,.hidden
    push hl
    call shotDraw
    pop hl
    ld a,(shotVisible)
    ld (hl),a
    inc hl
    ld a,(shotAddr)
    ld (hl),a
    inc hl
    ld a,(shotAddr+1)
    ld (hl),a
    inc hl
    ld a,(underShot)
    ld (hl),a
    inc hl
    ld a,(underShotInk)
    ld (hl),a
    inc hl
    jp .shown
.hidden:
    ld de,5
    add hl,de
.shown:
    pop bc
    dec b
    jp nz,.show
    ld hl,salvoClock
    inc (hl)
    ld a,(hl)
    cp 3
    ld b,42
    jp c,.wait
    ld (hl),0
    dec b
.wait:
    ; При ВИ53 вычитается прошедшее время. На STD вычитаем измеренную
    ; стоимость шести малых шагов каждого снаряда и строк активных вспышек.
    ld a,(gamePitActive)
    or a
    jp z,.software
    dec b
    jp .timed
.software:
    ld a,(frameCost)
    ld c,a
    ld a,b
    sub c
    jp c,.noiseOnly
    jp z,.noiseOnly
    ld b,a
.timed:
    ld a,(groupNoise)
    call intervalNoiseWait
    jp .eraseSetup
.noiseOnly:
    ld a,(groupNoise)
    or a
    ld c,a
    call nz,noiseBurst
.eraseSetup:
    ld a,(pieceCount)
    ld b,a
    ld de,-PIECE_SIZE
    ld hl,flightSlots+3*PIECE_SIZE+SHOT_STATE_BYTES+1
    cp 4
    jp z,.erase
    add hl,de
.erase:
    ld a,(hl)
    or a
    jp z,.back
    ld (hl),0
    push hl
    inc hl
    ld e,(hl)
    inc hl
    ld d,(hl)
    inc hl
    ld c,(hl)
    inc hl
    ld a,(hl)
    SET_INK
    ld a,c
    ld (de),a
    pop hl
.back:
    ld de,-PIECE_SIZE
    add hl,de
    dec b
    jp nz,.erase
    xor a
    ld (shotVisible),a
    call eraseDeployment
    call fuseStep
    call z,volleyBlast
    ld a,(deployBurst)
    or a
    jp nz,.frame
    ld a,(piecesFlying)
    or a
    jp nz,.frame
    ld a,(flashBusy)
    or a
    jp nz,.frame
    ld a,(groupRight)
    or a
    ret z
    ld a,(groupLeft)
    ld (firstPage),a
    ld a,(groupRight)
    ld (lastPage),a
    ld a,(groupBottom)
    ld (lastRow),a
    jp terrainClose

; Между кадрами залпа сохраняем полёты и вспышки за таблицами границ
; максимальной детонации R=76. После неё продолжаем тот же залп и общий кратер.
; Вход — маска primed. Выход — владелец выстрела восстановлен. Меняются все пары.
volleyBlast:
    ld hl,flightSlots
    ld de,rimLeft+160
    call .save
    ld hl,(attacker)
    push hl
    call .one
    call swapTanks
    call .one
    call swapTanks
    pop hl
    ld (attacker),hl
    ld hl,rimLeft+160
    ld de,flightSlots
    call .save
    xor a
    ld (primed),a
    jp clearVolleyRows
.one:
    ld a,(playerNumber)
    ld hl,primed
    and (hl)
    ret z
    jp cookOff.detonate
.save:
    ld b,2
.copy:
    push hl
    push de
    ld c,4*PIECE_SIZE
    call copyFlight.byte
    pop de
    pop hl
    inc h
    inc d
    dec b
    jp nz,.copy
    ret

; Z только на втором кадре после прямого удара. Меняются AF и HL.
fuseStep:
    ld hl,fuseTicks
    ld a,(hl)
    or a
    jp nz,.tick
    inc a
    ret
.tick:
    dec (hl)
    ret
fuseTicks: DB 0

; DE=X, A=Y, B=конечный радиус. Координаты фиксируются до вызовов графики.
newFlash:
    ld (circleY),a
    ex de,hl
    ld (impactX),hl
    ld a,b
    ld (ringRadius),a
    ld hl,effectCount
    ld a,(hl)
    inc (hl)
    ld c,a
    add a,a
    add a,a
    add a,a
    sub c
    ld l,a
    ld h,HIGH effectsList
    ld a,(impactX)
    ld (hl),a
    inc l
    ld a,(impactX+1)
    ld (hl),a
    inc l
    ld a,(circleY)
    ld (hl),a
    inc l
    xor a
    ld (hl),a
    inc l
    ld (hl),a
    inc l
    ld (hl),b
    inc l
    ld (hl),a
    ; Параллельно 7-байтовым дескрипторам храним маски уже задетых танков.
    ld a,l
    add a,5*FX_SIZE-6
    ld l,a
    push hl
    call groupOpen
    xor a
    ld (hitBits),a
    call contactHits
    pop hl
    ld a,(hitBits)
    ld (hl),a
    ret

updateFlashes:
    xor a
    ld (flashBusy),a
    ld (dirtyBottom),a
    dec a
    ld (dirtyTop),a
    ld a,(effectCount)
    or a
    ret z
    ld b,a
    ld hl,effectsList+3
.next:
    push bc
    push hl
    inc l
    ld a,(hl)
    dec l
    ld (hl),a
    inc l
    inc l
    ld c,(hl)
    inc l
    ld a,(hl)
    cp 2
    jp z,.done
    ld a,(hl)
    dec l
    dec l
    or a
    ld a,(hl)
    jp nz,.shrink
    add a,3
    cp c
    jp c,.save
    inc l
    inc l
    ld (hl),1
    dec l
    dec l
    ld a,c
    jp .save
.shrink:
    sub 3
    jp nz,.save
    inc l
    inc l
    ld (hl),2
    dec l
    dec l
.save:
    ld (hl),a
    dec l
    cp (hl)
    inc l
    call nc,volleyHits
    ld a,(frameCost)
    add a,10
    ld (frameCost),a
    ld a,1
    ld (flashBusy),a
    ld a,(hl)
    cp 3
    ld a,70
    jp z,.sound
    ld a,(groupNoise)
    or a
    jp nz,.bounds
    ld a,22
.sound:
    ld (groupNoise),a
.bounds:
    dec l
    dec l
    ld a,(hl)
    sub c
    jp nc,.clip
    xor a
.clip:
    cp HUD_END
    jp nc,.min
    ld a,HUD_END
.min:
    ld de,dirtyTop
    ld b,a
    ld a,(de)
    cp b
    jp c,.bottom
    ld a,b
    ld (de),a
.bottom:
    ld a,(hl)
    add a,c
    jp nc,.max
    ld a,255
.max:
    ld b,a
    ld a,(dirtyBottom)
    cp b
    jp nc,.done
    ld a,b
    ld (dirtyBottom),a
.done:
    pop hl
    ld de,FX_SIZE
    add hl,de
    pop bc
    dec b
    jp nz,.next
    ret

;---------------------------------------------------------------------------
; Проверить только растущую сферу. Вход: HL=адрес текущего радиуса, C=предел.
; Выход: обновлены маска контактов сферы и танки, HL/BC сохранены, AF/DE меняются.
;---------------------------------------------------------------------------
volleyHits:
    push hl
    push bc
    ld a,c
    ld (ringRadius),a
    ld b,(hl)
    dec l
    dec l
    ld a,(hl)
    ld (circleY),a
    dec l
    ld d,(hl)
    dec l
    ld e,(hl)
    ld a,l
    add a,5*FX_SIZE
    ld l,a
    ld a,(hl)
    ld (hitBits),a
    push hl
    ex de,hl
    ld (impactX),hl
    ld a,b
    call contactHits
    pop hl
    ld a,(hitBits)
    ld (hl),a
    pop bc
    pop hl
    ret

; Сначала объединяем горизонтальные сечения всех сфер в маске строки.
; Прошлый радиус отмечает байты для восстановления, новый задаёт цвет и выемку.
renderFlashes:
    SKIP16 .phaseReady
    call nextFlashPhase
.phaseReady:
    ld a,(dirtyTop)
    ld hl,dirtyBottom
    cp (hl)
    ret nc
.row:
    ld (rasterY),a
    ld a,SCREEN_END_PAGE
    ld (rowLeft),a
    ld a,SCREEN_FIRST_PAGE
    ld (rowRight),a
    ld hl,effectsList
    ld a,(effectCount)
    ld b,a
.disk:
    push bc
    push hl
    ld e,(hl)
    inc l
    ld d,(hl)
    inc l
    ld a,(rasterY)
    sub (hl)
    jp nc,.dy
    cpl
    inc a
.dy:
    ld c,a
    inc l
    push hl
    push de
    push bc
    ld a,(hl)
    ld b,0
    call span
    pop bc
    pop de
    pop hl
    inc l
    ld a,(hl)
    ld b,1
    call span
    pop hl
    ld de,FX_SIZE
    add hl,de
    pop bc
    dec b
    jp nz,.disk
    ld a,(rowLeft)
    ld h,a
    ld a,(rowRight)
    cp h
    jp c,.next
    ld l,h
.byte:
    ld h,HIGH lineDirty
    ld a,(hl)
    or a
    jp z,.more
    ld (hl),0
    ld h,HIGH lineBits
    ld a,(hl)
    ld (hl),0
    ld h,l
    ld l,a
    ld a,(rasterY)
    ld c,l
    ld l,a
    ld a,c
    or a
    jp z,.restore
    cpl
    ld c,a
    ld a,l
    cp MASK_TOP
    jp c,.sky
    ld a,h
    add a,MASK_OFFSET
    ld h,a
    ld a,(hl)
    and c
    ld (hl),a
    ld a,h
    sub MASK_OFFSET
    ld h,a
.sky:
    ld a,c
    call sceneFlashByte
    jp .painted
.restore:
    call paintByte
.painted:
    ld l,h
.more:
    ld a,(rowRight)
    cp l
    jp z,.next
    inc l
    jp .byte
.next:
    ld a,(rasterY)
    ld hl,dirtyBottom
    cp (hl)
    ret z
    inc a
    jp .row

; A=радиус 3,6,9,12, C=расстояние от центра по Y, DE=X, B=признак заливки.
span:
    or a
    ret z
    cp c
    ret c
    ld l,a
    add a,a
    add a,a
    add a,l                    ; Пять байтов адресного шага на единицу радиуса.
    add a,c
    ld l,a
    ld h,0
    push de
    ld de,smallWidths
    add hl,de
    ld c,(hl)
    pop hl
    ld d,0
    ld e,c
    push hl
    push de
    ld a,l
    sub e
    ld l,a
    ld a,h
    sbc a,d
    ld h,a
    jp nc,.left
    ld hl,0
.left:
    xor a
    call pixelAddress
    dec a
    add a,a
    inc a
    ld c,a                     ; Маска от левого края до конца байта.
    ld a,h
    ld hl,rowLeft
    cp (hl)
    jp nc,.leftKnown
    ld (hl),a
.leftKnown:
    ld (.first+1),a
    pop de
    pop hl
    add hl,de
    ld a,h
    cp 1
    jp c,.right
    ld a,l
    cp LOW SCREEN_WIDTH
    jp c,.right
    ld hl,SCREEN_WIDTH-1
.right:
    xor a
    call pixelAddress
    dec a
    cpl
    ld d,a
    ld a,h
    ld hl,rowRight
    cp (hl)
    jp c,.rightKnown
    ld (hl),a
.rightKnown:
    ld e,a
.first: ld l,0
    ld a,c
.loop:
    ld h,HIGH lineDirty
    ld (hl),1
    ld c,a
    ld a,e
    cp l
    ld a,c
    jp nz,.merge
    and d
.merge:
    ld h,HIGH lineBits
    ld c,a
    ld a,b
    or a
    jp z,.advance
    ld a,c
    or (hl)
    ld (hl),a
.advance:
    ld a,e
    cp l
    ret z
    inc l
    ld a,255
    jp .loop

groupKind: DB 0
effectCount: DB 0
groupNoise: DB 0
frameCost: DB 0
salvoClock: DB 0
flashBusy: DB 0
dirtyTop: DB 0
dirtyBottom: DB 0
rasterY: DB 0
rowLeft: DB 0
rowRight: DB 0
