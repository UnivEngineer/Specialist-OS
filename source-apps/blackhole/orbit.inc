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
    ASSERT (BH_K == 4 || BH_K == 5) && BH_N == BH_K*BH_M && BH_N <= 48

    ; При смещении обеих осей на 10 ячеек нулевой индекс обозначает
    ; пустой слот. Живые ячейки 22..105, расстояние до слота не менее 12.
    MACRO MAKE_INDEX primary, secondary, table
        ld bc,(BH_N+1)*256+1
.loop:
        ld h,high secondary
        ld l,c
        ld a,(hl)
        and 0FEh
        ld l,a
        ld h,high BH_ROWS
        ld e,(hl)
        inc l
        ld d,(hl)
        ld h,high primary
        ld l,c
        ld a,(hl)
        or a
        rra
        add a,e
        ld h,high table
        dec l
        ld (hl),a
        inc l
        ld a,d
        adc a,0
        ld (hl),a
        inc c
        inc c
        dec b
        jp nz,.loop
    ENDM

    MACRO GROUP_STEP coordinate, velocity, table, source, group
        ld b,2*group*BH_M
.next:
        ld h,high table
        ld l,b
        inc l
        ld a,(hl)
        or a
        jp z,.skip
        cpl
        add a,high BH_CENTER
        ld d,a
        dec l
        ld a,(hl)
        cpl
        ld e,a
        inc de
        ld hl,(table+2*BH_N)
        add hl,de
        ld a,(hl)
        add a,a
        ld hl,(source+2*group)
        ld sp,hl
        ; DAD сохраняет A. Вклад пары укладывается в POP, DAD, ADD.
        DUP BH_M
            pop hl
            add hl,de
            add a,(hl)
        EDUP
        ld c,a
        add a,a
        sbc a,a
        ld d,a
        ld h,high velocity
        ld l,b
        ld a,(hl)
        add a,c
        ld (hl),a
        ld e,a
        inc l
        ld a,(hl)
        adc a,d
        ld (hl),a
        ld d,a
        ld h,high coordinate
        dec l
        ld a,(hl)
        add a,e
        ld (hl),a
        inc l
        ld a,(hl)
        adc a,d
        ld (hl),a
.skip:
        inc b
        inc b
        ld a,b
        cp 2*(group+1)*BH_M
        jp nz,.next
    ENDM

    MACRO STEP_AXIS coordinate, velocity, table, source
        DUP BH_K, g
            GROUP_STEP coordinate, velocity, table, source, g
        EDUP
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
; Шаг симметричных пар. Дыра действует с массой 2*BH_K частиц каждый кадр.
; вход: MAIN, DI, стек игры. BH_X/Y и скорости в долях 1/64 пикселя,
;       активная область 176..847, удалённые записи полностью нулевые.
; выход: обновлены обе оси, индексы и фаза. SP восстановлен, остальные
;        регистры и флаги меняются. До следующего шага вызвать collect.
;----------------------------------------------------------------------------
gravityStep:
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
