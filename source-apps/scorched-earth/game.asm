; Scorched Earth для «Специалиста», Intel 8080.
    INCLUDE "specialist.inc"
WEAPON_Y      = 9
HINT_Y        = 18
ELEVATION_Y   = 27
POWER_Y       = 36
HUD_END       = 44
AIM_WIDTH     = 14
AIM_DIGITS    = AIM_WIDTH-3
MASK_TOP      = 68             ; Первые 28 строк маски отведены небу.
WPN_SCATTER   = 3
WPN_NAPALM    = 4
WPN_CLUSTER   = 5
WPN_ROLLER    = 6
WPN_LASER     = 7
NORMAL_RADIUS = 24
MAX_RADIUS    = 120
    ORG APP_ORIGIN

; Вход от RUN: стек вызывающей среды. Выход через соответствующий профиль.
start:
    ld hl,0
    add hl,sp
    ld (platformExit.stack+1),hl
    ld sp,gameStack            ; Стек оригинального монитора может лежать внутри маски.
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

; Подготовить обе записи до генерации карты, которая выберет позиции танков.
initTanks:
    xor a
    ld (deadMask),a
    ld (primed),a
    ld (fuseTicks),a
    ld (spentMask),a
    ld (rewardCount),a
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
    ret

newRound:
    call initTanks
    call terrainNew
beginRound:
    call windNew
    call placeBoth
    ld a,(roundStarter)
    cp 2
    call z,swapTanks
showTurn:
    call drawPanels
    ld a,(playerNumber)
    xor 3
    call clearAim
showAim:
    xor a
    ld (menuChoice),a
    call playerColor
    call aimAddress
    push hl
    ld de,angleLabel
    call panelText
    pop hl
    ld l,POWER_Y
    ld a,(weaponIndex)
    cp WPN_LASER
    ld de,powerLabel
    jp nz,.print
    ld de,blankAim
.print:
    call panelText
    call showValues
    call aimHints
    call showPath
controls:
    call frameBegin
    call windMove
    call blinkAmmo
    ld a,(menuPending)
    or a
    jp nz,openMenu
    call gameKey
    ld hl,lastKey
    cp (hl)
    jp z,controlIdle
    ld (hl),a
    or a
    jp z,controlIdle
    ; Отдельно запоминаем чит. Стрелка при зажатом ZXCV меняет lastKey,
    ; а повторно сменить карту можно лишь после отпускания сочетания.
    ; Опрос Esc в frameBegin не должен поглощать первое нажатие.
    jp p,.command
.held: cp 255
    jp z,controlIdle
    ld (.held+1),a
    cp 255
    jp z,controlIdle
.command:
    cp KEY_CASH
    jp z,bonusCash
    push af
    call hidePath
    pop af
    cp KEY_ARSENAL
    jp z,toggleArsenal
    cp KEY_NEXT_MAP
    jp z,skipMap
    cp KEY_EXIT
    jp z,pauseMenu
    cp 13
    jp z,shop
    cp 'I'
    jp z,inventory
    cp ' '
    jp z,tryFire
    cp KEY_LEFT
    jp z,angleDown
    cp KEY_RIGHT
    jp z,angleUp
    cp KEY_UP
    jp z,powerUp
    cp KEY_DOWN
    jp z,powerDown
    cp KEY_TAB
    jp z,cycleWeapon
    sub '0'
    cp 10
    jp nc,refreshPath
    call stock
    ld a,(hl)
    or a
    jp z,unavailable
chooseWeapon:
    ld a,c
    call selectWeapon
    jp showAim

; Вход — активный танк. Перебираем 1..9, 0 с переходом через пустые слоты.
; SHELL доступен всегда. Выход через обычный выбор, все регистры меняются.
cycleWeapon:
    ld a,(weaponIndex)
.next:
    inc a
    cp 10
    jp c,.test
    xor a
.test:
    call stock
    ld a,(hl)
    or a
    ld a,c
    jp z,.next
    jp chooseWeapon
unavailable:
    call rejectSound
    jp refreshPath

; Короткий нисходящий отказ. Входа нет, выход PC5=0, AF/BC/DE меняются.
rejectSound:
    ld de,2*256+94
    ld c,32
    call chirp
    ld e,199
    ld c,27
    jp chirp

; При пустом магазине ход и снаряжение сохраняются. Вход: активный танк.
; Выход через прицеливание или штатный выстрел. Регистры и флаги меняются.
tryFire:
    call currentStock
    jp nz,fire
    ld de,7*256+22
    ld c,5
    call chirp
    jp showAim

;---------------------------------------------------------------------------
; Выбрать оружие и сразу обновить обе таблички.
; Вход: A=доступный слот 0..9 активного игрока. Выход: weaponIndex обновлён,
; для нелазерного оружия угол ограничен горизонтом. Все регистры меняются.
;---------------------------------------------------------------------------
selectWeapon:
    ld hl,weaponIndex
    cp (hl)
    ld (hl),a
    push af
    call nz,weaponSound
    pop af
    cp WPN_LASER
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
    jp drawPanels
refreshPath:
    call showPath
controlIdle:
    call frameWait
    jp controls
; Вход E=±1. Без Shift увеличить шаг в пять раз. AF и E меняются.
aimStep:
    ld a,(PC5_MODE-2)
    and 2
    ret z
    ld a,e
    add a,a
    add a,a
    add a,e
    ld e,a
    ret
angleDown:
    ld e,-1
    jp angleStep
angleUp:
    ld e,1
angleStep:
    ld b,135
    ld a,(weaponIndex)
    cp WPN_LASER
    jp z,.modifier
    ld b,90
.modifier:
    call aimStep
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
    ld e,-1
    jp changePower
powerUp:
    ld e,1
changePower:
    ld a,(weaponIndex)
    cp WPN_LASER
    jp z,controls
    call aimStep
    ld hl,powerPct
    ld a,(hl)
    add a,e
    cp 10
    jp nc,.min
    ld a,10
.min:
    cp 101
    jp c,.store
    ld a,100
.store:
    cp (hl)
    jp z,refreshPath
    ld (hl),a
    call powerBeep
updateHud:
    call showValues
    call showPath
    jp controls

; Вход A=номер игрока. Снять обе настройки при смене хода и входе в магазин.
; Все регистры меняются. Фон панели однотонный, включая инверсию на туче.
clearAim:
    call aimAddress.side
    push hl
    ld de,blankAim
    call panelText
    pop hl
    ld l,POWER_Y
    ld de,blankAim
    jp panelText

; Выход HL=начало строки угла. Меняются AF и HL.
aimAddress:
    ld a,(playerNumber)
.side:
    cp 2
    HUD_AT 0,ELEVATION_Y
    ret nz
    ld h,SCREEN_END_PAGE-AIM_WIDTH
    ret
aimDigits:
    call aimAddress
    ld a,h
    add a,AIM_DIGITS
    ld h,a
    ret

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
    call aimDigits
    ld de,digits
    call panelText
    ld a,(weaponIndex)
    cp WPN_LASER
    ret z
    call aimDigits
    ld l,POWER_Y
    ld a,(powerPct)
    jp decimal

;---------------------------------------------------------------------------
; aimHints выбирает подсказку активного оружия. blinkAmmo вызывается раз за
; кадр прицеливания. hintText принимает DE=строка из 22 знаков с нулём.
; Выход: подсказка на фоне панели, hintVisible хранит цвет для снаряда.
; Все регистры и флаги меняются. Нулевой счётчик отключает мигание.
;---------------------------------------------------------------------------
blinkAmmo:
    ld hl,blinkTicks
    ld a,(hl)
    or a
    ret z
    dec (hl)
    ret nz
    ld (hl),12
    ld a,(hintVisible)
    or a
    jp nz,clearHint
    jp showEmpty
aimHints:
    xor a
    ld (blinkTicks),a
    call currentStock
    jp nz,.loaded
    call clearHint
    ld a,12
    ld (blinkTicks),a
    jp showEmpty
.loaded:
    ld a,(weaponIndex)
    cp WPN_LASER
    jp nz,clearHint
    ld de,preciseHint
hintText:
    HUD_AT 13,HINT_Y
    jp printHint
showEmpty:
    ld de,emptyHint
    HUD_AT 20,HINT_Y
printHint:
    SKIP8 .hint8
    ld a,(panelBg)
    or SPARK_YELLOW
    jp .hint8End
.hint8:
    ld a,SPARK_YELLOW
.hint8End:
    ld (hintVisible),a
    SET_INK
    jp panelText
clearHint:
    xor a
    ld (hintVisible),a
    ld h,SCREEN_FIRST_PAGE+13
    ld d,SCREEN_FIRST_PAGE+34
    ld bc,HINT_Y*256+HINT_Y+7
    jp paintRect
emptyHint:   DB "NO AMMO",0
preciseHint: DB "HOLD SHIFT FOR PRECISE",0
hintVisible: DB 0
blinkTicks:  DB 0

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
    INCLUDE "main-menu.inc"
    INCLUDE "graphics.inc"

    INCLUDE "terrain.inc"
    INCLUDE "scene.inc"
    INCLUDE "round.inc"
    INCLUDE "shop.inc"
    INCLUDE "wind.inc"
    INCLUDE "shot.inc"
    INCLUDE "effects.inc"
    INCLUDE "tank-burst.inc"
    INCLUDE "tables.inc"
    SCENE_PALETTES


angleLabel:  DB "Elevation: ",0
powerLabel:  DB "Power:     ",0
blankAim:    DB "              ",0
digits:      DB "   ",0
seed:        DW 0A73Dh
ridge:       DW 0
slope:       DB 0
; Активная запись и запись соперника. Порядок полей совпадает с шаблоном.
tankPage:     DB 0
tankY:        DB 0
angleIndex:   DB 0
powerPct:     DB 60
muzzleX:      DW 0
muzzleY:      DB 0
playerNumber: DB 0
needsSeat:    DB 0
weaponIndex:  DB 1
angleFine:    DB 0
tankChute:    DB 0             ; Спасательный парашют танка, отдельно от боеприпаса.
health:       DB 100
shield:       DB 0             ; 1 — Absorb, 2 — Reflect.
shieldPower:  DB 0             ; 250 единиц по 2 HP либо по 1/50 отражения, 255 — чит.
computer:     DB 0
protectedFall: DB 0
fallDistance: DB 0
shieldLeft:   DB 0             ; Видимая длина каждой стороны дуги до грунта.
shieldRight:  DB 0
TANK_SIZE     = $-tankPage
otherTank:    DS TANK_SIZE
initialTanks: DB 0,0,27,60,0,0,0,1,1,1,0,0,100,0,0,0,0,0,0,0
              DB 0,0,9,60,0,0,0,2,1,1,0,0,100,0,0,0,0,0,0,0
    ASSERT $-initialTanks == TANK_SIZE*2
pivotX:      DW 0
lastKey:     DB 0
shotX:       DW 0
shotY:       DW 0
speedX:      DW 0
speedY:      DW 0
pixelX:      DW 0
pixelY:      DW 0
launchX:     DW 0
launchY:     DB 0
windFraction: DB 0             ; Доля ускорения принадлежит конкретному снаряду.
shieldPass:   DB 0             ; Полоса купола, из которого снаряд выходит без повторного удара.
SHOT_STATE_BYTES = $-shotX
PIECE_SIZE = SHOT_STATE_BYTES+6
    ASSERT 160+4*PIECE_SIZE <= 256 && 5*(FX_SIZE+1) <= 4*PIECE_SIZE
    ASSERT effectsList == flightSlots+256 && rimRight == rimLeft+256
    ASSERT munition == attacker+1
impactX:     DW 0
circleY:     DB 0
firstPage:   DB 0
lastPage:    DB 0
topRow:      DB 0
lastRow:     DB 0
anyFall:     DB 0
; Отработавший пролог запуска больше не исполняется. После первого
; выстрела его 48 байтов занимают записи выплат, число задаёт rewardCount.
rewards     = start
rewardLimit = rewards+12*4
    ASSERT rewardLimit <= initTanks
codeEnd:

    ALIGN 256
; После заставки эти две страницы занимают таблицы взрыва.
flightSlots:
fullWidths:                    ; Таблица X окружности свободна на стадии стирания.
flowFloor:
circlePages:
titleScreen:
    call initTanks
    xor a
    ld (playerNumber),a
    call terrainNew
    ld a,HUD_COLOR
    call setPanelInk
    xor a
    ld (.invert+1),a
    SKIP16 .logoReady
    ld a,(weather)
    cp 3
    ld a,0
    jp nz,.logoInk
    SET_INK
    cpl                        ; Тёмные буквы на светлом навесе STD.
.logoInk:
    ld (.invert+1),a
.logoReady:
    ld hl,titleLogo
    ld de,SCREEN_BASE+(SCREEN_COLUMNS-TITLE_COLS)/2*256+8
    ld b,TITLE_COLS
.logo:
    ld c,8
.row:
    ld a,(hl)
.invert: xor 0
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
    jp mainMenu

; Маска, декор, цвета и позиции уже готовы. Этот вход нужен только до
; первого выстрела, затем его страницу занимают таблицы траекторий.
firstRound:
    call eraseMenu
    ld h,SCREEN_FIRST_PAGE+(SCREEN_COLUMNS-TITLE_COLS)/2
    ld d,SCREEN_FIRST_PAGE+(SCREEN_COLUMNS-TITLE_COLS)/2+TITLE_COLS-1
    ld bc,8*256+23
    call paintRect
    ld a,1
    ld (playerNumber),a
    jp beginRound

; После старта определение платформы больше не нужно. Вместе с кодом
; заставки эту часть страницы можно отдать таблицам траекторий.
    INCLUDE "../../sdk/asm/lib/game-platform.inc"

;----------------------------------------------------------------------------
; вход: MAIN, стек игры установлен, параметров нет.
; выход: ВВ55 в режиме 82h, настроены возврат и палитра. gamePitActive
;        показывает готовность таймера. Меняются AF, BC, DE, HL.
;----------------------------------------------------------------------------
platformInit:
    call gameDetectPlatform
    cp IMAGE_MODE_STD
    jp z,switchColors
    push af
    ld a,1
    ld (hardwareMX),a
    ld hl,previewInk
    ld (ink8+1),hl
    ld a,0C3h
    ld (ink8),a
    pop af
    ld hl,bios_reboot
    cp IMAGE_MODE_RF
    jp z,.launch
    ld hl,toCaller
.launch:
    ld (platformExit.return+1),hl
    ld hl,200
    ld b,GAME_PIT_ONESHOT
    jp gamePitStart

    ASSERT $ <= circlePages+256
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
    DS 256-($-circleMasks)
wideOctant:  DS MAX_RADIUS+2
    ALIGN 8
xMasks: DB 080h,040h,020h,010h,008h,004h,002h,001h
    DS SCREEN_FIRST_PAGE-($-wideOctant)
fallTops:    DS SCREEN_COLUMNS
flakes:       DS 8*8          ; Координаты, фаза, выдержка и адрес видимой точки.
    ALIGN 256
circleSink = 0                         ; Признак отсечённой полосы, не адрес буфера.
colorPatch:
lineBits:
rimLeft:     DS 256
lineDirty:
rimRight:    DS 256
wideWidths:  DS MAX_RADIUS+2
prevWidth:   DS MAX_RADIUS+1
    ALIGN 256
gameEnd:
SKY_ROWS      = 28
gameStack     = gameEnd+256
tileInks      = gameStack
terrainMask   = tileInks+256
MASK_OFFSET   = HIGH terrainMask-SCREEN_FIRST_PAGE
maskEnd       = terrainMask+SCREEN_COLUMNS*SCREEN_HEIGHT
workEnd       = maskEnd
    ASSERT TILE_COUNT <= 256 && SKY_ROWS <= MASK_TOP

    ASSERT LOW terrainMask == 0
    ASSERT workEnd <= APP_LIMIT
    ASSERT LOW xMasks <= 248
    ASSERT LOW circlePages == 0 && circleMasks == circlePages+256
    ASSERT LOW wideOctant == 0 && LOW circleSink == 0
    ASSERT MAX_RADIUS <= 126 && NORMAL_RADIUS <= MAX_RADIUS
    ASSERT gameEnd <= APP_LIMIT
