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
; выход: обновлены три счётчика, размер и массивы. Все регистры меняются.
;----------------------------------------------------------------------------
collect:
    ld a,(remaining)
    ld (.before+1),a
    ld hl,(PLAYER_X)
    add hl,hl
    ld a,h
    sub 6
    ld (.dx+1),a
    ld hl,(PLAYER_Y)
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
    ld a,(PLAYER_Y+1)
    sub (hl)
    add a,4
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
    ld hl,score
    inc (hl)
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
    call drawScore
    ld a,(score)
    jp setSize

;----------------------------------------------------------------------------
; Проверка положительной энергии на выходе из квадрата с полустороной 336.
; вход: С — нечётное смещение тела, стек игры. Масса равна числу живых тел.
; выход: CF=0 при уходе, CF=1 для связанной орбиты. Для последней отражаем
;        нормальную компоненту и возвращаем тело в мир. BC сохранён.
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
    ld a,(collect.before+1)
    add a,low threshold
    ld l,a
    ld h,high threshold
    ld a,(hl)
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
    ALIGN 64
threshold:
    DUP BH_N+1, num
        db 2048*num/(336*BH_K)
    EDUP
speedSq:
    DUP 32, num
        db num*num/4
    EDUP
    ASSERT high threshold == high (threshold+BH_N) && high speedSq == high ($-1)
;----------------------------------------------------------------------------
; вход: A — число захватов. Стек игры в MAIN.
; выход: выбран комплект из восьми сдвигов и порог квадрата расстояния
;        в единицах двух пикселей. A = 0, BC, HL, DE и флаги меняются.
;----------------------------------------------------------------------------
setSize:
    cp 32
    jp c,.ready
    ld a,31
.ready:
    ld hl,ringBits
    ld de,8*72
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
    ld (drawRing.base+1),hl
    ld hl,stage
    ld b,0
    add hl,bc
    ld a,(hl)
    ld (collect.limit+1),a
    xor a
    ret
stage:
    db 10,13,17,21,26,37
