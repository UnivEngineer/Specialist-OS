; Игровая сетка 96×192, один знаковый байт на проекцию ускорения.
BH_N         = BH_COUNT
BH_K         = BH_PERIOD
BH_M         = BH_N / BH_K
BH_X         = 3000h
BH_Y         = 3100h
BH_VX        = 3200h
BH_VY        = 3300h
BH_INDEX_X   = 3400h
BH_INDEX_Y   = 3500h
BH_GROUP_X   = 3700h
BH_GROUP_Y   = 3710h
BH_ROWS      = 3600h
BH_FORCE     = 4000h
BH_CENTER    = 6400h
CLOUD_MASS   = 5*BH_K
    ASSERT (BH_K == 4 || BH_K == 5) && BH_N == BH_K*BH_M && BH_N <= 48
    ASSERT 3*((CLOUD_MASS+BH_N+BH_K-1)/BH_K+BH_M) < 128

    ; При смещении обеих осей на 10 ячеек нулевой индекс обозначает
    ; пустой слот. Живые ячейки 22..105, расстояние до слота не менее 12.
    MACRO MAKE_INDEX primary, secondary, table
        ld sp,table+2*(BH_N+1)
        ; Обе координаты лежат на соседних страницах по одному индексу.
        ld bc,(high secondary)*256+2*BH_N+1
.loop:
        ld a,(bc)
        and 0FEh
        ld l,a
        ld h,high BH_ROWS
        ld e,(hl)
        inc l
        ld d,(hl)
        IF primary > secondary
            inc b
            ld a,(bc)
            dec b
        ELSE
            dec b
            ld a,(bc)
            inc b
        ENDIF
        or a
        rra
        add a,e
        ld l,a
        ld a,d
        adc a,0
        ld h,a
        push hl
        dec c
        dec c
        jp p,.loop
    ENDM

    ; Один цикл на ось. Адрес группы и предел B меняются раз в восемь тел.
    MACRO STEP_AXIS coordinate, velocity, table, source
        ld b,0
        ld hl,(source)
        ld a,2*BH_M
.group:
        ld (.read+1),hl
        ld (.limit+1),a
.next:
        ld h,high table
        ld l,b
        ld sp,hl
        pop de
        ld a,d
        or a
        jp z,.skip
        cpl
        add a,high BH_CENTER
        ld d,a
        ld a,e
        cpl
        ld e,a
        inc de
        ld hl,(table+2*BH_N)
        add hl,de
        ld a,(hl)
        or a
        jp z,.read
        add a,low holePull
        ld l,a
        ld h,high holePull
        ld a,(hl)
.read:
        ld sp,0
        ; DAD сохраняет A. Вклад пары укладывается в POP, DAD, ADD.
        DUP BH_M
            pop hl
            add hl,de
            add a,(hl)
        EDUP
.integrate:
        ; POP и PUSH читают и возвращают каждое слово по тому же адресу.
        ld e,a
        add a,a
        sbc a,a
        ld d,a
        ld h,high velocity
        ld l,b
        ld sp,hl
        pop hl
        add hl,de
        push hl
        ex de,hl
        ld h,high coordinate
        ld l,b
        ld sp,hl
        pop hl
        add hl,de
        push hl
.skip:
        inc b
        inc b
        ld a,b
.limit:
        cp 2*BH_M
        jp nz,.next
        cp 2*BH_N
        jp z,.done
        add a,2*BH_M
        ld hl,(.read+1)
        ld de,-2*BH_M
        add hl,de
        ld e,a
        ld a,l
        cp 2*BH_N
        ld a,e
        jp c,.group
        ld hl,table+2*(BH_N-BH_M)
        jp .group
.done:
        ld hl,(source+2*(BH_K-1))
        ex de,hl
        DUP BH_K-1, pos
            ld hl,(source+2*(BH_K-2-pos))
            ld (source+2*(BH_K-1-pos)),hl
        EDUP
        ex de,hl
        ld (source),hl
    ENDM

;----------------------------------------------------------------------------
; Шаг симметричных пар или орбит планетных систем. Дыра действует каждый кадр.
; вход: MAIN, DI, стек игры. BH_X/Y и скорости в долях 1/64 пикселя,
;       активная область 176..847, удалённые записи нулевые, карта в mapIndex.
; выход: обновлены обе оси. Для скоплений чередуются фазы. До трёх тел
;        индексы заменяют дробные разряды и список живых. SP восстановлен,
;        остальные регистры и флаги меняются.
;        До следующего шага вызвать collect.
;----------------------------------------------------------------------------
gravityStep:
    ld a,(remaining)
    or a
    ret z
.precision:
    cp PRECISE_MAX+1
    jp c,fineStep
    IF BH_N == 40
        ld a,(starBytes)
        or a
        jp nz,solarStep
    ENDIF
    call scalePull
    ld hl,0
    add hl,sp
    ld (.restore+1),hl
    MAKE_INDEX BH_X, BH_Y, BH_INDEX_X
    MAKE_INDEX BH_Y, BH_X, BH_INDEX_Y
    STEP_AXIS BH_X, BH_VX, BH_INDEX_X, BH_GROUP_X
    STEP_AXIS BH_Y, BH_VY, BH_INDEX_Y, BH_GROUP_Y
.restore:
    ld sp,0
    ret

;----------------------------------------------------------------------------
; вход: holeMass — масса ЧД, massUnit — делитель 4 или 5,
;       massRest — остаток прошлого шага, по нулю при старте.
; выход: таблица holePull[-3..3] на кадр и новый остаток. Дробная прибавка
;        массы учитывается на следующих кадрах. Меняются AF, BC, DE, HL.
;----------------------------------------------------------------------------
scalePull:
    ld hl,(holeMass)
    ld a,(massRest)
    ld e,a
    ld d,0
    add hl,de
    ld a,(massUnit)
    cpl
    inc a
    ld e,a
    dec d
    ld b,-1
.divide:
    inc b
    add hl,de
    jp c,.divide
    ld a,l
    sub e
    ld (massRest),a
    ld hl,holePull+1
    ld de,holePull-1
    xor a
    DUP 3
        sub b
        ld (de),a
        dec de
        cpl
        inc a
        ld (hl),a
        inc hl
        cpl
        inc a
    EDUP
    ret

holeMass: dw 0
massUnit: db BH_K
massRest: db 0
    ALIGN 8
    db 0,0,0
holePull:
    db 0,0,0,0
    ASSERT high (holePull-3) == high (holePull+3)

    ASSERT STAR_MASS == 8*SOLAR_SCALE && PLANET_MASS == 1 && BELT_MASS == 1
