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
    call shotAdvance
    jp nz,flightEnd
    call shotDraw
    call frameWait
    call shotErase
    jp flightFrame
flightEnd:
    push af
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
shotInit:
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
    ld hl,tankPage
    call .tank
    jp nz,.hit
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
    ld a,e
    cp 16
    jp nz,.clear
    ld a,1
    or a
    ret
.barrel:
    or e
    push de
    ld d,a
    inc hl
    ld a,(hl)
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

; Нарисовать белую точку на местном фоне. Сохранить исходный байт для снятия.
shotDraw:
    xor a
    ld (shotVisible),a
    ld hl,(pixelY)
    ld a,h
    or a
    ret nz
    ld a,l
    cp HUD_END
    ret c
    ld hl,(pixelX)
    call pixelAddress
    ld b,a
    ld (shotAddr),hl
    ld a,(hl)
    ld (underShot),a
    call sceneAttr
    IF HAS_COLOR_BG
    and 15
    or SHOT_INK
    ELSE
    ld a,SHOT_INK
    ENDIF
    SET_INK
    ld a,b
    or (hl)
    ld (hl),a
    ld a,1
    ld (shotVisible),a
    ret

shotErase:
    ld a,(shotVisible)
    or a
    ret z
    ld hl,(shotAddr)
    call sceneInk
    ld a,(underShot)
    ld (hl),a
    call refreshNearTank
    call swapTanks
    call refreshNearTank
    jp swapTanks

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
