; Таблицы содержат по одному входу на каждую цифровую клавишу.
weaponShots: DW nukeShot,basicShot,heavyShot,scatterShot,fireShot,clusterShot,rollerShot,laserShot,salvoShot,chuteShot
warheads:    DW nukeBlast,normalBlast,heavyBlast,scatterBlast,fireTrail,clusterBurst,rollerBlast,spentLaser,rocketBurstScript,heavyBlast
heavyShot:   DW ballisticEffect,heavyBlast
clusterShot: DW splitEffect
rollerShot:  DW ballisticEffect,rollContact
rollContact: DW rollerEffect
fireShot:    DW ballisticEffect,fireTrail
laserShot:   DW beamEffect
nukeShot:    DW ballisticEffect,nukeBlast
scatterShot: DW ballisticEffect,scatterBlast
scatterBlast: DW scatterEffect
salvoShot:   DW salvoEffect
chuteShot:   DW parachuteEffect
heavyBlast:  DW tintedRing
             DB 14,38,0
nukeBlast:   DW tintedRing
             DB 15,76,0
beamBlast:   DW tintedRing
beamColor:   DB 10,12,20
rollerBlast: DW ringEffect
             DB 19,0
rocketBurstScript: DW rocketBurst
clusterBurst: DW splitFromTank
spentLaser:  DW animateTankBursts
fireTrail:   DW flowEffect
flashKind:   DB 12             ; Штатный цвет определяет режим ядерной анимации.
flashColor:  DB 12             ; Цвет вспышки после проверки контраста.
surfaceInk:  DB 255            ; Цвет грунта на всей карте.
spentMask:   DB 0
splitArmed:  DB 0

; Вход A=индекс 0..127, HL=таблица слов. Выход HL=адрес, AF/BC меняются.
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

; Каждый погибший танк обрабатывается один раз, включая потери от детонации.
; Вход — маски погибших и обработанных. Выход — порядок танков сохранён.
cookOff:
    xor a
    ld (primed),a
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
    ; Прямой удар уже снял корпус до первого кольца.
    ld a,(fuseTicks)
    or a
    call z,eraseTank
    xor a
    ld (fuseTicks),a
    ld a,(playerNumber)
.detonate:
    ld hl,spentMask
    or (hl)
    ld (hl),a
    call currentStock
    jp z,animateTankBursts
    call attackOwner
    call spendRound            ; Вторичный подрыв расходует один оставшийся заряд.
    call tankCenterX
    ex de,hl
    ld a,(weaponIndex)
    ld hl,warheads
    call weaponPointer
    ld a,(tankY)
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
    SKIP8 .compare
    or 080h                    ; Светлый и тёмный оттенки одного цвета близки.
.compare:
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
    SKIP8 .flashReady
    ld (blastByte.tint+1),a
.flashReady:
    ret
flashPens: DB SPARK_GREEN,0,SPARK_RED,0,SPARK_YELLOW,SPARK_WHITE

; Вход DE=X, A=Y первого контакта после обычного полёта.
; На склоне выбираем спуск, на горизонтали сохраняем знак скорости.
rollerEffect:
    ex de,hl
    ld (pixelX),hl
    ld l,a
    ld h,0
    ld (pixelY),hl
    call .touch
    jp nz,.blast
    ld hl,(speedX)
    ld a,h
    or l
    ld a,h
    jp nz,.signed
    ld a,(playerNumber)         ; Строго вертикальный выстрел на ровном месте.
    rrca                        ; Игрок 1 вправо, игрок 2 влево.
    cpl
.signed:
    or a
    ld hl,1
    jp p,.incoming
    ld hl,-1
.incoming:
    call .direction
    ld hl,(pixelX)
    call surfaceHeight
    ret c                       ; Достигли низа экрана в сквозной воронке.
    dec a
    ld c,a                      ; C — нижняя свободная строка над грунтом.
    ld a,(pixelY)
    dec a
    cp c
    jp c,.land
    jp z,.land
    ; При боковом попадании остаёмся у стенки на высоте удара.
    ld a,c
    call .backStep
    cp c
    jp c,.original
    jp z,.original
    ld (pixelX),hl
    ld c,a
    jp .land
.original:
    ld hl,(pixelX)
.land:
    dec hl
    call .neighbor
    ld b,a
    inc hl
    inc hl
    call .neighbor
    cp b
    jp z,.position
    ld hl,-1
    jp c,.slope
    ld hl,1
.slope:
    call .direction
.position:
    ld a,c
    ld (.rest+1),a
    ld a,(pixelY)
    dec a
    cp c
    jp c,.place
    ld a,c
.place:
    ld (pixelY),a
    call groundImpact
.frame:
    call .touch
    jp nz,.blast
    call frameBegin
    call shotDraw
    call windMove
.visible:
    ld b,13                     ; Период шага в миллисекундах.
    xor a
    call intervalNoiseWait
    call windHide
    call shotErase
    ld a,(pixelY)
.rest: cp 0
    jp c,.drop
    cp 255
    ret z                       ; Снаряд провалился ниже последней строки.
.next:
    ld a,(pixelY)
    ld b,a
    ld hl,(pixelX)
.step: ld de,1
    add hl,de
    call .height
    or a
    ret z                       ; Уход через край поля завершает ход.
    cp b
    jp c,.rise
    ld (.rest+1),a
    ld (pixelX),hl
    jp .frame
.drop:
    ld hl,pixelY
    inc (hl)
    jp .frame
.rise:
    ; Упёрлись в подъём. Если площадка имеет спуск сзади, разворачиваемся.
    ; У дна впадины за площадкой тоже подъём, взрыв остаётся в последней точке.
    ld hl,(pixelX)
.scan:
    ld a,b                      ; На ровном участке достаточно двух строк маски.
    call .backStep
    or a
    jp z,.turn                  ; Открытый край площадки позволяет укатиться.
    cp b
    jp z,.scan
    jp c,.blast
.turn:
    ld hl,(.back+1)
    call .direction
    jp .next
.blast:
    ld hl,(pixelX)
    ex de,hl
    ld a,(pixelY)
    ld hl,rollerBlast
    jp runEffect

; A=высота соседа, за границей поля возвращается высота места посадки C.
.neighbor:
    ld a,c
    call .height
    or a
    ret nz
    ld a,c
    ret
.direction:
    ld (.step+1),hl
    call negHL
    ld (.back+1),hl
    ret
.backStep:
.back: ld de,0
    add hl,de
.height:
    call surfaceHeight.fromRow
    ccf
    sbc a,0                     ; Опора Y → Y-1, сквозной столбец → 255, край → 0.
    ret
.touch:
    ; Касание щита на грунте завершает качение без повторного полёта.
    ld a,1
    ld (rolling),a
    ld hl,(pixelX)
    ld a,(pixelY)
    call pixelAddress
    ld b,l
    ld c,a
    ld d,h
    call testGround.tanks
    ld a,0                     ; Сохраняем Z от проверки контакта.
    ld (rolling),a
    ret
rolling: DB 0

; Снижение компоненты скорости осколка CLUSTER с округлением до ближайшего.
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
    ret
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

    INCLUDE "napalm.inc"

;---------------------------------------------------------------------------
; Обработать попадание до разрушения грунта. Вход: круг и обе записи танков.
; Выход: погибшие исключены из перерисовки, порядок игроков
; сохранён, directHit сброшен. Все регистры и флаги меняются.
;---------------------------------------------------------------------------
flowHits:
    xor a
    ld (hitBits),a
    ld a,(ringRadius)
; A — видимый радиус. В hitBits отмечаем даже поглощённый щитом контакт.
; Полный радиус нужен для величины урона, прямое касание ствола действует сразу.
contactHits:
    ld (contactRadius),a
    call .one
    call swapTanks
    call .one
    xor a
    ld (directHit),a
    jp swapTanks
.one:
    ld a,(playerNumber)
    ld hl,hitBits
    and (hl)
    ret nz
    ld a,(directHit)
    ld hl,playerNumber
    cp (hl)
    ld a,(contactRadius)
    jp nz,.test
    ld a,(ringRadius)
.test:
    jp blastAt
hitBits:       DB 0
contactRadius: DB 0

; HL=X, выход A=Y поверхности. CF=1 при пустой полосе (255) или за краем (0).
; BC/HL сохранены.
surfaceHeight:
    ld a,MASK_TOP
.fromRow:                       ; A=первая строка поиска, BC/HL сохранены.
    ld e,a
    ld a,h
    cp HIGH SCREEN_WIDTH
    jp c,.scan
    jp nz,.out
    ld a,l
    cp LOW SCREEN_WIDTH
    jp nc,.out
.scan:
    push hl
    ld a,e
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
    scf
.found:
    ld a,l
    pop hl
    ret
.out:
    xor a
    scf
    ret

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
    call gameKey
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
    call deploymentBurst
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
    SKIP8 .piece8
    and 15
    or SHOT_INK
    jp .piece8End
.piece8:
    ld a,SHOT_INK
.piece8End:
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
