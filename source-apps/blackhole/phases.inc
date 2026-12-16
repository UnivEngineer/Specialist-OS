phaseSeed: db 0
lastCloud: db 0FFh
    IF BH_N == 40
;----------------------------------------------------------------------------
; вход: phaseSeed — отсчёт с клавиатуры или ВИ53, frames — длительность
;       предыдущей партии. Игрок уже установлен в конце массивов координат.
; выход: BH_X/Y/VX/VY заполнены. Повтора предыдущей фазы нет.
;        Меняются AF, BC, DE, HL. Стек игры в MAIN.
;----------------------------------------------------------------------------
chooseCloud:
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
    ret
cloudPhases:
    INCBIN "../../bin/blackhole/phases.bin"
    ASSERT $-cloudPhases == 8*BH_N*4
    ENDIF
