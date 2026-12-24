;---------------------------------------------------------------------------
; Кошельки и арсеналы принадлежат игрокам всю партию. 255 = без лимита.
; Вход stock: A=слот 0..9. Выход: HL=счётчик, C=слот, AF/B меняются.
;---------------------------------------------------------------------------
stock:
    ld c,a
    ld b,0
    ld a,(playerNumber)
    ld hl,stockOne
    cp 2
    jp nz,.add
    ld hl,stockTwo
.add:
    add hl,bc
    ret
stockOne: DB 0,255,0,0,0,0,0,0,0,0
stockTwo: DB 0,255,0,0,0,0,0,0,0,0
cashOne:  DW 0
cashTwo:  DW 0
attacker: DB 0
munition: DB 1
directHit: DB 0
rebounded: DB 0
rewardCount: DB 0
rewardTop:   DB 0

;---------------------------------------------------------------------------
; QWER. Вход: активный танк при прицеливании, прогноз уже скрыт.
; Выход через showAim. Личный запас и снаряжение меняются местами с
; резервом до следующего QWER. Здоровье, деньги и прицел сохраняются,
; угол при возврате с лазера ограничивается выбранным оружием.
; Все регистры и флаги меняются.
;---------------------------------------------------------------------------
toggleArsenal:
    call eraseTank
    ld a,(playerNumber)
    cp 2
    ld de,spareOne
    jp nz,.swap
    ld de,spareTwo
.swap:
    xor a
    call stock
    ld b,10
    call swapBytes
    ld hl,shield
    ld b,3                     ; Щит, его прочность и компьютер.
    call swapBytes
    ld hl,tankChute
    ld b,1
    call swapBytes
    ld a,(shieldPower)
    inc a
    jp nz,.restore
    ld a,1                     ; При каждом включении начинаем с ABSORB.
    ld (shield),a
    ld a,(weaponIndex)
    ld (de),a
    jp .redraw
.restore:
    ld a,(de)
    ld (weaponIndex),a
.redraw:
    call boltSound
    call drawTank
    ld a,(weaponIndex)
    call selectWeapon
    jp showAim

; Десять запасов, щит, прочность, компьютер, парашют и прежний выбор.
spareOne: DS 10,255
          DB 1,255,1,1,0
spareTwo: DS 10,255
          DB 1,255,1,1,0
    ASSERT shieldPower == shield+1 && computer == shield+2

;---------------------------------------------------------------------------
; ASDF. Вход: playerNumber=1/2, идёт прицеливание.
; Выход через controlIdle. Баланс и панель игрока обновлены, прогноз
; и очередь выплат сохраняются. Все регистры и флаги меняются.
;---------------------------------------------------------------------------
bonusCash:
    ld a,(playerNumber)
    call wallet
    ld de,1000
    call creditCash
    call saveCash
    call boltSound
    call playerColor
    call drawPanel
    jp controlIdle

; Вход: активный танк. Выход: записаны владелец, заряд, очищен список выплат. AF/DE/HL меняются.
beginAttack:
    ld a,(playerNumber)
    ld (payCash.turn+1),a
    xor a
    ld (rewardCount),a
    ld a,(shieldPower)
    inc a
    jp z,attackOwner
    xor a
    ld (computer),a
attackOwner:
    xor a
    ld (directHit),a
    ld a,(playerNumber)
    ld (attacker),a
    ld a,(weaponIndex)
    ld (munition),a
    ret

;---------------------------------------------------------------------------
; Вход: активный танк. currentStock возвращает HL=слот, A=запас, Z при нуле.
; spendRound списывает заряд, сохраняя выбор даже при пустом магазине.
; Выход: DE сохранён, AF/BC/HL меняются. Запас 255 не расходуется.
;---------------------------------------------------------------------------
currentStock:
    ld a,(weaponIndex)
    call stock
    ld a,(hl)
    or a
    ret
spendRound:
    call currentStock
    ret z
    inc a
    ret z
    dec (hl)
    ret

;---------------------------------------------------------------------------
; Вход HL=запись цели, B=строка контакта, pixelX=абсцисса.
; Выход speedX/Y отражены относительно касательной. Все регистры меняются.
; Матрица (C,S / S,−C) в масштабе 64 уже учитывает потерю энергии. Слева S меняет знак.
reflectVelocity:
    ld a,(hl)
    add a,a
    add a,a
    add a,a
    add a,(4-8*SCREEN_FIRST_PAGE) & 255
    ld e,a
    ld a,(pixelX)
    sub e                      ; Разность мала даже при переходе через X=256.
    push af
    jp nc,.right
    cpl
.right:
    and 3
    ld e,a
    inc hl
    ld a,b
    sub (hl)
    add a,6
    jp z,.top
    add a,3                    ; За четырьмя парами вершины идут боковые строки.
    ld e,a
.top:
    ld a,e
    add a,a
    ld e,a
    ld d,0
    ld hl,shieldReflection
    add hl,de
    ld c,(hl)
    inc hl
    pop af
    ld a,(hl)
    jp nc,.coeff
    cpl
    inc a
.coeff:
    ld b,a
    call .component
    push hl
    ld a,c
    ld c,b
    cpl
    inc a
    ld b,a
    call .component
    ld (speedY),hl
    pop hl
    ld (speedX),hl
    ret

; HL = (C × speedX + B × speedY + 32) >> 6. BC сохраняется.
.component:
    ld hl,(speedX)
    ld a,c
    call .product
    push hl
    ld hl,(speedY)
    ld a,b
    call .product
    pop de
    add hl,de
    ld de,32
    add hl,de
    jp integerPart

; Знаковый коэффициент A от −64 до 64. Вызывается только при рикошете.
.product:
    or a
    jp p,.positive
    cpl
    inc a
    push af
    call negHL
    pop af
.positive:
    ex de,hl
    ld hl,0
    or a
    ret z
.loop:
    add hl,de
    dec a
    jp nz,.loop
    ret

;---------------------------------------------------------------------------
; Проверить отражение после контакта с танком.
; Вход: A=номер цели, B=строка, munition=тип снаряда, speedX/Y в Q10.6.
; Выход: без CF — попадание, с CF и Z — рикошет, обновлены скорость,
; координаты, дуга и заряд цели. С CF и NZ — снаряд остановлен, A=2.
; Прогноз не тратит заряд. B сохранён, AF/C/DE/HL меняются.
;---------------------------------------------------------------------------
tankContact:
    ld c,a
    ld a,(preview)
    or a
    ret nz
    ld a,(munition)
    or a
    jp z,.hit
    cp WPN_LASER
    jp z,.hit
    ld hl,shield
    ld a,(playerNumber)
    cp c
    jp z,.check
    ld hl,otherTank+shield-tankPage
.check:
    ld a,(hl)
    cp 2
    jp nz,.hit
    ; Взрыв катящегося ROLLER на дуге наносит урон по расстоянию.
    ; Отскока нет, поэтому прочность REFLECT сохраняется.
    ld a,(rolling)
    or a
    ret nz
    inc hl
    ld a,(hl)
    cp 255
    jp nz,.spend
    ; В штиль при Vy=1 и Vx=0..1 округление возвращает снаряд в тот же
    ; пиксель с прежней скоростью. Бессрочный REFLECT гасит такой остаток.
    ld a,(wind)
    or a
    jp nz,.charged
    push hl
    ld hl,(speedX)
    ld a,l
    and 0FEh
    or h
    ld hl,(speedY)
    dec hl
    or h
    or l
    pop hl
    jp nz,.charged
    ld a,2
    or a
    scf
    ret
.spend:
    sub 50
    ld (hl),a
    jp nz,.charged
    dec hl
    ld (hl),a
    inc hl
.charged:
    dec hl
    push bc
    push hl
    ld de,tankPage-shield
    add hl,de
    ld a,(hl)
    ld (shieldPass),a
    call reflectVelocity
    pop hl
    call shieldUpdate
    call reflectSound
    pop bc
    ld hl,(pixelX)
    call toFixed
    ld (shotX),hl
    ld a,1
    ld (rebounded),a
    ld l,b
    ld h,0
    ld (pixelY),hl
    call toFixed
    ld (shotY),hl
    xor a
    ld (chuteState),a
    scf                        ; Z и CF вместе завершают кадр точно на щите.
    ret
.hit:
    ld a,c
    ld (directHit),a
    or a
    ret

;---------------------------------------------------------------------------
; Вход damageBlast: проверенное пересечение, B,C — расстояния до корпуса,
; ringRadius — конечный радиус. Вход damageTank: A=урон броне (1..100).
; Выход: обновлены щит, HP, деньги и маска гибели активного танка.
; Поглощённый урон не оплачивается. Все регистры и флаги меняются.
;---------------------------------------------------------------------------
damageBlast:
    ld a,(circleY)
    ld hl,ringRadius
    sub (hl)
    jp nc,.top
    xor a
.top:
    ld (rewardTop),a
    ld a,(directHit)
    ld hl,playerNumber
    cp (hl)
    ld a,100
    jp z,.absorb
    ld a,b
    cp c
    jp nc,.range
    ld a,c
.range:
    ld b,a
    ld a,(ringRadius)
    sub b
    add a,a
    add a,10
    cp 100
    jp c,.absorb
    ld a,100
.absorb:
    ld b,a
    ld a,(shield)
    dec a
    jp nz,.pass
    ld a,(munition)
    or a
    jp z,.pass
    cp WPN_LASER
    jp z,.pass
    cp WPN_NAPALM
    jp z,.pass
    ; Любой урон взрыва чётный. В счёт попадает только остаток после щита.
    ld a,b
    rrca
    ld b,a
    ld hl,shieldPower
    ld a,(hl)
    cp 255
    jp z,.safe
    sub b
    jp c,.overflow
    ld (hl),a
    jp nz,.safe
    ld (shield),a
    call eraseShield
.safe:
    ld a,1
    ld (protectedFall),a
    ret
.overflow:
    ld b,a
    ld hl,0
    ld (shield),hl
    push bc
    call eraseShield
    pop bc
    xor a
    sub b
    add a,a
    jp damageTank
.pass:
    ld a,b
damageTank:
    ld hl,health
    cp (hl)
    jp c,.apply
    ld a,(hl)
.apply:
    ld b,a
    ld a,(hl)
    sub b
    ld (hl),a
    push bc
    call z,markTankHit
    pop bc
    ld a,(attacker)
    or a
    ret z
    call wallet
    ld a,(playerNumber)
    ld c,a
    ld a,(attacker)
    cp c
    jp nz,.credit
    ld a,(health)
    or a
    ret nz
    ld de,-50
    add hl,de
    jp c,payCash
    ld hl,0
    jp payCash
.credit:
    push hl
    ld a,(health)
    or a
    jp nz,.add
    ld a,(directHit)
    cp c
    ld a,100
    jp nz,.bonus
    add a,100
.bonus:
    ld e,a
    ld d,0
    add hl,de
.add:
    ld e,b
    ld d,0
    call creditCash
    call payCash
    pop de
    ld a,l
    sub e
    ld l,a
    ld a,h
    sbc a,d
    ld h,a
    or l
    ret z
    jp addReward

;---------------------------------------------------------------------------
; Вход: HL=баланс с возможной премией за уничтожение (0..10199),
; DE=прибавка 0..1000. Выход: HL=min(9999, HL+DE), BC сохранён,
; AF и DE меняются. Запись баланса выполняет вызывающая процедура.
;---------------------------------------------------------------------------
creditCash:
    add hl,de
    ld de,-10000
    push hl
    add hl,de
    pop hl
    ret nc
    ld hl,9999
    ret

; Изменить баланс в момент попадания или падения, не затрагивая остальные
; поля панели. Вход и выход HL=новая сумма. AF/BC/DE меняются. При детонации
; владельцем выплаты может оказаться игрок с неактивной панелью.
payCash:
    call saveCash
    push hl
    call formatCash
    ld a,(attacker)
    cp 2
    HUD_AT 10,0
    jp nz,.ink
    ld h,SCREEN_FIRST_PAGE+33
.ink:
.turn: cp 1
    jp z,.active
    ld a,INACTIVE_INK
    call setPanelInk
    jp .print
.active:
    call colorForPlayer
.print:
    ld de,cashLabel
    call panelText
    pop hl
    ret

saveCash:
    ld (cashOne),hl
    ret

; Вход A=игрок, выход HL=баланс, saveCash привязан к нему. AF/DE меняются.
wallet:
    ld hl,cashOne
    cp 2
    jp nz,.load
    ld hl,cashTwo
.load:
    ld (saveCash+1),hl
    ld e,(hl)
    inc hl
    ld d,(hl)
    ex de,hl
    ret

;---------------------------------------------------------------------------
; Вход HL=сумма. Выход cashLabel содержит пять знаков с долларом
; перед первой значащей цифрой. Меняются все регистры.
formatCash:
    ld de,cashLabel+1
    call moneyText
    ld hl,cashLabel
    ld b,3
.next:
    ld (hl),' '
    inc hl
    ld a,(hl)
    cp '0'
    jp nz,.dollar
    dec b
    jp nz,.next
    inc hl
.dollar:
    dec hl
    ld (hl),'$'
    ret
cashLabel: DB "     ",0

; HL=0..9999, DE=поле из четырёх символов. Все регистры меняются.
moneyText:
    ld bc,-1000
    call .digit
    ld bc,-100
    call .digit
    ld bc,-10
    call .digit
    ld a,l
    add a,'0'
    ld (de),a
    ret
.digit:
    ld a,'0'-1
.count:
    inc a
    add hl,bc
    jp c,.count
    ld (de),a
    inc de
    ld a,l
    sub c
    ld l,a
    ld a,h
    sbc a,b
    ld h,a
    ret

;---------------------------------------------------------------------------
; Окно магазина. Цифры выбирают строку, стрелки обходят весь список.
; Вход shop/inventory: активный танк, прицел снят. shopSelected принимает
; A=0 для магазина, 1 для инвентаря. Пока окно открыто, circlePages хранит
; строки экрана, circleMasks — цвета. Выход в меню или прицеливание.
; Меняются арсенал, деньги, снаряжение, все регистры и флаги.
;---------------------------------------------------------------------------
shop:
    xor a
    jp shopSelected
inventory:
    ld a,1
shopSelected:
    ld (packMode),a
    or a
    jp z,.current
    call currentStock
    ld a,1
    jp z,.selected
.current:
    ld a,(weaponIndex)
.selected:
    ld (item),a
    call windowOpenSound
    call windHide
    call playerColor
    ld a,(playerNumber)
    call clearAim
.box:
    HUD_AT 5,28
    ld bc,38*256+200
    ld a,HUD_COLOR
    call menuBox
    ; Во время покупок страницы полёта свободны. Запоминаем Y и цвет строк.
    ld hl,circleMasks
    ld b,14
.reset:
    ld (hl),255
    inc l
    dec b
    jp nz,.reset
.refresh:
    call drawPanels
.balance:
    ld a,(playerNumber)
    call wallet
    add a,'0'
    ld (shopHeader+7),a
    call formatCash
    ld hl,cashLabel
    ld de,shopHeader+10
    ld b,5
    call copyPanelText
    HUD_AT 7,36
    ld a,HINT_INK
    SET_INK
    ld de,shopHeader
    call hudText
    ld a,(packMode)
    or a
    jp z,.table
    HUD_AT 23,36
    ld de,packHeader
    call hudText
.table:
    call .help
    ld a,50
    ld (nextY),a
    ld a,1
    ld (row),a
.next:
    call alarmPoll
    ld a,(packMode)
    or a
    jp z,.include
    call .ownedCount
    or a
    jp z,.skip
.include:
    ld a,(row)
    ld l,a
    ld h,HIGH circlePages
    ld a,(nextY)
    ld (hl),a
    add a,11
    ld (nextY),a
    call .checkItem
.skip:
    ld a,(row)
    ld de,nextItem
    call .step
    ld (row),a
    cp 1
    jp nz,.next
    jp .wait
.drawItem:
    ld h,HIGH circleMasks
    ld l,a
    ld (hl),255                ; Перенос курсора затрагивает и серые строки.
.checkItem:
    ld a,(packMode)
    or a
    jp nz,.active
    ld a,(row)
    call .quote
    ld a,INACTIVE_INK | (HUD_COLOR & 15)
    jp c,.ink
.active:
    ld a,(row)
    ld hl,item
    cp (hl)
    ld a,SHOP_INK
    jp nz,.ink
    ld a,HINT_INK
.ink:
    ld b,a
    ld a,(row)
    ld l,a
    ld h,HIGH circleMasks
    ld a,b
    cp (hl)
    jp nz,.changed
    ld a,(item)
    cp l
    ret nz
.changed:
    ld (hl),b
    push bc
    ld b,l
    ld h,HIGH circlePages
    ld l,(hl)
    ld h,SCREEN_FIRST_PAGE+6
    ld a,(item)
    cp b
    ld de,blankCursor
    jp nz,.cursor
    ld de,shopCursor
.cursor:
    ld a,HINT_INK
    SET_INK
    call hudText
    pop bc
    push hl
    ld a,b
    SET_INK
    ld a,(row)
    call itemName
    ex de,hl
    pop hl
    push hl
    ; В окне оставляем по пустой полосе слева и справа от значка.
    ld b,1
    call boundedText
    inc h
    ld b,1
    call boundedText
    inc h
    ld b,10
    call boundedText
    ld a,(packMode)
    or a
    jp nz,.stock
    ld h,SCREEN_FIRST_PAGE+23
    call .column
    ld h,SCREEN_FIRST_PAGE+33
    call .column
.stock:
    call .ownedCount
    jp .amount
.column:
    ex de,hl
    ld c,(hl)
    inc hl
    ld b,(hl)
    inc hl
    push hl
    ex de,hl
    ld d,b
    ld e,c
    call hudText
    pop de
    ret
.ownedCount:
    ld a,(row)
    call itemInfo
    ld a,(row)
    cp 10
    jp c,.normal
    ld a,(shieldPower)
    cp 255
    ret z
    ld a,(row)
    cp 10
    jp nz,.gear
    xor a
    sub (hl)                   ; Флаг купола 0/1 в колонке Own означает 0/∞.
    ret
.gear:
    cp 13
    jp nc,.normal
    sub 10
    cp (hl)
    ld a,0
    ret nz
    inc a
    ret
.normal:
    ld a,(hl)
    ret
.amount:
    cp 255
    ld de,forever
    jp z,.print
    call formatDecimal
    ld de,digits
.print:
    pop hl
    ld h,SCREEN_FIRST_PAGE+37
    jp hudText
.wait:
    call menuKey
    cp KEY_EXIT
    jp z,.back
    cp 13
    jp z,.buy
    cp 'I'
    jp z,.close
    cp ' '
    jp z,.buy
    cp KEY_UP
    jp z,.up
    cp KEY_DOWN
    jp z,.down
    sub '0'
    cp 10
    jp nc,.wait
    ld hl,packMode
    ld b,(hl)
    dec b
    jp nz,.move
    call stock
    ld a,(hl)
    or a
    jp nz,.quick
    call rejectSound
    jp .wait
.quick:
    ld a,c
    ld (item),a
    jp .equip
; Номера слотов совпадают с клавишами. Порядок на экране — 1..9, 0, снаряжение.
.up:
    ld de,prevItem
    jp .walk
.down:
    ld de,nextItem
.walk:
    ld a,(item)
.seek:
    call .step
    ld hl,packMode
    ld b,(hl)
    dec b
    jp nz,.move
    ld b,a
    ld a,(shieldPower)
    inc a
    ld a,b
    jp z,.move
    cp 10
    jp nc,.seek
    call stock
    ld a,(hl)
    or a
    ld a,c
    jp z,.seek
    jp .move
.step:
    ld l,a
    ld h,0
    add hl,de
    ld a,(hl)
    ret
.move:
    ld hl,item
    cp (hl)
    call nz,cursorSound
    ld b,(hl)
    ld (hl),a
    ld a,b
    ld (row),a
    call .drawItem
    ld a,(item)
    ld (row),a
    call .drawItem
    call .help
    jp .wait
.help:
    HUD_AT 7,207
    ld a,(packMode)
    or a
    ld de,shopHelp
    jp z,.helpInk
    ld de,packHelp
.helpInk:
    ld a,HUD_COLOR
    SET_INK
    jp hudText
; A=строка. При отказе CF=1 и DE=сообщение. При успехе CF=0,
; Z для покупки с остатком в HL, NZ для выбора из запаса.
.quote:
    push af
    call itemInfo
    ld b,(hl)
    pop af
    ld c,a
    ld a,b
    or a
    jp z,.price
    ld a,c
    cp 10
    jp nc,.busy
.available:
    ld a,1
    or a
    ret
.busy:
    ld a,(shieldPower)
    cp 255
    jp z,.available
    ld de,slotBusy
    scf
    ret
.price:
    ld a,(playerNumber)
    call wallet
    push hl
    ld a,c
    ld hl,prices
    call weaponPointer
    ex de,hl
    pop hl
    ld a,l
    sub e
    ld l,a
    ld a,h
    sbc a,d
    ld h,a
    ld de,noCredit
    ret c
    xor a
    ret
.buy:
    ld a,(item)
    call .quote
    jp c,.message
    jp nz,.equip
    call saveCash
    ld a,(item)
    call itemInfo
    ld a,(item)
    ld de,quantities
    add a,e
    ld e,a
    jp nc,.read
    inc d
.read:
    ld a,(de)
    ld (hl),a
    ld a,(item)
    sub 11
    cp 2
    jp nc,.owned
    ld a,250
    ld (shieldPower),a
.owned:
    ld a,(item)
    cp 10
    jp c,.equip
    call boltSound
    jp .refresh
.equip:
    ld a,(item)
    sub 10
    jp c,.weapon
    dec a
    cp 2
    jp nc,.owned
    inc a
    ld (shield),a
    jp .owned
.weapon:
    ld hl,weaponIndex
    ld a,(item)
    cp (hl)
    call z,weaponSound           ; Повторная установка, включая покупку новой пачки.
    ld a,(item)
    call selectWeapon
    jp .balance
.message:
    push de
    call rejectSound
    pop de
    HUD_AT 7,207
    ld a,HINT_INK
    SET_INK
    call hudText
    jp .wait
.back:
    ld a,(menuChoice)
    or a
    jp z,.close
    call restoreField
    jp mainMenu
.close:
    call restoreField
    jp showTurn

; A=строка. Выход HL=запас оружия или активный предмет. AF/BC меняются.
itemInfo:
    cp 10
    jp c,stock
    ld hl,tankChute
    ret z
    ld hl,computer
    cp 13
    ret z
    ld hl,shield
    ret
restoreField:
    call windowCloseSound
    ld h,SCREEN_FIRST_PAGE+5
    ld d,SCREEN_FIRST_PAGE+42
    ld bc,28*256+227
    call paintRect
redrawBoth:
    call drawTank
    call swapTanks
    call drawTank
    jp swapTanks
    IF HAS_COLOR_BG
SHOP_INK = 0B1h
    ELSE
SHOP_INK = HUD_COLOR
    ENDIF
packMode:   DB 0
nextY:      DB 0
packHeader: DB "Inventory   ",0
packHelp:   DB "Enter/Space equip        Esc back",0
item: DB 0
row: DB 0
nextItem:   DB 10,2,3,4,5,6,7,8,9,0,11,12,13,1
prevItem:   DB 9,13,1,2,3,4,5,6,7,8,0,10,11,12
prices:     DW 1000,0,100,100,200,200,200,200,500,500,200,100,200,500
quantities: DB 1,255,5,255,255,5,5,255,5,1,1,1,2,1
shopHeader: DB "Player 1  $0000 Price   Pack  Own",0
shopHelp:   DB "Enter/Space buy or equip Esc back",0
slotBusy:   DB "Slot occupied           ",0
shopCursor: DB ">",0
blankCursor: DB " ",0
noCredit:   DB "Need more cash          ",0
forever:    DB " ",INFINITY_LEFT,INFINITY_RIGHT,0
; Вход A=слот 0..13. Выход HL=запись длиной 16 байт, меняются BC и флаги.
itemName:
    ld l,a
    ld h,0
    DUP 4
    add hl,hl
    EDUP
    ld bc,weaponNames
    add hl,bc
    ret
priceFree: DB " Free",0
price100:  DB " $100",0
price200:  DB " $200",0
price500:  DB " $500",0
price1000: DB "$1000",0
packAll = forever+1
pack5:     DB " 5",0
pack1:     DB " 1",0
weaponNames:
buy0:  DB "0",ICON_BASE+0, "Nuke      "
       DW price1000,  pack1
buy1:  DB "1",ICON_BASE+1, "Shell     "
       DW priceFree,  packAll
buy2:  DB "2",ICON_BASE+2, "Heavy     "
       DW price100,   pack5
buy3:  DB "3",ICON_BASE+3, "Scatter   "
       DW price100,   packAll
buy4:  DB "4",ICON_BASE+4, "Napalm    "
       DW price200,   packAll
buy5:  DB "5",ICON_BASE+5, "Cluster   "
       DW price200,   pack5
buy6:  DB "6",ICON_BASE+6, "Roller    "
       DW price200,   pack5
buy7:  DB "7",ICON_BASE+7, "Laser     "
       DW price200,   packAll
buy8:  DB "8",ICON_BASE+8, "MLRS      "
       DW price500,   pack5
buy9:  DB "9",ICON_BASE+9, "Chute Bomb"
       DW price500,   pack1
buy10: DB " ",ICON_BASE+10,"Tank chute"
       DW price200,   packAll
buy11: DB " ",ICON_BASE+11,"Absorb    "
       DW price100,   pack1
buy12: DB " ",ICON_BASE+12,"Reflect   "
       DW price200,   pack1
buy13: DB " ",ICON_BASE+13,"Computer  "
       DW price500,   pack1
    ASSERT $-weaponNames == 14*16
;---------------------------------------------------------------------------
; Траектория до первого контакта. Пустые страницы окружности хранят адреса
; точек до смены прицела. Вход: активный танк. Выход: все регистры меняются.
;---------------------------------------------------------------------------
preview: DB 0
showPath:
    ld a,(computer)
    or a
    ret z
    ld a,(weaponIndex)
    cp WPN_LASER
    ret z
    call windHide
    ld a,1
    ld (preview),a
    ld hl,(muzzleX)
    ex de,hl
    ld a,(muzzleY)
    call shotInit
.frame:
    call windMove
    ld a,7                     ; Семь точек прогноза занимают примерно один кадр ветра.
    ld (.remaining+1),a
.loop:
    call alarmPoll
.remaining: ld a,0
    dec a
    ld (.remaining+1),a
    jp m,.frame
    call shotAdvance
    or a
    ret nz
    ld hl,(pixelY)
    ld a,h
    or a
    jp nz,.loop
    ld a,l
    cp HUD_END
    jp c,.loop
    call shotDraw
    xor a
    ld (shotVisible),a
    ld hl,preview
    ld e,(hl)
    inc (hl)
    ld d,HIGH circlePages
    ld hl,(shotAddr)
    ld a,h
    ld (de),a
    inc d
    ld a,l
    ld (de),a
    ld a,e
    cp 254
    jp c,.loop
    ret
hidePath:
    ld a,(preview)
    or a
    ret z
    call windHide
.back:
    call alarmPoll
    ld hl,preview
    dec (hl)
    jp z,redrawBoth
    ld e,(hl)
    ld d,HIGH circlePages
    ld a,(de)
    ld h,a
    inc d
    ld a,(de)
    ld l,a
    call paintByte
    jp .back

;---------------------------------------------------------------------------
; Записать выплату сразу при списании HP. Вход: HL=1..300, активна цель,
; rewardTop — верх вспышки либо высота посадки. Выход: запись Y, полоса,
; сумма LE до конца выстрела. При заполнении списка деньги уже начислены.
; Все регистры меняются. Записи в одной полосе разводятся по вертикали.
;---------------------------------------------------------------------------
addReward:
    push hl
    ld a,(tankPage)
    dec a
    cp SCREEN_FIRST_PAGE
    jp nc,.left
    ld a,SCREEN_FIRST_PAGE
.left:
    cp SCREEN_END_PAGE-4
    jp c,.right
    ld a,SCREEN_END_PAGE-4
.right:
    ld d,a
    ld a,(rewardTop)
    cp HUD_END+14
    jp nc,.height
    ld a,HUD_END+14
.height:
    sub 13
    ld e,a
    ld a,9
    jp p,.step
    ld a,-9
.step:
    ld (.shift+1),a
.retry:
    ld hl,rewards
    ld a,(rewardCount)
    cp (rewardLimit-rewards)/4
    jp nc,.full
    ld b,a
    or a
    jp z,.store
.scan:
    ld c,(hl)
    inc hl
    ld a,(hl)
    cp d
    jp nz,.next
    ld a,e
    sub c
    add a,8
    cp 17
    jp nc,.next
    ld a,c
.shift: add a,9
    ld e,a
    jp .retry
.next:
    inc hl
    inc hl
    inc hl
    dec b
    jp nz,.scan
.store:
    ld (hl),e
    inc hl
    ld (hl),d
    inc hl
    pop de
    ld (hl),e
    inc hl
    ld (hl),d
    ld hl,rewardCount
    inc (hl)
    jp drawRewards
.full:
    pop hl
    ret

;---------------------------------------------------------------------------
; Вход: список текущего выстрела. drawRewards повторяет надписи после осыпи,
; finishRewards после детонаций оставляет их до смены карты либо восстанавливает
; пейзаж и танки. Выход: все регистры и флаги меняются.
;---------------------------------------------------------------------------
finishRewards:
    call drawRewards
    ld a,(deadMask)
    or a
    ret nz
    ld a,(rewardCount)
    or a
    ret z
    ld b,13
.pause:
    push bc
    call frameBegin
    call frameWait
    pop bc
    dec b
    jp nz,.pause
    ld c,1
    call rewardList
    xor a
    ld (rewardCount),a
    jp redrawBoth
drawRewards:
    ld c,0
rewardList:
    ld a,(rewardCount)
    or a
    ret z
    ld b,a
    ld hl,rewards
.loop:
    ld e,(hl)
    inc hl
    ld d,(hl)
    inc hl
    push bc
    push hl
    ld a,c
    or a
    jp nz,.erase
    push de
    ld a,(hl)
    inc hl
    ld h,(hl)
    ld l,a
    ld de,reward
    call moneyText
    ld hl,reward+1
.trim:
    ld a,(hl)
    cp '0'
    jp nz,.plus
    inc hl
    jp .trim
.plus:
    dec hl
    ld (hl),'+'
    ex de,hl
    pop hl
    ld a,HINT_INK
    SET_INK
    call hudText
    jp .next
.erase:
    ex de,hl
    ld a,h
    add a,3
    ld d,a
    ld b,l
    ld a,l
    add a,7
    ld c,a
    call paintRect
.next:
    pop hl
    inc hl
    inc hl
    pop bc
    dec b
    jp nz,.loop
    ret
reward: DB "0000",0
