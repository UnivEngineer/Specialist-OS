; Пересечение круга взрыва с прямоугольником корпуса 8×4. Координаты
; танка берутся до осыпания. DX и DY — расстояния до ближайшей точки корпуса.
blastHits:
    ld a,(playerNumber)
    or a
    ret z
    ld hl,deadMask
    and (hl)
    ret nz
    ld a,(tankPage)
    sub SCREEN_FIRST_PAGE
    ld l,a
    ld h,0
    add hl,hl
    add hl,hl
    add hl,hl
    ex de,hl
    ld hl,(impactX)
    ld a,l
    sub e
    ld l,a
    ld a,h
    sbc a,d
    ld h,a
    jp nc,.right
    xor a
    sub l
    ld l,a
    ld a,0
    sbc a,h
    ld h,a
    jp .dx
.right:
    ld a,l
    sub 7
    ld l,a
    ld a,h
    sbc a,0
    ld h,a
    jp nc,.dx
    ld hl,0
.dx:
    ld a,h
    or a
    ret nz
    ld a,(ringRadius)
    cp l
    ret c
    ld b,l
    ld hl,tankY
    ld a,(circleY)
    sub (hl)
    jp c,.above
    jp z,.above
    sub 4
    jp nc,.dy
    xor a
    jp .dy
.above:
    cpl
    add a,2
.dy:
    ld c,a
    ld a,(ringRadius)
    cp c
    ret c
    call square
    push hl
    ld a,b
    call square
    push hl
    ld a,c
    call square
    pop de
    add hl,de
    ex de,hl
    pop hl
    ld a,l
    sub e
    ld a,h
    sbc a,d
    ret c
; Отметить поражение активного игрока. Корпус останется на экране до посадки.
; Вход: playerNumber=1/2. Выход: deadMask, burstPending и needsSeat обновлены, AF/HL меняются.
markTankHit:
    ld hl,deadMask
    ld a,(playerNumber)
    or (hl)
    ld (hl),a
    ld hl,burstPending
    ld a,(playerNumber)
    or (hl)
    ld (hl),a
    ld a,1
    ld (needsSeat),a
    ret
square:
    ld e,a
    ld d,0
    ld hl,0
    or a
    ret z
.times:
    add hl,de
    dec a
    jp nz,.times
    ret

;---------------------------------------------------------------------------
; Вывести обе таблички. Вход: playerNumber=1/2, scoreOne/Two — по четыре
; знака. Выход: имя, оружие и счёт каждого игрока, меняются все регистры.
;---------------------------------------------------------------------------
drawPanels:
    ld a,1
    HUD_AT 0,0
    ld de,scoreLeft
    call drawPanel
    ld a,2
    HUD_AT SCREEN_COLUMNS-PANEL_WIDTH,0
    ld de,scoreRight
    call drawPanel
    IF !HAS_COLOR_BG
    ld a,(weather)
    cp 3
    ret nz
    ld hl,SCREEN_BASE+8*256
    ld de,SCREEN_BASE+(SCREEN_COLUMNS-PANEL_WIDTH+8)*256
    ld a,(playerNumber)
    cp 1
    jp z,.mark
    ex de,hl
.mark:
    ld b,8
    ld a,0FFh
.clear:
    ld (de),a
    inc e
    dec b
    jp nz,.clear
    ld de,turnMarker
    jp panelText
    ENDIF
    ret

; A=номер, HL=левый край таблички, DE=строка счёта. Все регистры меняются.
drawPanel:
    push de
    ld b,a
    add a,'0'
    ld (panelName+7),a
    ld a,(playerNumber)
    cp b
    jp nz,.inactive
    ld a,b
    call colorForPlayer
    jp .name
.inactive:
    ld a,INACTIVE_INK
    call setPanelInk
.name:
    push hl
    ld de,panelName
    call panelText
    pop hl
    ld l,8
    push hl
    ld a,(panelName+7)
    sub '0'
    ld b,a
    ld a,(playerNumber)
    cp b
    ld a,(weaponIndex)
    jp z,.weapon
    ld a,(otherTank+weaponIndex-tankPage)
.weapon:
    push hl
    ld hl,weaponNames
    call weaponPointer
    ex de,hl
    pop hl
    call panelText
    pop hl
    ld l,16
    pop de
    jp panelText

;---------------------------------------------------------------------------
; Завершить раунд. Вход: A=маска погибших 1/2/3, поле после осыпания.
; Выход: выжившему добавлено очко, при ничьей счёт прежний. После показа
; результата в центре экрана переходит на новую карту. Все регистры меняются.
;---------------------------------------------------------------------------
roundResult:
    cp 3
    jp z,.draw
    xor 3
    push af
    add a,'0'
    ld (winnerName+7),a
    ld hl,scoreOne+3
    cp '1'
    jp z,.award
    ld hl,scoreTwo+3
.award:
    call addPoint
    call drawPanels
    pop af
    ld de,winnerName
    ld b,1
    jp .print
.draw:
    ld de,drawLabel
    ld b,6
.print:
    push bc
    push de
    HUD_AT 16,118
    ld bc,16*256+20
    ld a,HUD_COLOR
    call menuBox
    pop de
    pop bc
    ld c,6
    ld a,HUD_COLOR
    call menuText
    ld b,35
.pause:
    push bc
    call frameBegin
    call frameWait
    pop bc
    dec b
    jp nz,.pause
    ld a,(playerNumber)
    xor 3                      ; После завершающего выстрела ход переходит сопернику.
    ld (roundStarter),a
    jp newRound

    IF !HAS_COLOR_BG
turnMarker:   DB "<",0
    ENDIF
roundStarter: DB 1

; Четыре десятичных разряда, насыщение на 9999.
addPoint:
    push hl
    ld b,4
.carry:
    ld a,(hl)
    cp ' '
    jp nz,.digit
    ld (hl),'0'
.digit:
    inc (hl)
    ld a,(hl)
    cp '9'+1
    jp c,.done
    ld (hl),'0'
    dec hl
    dec b
    jp nz,.carry
    pop hl
    ld b,4
.max:
    ld (hl),'9'
    dec hl
    dec b
    jp nz,.max
    ret
.done:
    pop hl
    ret

deadMask:   DB 0
panelName:  DB "PLAYER 1",0
PANEL_WIDTH = 11
scoreLeft:  DB "SCORE: "
scoreOne:   DB "   0",0
    ASSERT $-scoreLeft-1 == PANEL_WIDTH
scoreRight: DB "SCORE: "
scoreTwo:   DB "   0",0
    ASSERT $-scoreRight-1 == PANEL_WIDTH
winnerName: DB "PLAYER 1 WIN!",0
WINNER_WIDTH = $-winnerName-1
drawLabel:  DB "DRAW",0
DRAW_WIDTH = $-drawLabel-1
