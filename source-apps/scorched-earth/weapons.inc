; Таблицы содержат по одному входу на каждую цифровую клавишу.
weaponShots: DW nukeShot,basicShot,heavyShot,clusterShot,bounceShot,fireShot,laserShot,scatterShot,salvoShot,chuteShot
warheads:    DW nukeBlast,normalBlast,heavyBlast,clusterBurst,bounceBlast,fireTrail,spentLaser,scatterBlast,rocketBurstScript,heavyBlast
weaponNames: DW name0,name1,name2,name3,name4,name5,name6,name7,name8,name9
name0: DB "0 NUKE     ",0
name1: DB "1 SHELL    ",0
name2: DB "2 HEAVY    ",0
name3: DB "3 CLUSTER  ",0
name4: DB "4 BOUNCER  ",0
name5: DB "5 NAPALM   ",0
name6: DB "6 LASER    ",0
name7: DB "7 SCATTER  ",0
name8: DB "8 MLRS     ",0
name9: DB "9 PARACHUTE",0

heavyShot:   DW ballisticEffect,heavyBlast
clusterShot: DW splitEffect
bounceShot:  DW ricochetEffect
             DB 1
fireShot:    DW ballisticEffect,fireTrail
laserShot:   DW beamEffect
nukeShot:    DW ballisticEffect,nukeBlast
scatterShot: DW ballisticEffect,scatterBlast
scatterBlast: DW scatterEffect
salvoShot:   DW salvoEffect
chuteShot:   DW parachuteEffect
heavyBlast:  DW tintedRing
             DB 14,38,12
nukeBlast:   DW tintedRing
             DB 15,84,0
beamBlast:   DW tintedRing
beamColor:   DB 10,12,20
bounceBlast: DW ringEffect
             DB 19,20
rocketBurstScript: DW rocketBurst
clusterBurst: DW splitFromTank
spentLaser:  DW spentLaserEnd
spentLaserEnd: ret
fireTrail:   DW flowEffect
flashKind:   DB 12             ; Штатный цвет определяет режим ядерной анимации.
flashColor:  DB 12             ; Цвет вспышки после проверки контраста.
surfaceInk:  DB 255            ; Цвет единиц верхнего материала карты.
spentMask:   DB 0
splitArmed:  DB 0

; Вход A=клавиша 0..9, HL=таблица слов. Выход HL=адрес, AF/BC меняются.
weaponPointer:
    add a,a
    ld c,a
    ld b,0
    add hl,bc
    ld a,(hl)
    inc hl
    ld h,(hl)
    ld l,a
    ret

; Сначала заканчивается исходный выстрел. Каждый погибший танк выпускает
; свой заряд один раз, включая потери от вторичного взрыва. Сохраняет очередь.
cookOff:
    call .one
    call swapTanks
    call .one
    call swapTanks
    ld a,(spentMask)
    ld hl,deadMask
    cp (hl)
    ret z
    jp cookOff
.one:
    ld a,(spentMask)
    cpl
    ld hl,deadMask
    and (hl)
    ld hl,playerNumber
    and (hl)
    ret z
    ld hl,spentMask
    or (hl)
    ld (hl),a
    ld a,(wreckPage)
    sub SCREEN_FIRST_PAGE
    ld l,a
    ld h,0
    add hl,hl
    add hl,hl
    add hl,hl
    ld de,3
    add hl,de
    ex de,hl
    ld a,(weaponIndex)
    ld hl,warheads
    call weaponPointer
    ld a,(wreckY)
    add a,2
    jp runEffect

; Вход DE=X, A=Y, HL указывает на цвет, радиус и темп. По выходе обычный цвет восстановлен.
tintedRing:
    push af
    ld a,(hl)
    inc hl
    call setFlash
    pop af
    call ringEffect
    ld a,12
; Вход: A — штатный цвет 10, 12, 14 или 15. Выход: выбран цвет вспышки,
; сохранён вид заряда. BC/DE/HL сохранены, AF меняется.
setFlash:
    ld (flashKind),a
    push hl
    push de
    sub 10
    ld e,a
    ld d,0
    ld hl,flashPens
    add hl,de
    ld a,(surfaceInk)
    cp (hl)
    ld a,(flashKind)
    jp nz,.chosen
    cp 14
    jp c,.greenRed
    xor 1                      ; Жёлтый и белый.
    jp .chosen
.greenRed:
    xor 6                      ; Зелёный и красный.
.chosen:
    pop de
    pop hl
    ld (flashColor),a
    IF HAS_COLOR_BG
    ld (blastByte.tint+1),a
    ENDIF
    ret
flashPens: DB SPARK_GREEN,0,SPARK_RED,0,SPARK_YELLOW,SPARK_WHITE

; Вход DE=X, A=Y, (HL)=число отскоков. Полёт продолжается с остаточной
; скоростью после касания земли. Прямой контакт с танком сразу подрывает заряд.
ricochetEffect:
    ld b,(hl)
    push bc
    call flyShot
.next:
    pop bc
    ret c
    dec b
    jp m,.end
    push af
    push de
    push bc
    ld hl,(impactX)
    call pixelAddress
    ld d,h
    ld b,l
    ld c,a
    ld hl,tankPage
    call testGround.tank
    jp nz,.direct
    ld hl,otherTank
    call testGround.tank
    jp nz,.direct
    pop bc
    pop de
    pop af
    push bc
    ; Возвращаем снаряд на свободную сторону границы. На встречном склоне
    ; горизонтальная скорость направлена обратно, на ровной земле сохраняется.
    ex de,hl
    ld de,1
    ld a,(speedX+1)
    or a
    jp p,.side
    ld de,-1
.side:
    push de
    add hl,de
    call surfaceHeight
    ld b,a
    pop de
    ld hl,(impactX)
    ld a,l
    sub e
    ld l,a
    ld a,h
    sbc a,d
    ld h,a
    push hl
    call surfaceHeight
    cp b
    jp c,.launch
    jp z,.launch
    ld hl,(speedX)
    xor a
    sub l
    ld l,a
    ld a,0
    sbc a,h
    ld h,a
    ld (speedX),hl
.launch:
    pop hl
    ld a,h
    cp 2
    jp nc,.atImpact
    or a
    jp z,.position
    ld a,l
    cp LOW SCREEN_WIDTH
    jp c,.position
.atImpact:
    ld hl,(impactX)
.position:
    ld (launchX),hl
    ld (pixelX),hl
    push hl
    call surfaceHeight
    ld b,a
    ld a,(circleY)
    cp b
    jp c,.above
    ld a,b
.above:
    sub 2
    ld (launchY),a
    ld l,a
    ld h,0
    ld (pixelY),hl
    call toFixed
    ld (shotY),hl
    pop hl
    call toFixed
    ld (shotX),hl
    ld hl,(speedX)
    call dampSpeed
    ld (speedX),hl
    ld hl,(speedY)
    ld a,h
    or a
    call m,negHL
.bounce:
    call dampSpeed
    call negHL
    ld (speedY),hl
.rebound:
    call flightFrame
    jp .next
.direct:
    pop bc
    pop de
    pop af
.end:
    ld hl,bounceBlast
    jp runEffect

 ; Обе компоненты скорости умножаются на 45/64, энергия сохраняется на 49%.
dampSpeed:
    ld a,h
    or a
    push af
    call m,negHL
    ld d,h
    ld e,l
    add hl,hl
    add hl,hl
    add hl,de
    add hl,hl
    add hl,de
    add hl,hl
    add hl,hl
    add hl,de
    ld de,32
    add hl,de
    call integerPart
    pop af
    ret p
    jp negHL

    INCLUDE "volley.inc"

groupOpen:
    call openCrater
    ld a,(firstPage)
    ld hl,groupLeft
    cp (hl)
    jp nc,.right
    ld (hl),a
.right:
    ld a,(lastPage)
    ld hl,groupRight
    cp (hl)
    jp c,.bottom
    ld (hl),a
.bottom:
    ld a,(lastRow)
    ld hl,groupBottom
    cp (hl)
    jp c,.hits
    ld (hl),a
.hits:
    jp flowHits
groupLeft: DB 0
groupRight: DB 0
groupBottom: DB 0
pieceCount: DB 0
copyFlight:
    ld c,SHOT_STATE_BYTES
.byte:
    ld a,(hl)
    ld (de),a
    inc hl
    inc de
    dec c
    jp nz,.byte
    ret
piecesFlying: DB 0

; Напалм движется по поверхности с шагом в пиксель. Пламя снимает
; верхние три точки грунта, за фронтом остаётся горящий след до конца пробега.
; Вход DE=X, A=Y контакта; выход — выжженная дорожка, AF/BC/DE/HL меняются.
flowEffect:
    ld (circleY),a
    ex de,hl
    ld (impactX),hl
    ld (flowX),hl
    ld a,48
    ld (ringRadius),a
    call openCrater
    ld a,8
    ld (ringRadius),a
    call flowHits
    ld hl,(flowX)
    ld de,4
    add hl,de
    call surfaceHeight
    ld b,a
    ld hl,(flowX)
    ld de,-4
    add hl,de
    call surfaceHeight
    cp b
    ld de,-1
    jp c,.right
    jp nz,.stride
    ld a,(spentMask)
    ld hl,playerNumber
    and (hl)
    jp nz,.spill
    ld a,(angleIndex)
    cp 18
    jp c,.stride
    jp .right
.spill:
    ld a,(flowX)
    and 1
    jp z,.stride
.right:
    ld de,1
.stride:
    ex de,hl
    ld (flowStep),hl
    ld b,48
    ld hl,(flowX)
    call surfaceHeight
.pool:
    push bc
    ld (circleY),a
    ld (impactX),hl
    call frameBegin
    ld a,4
    ld (ringRadius),a
    call flowHits
    ld hl,(impactX)
    ld a,(circleY)
    call pixelAddress
    ld b,a
    cpl
    ld c,a
    ld a,h
    add a,MASK_OFFSET
    ld h,a
    ld d,3
.burn:
    ld a,(hl)
    and c
    ld (hl),a
    call paintMaskByte
    inc l
    jp z,.flame
    dec d
    jp nz,.burn
.flame:
    ld a,h
    sub MASK_OFFSET
    ld h,a
    ld a,(circleY)
    ld l,a
    ld a,(impactX)
    and 3
    add a,3
    ld d,a
.tip:
    call flowPoint
    dec l
    ld a,l
    cp HUD_END
    jp c,.lit
    dec d
    jp nz,.tip
.lit:
    ld c,32
    call noiseBurst
    call frameWait
    pop bc
    dec b
    jp z,.out
    ld hl,(flowStep)
    ex de,hl
    ld hl,(impactX)
    add hl,de
    call surfaceHeight
    or a
    jp z,.out
    ld c,a
    ld a,(circleY)
    cp c
    ld a,c
    jp c,.pool
    jp z,.pool
.out:
    ; Перерисовываем только полосы следа, включая языки пламени над склоном.
    ld hl,(flowX)
    call pixelAddress
    ld d,h
    push de
    ld hl,(impactX)
    call pixelAddress
    pop de
    ld a,h
    cp d
    jp c,.clean
    ld h,d
    ld d,a
.clean:
    ld b,HUD_END
    ld c,255
    call paintRect
    call animateTankBursts
    jp placeBoth

; MXOS. Добавить пиксель пламени к текущему изображению склона.
; Вход: HL — адрес VRAM, B — маска точки. Выход: байт и атрибут обновлены.
; AF и E меняются, BC, D и HL сохранены.
flowPoint:
    ; На склоне семь соседних пикселей делят с огнём один атрибут.
    ; Пока в байте остаётся грунт, рисуем точку его палитрой.
    ld a,h
    add a,MASK_OFFSET
    ld h,a
    ld e,(hl)
    ld a,h
    sub MASK_OFFSET
    ld h,a
    ld a,e
    or a
    jp z,.red
    call sceneInk
    jp .point
.red:
    IF HAS_COLOR_BG
    ld a,(skyInk)
    or SPARK_RED
    ELSE
    ld a,SPARK_RED
    ENDIF
    SET_INK
.point:
    ld a,(hl)
    or b
    ld (hl),a
    ret

flowHits:
    call blastHits
    call swapTanks
    call blastHits
    jp swapTanks

; HL=X, выход A=Y поверхности или 0 за краем. BC/HL сохранены.
surfaceHeight:
    ld a,h
    cp HIGH SCREEN_WIDTH
    jp c,.scan
    jp nz,.out
    ld a,l
    cp LOW SCREEN_WIDTH
    jp nc,.out
.scan:
    push hl
    ld a,HUD_END
    call pixelAddress
    ld e,a
    ld a,h
    add a,MASK_OFFSET
    ld h,a
.row:
    ld a,(hl)
    and e
    jp nz,.found
    inc l
    jp nz,.row
    dec l
.found:
    ld a,l
    pop hl
    ret
.out:
    xor a
    ret
flowStep: DW 0
flowX:    DW 0

; Луч: трассировать по направлению ствола до первой преграды, показать
; отрезок, восстановить его прямоугольник, затем применить заряд в точке контакта.
    INCLUDE "laser.inc"

; Пробел после отпускания пусковой клавиши останавливает бомбу над текущим X.
parachuteEffect:
    ld hl,chuteHint
    jp manualShot
splitEffect:
    push af
    ld a,1
    ld (splitArmed),a
    pop af
    ld hl,splitHint
manualShot:
    push af
    push de
    ld a,1
    ld (chuteState),a
    ex de,hl
    call hintText
    pop de
    pop af
    call flyShot
    push af
    push de
    xor a
    ld (chuteState),a
    call clearHint
    pop de
    ld hl,splitArmed
    ld b,(hl)
    ld (hl),0
    pop af
    ret c
    dec b
    jp z,normalImpact
    jp p,splitFlight
    ld hl,heavyBlast
    jp runEffect
advanceWeapon:
    ld a,(chuteState)
    or a
    jp z,shotAdvance
    cp 3
    jp z,.drop
    call keyScan
    ld (lastKey),a
    cp ' '
    ld a,2
    jp nz,.state
    ld a,(chuteState)
    cp 2
    jp nz,shotAdvance
    ld a,(splitArmed)
    or a
    jp z,.deploy
    ld a,3
    ld (splitArmed),a
    xor a
    ret
.deploy:
    call clearHint
    call deploymentBurst
    ld hl,0
    ld (speedX),hl
    ld hl,64
    ld (speedY),hl
    ld a,3
    ld (chuteState),a
.drop:
    jp stepShot
.state:
    ld (chuteState),a
    jp shotAdvance
normalImpact:
    ld hl,normalBlast
    jp runEffect
splitHint: DB "PRESS SPACE TO SPLIT  ",0
chuteHint: DB "PRESS SPACE TO DEPLOY ",0
chuteState: DB 0

; Небольшой купол с боковыми стропами. Каждый пиксель сохраняется вместе
; с цветом, обратный обход правильно восстанавливает даже общий экранный байт.
canopyDraw:
    ld a,(chuteState)
    cp 3
    ret nz
    ld hl,canopySave
    ld (canopyEnd),hl
    ld hl,(pixelY)
    ld a,h
    or a
    ret nz
    ld a,l
    cp HUD_END+8
    ret c
    ld bc,canopyShape
.next:
    ld a,(bc)
    inc bc
    cp 127
    ret z
    ld e,a
    add a,a
    sbc a,a
    ld d,a
    ld hl,(pixelX)
    add hl,de
    ld a,(bc)
    inc bc
    ld d,a
    ld a,h
    cp HIGH SCREEN_WIDTH
    jp c,.pixel
    jp nz,.next
    ld a,l
    cp LOW SCREEN_WIDTH
    jp nc,.next
.pixel:
    ld a,(pixelY)
    sub d
    call pixelAddress
    push bc
    ld b,a
    call shotUnderInk
    ld c,a
    ex de,hl
    ld hl,(canopyEnd)
    ld (hl),e
    inc hl
    ld (hl),d
    inc hl
    ld a,(de)
    ld (hl),a
    inc hl
    ld (hl),c
    inc hl
    ld (canopyEnd),hl
    ld a,c
    IF HAS_COLOR_BG
    and 15
    or SHOT_INK
    ELSE
    ld a,SHOT_INK
    ENDIF
    SET_INK
    ld a,(de)
    xor b
    ld (de),a
    pop bc
    jp .next
canopyErase:
    ld a,(chuteState)
    cp 3
    ret nz
    ld hl,(canopyEnd)
.next:
    ld a,l
    cp LOW canopySave
    ret z
    dec hl
    ld a,(hl)
    SET_INK
    dec hl
    ld b,(hl)
    dec hl
    ld d,(hl)
    dec hl
    ld e,(hl)
    ld a,b
    ld (de),a
    jp .next
canopyShape: DB -3,6,-2,7,-1,8,0,8,1,8,2,7,3,6,-2,5,2,5,-1,4,1,4
             DB 0,3,-1,2,0,2,1,2,-1,1,0,1,1,1,127
canopyEnd: DW 0
canopySave: DS 18*4
