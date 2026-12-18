; Младшие байты продолжают X,Y,VX,VY от 10.6 до 10.14. Временные
; страницы индексов свободны, когда остаются только последние тела.
PRECISE_MAX = 3
FRACTIONS   = BH_INDEX_X
SURVIVORS   = BH_INDEX_Y
fineCount:  db 0
soloFrac:   defs 4
soloIndex:  db 0
holeGM:     dw 0
soloX:      dw 0
soloY:      dw 0
soloSigns:  dw 0
squareLo:   dw 0
squareHi:   dw 0
radius64:   dw 0
kickSize:   dw 0

;----------------------------------------------------------------------------
; вход: remaining от 1 до PRECISE_MAX. Слоты удалённых тел нулевые.
;       fineCount = 0 в начале раунда. В MAIN активен стек игры.
; выход: дрейф–импульс–дрейф. Для одной частицы два полушага.
;        Меняются AF, BC, DE и HL. До следующего шага вызвать collect.
;----------------------------------------------------------------------------
fineStep:
    ld a,(remaining)
    ld hl,fineCount
    cp (hl)
    jp z,.run
    ld b,(hl)
    ld (hl),a
    ld a,b
    or a
    jp nz,.list
    ld hl,FRACTIONS
    ld b,BH_N*4
.zero:
    ld (hl),a
    inc l
    dec b
    jp nz,.zero
.list:
    ld hl,BH_X+1
    ld de,SURVIVORS
.find:
    ld a,(hl)
    or a
    jp z,.skip
    ld a,l
    ld (de),a
    inc e
.skip:
    inc l
    inc l
    ld a,l
    cp 2*BH_N+1
    jp c,.find
    xor a
    ld (de),a
    ; GM × 32 = масса × 2048 / massUnit.
    ld hl,(holeMass)
    ld de,2048
    call product
    ld a,(massUnit)
    ld e,a
    ld d,0
    call quotient
    ld (holeGM),hl
.run:
    ld a,(fineCount)
    dec a
    jp nz,.many
    ld a,(SURVIVORS)
    call .load
    call drift
    call centralKick
    call drift
    call drift
    call centralKick
    call drift
    jp .store
.many:
    ld de,.advance
    call .each
    call mutual
    ld de,.force
    ; Все тела уже в середине шага, силы не зависят от порядка слотов.
.each:
    ex de,hl
    ld (.action+1),hl
    ld hl,SURVIVORS
.next:
    ld a,(hl)
    or a
    ret z
    push hl
    call .load
.action:
    call 0
    call .store
    pop hl
    inc l
    jp .next
.force:
    call centralKick
.advance:
    call drift
    jp drift
.load:
    dec a
    ld (soloIndex),a
    add a,a
    ld l,a
    ld h,high FRACTIONS
    ld de,soloFrac
    jp .copy
.store:
    ld a,(soloIndex)
    add a,a
    ld e,a
    ld d,high FRACTIONS
    ld hl,soloFrac
.copy:
    DUP 4
        ld a,(hl)
        ld (de),a
        inc hl
        inc de
    EDUP
    ret

;----------------------------------------------------------------------------
; вход: список нечётных смещений SURVIVORS, все тела в середине шага.
; выход: парные импульсы в скоростях. Оба тела получают равные встречные
;        приращения. В планетных системах источниками служат звёзды.
;        Меняются AF, BC, DE и HL.
;----------------------------------------------------------------------------
mutual:
    IF BH_N == 40
        ld a,(starBytes)
        or a
        jp z,.cloud
        call prepareSuns
        ld hl,SURVIVORS
.planet:
        ld c,(hl)
        ld a,c
        or a
        ret z
        inc l
        ld a,(starBytes)
        cp c
        jp nc,.planet
        push hl
        ld de,0
        call stellarPull
        push de
        ld a,d
        ld h,high BH_VX
        call solarAxisImpulse
        pop de
        ld a,e
        ld h,high BH_VY
        call solarAxisImpulse
        pop hl
        jp .planet
.cloud:
    ENDIF
    ld hl,SURVIVORS
.source:
    ld b,(hl)
    push hl
.loop:
    inc l
    ld c,(hl)
    ld a,c
    or a
    jp z,.next
    push hl
    ld h,high BH_X
    ld l,b
    ld d,(hl)
    inc h
    ld e,(hl)
    call solarPull
    push de
    ld a,d
    ld h,high BH_VX
    call .pair
    pop de
    ld a,e
    ld h,high BH_VY
    call .pair
    pop hl
    jp .loop
.next:
    pop hl
    inc l
    ld a,(hl)
    or a
    jp nz,.source
    ret
.pair:
    ; Единица поля 512. Половина импульса с множителем 16/BH_K
    ; помещается в знаковый байт даже при максимальном ускорении 22.
    add a,low pairScale
    ld e,a
    ld d,high pairScale
    ld a,(de)
    ld e,a
    ld a,h
    sub high BH_VX
    ld d,a
    push bc
    call .apply
    pop bc
    ld a,e
    cpl
    inc a
    ld e,a
    push bc
    ld c,b
    call .apply
    pop bc
    ret
.apply:
    ld a,c
    add a,a
    add a,d
    ld l,a
    ld h,high FRACTIONS
    ld a,e
    add a,a
    sbc a,a
    ld b,a
    ld a,d
    add a,high BH_VX
    ld d,a
    ld a,e
    add a,a
    add a,(hl)
    ld (hl),a
    ld h,d
    ld l,c
    dec l
    ld a,(hl)
    adc a,b
    ld (hl),a
    inc l
    ld a,(hl)
    adc a,b
    ld (hl),a
    ld a,d
    sub high BH_VX
    ld d,a
    ret
    ALIGN 64
    DUP 22, num
        db -((16*(22-num)+BH_K/2)/BH_K)
    EDUP
pairScale:
    DUP 23, num
        db (16*num+BH_K/2)/BH_K
    EDUP

;----------------------------------------------------------------------------
; вход: индекс частицы в soloIndex, GM × 32 в holeGM, середина шага.
; выход: изменение скорости в поле ЧД. Меняются AF, BC, DE, HL.
;----------------------------------------------------------------------------
centralKick:
    DUP 2, axis
        ld a,(soloIndex)
        ld l,a
        ld h,high BH_X+axis
        ld e,(hl)
        inc l
        ld d,(hl)
        ld hl,(PLAYER_X+axis*256)
        ld a,l
        sub e
        ld l,a
        ld a,h
        sbc a,d
        ld h,a
        sbc a,a
        ld (soloSigns+axis),a
        call c,negate
        ld (soloX+axis*2),hl
        ld d,h
        ld e,l
        call product
        IF axis == 0
            ld (squareLo),hl
            ld h,b
            ld l,c
            ld (squareHi),hl
        ELSE
            ex de,hl
            ld hl,(squareLo)
            add hl,de
            ld (squareLo),hl
            ld hl,(squareHi)
            jp nc,.sum
            inc hl
.sum:
            add hl,bc
            ld (squareHi),hl
        ENDIF
    EDUP
    ; Начальное приближение корня max + min/2. Две итерации Ньютона.
    ld hl,(soloX)
    ex de,hl
    ld hl,(soloY)
    ld a,l
    sub e
    ld a,h
    sbc a,d
    jp c,.smaller
    ex de,hl
.smaller:
    ld a,h
    or a
    rra
    ld h,a
    ld a,l
    rra
    ld l,a
    add hl,de
    jp nc,.radius
    ld hl,0FFFFh
.radius:
    ld a,h
    cp 2
    ret c                       ; Внутри четырёх пикселей сработает collect.
    ld a,2
.sqrt:
    push af
    ex de,hl
    call .reload
    add hl,de
    ld a,h
    rra
    ld h,a
    ld a,l
    rra
    ld l,a
    pop af
    dec a
    jp nz,.sqrt
    ld (radius64),hl
    ex de,hl
    ; |Δv| в 1/16384 = GM × 2^25 / radius64² за половину кадра.
    ld hl,(holeGM)
    ld b,h
    ld c,l
    ld l,0
    ld h,c
    ld c,b
    ld b,0
    call quotient
    ; Множитель 4096 за полшага, 8192 за полный.
    ld a,(fineCount)
    dec a
    ld b,4
    jp z,.shift
    inc b
.shift:
    xor a
.shiftBit:
    add hl,hl
    rla
    dec b
    jp nz,.shiftBit
    ld c,h
    ld b,a
    ld h,l
    ld l,0
    call .divide
    ld (kickSize),hl
    DUP 2, axis
        ld hl,(soloX+2*axis)
        ex de,hl
        ld hl,(kickSize)
        call product
        call .divide
        ld a,h
        or l
        ld a,(soloSigns+axis)
        call z,noKick
        ld b,a
        or a
        call nz,negate
        ld a,(soloFrac+2+axis)
        add a,l
        ld (soloFrac+2+axis),a
        ld a,h
        adc a,0
        ld e,a
        ld a,b
        adc a,0
        ld d,a
        ld a,(soloIndex)
        ld l,a
        ld h,high BH_VX+axis
        ld a,(hl)
        add a,e
        ld (hl),a
        inc l
        ld a,(hl)
        adc a,d
        ld (hl),a
    EDUP
    ret
.reload:
    ld hl,(squareHi)
    ld b,h
    ld c,l
    ld hl,(squareLo)
    jp quotient
.divide:
    ex de,hl
    ld hl,(radius64)
    ex de,hl
    jp quotient

;----------------------------------------------------------------------------
; вход: нулевой импульс для одной оси. Выход: знак A = 0, меняются флаги.
;----------------------------------------------------------------------------
noKick:
    xor a
    ret

;----------------------------------------------------------------------------
; вход: индекс тела и дробные разряды в soloIndex и soloFrac.
; выход: прибавлена четверть скорости к положению. Меняются AF, BC, DE, HL.
;----------------------------------------------------------------------------
drift:
    DUP 2, axis
        ld a,(soloIndex)
        ld l,a
        ld h,high BH_VX+axis
        ld e,(hl)
        inc l
        ld d,(hl)
        ld a,(soloFrac+2+axis)
        ld b,a
        DUP 2
            ld a,d
            add a,a
            ld a,d
            rra
            ld d,a
            ld a,e
            rra
            ld e,a
            ld a,b
            rra
            ld b,a
        EDUP
        ld a,(soloFrac+axis)
        add a,b
        ld (soloFrac+axis),a
        dec l
        ld h,high BH_X+axis
        ld a,(hl)
        adc a,e
        ld (hl),a
        inc l
        ld a,(hl)
        adc a,d
        ld (hl),a
    EDUP
    ret

;----------------------------------------------------------------------------
; вход: HL — слово. Выход: HL = −HL. Меняются AF.
;----------------------------------------------------------------------------
negate:
    xor a
    sub l
    ld l,a
    ld a,0
    sbc a,h
    ld h,a
    ret

;----------------------------------------------------------------------------
; вход: HL и DE без знака. Выход: произведение BC:HL. Меняется AF, DE сохранён.
;----------------------------------------------------------------------------
    MACRO PRODUCT_BIT
        add hl,hl
        ld a,c
        rla
        ld c,a
        ld a,b
        rla
        ld b,a
        jp nc,.next
        add hl,de
        jp nc,.next
        inc bc
.next:
    ENDM

product:
    ld b,h
    ld c,l
    ld hl,0
    ld a,4
.bit:
    push af
    DUP 4
        PRODUCT_BIT
    EDUP
    pop af
    dec a
    jp nz,.bit
    ret

;----------------------------------------------------------------------------
; вход: BC:HL — числитель без знака, DE — ненулевой делитель.
; выход: HL — округлённое частное с насыщением. Меняются AF, BC, DE сохранён.
;----------------------------------------------------------------------------
    MACRO QUOTIENT_BIT
        add hl,hl
        ld a,c
        rla
        ld c,a
        ld a,b
        rla
        ld b,a
        jp c,.subtract
        ld a,c
        sub e
        ld a,b
        sbc a,d
        jp c,.next
.subtract:
        ld a,c
        sub e
        ld c,a
        ld a,b
        sbc a,d
        ld b,a
        inc l
.next:
    ENDM

quotient:
    ld a,c
    sub e
    ld a,b
    sbc a,d
    jp nc,.limit
    ld a,4
.bit:
    push af
    DUP 4
        QUOTIENT_BIT
    EDUP
    pop af
    dec a
    jp nz,.bit
    ld a,c
    add a,a
    ld c,a
    ld a,b
    rla
    ld b,a
    jp c,.up
    ld a,c
    sub e
    ld a,b
    sbc a,d
    ret c
.up:
    inc hl
    ld a,h
    or l
    ret nz
.limit:
    ld hl,0FFFFh
    ret
