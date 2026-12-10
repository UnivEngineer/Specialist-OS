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
    ld hl,deadMask
    ld a,(playerNumber)
    or (hl)
    ld (hl),a
    ld hl,burstPending
    ld a,(playerNumber)
    or (hl)
    ld (hl),a
    xor a
    ld (needsSeat),a
    ret
square:
    add a,a
    ld e,a
    ld d,0
    ld hl,distSquares
    add hl,de
    ld e,(hl)
    inc hl
    ld d,(hl)
    ex de,hl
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
    ld a,0FFh
    ld (hudText.pattern+1),a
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
    IF !HAS_COLOR_BG
    ld a,0FFh
    ld (hudText.pattern+1),a
    ENDIF
    ld a,b
    call colorForPlayer
    jp .name
.inactive:
    IF !HAS_COLOR_BG
    ld a,0EEh
    ld (hudText.pattern+1),a
    ENDIF
    ld a,INACTIVE_INK
    call setSkyInk
.name:
    push hl
    ld de,panelName
    call hudText
    pop hl
    ld l,8
    push hl
    ld de,weaponName
    call hudText
    pop hl
    ld l,16
    pop de
    jp hudText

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
    call colorForPlayer
    HUD_AT (SCREEN_COLUMNS-WINNER_WIDTH)/2,(SCREEN_HEIGHT-8)/2
    ld de,winnerName
    jp .print
.draw:
    COLOR HUD_COLOR
    HUD_AT (SCREEN_COLUMNS-DRAW_WIDTH)/2,(SCREEN_HEIGHT-8)/2
    ld de,drawLabel
.print:
    call hudText
    ld b,35
.pause:
    push bc
    call frameBegin
    call frameWait
    pop bc
    dec b
    jp nz,.pause
    jp newRound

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
weaponName: DB "WEAPON: GUN",0
PANEL_WIDTH = $-weaponName-1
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
