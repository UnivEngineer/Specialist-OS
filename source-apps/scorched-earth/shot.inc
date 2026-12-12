;---------------------------------------------------------------------------
; Выстрел из среза ствола. Координаты и скорости Q10.6, шесть малых шагов
; на видимый кадр. Гравитация +1/64 пикселя на малый шаг скорости за кадр.
; Траектория возвращает контакт вызывающему эффекту.
;---------------------------------------------------------------------------
; Вход DE=X, A=Y точки пуска. angleIndex/powerIndex задают скорость.
; Выход CF=1 при промахе; при попадании CF=0, DE=X, A=Y.
flyShot:
    push af
    push de
    call shotSound
    pop de
    pop af
    call shotInit
flightFrame:
    call frameBegin
    call windHide
    call advanceWeapon
    jp nz,flightEnd
    ld a,(splitArmed)
    cp 3
    jp nz,.draw
    call toneStop
    xor a
    ret
.draw:
    call drawDeployment
    call shotDraw
    call canopyDraw
    call windMove
    ld a,(deployNoise)
    or a
    jp nz,.splitNoise
    call frameWait
    jp .hide
.splitNoise:
    call frameNoiseWait
    xor a
    ld (deployNoise),a
.hide:
    call windHide
    call canopyErase
    call shotErase
    call eraseDeployment
    jp flightFrame
flightEnd:
    push af
    xor a
    ld (deployBurst),a
    ld (deployNoise),a
    call windHide
    call toneStop
    pop af
    cp 1
    jp z,.hit
    scf
    ret
.hit:
    ld hl,(impactX)
    ex de,hl
    ld a,(circleY)
    or a
    ret

; Подготовить полёт без звука и рисования. DE=X, A=Y точки пуска,
; angleIndex и powerIndex задают скорость. Выход — блок shotX длиной
; SHOT_STATE_BYTES, AF/BC/DE/HL меняются.
setLaunch:

    ld (launchY),a
    ex de,hl
    ld (launchX),hl
    ld (pixelX),hl
    call toFixed
    ld (shotX),hl
    ld a,(launchY)
    ld l,a
    ld h,0
    ld (pixelY),hl
    call toFixed
    ld (shotY),hl
    xor a
    ld (windFraction),a
    ret
shotInit:
    call setLaunch
    ld a,(angleIndex)
    cp 37
    jp nc,fineVelocity
    ld a,(angleFine)
    or a
    jp nz,fineVelocity
    ld a,(powerIndex)
    ld l,a
    ld h,0
    ld d,h
    ld e,l
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,de
    add hl,de
    add hl,de
    ld de,sineSpeed
    add hl,de
    push hl
    ld a,(angleIndex)
    sub 18
    ld d,0
    jp p,.right
    cpl
    inc a
    ld e,a
    add hl,de
    xor a
    sub (hl)
    ld l,a
    sbc a,a
    ld h,a
    jp .horizontal
.right:
    ld e,a
    add hl,de
    ld l,(hl)
    ld h,0
.horizontal:
    ld (speedX),hl
    pop hl
    ld a,18
    sub e
    ld e,a
    add hl,de
    xor a
    sub (hl)
    ld l,a
    sbc a,a
    ld h,a
    ld (speedY),hl
    xor a
    ld (windFraction),a
    ret

fineVelocity:
    ld a,(powerIndex)
    ld e,a
    ld d,0
    ld hl,powerSpeed
    add hl,de
    ld b,(hl)
aimVelocity:
    push bc
    call aimMagnitude
    pop bc
    push af
    cp 91
    jp c,.angle
    cpl
    add a,181                  ; Отразить угол вверх для таблицы синусов.
    or a                       ; CF=0 для луча ниже горизонта.
.angle:
    push af
    call .component
    ex de,hl
    pop af
    ld c,a
    ld a,0
    adc a,0
    ld (.up+1),a
    pop af
    ex de,hl
    call c,negHL
    ld (speedX),hl
    ld a,90
    sub c
    call .component
.up: ld a,0
    or a
    call nz,negHL
    ld (speedY),hl
    xor a
    ld (windFraction),a
    ret
.component:
    ld e,a
    ld d,0
    ld hl,degreeSine
    add hl,de
    ld e,(hl)
    ld hl,64
    push bc
    ; B хранит модуль скорости вызывающего обработчика.
    ld a,b
    or a
    jp z,.scaled
.mul:
    add hl,de
    dec b
    jp nz,.mul
.scaled:
    add hl,hl
    ld l,h
    ld h,0
    pop bc
    ret
negHL:
    xor a
    sub l
    ld l,a
    ld a,0
    sbc a,h
    ld h,a
    ret

; Продвинуть активный снаряд на кадр без ожидания и вывода. A=0/Z — полёт,
; 1/NZ — контакт (impactX/circleY), 2/NZ — выход за край. AF/BC/DE/HL меняются.
shotAdvance:
    ld b,6
.substep:
    push bc
    call stepShot
    pop bc
    or a
    ret nz
    dec b
    jp nz,.substep
    ld hl,(speedY)
    inc hl
    ld (speedY),hl
    call windAccelerate
    xor a
    ret

; Перевод целого в Q10.6. HL=0..383, выход HL, флаги меняются.
toFixed:
    DUP 6
    add hl,hl
    EDUP
    ret

; Целая часть знакового Q10.6 с округлением вниз. HL -> HL, AF меняется.
integerPart:
    ld a,h
    add hl,hl
    add hl,hl
    ld l,h
    rlca
    rlca
    and 3
    cp 2
    jp c,.positive
    or 0FCh
.positive:
    ld h,a
    ret

; Один шаг. A=0 полёт, 1 контакт (impactX/circleY), 2 уход за край.
; Сверяет промежуточную строку при падении на две точки за шаг. AF/BC/DE/HL меняются.
stepShot:
    ld hl,(speedX)
    ex de,hl
    ld hl,(shotX)
    add hl,de
    ld (shotX),hl
    call integerPart
    ld a,h
    cp HIGH SCREEN_WIDTH
    jp c,.xOk
    jp nz,.miss
    ld a,l
    cp LOW SCREEN_WIDTH
    jp nc,.miss
.xOk:
    ld (pixelX),hl
    ld hl,(pixelY)
    push hl
    ld hl,(speedY)
    ex de,hl
    ld hl,(shotY)
    add hl,de
    ld (shotY),hl
    call integerPart
    ld (pixelY),hl
    pop de
    ld a,h
    or a
    jp m,.air
    jp nz,.floor
    ld a,l
    cp HUD_END
    jp c,.air
    sub e
    cp 2
    jp nz,.current
    ld a,l
    dec a
    call testGround
    ret nz
.current:
    ld a,(pixelY)
    call testGround
    ret
.floor:
    ld a,255
    ld (circleY),a
    ld hl,(pixelX)
    ld (impactX),hl
    ld a,1
    ret
.air:
    xor a
    ret
.miss:
    ld a,2
    ret

; A=строка. Проверить пиксель X из pixelX. При столкновении A=1/NZ,
; impactX/circleY сохранены. При свободном небе A=0/Z. AF/DE/HL меняются.
testGround:
    cp HUD_END
    jp nc,.field
    xor a
    ret
.field:
    ld hl,(pixelX)
    ld d,h
    ld e,l
    ld hl,(launchX)
    ld b,a
    ld a,d
    cp h
    jp nz,.sample
    ld a,e
    cp l
    jp nz,.sample
    ld a,(launchY)
    cp b
    jp nz,.sample
    xor a                       ; Пиксель среза принадлежит стволу.
    ret
.sample:
    ex de,hl
    ld a,b
    call pixelAddress
    ld c,a
    ld a,h
    add a,MASK_OFFSET
    ld h,a
    ld a,c
    and (hl)
    jp nz,.hit
    ld a,h
    sub MASK_OFFSET
    ld d,a
.tanks:                         ; D=полоса экрана, B=Y, C=маска точки.
    ld a,(deadMask)
    ld hl,playerNumber
    and (hl)
    jp nz,.other
    ld hl,tankPage
    call .tank
    jp nz,.hit
.other:
    ld a,(deadMask)
    ld hl,otherTank+playerNumber-tankPage
    and (hl)
    jp z,.live
    xor a
    ret
.live:
    ld hl,otherTank
    call .tank
    ret z
.hit:
    ld hl,(pixelX)
    ld (impactX),hl
    ld a,b
    ld (circleY),a
    ld a,1
    or a
    ret

; HL=запись танка, D=экранная полоса, B=Y, C=маска пикселя. NZ=корпус/ствол.
; B/C/D сохранены. Сравнение с готовым рисунком ствола совпадает с видимым углом.
.tank:
    ld a,d
    sub (hl)
    inc a
    cp 3
    jp nc,.clear
    rlca
    rlca
    rlca
    rlca
    ld e,a
    inc hl
    ld a,(hl)
    sub b
    cp 10
    jp c,.barrel
    cp 252
    jp c,.clear
    push af
    push hl
    cpl
    ld l,a
    ld h,0
    ld a,e
    cp 16
    jp nz,.below
    push de
    ld de,tankHull
    add hl,de
    pop de
    ld a,c
    and (hl)
    jp z,.below
    pop hl
    pop af
    ld a,1
    or a
    ret
.below:
    pop hl
    pop af
    and 15
.barrel:
    or e
    push de
    ld d,a
    inc hl
    ld a,(hl)
    add a,9
    add a,a
    ld l,a
    ld h,0
    push bc
    ld bc,barrelTable
    add hl,bc
    ld a,(hl)
    inc hl
    ld h,(hl)
    ld l,a
    pop bc
.next:
    ld a,(hl)
    cp 255
    jp z,.absent
    inc hl
    cp d
    jp z,.test
    inc hl
    jp .next
.test:
    ld a,c
    and (hl)
    pop de
    ret
.absent:
    pop de
.clear:
    xor a
    ret

; Вход: pixelX в пределах экрана, pixelY знаковый. На поле рисуется белая точка,
; поверх интерфейса инвертируется бит. Выход: сохранены байт и цвет для снятия,
; shotVisible установлен для видимой строки. AF/BC/DE/HL меняются.
shotDraw:
    xor a
    ld (shotVisible),a
    ld hl,(pixelY)
    ld a,h
    or a
    ret nz
    ld a,l
    ld hl,(pixelX)
    call pixelAddress
    ld b,a
    ld (shotAddr),hl
    ld a,(hl)
    ld (underShot),a
    call shotUnderInk
    ld (underShotInk),a
    ld c,a
    ld a,(hl)
    or a
    jp nz,.invert              ; На декоре и буквах меняется только бит снаряда.
    ld a,c
    IF HAS_COLOR_BG
    and 15
    or SHOT_INK
    ELSE
    ld a,SHOT_INK
    ENDIF
    SET_INK
    ld a,b
    jp .write
.invert:
    ld a,c
    SET_INK
    ld a,b
    xor (hl)
.write:
    ld (hl),a
    ld a,1
    ld (shotVisible),a
    ret

shotErase:
    ld a,(shotVisible)
    or a
    ret z
    xor a
    ld (shotVisible),a
    ld hl,(shotAddr)
    ld a,(underShotInk)
    SET_INK
    ld a,(underShot)
    ld (hl),a
    call refreshNearTank
    call swapTanks
    call refreshNearTank
    jp swapTanks

underShotInk: DB 0

; Вход: HL — адрес экранного байта. Выход: A — его цвет до выстрела.
; Для надписей учитываются границы строк и активный игрок. BC/DE/HL сохранены.
shotUnderInk:
    ld a,l
    cp HUD_END
    jp nc,sceneAttr
    cp 8
    jp c,.panelArea
    ld a,h
    sub SCREEN_FIRST_PAGE+13
    cp 22
    jp nc,.panelArea
    ld a,l
    cp 16
    jp nc,sceneAttr
    ld a,(hintVisible)
    or a
    ret nz
    jp sceneAttr
.panelArea:
    IF !HAS_COLOR_BG
    ld a,(weather)
    cp 3
    ld a,INACTIVE_INK           ; Вся панель на светлой туче печатается инверсно.
    ret z
    ENDIF
    push bc
    ld a,h
    sub SCREEN_FIRST_PAGE
    ld c,1
    cp PANEL_WIDTH
    jp c,.panel
    sub SCREEN_COLUMNS-PANEL_WIDTH
    jp c,.center
    inc c
.panel:
    cp 8
    jp c,.label
    ld a,l
    cp 8
    jp c,.sky
.label:
    ld a,(playerNumber)
    cp c
    ld a,INACTIVE_INK
    jp nz,.ink
.active:
    ld a,(playerNumber)
    cp 2
    ld a,(playerOneInk)
    jp nz,.ink
    ld a,(playerTwoInk)
.ink:
    IF HAS_COLOR_BG
    and 0F0h
    ld c,a
    ld a,(panelBg)
    or c
    ENDIF
    pop bc
    ret
.center:
    ld a,l
    cp 8
    jp c,.aim
    cp 16
    jp nc,.sky
    jp .sky
.aim:
    ld a,h
    sub SCREEN_FIRST_PAGE+POWER_COL
    jp c,.angleOffset
    ld b,a
    ld a,(weaponIndex)
    cp 6
    jp z,.sky
    ld a,b
    jp .offset
.angleOffset:
    add a,POWER_COL-ANGLE_COL
.offset:
    cp 5
    jp c,.active
    jp z,.sky
    cp 9
    jp c,.active
.sky:
    pop bc
    jp sceneAttr

; Если байт снаряда содержал часть танка, восстановить и её цвет.
refreshNearTank:
    ld hl,(shotAddr)
    ld a,(tankPage)
    sub h
    inc a
    cp 3
    ret nc
    ld a,(tankY)
    sub l
    add a,4
    cp 14
    ret nc
    call eraseTank
    jp drawTank

shotAddr:    DW 0
underShot:   DB 0
shotVisible: DB 0
