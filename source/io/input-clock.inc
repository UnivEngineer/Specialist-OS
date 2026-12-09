; Настройка клавиатурных часов в MAIN IO. Аппаратный профиль MX.

;----------------------------------------------------------------------------
; MXOS
;
; Запустить каскад клавиатурных часов и подготовить несущую щелчка.
;
; вход:
;   DOS проверила, что таймер свободен. Процедура исполняется в MAIN.
;
; выход:
;   CF=0, ZF=0 при рабочем каскаде. CF=1, ZF=1 при неправильной частоте.
;   При успехе HL = CH0. BC и DE сохранены. A, HL и остальные флаги меняются.
;----------------------------------------------------------------------------

ioKeyClockInit:
    ld hl,IO_TIMER_MODE
    ld (hl),036h
    ld (hl),074h
    ld (hl),0B0h
    dec hl
    dec hl
    ld (hl),0
    ld (hl),1
    inc hl
    ld (hl),1              ; OUT2 переходит в тихое состояние на первом отсчёте.
    ld (hl),0
    push bc
    call delay_l            ; Дождаться загрузки CH2 по первому фронту CLK2.
    call io_pitRead
    ld b,h
    ld c,l
    xor a
.sampleDelay:
    dec a
    jp nz,.sampleDelay      ; 3840 тактов, около 15 отсчётов CLK2.
    call io_pitRead
    ld a,c
    sub l
    ld c,a
    ld a,b
    sbc a,h
    jp nz,.badClock
    ld a,c
    sub 8
    cp 17                  ; Допустимо 8..24, включая переход через 0000h.
    jp nc,.badClock
    ld hl,IO_TIMER_CH0      ; Несущая разрешается только на рабочем каскаде.
    ld (hl),low KEY_CLICK_DIVISOR
    ld (hl),high KEY_CLICK_DIVISOR
    ccf                     ; CP установил CF при допустимом отсчёте.
    pop bc
    ret
.badClock:
    xor a
    scf
    pop bc
    ret
