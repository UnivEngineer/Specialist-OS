; Scorched Earth для «Специалиста», Intel 8080.
    INCLUDE "specialist.inc"
HUD_END       = 24
ANGLE_COL     = 13
POWER_COL     = 25
NORMAL_RADIUS = 24
MAX_RADIUS    = 120
    ORG APP_ORIGIN

; Вход от RUN: стек вызывающей среды. Выход через соответствующий профиль.
start:
    call platformInit
    COLOR FIELD_COLOR
    call clearScreen
    COLOR HUD_COLOR
    HUD_AT 0,4
    ld de,title
    call hudText
titlePoll:
    call random                 ; Зерно зависит от момента нажатия пробела.
    call keyScan
    cp ' '
    jp z,newRound
    cp KEY_EXIT
    jp z,platformExit
    jp titlePoll

newRound:
    xor a
    ld (deadMask),a
    ld (burstPending),a
    ld hl,initialTanks
    ld de,tankPage
    ld b,TANK_SIZE*2
.init:
    ld a,(hl)
    ld (de),a
    inc hl
    inc de
    dec b
    jp nz,.init
    call terrainNew
    call placeBoth
showTurn:
    call drawPanels
    call playerColor
    HUD_AT ANGLE_COL,0
    ld de,angleLabel
    call hudText
    HUD_AT POWER_COL,0
    ld de,powerLabel
    call hudText
    call showValues
controls:
    call keyScan
    ld hl,lastKey
    cp (hl)
    jp z,controls
    ld (hl),a
    cp ' '
    jp z,fire
    cp KEY_LEFT
    jp z,angleDown
    cp KEY_RIGHT
    jp z,angleUp
    cp KEY_UP
    jp z,powerUp
    cp KEY_DOWN
    jp z,powerDown
    cp KEY_EXIT
    jp z,platformExit
    jp controls
angleDown:
    ld a,(angleIndex)
    or a
    jp z,controls
    dec a
    jp changeAngle
angleUp:
    ld a,(angleIndex)
    cp 36
    jp z,controls
    inc a
changeAngle:
    push af
    call eraseTank
    pop af
    ld (angleIndex),a
    call drawTank
    call ratchet
    jp updateHud
powerDown:
    ld a,(powerIndex)
    or a
    jp z,controls
    dec a
    jp changePower
powerUp:
    ld a,(powerIndex)
    cp 18
    jp z,controls
    inc a
changePower:
    ld hl,powerIndex
    cp (hl)
    ld (hl),a
    call powerBeep
updateHud:
    call showValues
    jp controls

; Показать угол в градусах и силу в процентах. Две области по три байта
; шириной перезаписываются независимо от остального поля. Все регистры меняются.
showValues:
    call playerColor
    ld a,(angleIndex)
    sub 18
    ld d,'+'
    jp p,.angle
    cpl
    inc a
    ld d,'-'
.angle:
    call timesFive
    call formatDecimal
    ld hl,digits+1
    ld a,(hl)
    cp ' '
    jp z,.oneDigit
    dec hl
.oneDigit:
    ld a,(angleIndex)
    cp 18
    jp z,.print
    ld (hl),d
.print:
    HUD_AT ANGLE_COL+6,0
    ld de,digits
    call hudText
    ld a,(powerIndex)
    call timesFive
    add a,10
    HUD_AT POWER_COL+6,0
    call decimal
    ret

; Умножить A (0..18) на пять. Выход A, B и флаги меняются.
timesFive:
    ld b,a
    add a,a
    add a,a
    add a,b
    ret

; A=0..100, HL=экран. Три цифры с пробелами слева. Все регистры меняются.
decimal:
    call formatDecimal
    ld de,digits
    jp hudText
formatDecimal:
    ld b,' '
    cp 100
    jp c,.tens
    ld b,'1'
    sub 100
.tens:
    ld c,'0'-1
.count:
    inc c
    sub 10
    jp nc,.count
    add a,10+'0'
    ld (digits+2),a
    ld a,b
    ld (digits),a
    cp ' '
    ld a,c
    jp nz,.units
    cp '0'
    jp nz,.units
    ld a,' '
.units:
    ld (digits+1),a
    ret

    INCLUDE "platform.inc"
    INCLUDE "graphics.inc"
    INCLUDE "terrain.inc"
    INCLUDE "scene.inc"
    INCLUDE "round.inc"
    INCLUDE "shot.inc"
    INCLUDE "effects.inc"
    INCLUDE "tank-burst.inc"
    INCLUDE "tables.inc"
    SCENE_PALETTES


title:       DB "SC-EARTH   SPACE START/FIRE",0
angleLabel:  DB "ANGLE",0
powerLabel:  DB "POWER",0
digits:      DB "   ",0
seed:        DW 0A73Dh
ridge:       DW 0
slope:       DB 0
; Активная запись и запись соперника. Порядок полей совпадает с шаблоном.
tankPage:     DB 0
tankY:        DB 0
angleIndex:   DB 0
powerIndex:   DB 0
muzzleX:      DW 0
muzzleY:      DB 0
playerNumber: DB 0
needsSeat:    DB 0
TANK_SIZE     = $-tankPage
otherTank:    DS TANK_SIZE
initialTanks: DB 0,0,27,10,0,0,0,1,1
              DB 0,0,9,10,0,0,0,2,1
    ASSERT $-initialTanks == TANK_SIZE*2
pivotX:      DW 0
lastKey:     DB ' '
shotX:       DW 0
shotY:       DW 0
speedX:      DW 0
speedY:      DW 0
pixelX:      DW 0
pixelY:      DW 0
launchX:     DW 0
launchY:     DB 0
SHOT_STATE_BYTES = $-shotX
impactX:     DW 0
circleY:     DB 0
firstPage:   DB 0
lastPage:    DB 0
topRow:      DB 0
lastRow:     DB 0
anyFall:     DB 0

    ALIGN 256
xMasks:
    DUP 32
    DB 080h,040h,020h,010h,008h,004h,002h,001h
    EDUP
xPages:
pageIndex = 0
    DUP 32
    DS 8,SCREEN_FIRST_PAGE+pageIndex
pageIndex = pageIndex+1
    EDUP
circlePages: DS 256
circleMasks: DS 256
wideOctant:  DS MAX_RADIUS+2
    DS SCREEN_FIRST_PAGE-($-wideOctant)
fallTops:    DS SCREEN_COLUMNS
    ALIGN 256
circleSink:  DS 256
    IF HAS_COLOR_BG
rimLeft:     DS 256
rimRight:    DS 256
wideWidths:  DS MAX_RADIUS+2
prevWidth:   DS MAX_RADIUS+1
    ENDIF
    ALIGN 256
gameEnd:
sceneTiles    = gameEnd                 ; Один номер рисунка на ячейку 8×8.
skyTiles      = sceneTiles+SCREEN_COLUMNS*32
tileInks      = skyTiles+SCREEN_COLUMNS*32
terrainMask   = tileInks+256
MASK_OFFSET   = HIGH terrainMask-SCREEN_FIRST_PAGE
workEnd       = terrainMask+SCREEN_COLUMNS*SCREEN_HEIGHT
    ASSERT LOW terrainMask == 0
    ASSERT workEnd <= APP_LIMIT
    ASSERT LOW xMasks == 0 && xPages == xMasks+256
    ASSERT LOW circlePages == 0 && circleMasks == circlePages+256
    ASSERT LOW wideOctant == 0 && LOW circleSink == 0
    ASSERT MAX_RADIUS <= 126 && NORMAL_RADIUS <= MAX_RADIUS
    ASSERT gameEnd <= APP_LIMIT
