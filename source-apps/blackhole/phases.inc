MAP_SPIRAL  = 0
MAP_CLUSTER = 1
MAP_SOLAR   = 2
MAP_TWIN    = 3
MAP_BINARY  = 4
MAP_COUNT   = 5
phaseSeed:  db 0
lastCloud:  db 0FFh
starBytes:  db 0                 ; По два байта координаты на массивную звезду.
    IF BH_N == 40
mapIndex:   db MAP_COUNT-1       ; Первый resetScene переходит на спираль.
;----------------------------------------------------------------------------
; вход: карта mapIndex, phaseSeed от клавиатуры или ВИ53, число кадров
;       frames в прошлом раунде. Стек игры в MAIN.
; выход: заполнены BH_X/Y/VX/VY, starBytes и позиция игрока. Для спирали фаза
;        не повторяется два раза подряд. Меняются AF, BC, DE, HL.
;----------------------------------------------------------------------------
chooseCloud:
    ld hl,744*64
    ld (PLAYER_X),hl
    ld hl,648*64
    ld (PLAYER_Y),hl
    ld a,(mapIndex)
    add a,7
    cp 8
    jp nc,.load
    ld a,(frames)
    ld hl,phaseSeed
    xor (hl)
    and 7
    ld hl,lastCloud
    cp (hl)
    jp nz,.chosen
    inc a
    and 7
.chosen:
    ld (hl),a
.load:
    ld l,a
    ld h,0
    DUP 5
        add hl,hl
    EDUP
    ld d,h
    ld e,l
    add hl,hl
    add hl,hl
    add hl,de
    ld de,cloudPhases
    add hl,de
    ld bc,BH_N*256
.loop:
    ; Распаковка координат вокруг центра мира и знаковых скоростей.
    ld d,high BH_X
    DUP 2
        ld a,(hl)
        inc hl
        ld e,c
        rrca
        rrca
        rrca
        push af
        and 0E0h
        or 16
        ld (de),a
        inc e
        pop af
        and 31
        add a,70h
        ld (de),a
        inc d
    EDUP
    DUP 2
        ld e,c
        ld a,(hl)
        inc hl
        ld (de),a
        inc e
        add a,a
        sbc a,a
        ld (de),a
        inc d
    EDUP
    inc c
    inc c
    dec b
    jp nz,.loop
    ; Номера двух планетных карт равны длине списка звёзд в байтах.
    ASSERT MAP_SOLAR == 2 && MAP_BINARY == 4 && MAP_TWIN == 3
    ld a,(mapIndex)
    cp MAP_SOLAR
    jp z,.stars
    cp MAP_BINARY
    jp z,.stars
    xor a
.stars:
    ld (starBytes),a
    or a
    ret z
    ; Скорости солнечной системы упакованы с шагом 1/32 пикселя.
    ld hl,BH_VX
    ld b,2
.axis:
    ld l,0
.double:
    ld a,(hl)
    add a,a
    ld (hl),a
    inc l
    ld a,(hl)
    rla
    ld (hl),a
    inc l
    ld a,l
    cp 2*BH_N
    jp nz,.double
    inc h
    dec b
    jp nz,.axis
    ret
cloudPhases:
    INCBIN "../../bin/blackhole/phases.bin"
    ASSERT $-cloudPhases == (7+MAP_COUNT)*BH_N*4
    ELSE
mapIndex:   db MAP_SPIRAL
initial:
    INCBIN "../../bin/blackhole/compact-cloud.bin"
    ENDIF
