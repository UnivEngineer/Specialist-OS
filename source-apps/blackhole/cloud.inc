; Вычислить номер полупиксельной пары без циклического переноса на краях.
    MACRO HALF_PIXEL
        dec l
        ld a,(hl)
        add a,a
        inc l
        ld a,(hl)
        rla
    ENDM

;----------------------------------------------------------------------------
; После шага обрабатываем захват и пересечение внешней границы мира.
; вход: MAIN, координаты и скорости в долях 1/64, удалённые слоты нулевые.
;       starBytes равен удвоенному числу звёзд планетной системы при старте.
; выход: обновлены счётчики, масса ЧД, размер и массивы. Все регистры
;        и флаги меняются. Премии начисляются при переходе к LEFT = 0.
;----------------------------------------------------------------------------
collect:
    ld a,(remaining)
    ld (.before+1),a
    IF BH_N == 40
        ; Для всех уходов в этом кадре берём число звёзд до захватов.
        ld a,(starBytes)
        or a
        jp z,.sources
        ld b,a
        ld a,(BH_X+1)
        or a
        jp z,.second
        ld a,1
.second:
        ld c,a
        ld a,b
        cp 4
        ld a,c
        jp nz,.sources
        ld a,(BH_X+3)
        or a
        ld a,c
        jp z,.sources
        inc a
.sources:
        ld (escape.star+1),a
    ENDIF
    ld hl,(PLAYER_X)
    add hl,hl
    ld a,h
    sub 6
    ld (.dx+1),a
    ld hl,(PLAYER_Y)
    ld a,h
    sub 44+4
    ld (.band+1),a
    add hl,hl
    ld a,h
    sub 6
    ld (.dy+1),a
    ld bc,BH_N*256+1
.loop:
    ld h,high BH_X
    ld l,c
    ld a,(hl)
    or a
    jp z,.next
    sub 44
    cp 168
    jp nc,.edge
    inc h
    ld a,(hl)
    sub 44
    cp 168
    jp nc,.edge
    ; Сначала грубая проверка по 4 пикселя, чтобы разность не
    ; свернулась через 512 при переходе к более точной сетке.
.band:
    sub 0
    cp 9
    jp nc,.next
    dec h
    ld a,(PLAYER_X+1)
    sub (hl)
    add a,4
    cp 9
    jp nc,.next
    HALF_PIXEL
.dx:
    sub 0
    cp 13
    jp nc,.next
    add a,low squares
    ld e,a
    ld d,high squares
    ld a,(de)
    ld d,a
    inc h
    HALF_PIXEL
.dy:
    sub 0
    cp 13
    jp nc,.next
    add a,low squares
    ld l,a
    ld h,high squares
    ld a,(hl)
    add a,d
.limit:
    cp 10
    jp nc,.next
    call earnPoints
    ld hl,eaten
    inc (hl)
    ld hl,(holeMass)
    inc hl
    IF BH_N == 40
        ld a,(starBytes)
        cp c
        jp c,.mass
        ld de,STAR_MASS-1
        add hl,de
.mass:
    ENDIF
    ld (holeMass),hl
    ld a,4
    ld (flash),a
    jp .remove
.edge:
    call escape
    jp c,.next
    ld hl,lost
    inc (hl)
.remove:
    ld hl,remaining
    dec (hl)
    ld h,high BH_X
    ld l,c
    xor a
    DUP 4
        ld (hl),a
        dec l
        ld (hl),a
        inc l
        inc h
    EDUP
.next:
    inc c
    inc c
    dec b
    jp nz,.loop
    ld a,(remaining)
.before:
    cp 0
    ret z
    or a
    call z,finishScore
    call drawScore
    ld a,(eaten)
    jp captureSize

;----------------------------------------------------------------------------
; вход: C — нечётное смещение пойманного тела в координатах 10.6.
; выход: добавлено 1..4 очка по расстоянию от центра карты. BC сохранён,
;        меняются AF, DE и HL. Шаг координаты четыре пикселя.
;----------------------------------------------------------------------------
earnPoints:
    push bc
    ld h,high BH_X
    ld l,c
    call .square
    push hl
    ld h,high BH_Y
    ld l,c
    call .square
    pop de
    add hl,de
    pop bc
    ld a,h
    ld hl,score
    inc (hl)
    cp 1
    ret c
    inc (hl)
    cp 4
    ret c
    inc (hl)
    cp 9
    ret c
    inc (hl)
    ret
.square:
    ld a,(hl)
    sub 128
    jp nc,.abs
    cpl
    inc a
.abs:
    ld e,a
    ld d,0
    ld hl,0
    ld b,8
.bit:
    add hl,hl
    add a,a
    jp nc,.next
    add hl,de
.next:
    dec b
    jp nz,.bit
    ret

;----------------------------------------------------------------------------
; вход: удалено последнее тело раунда. timeBonus в диапазоне 0..50.
; выход: в score итог с обеими премиями, ноль при отсутствии захватов.
;        Меняются AF и HL. В файле нулевой байт занят признаком пустой строки.
;----------------------------------------------------------------------------
finishScore:
    ld a,(eaten)
    or a
    jp nz,.caught
    ld (timeBonus),a
    ret
.caught:
    cp BH_N
    jp nz,.time
    ld a,PERFECT
    ld (fullBonus),a
.time:
    ld a,(timeBonus)
    ld hl,fullBonus
    add a,(hl)
    ld hl,score
    add a,(hl)
    IF 4*BH_N+TIME_MAX+PERFECT > 254
        jp c,.cap
        cp 255
        jp c,.store
.cap:
        ld a,254
.store:
    ENDIF
    ld (hl),a
    ret

;----------------------------------------------------------------------------
; Проверка положительной энергии на выходе из квадрата с полустороной 336.
; вход: С — нечётное смещение тела, стек игры. Число тел в collect.before,
;       на планетных картах .star хранит число звёзд в начале шага.
; выход: CF=0 при уходе, CF=1 для связанной орбиты. Для последней отражаем
;        нормальную компоненту и возвращаем тело в мир. BC сохранён,
;        меняются AF, DE, HL.
;----------------------------------------------------------------------------
escape:
    ld h,high BH_VX
    ld l,c
    call kinetic
    ret nc
    ld d,a
    inc h
    call kinetic
    ret nc
    add a,d
    jp c,.free
    ld e,a
    IF BH_N == 40
        ld a,(starBytes)
        or a
        jp z,.cloud
.star:
        ld a,0
        or a
        jp z,.noStar
        dec a
        ld a,(collect.before+1)
        jp nz,.twoStars
        add a,low solarThreshold
        jp .lookup
.twoStars:
        ; Целая часть 2048 × (1998 + N) / (336 × 125) меняется дважды.
        ASSERT STAR_MASS == 1000 && SOLAR_SCALE == 125
        cp 12
        jp c,.below
        cp 33
        ld a,99
        sbc a,0
        jp .compare
.below:
        ld a,97
        jp .compare
.noStar:
        ld a,(collect.before+1)
        ; До 39 единичных масс: порог равен нулю или единице.
        cp (336*SOLAR_SCALE+2047)/2048
        sbc a,a
        inc a
        jp .compare
.cloud:
    ENDIF
    ld a,(collect.before+1)
    add a,low threshold
.lookup:
    ld l,a
    ld h,high threshold
    ld a,(hl)
.compare:
    cp e
    jp c,.free
    ; Эллиптическую дугу вне сетки заменяем возвратом в точку выхода.
    ld l,c
    DUP 2, axis
        ld h,high BH_X+axis
        call fold
    EDUP
    scf
    ret
.free:
    or a
    ret

;----------------------------------------------------------------------------
; вход: HL указывает на старший байт знаковой скорости 10.6.
; выход: CF=1, A = квадрат скорости в 1/16, либо CF=0 при |v| >= 4.
;        Меняются AF и E. HL указывает на тот же байт.
;----------------------------------------------------------------------------
kinetic:
    ld a,(hl)
    or a
    jp z,.positive
    inc a
    jp nz,.fast
    dec l
    ld a,(hl)
    inc l
    or a
    jp z,.fast
    cpl
    inc a
    jp .square
.positive:
    dec l
    ld a,(hl)
    inc l
.square:
    rrca
    rrca
    rrca
    and 31
    push hl
    add a,low speedSq
    ld l,a
    ld h,high speedSq
    ld a,(hl)
    pop hl
    scf
    ret
.fast:
    or a
    ret

;----------------------------------------------------------------------------
; вход: HL — старший байт координаты связанной частицы.
; выход: при выходе зеркально изменены координата и скорость. Сохранены BC, L.
;----------------------------------------------------------------------------
fold:
    ld a,(hl)
    cp 44
    jp c,.low
    cp 212
    ret c
    ld a,167
    jp .turn
.low:
    ld a,87
.turn:
    sub (hl)
    ld (hl),a
    dec l
    ld a,(hl)
    cpl
    ld (hl),a
    inc h
    inc h
    xor a
    sub (hl)
    ld (hl),a
    inc l
    ld a,0
    sbc a,(hl)
    ld (hl),a
    ret

    ; v² > 2GM/r, G = 64/BH_K, r ≈ 336, v в пикселях за кадр.
    ALIGN 128
threshold:
    DUP BH_N+1, num
        db 2048*num/(336*BH_K)
    EDUP
speedSq:
    DUP 32, num
        db num*num/4
    EDUP
    ASSERT high threshold == high (threshold+BH_N) && high speedSq == high ($-1)
    IF BH_N == 40
solarThreshold:
        DUP BH_N+1, num
            db 2048*(STAR_MASS-1+num)/(336*SOLAR_SCALE)
        EDUP
        ASSERT high threshold == high ($-1) && (BH_N-1)*2048 < 2*336*SOLAR_SCALE
    ENDIF
;----------------------------------------------------------------------------
; вход: A — число захватов, starBytes задан при старте карты, стек игры в MAIN.
; выход: кольцо и расстояние захвата для игрового поля. На солнечной
;        карте кольцо радиусом 7, с седьмого захвата 8. Меняются AF, BC, DE, HL.
;----------------------------------------------------------------------------
captureSize:
    IF BH_N == 40
        ld b,a
        ld a,(starBytes)
        or a
        ld a,b
        jp z,setSize
        cp 7
        ld a,15
        jp c,.size
        ld a,31
.size:
        call setSize
        ld a,(eaten)
        cp 7
        ld a,26
        jp c,.limit
        ld a,37
.limit:
        ld (collect.limit+1),a
        xor a
        ret
    ENDIF

;----------------------------------------------------------------------------
; вход: A — число захватов для скоплений или размер курсора по той же
;       шкале. Стек игры в MAIN.
; выход: выбран комплект из восьми сдвигов и порог квадрата расстояния
;        в единицах двух пикселей. A = 0, BC, HL, DE и флаги меняются.
;----------------------------------------------------------------------------
setSize:
    cp 32
    jp c,.ready
    ld a,31
.ready:
    ld hl,compactRing
    ld de,54
    inc a
    ld c,0
.loop:
    or a
    rra
    or a
    jp z,.found
    add hl,de
    inc c
    jp .loop
.found:
    ld a,c
    ld (ringLevel),a
    push hl
    ld hl,stage
    ld b,0
    add hl,bc
    ld a,(hl)
    ld (collect.limit+1),a
    ld de,ringBits
    ld hl,ringBits
    ld (drawRing.base+1),hl
    pop hl
.last:
    ld a,low (compactRing+1)
    cp l
    jp z,.done
    ld a,l
    ld (.last+1),a
    call ringStart
.done:
    xor a
    ret
stage:
    db 2,3,4,5,7,10
ringLevel: db 0
