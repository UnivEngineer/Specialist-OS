;---------------------------------------------------------------------------
; Выстрел из среза ствола. Координаты и скорости Q10.6, шесть малых шагов
; на видимый кадр. Гравитация +1/64 пикселя на малый шаг скорости за кадр.
; Траектория возвращает контакт вызывающему эффекту.
;---------------------------------------------------------------------------
; Вход DE=X, A=Y точки пуска. angleIndex/powerPct задают скорость.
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
    call drawFlyingShot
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
; angleIndex и powerPct задают скорость. Выход — блок shotX длиной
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
    ld a,(tankPage)
    ld (shieldPass),a
    ret
shotInit:
    call setLaunch
    ; Модуль скорости в единицах 1/25 от младшего бита Q10.6.
    ; 16*P + 15*max(P-60,0). Один расчёт для прицела и реального выстрела.
    ld a,(powerPct)
    ld l,a
    ld h,0
    sub 60
    jp c,.scale
    ld e,a
    ld d,0
    add hl,de
.scale:
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    ld a,(powerPct)
    cp 60
    jp c,aimVelocity
    ld a,l
    sub e
    ld l,a
    ld a,h
    sbc a,d
    ld h,a
; Вход HL=модуль × 25. Обе компоненты округляем один раз после умножения.
aimVelocity:
    ld (.factor+1),hl
    call aimMagnitude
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
    push bc
    add a,a
    ld e,a
    ld d,0
    ld hl,degreeSine
    add hl,de
    ld e,(hl)
    inc hl
    ld d,(hl)
.factor: ld bc,0
    ; 12 бит модуля × 16 бит синуса. После 12 сдвигов HL содержит
    ; старшие 16 бит произведения. Округление до байта даёт деление на 2^20.
    ld hl,0
    ld a,12
.mul:
    push af
    ld a,c
    and 1
    jp z,.shift
    add hl,de
.shift:
    ld a,h
    rra
    ld h,a
    ld a,l
    rra
    ld l,a
    ld a,b
    rra
    ld b,a
    ld a,c
    rra
    ld c,a
    pop af
    dec a
    jp nz,.mul
    ld a,l
    add a,a
    ld a,h
    adc a,0
    ld l,a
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
    ret c                      ; Показать точку отскока до следующего кадра.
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

; Один шаг. A=0 полёт (CF=1 при отскоке), 1 контакт, 2 уход за край.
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
    ret c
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

;---------------------------------------------------------------------------
; testGround проверяет грунт и танки. Вход: A=строка, pixelX в пределах поля.
; Вход .tanks: B=строка, C=маска точки, D=экранная полоса, pixelX задан.
; Выход: A=1 при ударе с записью impactX/circleY, 2 при остановке на щите,
; 0 при свободном полёте или рикошете. Z при A=0, CF при ответе REFLECT.
; Все регистры меняются.
;---------------------------------------------------------------------------
testGround:
    cp MASK_TOP-11             ; Дуга может подниматься на 11 строк выше грунта.
    jp nc,.field
    xor a
    ld (shieldPass),a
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
    ld d,h
    ld a,b
    cp MASK_TOP
    jp c,.tanks
    ld a,h
    add a,MASK_OFFSET
    ld h,a
    ld a,c
    and (hl)
    jp nz,.hit
.tanks:                         ; D=полоса экрана, B=Y, C=маска точки.
    ld a,(deadMask)
    ld hl,playerNumber
    and (hl)
    jp nz,.other
    ld a,(shield)
    ld hl,tankPage
    call .protectedTank
    ld a,(playerNumber)
    jp nz,.contact
.other:
    ld a,(deadMask)
    ld hl,otherTank+playerNumber-tankPage
    and (hl)
    jp z,.live
    xor a
    ret
.live:
    ld a,(otherTank+shield-tankPage)
    ld hl,otherTank
    call .protectedTank
    ret z
    ld a,(otherTank+playerNumber-tankPage)
.contact:
    call tankContact
    ret c
.hit:
    ld hl,(pixelX)
    ld (impactX),hl
    ld a,b
    ld (circleY),a
    ld a,1
    or a
    ret

; HL=запись танка. Внутренность купола тоже проверяем, иначе быстрый
; снаряд может перескочить дугу. При выходе разрешение действует до края.
.protectedTank:
    or a
    jp z,.tank
    ld e,a
    ld a,(preview)
    or a
    ld a,(munition)
    jp z,.kind
    ld a,(weaponIndex)
.kind:
    or a
    jp z,.tank
    cp WPN_LASER
    jp z,.tank
    cp WPN_NAPALM
    jp nz,.arc
    dec e
    jp z,.tank
.arc:
    ld a,d
    sub (hl)
    inc a
    cp 3
    jp nc,.outside
    add a,a
    add a,a
    add a,a
    ld e,a
    inc hl
    ld a,b
    sub (hl)
    dec hl
    add a,6
    cp shieldWest-shieldEdges
    jp nc,.outside
    push hl
    push de
    push af
    ld a,(pixelX)
    and 7
    add a,e
    ld de,shieldLeft-tankPage
    add hl,de
    cp 12
    jp c,.left
    inc hl
    cpl
    add a,24
.left:
    ld e,a
    pop af
    ; Грунт ограничивает видимую дугу только для входящего снаряда.
    ; У вылетающего снимаем пропуск за границей полной окружности.
    cp (hl)
    push af
    ld l,a
    ld h,0
    ld a,e
    ld de,shieldEdges
    add hl,de
    add a,(hl)
    cp 8
    jp nc,.inside
    pop af
    pop de
    pop hl
.outside:
    ld a,(shieldPass)
    cp (hl)
    jp nz,.clear
    xor a
    ld (shieldPass),a
    ret

.inside:
    pop af
    pop de
    pop hl
    jp c,.visible
    jp nz,.clear
.visible:
    ld a,(shieldPass)
    cp (hl)
    ret nz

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
    push bc
    call barrelPointer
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

; В полёте NUKE занимает квадрат 2×2. Физика и пунктир используют
; левую верхнюю точку. Повторный XOR тем же штампом снимает квадрат
; до следующего шага. Вход: pixelX, pixelY. Все регистры меняются.
drawFlyingShot:
    ld a,(munition)
    or a
    jp nz,shotDraw
    ld a,2
    call nukeSprite
    ld a,2
    ld (shotVisible),a
    ret

; A=2 при выводе, 0 при стирании. Отсечение по каждой строке и полосе.
nukeSprite:
    ld (.mode+1),a
    ld hl,(pixelX)
    ld a,(pixelY)
    call pixelAddress
    ld (shotAddr),hl
    ; Сосед справа попадает в следующую полосу только при маске 01h.
    ld d,a
    ld e,0
    rrca
    jp nc,.same
    ld e,a
    jp .rows
.same:
    or d
    ld d,a
.rows:
    ld hl,(pixelY)
    ld b,2
.row:
    ld a,h
    or a
    jp nz,.next
    push hl
    push bc
    ld a,(shotAddr+1)
    ld h,a
    push de
    ld b,d
    call .byte
    pop de
    push de
    inc h
    ld b,e
    call .byte
    pop de
    pop bc
    pop hl
.next:
    inc hl
    dec b
    jp nz,.row
    ret
.byte:
    ld a,b
    or a
    ret z
    ld a,h
    cp SCREEN_FIRST_PAGE
    ret c
    cp SCREEN_END_PAGE
    ret nc
    call shotUnderInk
    ld c,a
.mode: ld a,0
    or a
    ld a,(hl)
    jp nz,shotDraw.test
    ld a,c
    SET_INK
    ld a,b
    xor (hl)
    ld (hl),a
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
    ; У вершины дуги несколько точек прогноза занимают один байт.
    ; Выбираем цвет по исходному пейзажу, сохраняя уже поставленные точки.
    ld a,(preview)
    or a
    jp z,.live
    push bc
    call sceneSample
    pop bc
    ld c,e
    cp (hl)
    call nz,clearPathFlake
    jp .test
.live:
    ld a,(hl)
    ld (underShot),a
    call shotUnderInk
    ld (underShotInk),a
    ld c,a
    ld a,(hl)
.test:
    or a
    jp nz,.invert              ; На декоре и буквах меняется только бит снаряда.
    ld a,c
    SKIP8 .shot8
    and 15
    or SHOT_INK
    jp .shot8End
.shot8:
    ld a,SHOT_INK
.shot8End:
    SET_INK
    ld a,b
    or (hl)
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
    cp 2
    jp nz,.point
    xor a
    ld (shotVisible),a
    call nukeSprite
    jp .tanks
.point:
    xor a
    ld (shotVisible),a
    ld hl,(shotAddr)
    ld a,(underShotInk)
    SET_INK
    ld a,(underShot)
    ld (hl),a
.tanks:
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
    SKIP16 .normal
    ld a,(weather)
    cp 3
    ld a,INACTIVE_INK
    ret z
.normal:
    push bc
    ld a,h
    sub SCREEN_FIRST_PAGE
    ld b,a
    ld c,1
    cp 24
    jp c,.side
    inc c
    ld a,47
    sub b
    ld b,a
.side:
    ; B — расстояние от внешнего края, C — владелец половины экрана.
    ld a,l
    cp 8
    jp c,.top
    cp WEAPON_Y
    jp c,.sky
    cp HINT_Y
    jp c,.weapons
    cp HINT_Y+8
    jp c,.health
    cp ELEVATION_Y
    jp c,.sky
    ld a,(playerNumber)
    cp c
    jp nz,.sky
    ld a,b
    cp AIM_WIDTH
    jp nc,.sky
    ld a,l
    cp ELEVATION_Y+8
    jp c,.active
    cp POWER_Y
    jp c,.sky
    ld a,(weaponIndex)
    cp WPN_LASER
    jp z,.sky
    jp .active
.top:
    ld a,b
    cp 8
    jp c,.label
    cp 10
    jp c,.sky
    cp 15
    jp c,.label
    cp 20
    jp c,.sky
    jp .inner
.weapons:
    cp WEAPON_Y+8
    jp c,.all
    ld a,b
    cp 13
    jp c,.sky
.all:
    ld a,b
.inner:
    cp 23
    jp nc,.sky
    jp .label
.health:
    ld a,b
    cp 3
    jp c,.label
    cp 13
    jp c,.sky
    ld a,(hintVisible)
    or a
    jp z,.sky
    pop bc
    ret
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
    SKIP8 .labelReady
    and 0F0h
    ld c,a
    ld a,(panelBg)
    or c
.labelReady:
    pop bc
    ret
.sky:
    pop bc
    jp sceneAttr

; Если байт снаряда содержал часть танка, восстановить и её цвет.
refreshNearTank:
    ld hl,(shotAddr)
    ld a,(tankPage)
    sub h
    add a,2
    cp 5
    ret nc
    ld a,(tankY)
    sub l
    add a,15
    cp 24
    ret nc
    call eraseTank
    jp drawTank

shotAddr:    DW 0
underShot:   DB 0
shotVisible: DB 0
