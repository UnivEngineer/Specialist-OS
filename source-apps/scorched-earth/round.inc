; Пересечение круга взрыва с прямоугольником корпуса 8×4. Координаты
; танка берутся до осыпания. DX и DY — расстояния до ближайшей точки корпуса.
blastHits:
    ld a,(ringRadius)
blastAt:
    ld (.width+1),a
    ld (.radius+1),a
    ld a,(playerNumber)
    or a
    ret z
    ld hl,deadMask
    and (hl)
    ret nz
    call tankLeftX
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
.width: ld a,0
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
.radius: ld a,0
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
    ld hl,hitBits
    ld a,(playerNumber)
    or (hl)
    ld (hl),a
    jp damageBlast
; Снять погибший танк с проверки опоры и перерисовки поверх сферы.
; При прямом ударе сразу убрать весь силуэт. Оставить в очереди только
; более мощный заряд. Вход — активная запись, все регистры меняются.
markTankHit:
    xor a
    ld (needsSeat),a
    ld hl,deadMask
    ld a,(playerNumber)
    or (hl)
    ld (hl),a
    ld a,(directHit)
    ld hl,playerNumber
    cp (hl)
    ret nz
    call eraseTank
    call currentStock
    jp z,.skip
    ld a,c
    or a
    ld b,76
    jp z,.compare
    cp 2
    jp z,.heavy
    cp 9
    jp nz,.skip
.heavy:
    ld b,38
.compare:
    ld a,(ringRadius)
    cp b
    jp nc,.skip
    ld a,(playerNumber)
    ld hl,primed
    or (hl)
    ld (hl),a
    ld a,2
    ld (fuseTicks),a
    ret
.skip:
    ld hl,spentMask
    ld a,(playerNumber)
    or (hl)
    ld (hl),a
    ret
primed: DB 0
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
; Вывести обе таблички. Вход: активный танк и запас обоих игроков.
; Выход: порядок записей сохранён, AF/BC/DE/HL меняются.
drawPanels:
    call playerColor
    call drawPanel
    call swapTanks
    ld a,INACTIVE_INK
    call setPanelInk
    call drawPanel
    jp swapTanks

; Вход HL=строка, DE=приёмник, B=длина. Выход HL и DE за строкой,
; B=0, AF меняется.
copyPanelText:
    ld a,(hl)
    ld (de),a
    inc hl
    inc de
    dec b
    jp nz,copyPanelText
    ret

; Сформировать строку из 13 знаков. В магазине заряды выдаются пачкой
; до пяти, бесконечный запас занимает те же две позиции, что и «5x».
panelLoadout:
    call currentStock
    ld hl,INFINITY_LEFT+256*INFINITY_RIGHT
    cp 255
    jp z,.name
    add a,'0'
    ld l,a
    ld h,'x'
.name:
    ld (panelWeapon),hl
    ld a,' '
    ld (panelWeapon+2),a
    ld a,(weaponIndex)
    call itemName
    inc hl
    inc hl
    ld de,panelWeapon+3
    ld b,10
    call copyPanelText
    ld a,(playerNumber)
    cp 2
    ret nz
    ; Сдвинуть короткое имя вправо, сохраняя край у борта экрана.
.align:
    ld hl,panelWeapon+12
    ld a,(hl)
    cp ' '
    ret nz
    ld b,12
.shift:
    dec hl
    ld a,(hl)
    inc hl
    ld (hl),a
    dec hl
    dec b
    jp nz,.shift
    ld (hl),' '
    jp .align

; Вход: текущая запись танка, цвет уже выставлен. Выход: три строки HUD,
; запас в порядке 1..9, 0 с подчёркиванием выбора. AF/BC/DE/HL меняются.
drawPanel:
    ld a,(playerNumber)
    call wallet
    add a,'0'
    ld (panelName+7),a
    call formatCash
    call panelLoadout
    ld hl,panelGear
    ld a,(tankChute)
    ld b,ICON_BASE+9
    call .gear
    ld a,(shield)
    inc b
    call .gear
    ld a,(computer)
    ld b,ICON_BASE+12
    call .gear
    ld de,panelStock
    ld a,1
.slot:
    call stock
    ld a,(hl)
    ld b,ICON_BASE
    call .icon
    ld (de),a
    inc de
    ld a,c
    or a
    jp z,.print
    inc a
    cp 10
    jp c,.slot
    xor a
    jp .slot
.print:
    ld a,(health)
    call formatDecimal
    ld a,(playerNumber)
    cp 2
    jp z,.right
    ld hl,digits
.leftHP:
    ld a,(hl)
    cp ' '
    jp nz,.left
    ld a,(digits+1)
    ld (hl),a
    ld a,(digits+2)
    ld (digits+1),a
    ld a,' '
    ld (digits+2),a
    jp .leftHP
.left:
    HUD_AT 0,0
    ld de,panelName
    call panelText
    HUD_AT 10,0
    ld de,cashLabel
    call panelText
    HUD_AT 20,0
    ld de,panelGear
    call panelText
    HUD_AT 0,HINT_Y
    ld de,digits
    call panelText
    HUD_AT 0,WEAPON_Y
    ld de,panelWeapon
    call panelText
    HUD_AT 13,WEAPON_Y
    jp .slots
.right:
    HUD_AT 40,0
    ld de,panelName
    call panelText
    HUD_AT 33,0
    ld de,cashLabel
    call panelText
    HUD_AT 25,0
    ld de,panelGear
    call panelText
    HUD_AT 45,HINT_Y
    ld de,digits
    call panelText
    HUD_AT 35,WEAPON_Y
    ld de,panelWeapon
    call panelText
    HUD_AT 25,WEAPON_Y
.slots:
    ld de,panelStock
    call panelText
    ; Пустая строка под рисунком даёт фон и при инверсии на туче STD.
    dec h
    ld l,WEAPON_Y+7
    ld a,(hl)
    inc l
    ld b,10
.clear:
    ld (hl),a
    dec h
    dec b
    jp nz,.clear
    ld a,(weaponIndex)
    or a
    jp nz,.index
    ld a,10
.index:
    add a,h
    ld h,a
    ld a,(hl)
    xor 07Eh
    ld (hl),a
    ; К концу отрисовки ВИ53 уже принял начальное значение счётчика.
    jp alarmPoll
.gear:
    ld c,a
    call .icon
    ld (hl),a
    inc hl
    ret
.icon:
    or a
    ld a,' '
    ret z
    ld a,c
    add a,b
    ret

;---------------------------------------------------------------------------
; Завершить раунд. Вход: A=маска погибших 1/2/3, поле после осыпания.
; Выход: выплаты учтены в момент урона. После показа
; результата в центре экрана переходит на новую карту. Все регистры меняются.
;---------------------------------------------------------------------------
roundResult:
    push af
    call drawPanels
    pop af
    cp 3
    jp z,.draw
    xor 3
    push af
    add a,'0'
    ld (winnerName+7),a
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
    jp nextMap

;---------------------------------------------------------------------------
; skipMap (ZXCV) оставляет ход за текущим игроком. Вход: прицеливание
; с убранным прогнозом. nextMap принимает A=номер начинающего игрока 1/2.
; Выход через newRound. Выбор оружия и установленное снаряжение обоих
; игроков переходят на новую карту. Все регистры и флаги меняются.
;---------------------------------------------------------------------------
skipMap:
    call toneStop
    ld a,(playerNumber)
nextMap:
    ld (roundStarter),a
    ld a,(playerNumber)
    cp 2
    call z,swapTanks
    ld a,(weaponIndex)
    ld (initialTanks+weaponIndex-tankPage),a
    ld a,(otherTank+weaponIndex-tankPage)
    ld (initialTanks+TANK_SIZE+weaponIndex-tankPage),a
    ld a,(tankChute)
    ld (initialTanks+tankChute-tankPage),a
    ld a,(otherTank+tankChute-tankPage)
    ld (initialTanks+TANK_SIZE+tankChute-tankPage),a
    ld hl,(shield)
    ld (initialTanks+shield-tankPage),hl
    ld hl,(otherTank+shield-tankPage)
    ld (initialTanks+TANK_SIZE+shield-tankPage),hl
    ld a,(computer)
    ld (initialTanks+computer-tankPage),a
    ld a,(otherTank+computer-tankPage)
    ld (initialTanks+TANK_SIZE+computer-tankPage),a
    jp newRound

roundStarter: DB 1

deadMask:   DB 0
panelName:  DB "PLAYER 1",0
panelWeapon: DB "1x           ",0
panelGear:  DB "   ",0
panelStock: DS 11
winnerName: DB "PLAYER 1 WIN!",0
WINNER_WIDTH = $-winnerName-1
drawLabel:  DB "DRAW",0
DRAW_WIDTH = $-drawLabel-1
