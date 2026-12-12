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
    ld hl,0
    add hl,sp
    ld (platformExit.stack+1),hl
    IF PROFILE != MX
    ld sp,gameStack            ; Стек оригинального монитора может лежать внутри маски.
    ENDIF
    call platformInit
    COLOR FIELD_COLOR
    ; Содержимое экрана загрузчика примешивается до первого вывода.
    ld hl,(seed)
    ex de,hl
    ld hl,SCREEN_BASE
.seed:
    ld a,d
    rlca
    xor (hl)
    add a,e
    ld d,e
    ld e,a
    inc hl
    ld a,h
    cp SCREEN_END_PAGE
    jp nz,.seed
    ex de,hl
    ld a,h
    or l
    jp nz,.ready
    inc hl
.ready:
    ld (seed),hl
    jp titleScreen

newRound:
    xor a
    ld (deadMask),a
    ld (burstPending),a
    ld (spentMask),a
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
    call windNew
    call placeBoth
    ld a,(roundStarter)
    cp 2
    call z,swapTanks
showTurn:
    call drawPanels
    call playerColor
    HUD_AT ANGLE_COL,0
    ld de,angleLabel
    call panelText
    ld a,(weaponIndex)
    cp 6
    jp nz,.power
    ld h,SCREEN_FIRST_PAGE+POWER_COL
    ld d,SCREEN_FIRST_PAGE+POWER_COL+8
    ld bc,7
    call paintRect
    jp .values
.power:
    HUD_AT POWER_COL,0
    ld de,powerLabel
    call panelText
.values:
    call showValues
    call aimHints
controls:
    call frameBegin
    call windMove
    call gameKey
    ld hl,lastKey
    cp (hl)
    jp z,controlIdle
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
    sub '0'
    cp 10
    jp nc,controlIdle
selectWeapon:
    ld (weaponIndex),a
    cp 6
    jp z,.panels
    call aimMagnitude
    ld c,0
    jp nc,.check
    inc c
.check:
    cp 91
    jp c,.panels
    ld a,90
    call setAim
.panels:
    jp showTurn
controlIdle:
    call frameWait
    jp controls
angleDown:
    ld e,-1
    jp angleStep
angleUp:
    ld e,1
angleStep:
    ld b,135
    ld a,(weaponIndex)
    cp 6
    jp z,.modifier
    ld b,90
.modifier:
    ld a,(PC5_MODE-2)
    and 2
    jp z,.fine
    ld a,e
    add a,a
    add a,a
    add a,e
    ld e,a
.fine:
    push bc
    call aimMagnitude
    pop bc
    ld c,0
    jp nc,.step
    inc c
    ld d,a
    xor a
    sub e
    ld e,a
    ld a,d
.step:
    add a,e
    cp 251
    jp c,.limit
    cpl
    inc a
    push af
    ld a,c
    xor 1
    ld c,a
    pop af
.limit:
    cp b
    jp c,.bounded
    ld a,b
.bounded:
    call setAim
    call ratchet
    jp updateHud

; A=отклонение от вертикали 0..135, C=1 при наклоне влево.
setAim:
    push af
    push bc
    call eraseTank
    pop bc
    pop af
    ld b,-1
.divide:
    inc b
    sub 5
    jp nc,.divide
    add a,5
    ld d,a
    ld a,c
    or a
    ld a,d
    jp z,.right
    or a
    jp z,.left
    ld a,5
    sub d
    inc b
.left:
    ld (angleFine),a
    ld a,18
    sub b
    jp .store
.right:
    ld (angleFine),a
    ld a,b
    add a,18
.store:
    ld (angleIndex),a
    jp drawTank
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
    ld b,a
    ld a,(weaponIndex)
    cp 6
    jp z,controls
    ld a,b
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
    call aimMagnitude
    ld b,a
    ld a,90
    sub b
    push af
    jp nc,.angle
    cpl
    inc a
.angle:
    call formatDecimal
    pop af
    jp nc,.print
    ld hl,digits+1
    ld a,(hl)
    cp ' '
    jp z,.minus
    dec hl
.minus:
    ld (hl),'-'
.print:
    HUD_AT ANGLE_COL+6,0
    ld de,digits
    call panelText
    ld a,(weaponIndex)
    cp 6
    ret z
    ld a,(powerIndex)
    call timesFive
    add a,10
    HUD_AT POWER_COL+6,0
    call decimal
    ret

; Под ANGLE и POWER помещается одна строка из 22 знаков.
aimHints:
    ld a,(weaponIndex)
    cp 6
    jp nz,clearHint
    ld de,preciseHint
hintText:
    HUD_AT 13,8
    ld a,HINT_INK
    ld (hintVisible),a
    SET_INK
    jp hudText
clearHint:
    xor a
    ld (hintVisible),a
    ld h,SCREEN_FIRST_PAGE+13
    ld d,SCREEN_FIRST_PAGE+34
    ld bc,8*256+15
    jp paintRect
preciseHint: DB "HOLD SHIFT FOR PRECISE",0
hintVisible: DB 0

; Умножить A (0..18) на пять. Выход A, B и флаги меняются.
aimMagnitude:
    call aimDegrees
    ld c,a
    ld a,(angleIndex)
    or a
    jp m,.left
    cp 18
    jp c,.left
    ld a,c
    sub 90
    or a
    ret
.left:
    ld a,90
    sub c
    scf
    ret
aimDegrees:
    ld a,(angleIndex)
    call timesFive
    ld hl,angleFine
    add a,(hl)
    ret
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
    jp panelText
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
    INCLUDE "menu.inc"
    INCLUDE "graphics.inc"
    INCLUDE "soil-fall.inc"
    INCLUDE "terrain.inc"
    INCLUDE "scene.inc"
    INCLUDE "round.inc"
    INCLUDE "wind.inc"
    INCLUDE "shot.inc"
    INCLUDE "effects.inc"
    INCLUDE "tank-burst.inc"
    INCLUDE "tables.inc"
    SCENE_PALETTES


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
weaponIndex:  DB 1
angleFine:    DB 0
tankChute:    DB 0             ; Спасательный парашют танка, отдельно от боеприпаса.
TANK_SIZE     = $-tankPage
otherTank:    DS TANK_SIZE
initialTanks: DB 0,0,27,10,0,0,0,1,1,1,0,0
              DB 0,0,9,10,0,0,0,2,1,1,0,0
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
windFraction: DB 0             ; Доля ускорения принадлежит конкретному снаряду.
SHOT_STATE_BYTES = $-shotX
PIECE_SIZE = SHOT_STATE_BYTES+6
    ASSERT 4*PIECE_SIZE <= 256 && 5*FX_SIZE <= 256
impactX:     DW 0
circleY:     DB 0
firstPage:   DB 0
lastPage:    DB 0
topRow:      DB 0
lastRow:     DB 0
anyFall:     DB 0

; В рабочей полосе нужны лишь строки 96..255. Они занимают хвост страницы.
soilRows = (($+(256-SOIL_TOP)+255) & ~255)-256
    DS soilRows+SOIL_TOP-$
    DS 256-SOIL_TOP
    ALIGN 256
; После заставки эти две страницы занимают таблицы взрыва.
flightSlots:
fullWidths:                    ; Таблица X окружности свободна на стадии стирания.
flowFloor:
circlePages:
titleScreen:
    xor a
    ld (playerNumber),a
    call terrainNew
    ld a,HUD_COLOR
    call setPanelInk
    IF !HAS_COLOR_BG
    ld a,(weather)
    cp 3
    ld a,0
    jp nz,.logoInk
    SET_INK
    cpl                        ; Тёмные буквы на светлом навесе STD.
.logoInk:
    ld (.invert+1),a
    ENDIF
    ld hl,titleLogo
    ld de,SCREEN_BASE+(SCREEN_COLUMNS-TITLE_COLS)/2*256+8
    ld b,TITLE_COLS
.logo:
    ld c,8
.row:
    ld a,(hl)
    IF !HAS_COLOR_BG
.invert: xor 0
    ENDIF
    ld (de),a
    inc e
    ld (de),a
    inc e
    inc hl
    dec c
    jp nz,.row
    ld e,8
    inc d
    dec b
    jp nz,.logo
    HUD_AT 9,99
    ld bc,30*256+72
    ld a,HUD_COLOR
    call menuBox
    ld hl,titleControls
    ld c,9
    call titlePair
    ld hl,titleControls+4
    ld c,21
    call titlePair
    ld hl,titleControls+8
    ld c,33
    call titlePair
    ld bc,1*256+45
    ld de,titleWeapon
    ld a,HUD_COLOR
    call menuText
    ld bc,4*256+59
    ld de,titleStart
    ld a,P1_COLOR
    call menuText
titlePoll:
    call random                 ; Зерно зависит от момента нажатия пробела.
    call gameKey
    cp ' '
    jp z,newRound
    jp titlePoll

; HL — пара указателей, C — отступ по Y. Общие колонки подсказок заставки.
titlePair:
    ld b,1
    ld a,HUD_COLOR
    ld d,16
    jp menuPair

titleControls: DW titleAngle,titleAim,titlePower,titleForce,titleSpace,titleFire
titleWeapon:   DB "0...9  choose weapon",0
titleAngle:    DB "Left / Right",0
titleAim:      DB "Change angle",0
    DS 256-($-circlePages)
effectsList:
canopySave:                    ; Купол снимается до подготовки первого кольца.
flowLevel:
circleMasks:
; За сторожевой ячейкой рабочей страницы остаётся место для состояния эффекта.
flowStart     = flowFloor+248
flowWidth     = flowStart+2
flowLeft      = flowWidth+1
flowRight     = flowLeft+1
flowRemaining = flowRight+1
flowPhase     = flowRemaining+1
    ASSERT (2*(FLOW_VOLUME/FLOW_FILM)+16) < LOW flowStart
    ASSERT HIGH flowLevel == HIGH flowFloor+1
    TITLE_BITMAP
titlePower:    DB "Up / Down",0
titleForce:    DB "Change power",0
titleSpace:    DB "Space",0
titleFire:     DB "Fire",0
titleStart:    DB "Press space to start!",0
    DS 256-($-circleMasks)
wideOctant:  DS MAX_RADIUS+2
    ALIGN 8
xMasks: DB 080h,040h,020h,010h,008h,004h,002h,001h
fadeRaster: DS 8
    DS SCREEN_FIRST_PAGE-($-wideOctant)
fallTops:    DS SCREEN_COLUMNS
flakes:       DS 8*8          ; Координаты, фаза, выдержка и адрес видимой точки.
    ALIGN 256
circleSink = 0                         ; Признак отсечённой полосы, не адрес буфера.
lineBits:
rimLeft:     DS 256
lineDirty:
rimRight:    DS 256
wideWidths:  DS MAX_RADIUS+2
prevWidth:   DS MAX_RADIUS+1
    ALIGN 256
gameEnd:
sceneTiles    = gameEnd                 ; Один номер рисунка на ячейку 8×8.
    IF HAS_COLOR_BG
FIRST_SOIL_ROW = 12                     ; Верхняя точка рельефа — Y=96.
SOIL_ROWS      = 32-FIRST_SOIL_ROW
soilNodes      = sceneTiles+SCREEN_COLUMNS*SOIL_ROWS
subsoilNodes   = soilNodes+SCREEN_COLUMNS+1
roofNodes      = subsoilNodes+SCREEN_COLUMNS+1
floorNodes     = roofNodes+SCREEN_COLUMNS+1
seamRaster     = (floorNodes+SCREEN_COLUMNS+8) & ~7
rockRaster     = seamRaster+8
SKY_ROWS       = 28                     ; Последняя возможная звезда в строке 27.
skyTail        = rockRaster+8
    ELSE
SKY_ROWS      = 28
skyTail       = sceneTiles+SCREEN_COLUMNS*32
    ENDIF
skyEnd        = skyTail+SCREEN_COLUMNS*(SKY_ROWS-HUD_END)
    IF PROFILE == MX
tileInks      = (skyEnd+255) & ~255
    ELSE
gameStack     = skyEnd+128              ; Собственный стек MON/RF в свободной области после тайлов.
tileInks      = (gameStack+255) & ~255
    ENDIF
terrainMask   = tileInks+256
MASK_OFFSET   = HIGH terrainMask-SCREEN_FIRST_PAGE
maskEnd       = terrainMask+SCREEN_COLUMNS*SCREEN_HEIGHT
soilTouched   = maskEnd                 ; Признаки изменённых полос карты.
soilStreams   = soilTouched+SCREEN_COLUMNS
workEnd       = soilStreams+SCREEN_COLUMNS*SOIL_RECORD
    ASSERT SKY_ROWS-HUD_END == 4
    ASSERT LOW terrainMask == 0
    ASSERT workEnd <= APP_LIMIT
    ASSERT LOW xMasks <= 248
    ASSERT LOW circlePages == 0 && circleMasks == circlePages+256
    ASSERT LOW wideOctant == 0 && LOW circleSink == 0
    ASSERT MAX_RADIUS <= 126 && NORMAL_RADIUS <= MAX_RADIUS
    ASSERT gameEnd <= APP_LIMIT
