;---------------------------------------------------------------------------
; Выбрать постоянный ветер раунда. Вход: ненулевое состояние ГПСЧ.
; Выход: wind от -4 (влево) до +4 (вправо), ноль — штиль. Новые частицы
; ещё не нарисованы. AF/BC/DE/HL меняются.
;---------------------------------------------------------------------------
windNew:
    call random
    and 7
    cp 5
    jp nc,windNew
    or a
    jp z,.set
    ld b,a
    ld a,(lastWind)
    or a
    jp nz,.alternate
    ld a,h
    and 1
    jp .direction
.alternate:
    rlca
    cpl
    and 1
.direction:
    or a
    ld a,b
    jp z,.remember
    cpl
    inc a
.remember:
    ld (lastWind),a
.set:
    ld (wind),a
    ld a,(weather)
    cp 3
    ld a,8
    jp z,.count
    ld a,(wind)
    or a
    jp z,.count
    ld a,4
.count:
    ld (flakeCount),a
    or a
    ret z
    ld b,a
    ld hl,flakes
.seed:
    push bc
    push hl
    call flakeSpawn
    call random
    and 63
    add a,HUD_END
    ld (flakeY),a
    pop de
    ld hl,flakeX
    call flakeCopy
    ex de,hl
    pop bc
    dec b
    jp nz,.seed
    ret

; Вход: speedX в Q10.6, windFraction — накопленная доля ускорения с начала
; полёта. Выход: скорость обновлена на один кадр. AF/C/HL меняются.
windAccelerate:
    ld a,(wind)
    or a
    ret z
    ld c,a
    jp p,.accumulate
    cpl
    inc a
.accumulate:
    ld hl,windFraction
    add a,(hl)
    ld (hl),a
    cp 16
    ret c
    sub 16
    ld (hl),a
    ld hl,(speedX)
    ld a,c
    or a
    jp p,.right
    dec hl
    jp .store
.right:
    inc hl
.store:
    ld (speedX),hl
    ret

; Один кадр снежинок. Вход: состояние раунда. Выход: VRAM и координаты
; обновлены, маска грунта сохранена. AF/BC/DE/HL меняются.
windMove:
    call windHide
    ld a,(flakeCount)
    or a
    ret z
    ld b,a
    ld hl,flakes
.each:
    push bc
    push hl
    ld de,flakeX
    call flakeCopy
    call flakeAdvance
    pop de
    ld hl,flakeX
    call flakeCopy
    ex de,hl
    pop bc
    dec b
    jp nz,.each
    ret

; Снять только реально показанные точки. Вход: таблица flakes; AF/BC/DE/HL меняются.
windHide:
    ld a,(flakeCount)
    or a
    ret z
    ld b,a
    ld hl,flakes+5
.next:
    ld e,(hl)
    inc hl
    ld d,(hl)
    ld (hl),0
    ld a,d
    or a
    jp z,.skip
    push hl
    ex de,hl
    call paintByte
    pop hl
.skip:
    ld de,7
    add hl,de
    dec b
    jp nz,.next
    ret

; Точка прогноза перекрыла снежинку. Перед записью вернуть байт фона,
; иначе windHide позже сотрёт и пунктир. Под уже нарисованные точки
; flakeAdvance новые снежинки не ставит. Вход HL=VRAM, A=фон, меняется DE.
clearPathFlake:
    push af
    push bc
    ld a,(flakeCount)
    or a
    jp z,.done
    ld b,a
    ld de,flakes+5
.next:
    ld a,(de)
    cp l
    jp nz,.skip
    inc de
    ld a,(de)
    cp h
    jp z,.found
    dec de
.skip:
    ld a,e
    add a,8
    ld e,a                     ; Все восемь записей лежат в одной странице.
    dec b
    jp nz,.next
.done:
    pop bc
    pop af
    ret
.found:
    xor a
    ld (de),a
    pop bc
    pop af
    ld (hl),a
    ret

; HL — источник, DE — приёмник восьми байтов. Оба указателя продвигаются, AF/C меняются.
flakeCopy:
    ld c,8
.byte:
    ld a,(hl)
    ld (de),a
    inc hl
    inc de
    dec c
    jp nz,.byte
    ret

; Случайная X по всей ширине, Y у нижней границы HUD. Меняет AF/HL.
flakeSpawn:
    call random
    ld a,h
    and 1
    ld h,a
    or a
    jp z,.ready
    ld a,l
    cp 128
    jp nc,flakeSpawn
.ready:
    ld (flakeX),hl
    ld a,HUD_END
    ld (flakeY),a
    ld a,l
    ld (flakePhase),a
    xor a
    ld (flakeRest),a
    ld (flakeAddr+1),a
    ret

; Один шаг частицы. При контакте остаётся на последней свободной точке
; на восемь кадров, затем появляется сверху. Меняет AF/BC/DE/HL.
flakeAdvance:
    ld hl,flakeRest
    ld a,(hl)
    or a
    jp z,.fly
    dec (hl)
    jp z,flakeSpawn
    jp .paint
.fly:
    ld hl,flakePhase
    inc (hl)
    ld a,(hl)
    and 15
    ld b,0
    cp 3
    jp nc,.sway
    inc b
    jp .drift
.sway:
    sub 8
    cp 3
    jp nc,.drift
    dec b
.drift:
    ld a,(wind)
    add a,b
    ld e,a
    add a,a
    sbc a,a
    ld d,a
    ld hl,(flakeX)
    add hl,de
    ld a,h
    or a
    jp p,.right
    ld de,SCREEN_WIDTH
    add hl,de
.right:
    ld a,h
    or a
    jp z,.fall
    ld a,l
    cp LOW SCREEN_WIDTH
    jp c,.fall
    ld de,-SCREEN_WIDTH
    add hl,de
.fall:
    ld a,(flakePhase)
    and 1
    ld b,a
    ld a,(flakeY)
    add a,b
    jp c,flakeSpawn
    push af
    push hl
    call pixelAddress
    ld b,a
    call groundBits
    and b
    jp nz,.land
    pop hl
    ld (flakeX),hl
    pop af
    ld (flakeY),a
.paint:
    ld hl,(flakeX)
    ld a,(flakeY)
    call pixelAddress
    ld b,a
    ld a,(shotVisible)
    or a
    jp z,.tank
    ld a,(shotAddr)
    cp l
    jp nz,.tank
    ld a,(shotAddr+1)
    cp h
    ret z
.tank:
    ld a,(tankPage)
    ld de,tankY
    call .near
    ret c
    ld a,(otherTank)
    ld de,otherTank+1
    call .near
    ret c
    push bc
    call sceneSample
    pop bc
    cp (hl)                    ; Сохраняем чужую частицу в том же байте.
    ret nz
    ld c,a
    or a
    ld a,e
    jp nz,.ink
    SKIP8 .flake8
    and 15
    or 0F0h
    jp .flake8End
.flake8:
    ld a,INACTIVE_INK
.flake8End:
.ink:
    SET_INK
    ld a,c
    xor b
    ld (hl),a
    ld (flakeAddr),hl
    ret
.land:
    pop hl
    pop af
    ld a,8
    ld (flakeRest),a
    jp .paint
.near:
    sub h
    inc a
    cp 3
    ret nc
    ld a,(de)
    sub l
    add a,4
    cp 11
    ret

wind:       DB 0
lastWind:   DB 0
flakeCount: DB 0
flakeX:     DW 0
flakeY:     DB 0
flakePhase: DB 0
flakeRest:  DB 0
flakeAddr:  DW 0
            DB 0
