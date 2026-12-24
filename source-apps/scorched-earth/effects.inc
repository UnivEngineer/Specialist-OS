; Дескриптор эффекта: DW обработчик, затем его параметры. Разные типы
; свободно определяют хвост записи. Дескриптор может находиться в ОЗУ.
basicShot:   DW ballisticEffect,normalBlast
normalBlast: DW ringEffect
             DB NORMAL_RADIUS,0
SMALL_BLAST_MAX = 12

; Начать ход из среза активного ствола. Только этот уровень передаёт ход.
fire:
    call windHide
    call beginAttack
    call spendRound
    ld hl,(muzzleX)
    ex de,hl
    ld a,(muzzleY)
    push af
    ld a,(weaponIndex)
    ld hl,weaponShots
    call weaponPointer
    pop af
    call runEffect
    call cookOff
    call finishRewards
    ld a,(deadMask)
    or a
    jp nz,roundResult
    call swapTanks
    jp showTurn

; Вход: HL=дескриптор, DE=X, A=Y. Обработчик получает те же координаты и
; HL=первый байт своих параметров. RET завершает эффект. Все регистры свободны.
runEffect:
    ld c,(hl)
    inc hl
    ld b,(hl)
    inc hl
    push bc
    ret

; Параметры: DW эффект при попадании. При промахе завершается сразу.
ballisticEffect:
    push hl
    call flyShot
    pop hl
    ret c
    ld c,(hl)
    inc hl
    ld h,(hl)
    ld l,c
    jp runEffect

; Последовательные кольца и осыпание кратера. DE=X, A=Y в игровом поле.
; HL указывает на DB радиус, период_мс. Допустимы 0..MAX_RADIUS и 0..255 мс.
; Период действует только до радиуса 12 включительно. У крупных взрывов
; и при осыпании ограничение скорости задаёт время обработки растра.
ringEffect:
    ld (circleY),a
    ld a,(hl)
    cp MAX_RADIUS+1
    jp c,.radius
    ld a,MAX_RADIUS
.radius:
    ld (ringRadius),a
    cp SMALL_BLAST_MAX+1       ; Только малые вспышки выдерживают период дескриптора.
    inc hl
    ld a,(hl)
    jp c,.period
    xor a
.period:
    ld (ringPeriod),a
    ex de,hl
    ld (impactX),hl
    call openCrater
    xor a
    ld (hitBits),a
    ld a,(ringRadius)
    cp SMALL_BLAST_MAX+1
    jp c,.kind
    ld a,1
    ld (animationRing.noise+1),a
.kind:
    ld a,(flashKind)
    cp 15
    jp nz,.ordinary
    ld a,1
    ld (circleSelect.noise+1),a
    ld (animationRing.noise+1),a
    ld c,160
    call noiseBurst
    jp .prepare
.ordinary:
    call blastSound
.prepare:
    ld a,(ringRadius)
    ld b,a
    ld hl,(impactX)
    ld a,(circleY)
    call prepareRings
    ld b,0
    ld c,160                   ; На больших радиусах шум затихает до нуля.
.ring:
    ld a,(ringPeriod)
    or a
    jp nz,.timed
    call pollExit
    jp .startRing
.timed:
    call frameBegin
.startRing:
    push bc
    ld a,(flashKind)
    cp 15
    ld a,b
    jp nz,.visible
    ld a,(ringRadius)
    cp b
    ld a,b
    jp z,.visible
    and 3
    ld a,b
    jp z,.visible
    call circleClear
    jp .drawn
.visible:
    SKIP16 .phaseReady
    push af
    call nextFlashPhase
    pop af
.phaseReady:
    push af
    call contactHits
    pop af
    call drawRing
.drawn:
    pop bc
    ld a,(ringPeriod)
    or a
    jp z,.advance
    push bc
    ld b,a
    ld a,c
    call intervalNoiseWait
    pop bc
.advance:
    ld a,c
    sub 6
    jp nc,.volume
    xor a
.volume:
    ld c,a
    ld a,b
    cp 3
    jp nz,.next
    call toneStop
    ; Первые четыре кольца целиком попадут внутрь более мощного заряда.
    ; Его проход завершит выемку и осыпание без стирания первой вспышки.
    ld a,(fuseTicks)
    or a
    jp nz,cookOff
.next:
    ld a,(ringRadius)
    cp b
    jp z,.ringsDone
    inc b
    jp .ring
.ringsDone:
    call toneStop
    call finishRings
    xor a
    ld (animationRing.noise+1),a
    ld a,PC5_LOW
    ld (PC5_MODE),a
    xor a
    ld (circleSelect.noise+1),a
    ld a,(primed)              ; Внутри залпа осыпание общее для всех сфер.
    or a
    jp nz,groupOpen
    ld a,(flashKind)
    cp 15
    jp nz,terrainClose
    jp settleNuke

; Открыть видимую часть квадрата вокруг impactX/circleY с радиусом ringRadius.
; При касании края обрезает X, Y и область HUD. AF/BC/DE/HL меняются.
openCrater:
    ld a,(ringRadius)
    ld e,a
    ld d,0
    ld hl,(impactX)
    add hl,de
    ld a,h
    cp HIGH SCREEN_WIDTH
    jp c,.right
    jp nz,.clipRight
    ld a,l
    cp LOW SCREEN_WIDTH
    jp c,.right
.clipRight:
    ld hl,SCREEN_WIDTH-1
.right:
    push hl
    ld hl,(impactX)
    ld a,l
    sub e
    ld l,a
    ld a,h
    sbc a,0
    ld h,a
    jp nc,.left
    ld hl,0
.left:
    ld a,(circleY)
    add a,e
    jp nc,.bottom
    ld a,255
.bottom:
    ld c,a
    ld a,(circleY)
    sub e
    jp c,.top
    cp HUD_END
    jp nc,.ready
.top:
    ld a,HUD_END
.ready:
    ld b,a
    pop de
    jp terrainOpen

ringRadius: DB 0
ringPeriod: DB 0

    INCLUDE "weapons.inc"
