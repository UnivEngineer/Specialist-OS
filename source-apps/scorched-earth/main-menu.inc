;---------------------------------------------------------------------------
; Общее меню. Вход mainMenu: playerNumber=0 на заставке, 1/2 в игре,
; прицел скрыт. openMenu принимает отложенный Esc после анимации.
; Выход через firstRound, showAim, выбранное подменю или platformExit.
; Стек сбалансирован, все регистры и флаги меняются.
;---------------------------------------------------------------------------
openMenu:
    ld (lastKey),a
    call hidePath
pauseMenu:
    call windowOpenSound
mainMenu:
    call windHide
    xor a
    ld (menuPending),a
    ld (menuChoice),a
    ld a,(hardwareMX)
    add a,3
    ld b,a
    ld a,(playerNumber)
    or a
    ld a,b
    jp z,.count
    ld a,5
.count:
    ld (menuCount),a
;---------------------------------------------------------------------------
; menuDraw открывает окно целиком. menuRows обновляет старую и новую строки.
; Вход: menuChoice — новый пункт, A для menuRows — прежний пункт или 255
; для всех строк. Выход в titlePoll, все регистры и флаги меняются.
;---------------------------------------------------------------------------
menuDraw:
    HUD_AT 17,92
    ld bc,14*256+72
    ld a,HUD_COLOR
    call menuBox
    ld a,255
menuRows:
    ld (previousChoice),a
    ld a,(playerNumber)
    or a
    ld de,playLabels
    ld c,100
    jp nz,.ready
    ld de,startLabels
    ld c,112
    ld a,(hardwareMX)
    or a
    jp z,.ready
    ld de,mxLabels
    ld c,106
.ready:
    ld b,0
.row:
    ld a,(menuChoice)
    cp b
    jp z,.selected
    ld a,(previousChoice)
    cp b
    jp z,.normal
    inc a
    jp z,.normal
.skip:
    ld a,(de)
    inc de
    or a
    jp nz,.skip
    jp .next
.normal:
    ld a,' '
    ld (de),a
    ld a,SHOP_INK
    jp .paint
.selected:
    ld a,'>'
    ld (de),a
    ld a,HINT_INK
.paint:
    SET_INK
    push bc
    ld h,SCREEN_FIRST_PAGE+18
    ld l,c
    call hudText
    inc de
    pop bc
.next:
    ld a,c
    add a,12
    ld c,a
    inc b
    ld a,(menuCount)
    cp b
    jp nz,.row
titlePoll:
    ld a,(playerNumber)
    or a
    call z,random
    call menuKey
    cp KEY_EXIT
    jp z,.back
    cp KEY_UP
    jp z,.up
    cp KEY_DOWN
    jp z,.down
    cp 13
    jp z,.choose
    cp ' '
    jp nz,titlePoll
.choose:
    ld a,(menuChoice)
    or a
    jp z,.first
    ld b,a
    ld a,(menuCount)
    sub b
    dec a
    jp nz,.submenu
    call windowCloseSound
    jp platformExit
.submenu:
    ld c,a
    ld a,(menuCount)
    cp 4
    jp nz,.normalMenu
    ld a,b
    dec a
    jp z,helpScreen
    call cursorSound
    call switchColors
    jp titleScreen
.normalMenu:
    ld a,c
    dec a
    jp z,helpScreen
    dec a
    jp z,shop
    jp inventory
.first:
    ld a,(playerNumber)
    or a
    jp z,firstRound
.back:
    ld a,(playerNumber)
    or a
    jp z,titlePoll
    call eraseMenu
    call redrawBoth
    jp showAim
.up:
    ld a,(menuChoice)
    or a
    jp nz,.dec
    ld a,(menuCount)
.dec:
    dec a
    jp .move
.down:
    ld a,(menuChoice)
    inc a
    ld hl,menuCount
    cp (hl)
    jp c,.move
    xor a
.move:
    call cursorSound
    ld hl,menuChoice
    ld b,(hl)
    ld (hl),a
    ld a,b
    jp menuRows

; Убрать только общее окно меню. Входа нет, все регистры меняются.
eraseMenu:
    call windowCloseSound
    ld h,SCREEN_FIRST_PAGE+17
    ld d,SCREEN_FIRST_PAGE+30
    ld bc,92*256+163
    jp paintRect

; Один опрос без автоповтора. Входа нет, A=новый код или 0, меняются AF/HL.
menuKey:
    call alarmPoll
    call gameKey
    ld hl,lastKey
    cp (hl)
    jp nz,.new
    xor a
.new:
    ret z
    ld (hl),a
    ret

; Справка открывается с обеих страниц. Выход в то же меню, фон восстановлен.
; Входа нет, playerNumber определяет наличие танков. Все регистры меняются.
helpScreen:
    call windowOpenSound
    HUD_AT 8,86
    ld bc,32*256+84
    ld a,HUD_COLOR
    call menuBox
    ld de,helpLines
    ld c,94
.line:
    push bc
    ld h,SCREEN_FIRST_PAGE+10
    ld l,c
    call hudText
    inc de
    ld h,SCREEN_FIRST_PAGE+25
    call hudText
    inc de
    pop bc
    ld a,c
    add a,12
    ld c,a
    cp 166
    jp c,.line
.wait:
    call menuKey
    cp KEY_EXIT
    jp z,.close
    cp 13
    jp z,.close
    cp ' '
    jp nz,.wait
.close:
    call windowCloseSound
    ld h,SCREEN_FIRST_PAGE+8
    ld d,SCREEN_FIRST_PAGE+39
    ld bc,86*256+169
    call paintRect
    ld a,(playerNumber)
    or a
    call nz,redrawBoth
    jp menuDraw

menuPending:    DB 0
menuChoice:     DB 0
previousChoice: DB 0
menuCount:      DB 0
; Первый символ каждой строки отведён для курсора.
    IF HAS_COLOR_BG
mxLabels:    DB " Start",0," Help",0," Colors 16",0," Exit",0
    ELSE
mxLabels:    DB " Start",0," Help",0," Colors  8",0," Exit",0
    ENDIF
startLabels: DB " Start",0," Help",0," Exit",0
playLabels:  DB " Return",0," Inventory",0," Shop",0," Help",0," Exit",0
helpLines:   DB "Left / Right",0,"Change angle",0
             DB "Up / Down",0,"Change power",0
             DB "Space",0,"Fire",0
             DB "0-9 / Tab",0,"Select weapon",0
             DB "I / Enter",0,"Items / Shop",0
             DB "Esc",0,"Back to menu",0
