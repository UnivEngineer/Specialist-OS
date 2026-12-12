;---------------------------------------------------------------------------
; Реализация ввода, вывода, звука, часов и возврата в ОС «Специалиста».
;---------------------------------------------------------------------------
    IF HAS_PIT
    MACRO PIT_WRITE proc,reg
        IF PROFILE == MX
            call proc
        ELSE
            ld (reg),a
        ENDIF
    ENDM
    ENDIF

; Входа нет. Настроить единые часы 10 кГц, проверить движение счётчика.
; При отсутствии тиков включается программная задержка. Все регистры меняются.
platformInit:
    IF !HAS_PIT
    ret
    ELSE
    IF PROFILE == MX
    ld a,TIMER_RAW
    MXOS_CALL_REGS MXOS_DOS_TIMER
    ret c
    ld a,1
    ld (pitOwned),a
    call pitTimerBindWrites
    ENDIF
    ld a,036h
    PIT_WRITE pitTimerWriteControl,IO_PIT_CONTROL
    ld a,074h
    PIT_WRITE pitTimerWriteControl,IO_PIT_CONTROL
    ld a,200
    PIT_WRITE pitTimerWriteCh1,IO_PIT_CH1
    xor a
    PIT_WRITE pitTimerWriteCh1,IO_PIT_CH1
    call clockRestart
    call counterRead
    ld e,l
    ld b,0
.probe:
    call counterRead
    ld a,l
    sub e
    jp nz,.ready
    dec b
    jp nz,.probe
    ret
.ready:
    ld a,1
    ld (pitActive),a
    ret

; Сброс отсчёта с OUT2=0: открывает выход несущей на время эффекта.
; Входа нет, AF меняется. Старые отметки кадра после этого недействительны.
clockRestart:
    ld a,0B0h
    PIT_WRITE pitTimerWriteControl,IO_PIT_CONTROL
    xor a
    PIT_WRITE pitTimerWriteCh2,IO_PIT_CH2
    PIT_WRITE pitTimerWriteCh2,IO_PIT_CH2
    ret

; Выход HL=защёлкнутое значение CH2. AF меняется, BC и DE сохранены.
counterRead:
    IF PROFILE == MX
    jp io_pitRead
    ELSE
    ld a,080h
    ld (IO_PIT_CONTROL),a
    ld a,(IO_PIT_CH2)
    ld l,a
    ld a,(IO_PIT_CH2)
    ld h,a
    ret
    ENDIF
    ENDIF

; Начать отсчёт кадра перед рисованием. Входа нет, AF/HL меняются.
frameBegin:
    call pollExit
    IF HAS_PIT
    ld a,(pitActive)
    or a
    ret z
    call counterRead
    ld (frameStart),hl
    ENDIF
    ret

; frameWait и frameNoiseWait завершают обычный кадр (40 мс).
; intervalNoiseWait: B=период 0..255 мс от frameBegin, A=0..160 бит шума.
; Ноль сразу возвращает управление. На STD шум занимает часть программной
; паузы; на ВИ53 вычитается уже затраченное время. AF/BC/DE/HL меняются.
frameWait:
    xor a
frameNoiseWait:
    ld b,40
intervalNoiseWait:
    ld c,a
    ld a,b
    or a
    ret z
    push bc
    ld l,b
    ld h,0
    ld d,h
    ld e,l
    add hl,hl
    add hl,hl
    add hl,de
    dec a
    rrca
    rrca
    rrca
    and 31
    ld e,a
    add hl,de                  ; 5*мс + (мс-1)/8, при 40 мс ровно 204 кванта.
    IF HAS_PIT
    ld a,b
    cp 40
    jp nc,.budget              ; У обычного кадра сохраняем весь звук выстрела или осыпи.
    ; Два тика ВИ53 занимают примерно один шумовой отсчёт PC5.
    ; Вычтем время рисования до запуска шумовой огибающей.
    ld a,(pitActive)
    or a
    jp z,.budget
    push hl
    call counterRead
    ex de,hl
    ld hl,(frameStart)
    ld a,l
    sub e
    ld l,a
    ld a,h
    sbc a,d
    or a
    rra
    ld d,a
    ld a,l
    rra
    ld e,a
    pop hl
    ld a,l
    sub e
    ld l,a
    ld a,h
    sbc a,d
    ld h,a
    jp nc,.budget
    ld hl,1                     ; У просроченного кадра остаётся один шумовой отсчёт.
.budget:
    ENDIF
    ld a,h
    or a
    jp nz,.fit
    ld a,l
    cp c
    jp nc,.fit
    ld c,l                     ; Короткий интервал ограничивает длину шума.
.fit:
    ld a,l
    sub c
    ld l,a
    ld a,h
    sbc a,0
    ld h,a
    push hl
    ld a,c
    or a
    call nz,noiseBurst
    pop hl
    pop bc
    IF HAS_PIT
    ld a,(pitActive)
    or a
    jp z,.software
    ld h,0
    ld l,b
    ld d,h
    ld e,l
    add hl,hl
    add hl,hl
    add hl,de
    add hl,hl
    ld b,h
    ld c,l                     ; BC = мс × 10 тиков ВИ53.
    ld hl,(frameStart)
    ex de,hl
.wait:
    call counterRead
    ld a,e
    sub l
    ld l,a
    ld a,d
    sbc a,h
    cp b
    jp c,.wait
    ret nz
    ld a,l
    cp c
    jp c,.wait
    ret
    ENDIF
.software:
    ld a,h
    or l
    ret z
    ld d,h
    ld b,l
    ld a,b
    or a
    jp z,.full
.slice:
    ld c,22
.delay:
    dec c
    jp nz,.delay
    dec b
    jp nz,.slice
    ld a,d
    or a
    ret z
.full:
    dec d
    ld b,0
    jp .slice

; Вход HL=делитель низкого тона ВИ53 под шумовой атакой.
; Эффект запускается до frameBegin. AF меняется, в STD работает один PC5.
toneStart:
    IF HAS_PIT
    ld a,(pitActive)
    or a
    ret z
    call clockRestart
    ld a,036h
    PIT_WRITE pitTimerWriteControl,IO_PIT_CONTROL
    ld a,l
    PIT_WRITE pitTimerWriteCh0,IO_PIT_CH0
    ld a,h
    PIT_WRITE pitTimerWriteCh0,IO_PIT_CH0
    ENDIF
    ret

; Выключить несущую. AF меняется.
toneStop:
    IF HAS_PIT
    ld a,(pitActive)
    or a
    ret z
    ld a,036h
    PIT_WRITE pitTimerWriteControl,IO_PIT_CONTROL
    ENDIF
    ret

; Завершить игру, освободить таймер MXOS и вернуть управление загрузчику.
gameKey:
    call keyScan
    IF PROFILE == RF
    ; Нижний Esc матрицы MX читается как дополнительный пробел таблицей RAMFOS.
    cp ' '
    jp nz,.code
    ld a,0FFh
    ld (IO_KEYB_A),a
    ld a,(IO_KEYB_B)
    and 4
    jp z,.space
    ld a,0BFh                  ; PA6 × PB2, настоящий пробел находится на PA5.
    ld (IO_KEYB_A),a
    ld a,(IO_KEYB_B)
    and 4
    jp z,platformExit
.space:
    xor a
    ld (IO_KEYB_A),a           ; Вернуть обычный выбор всех колонок.
    ld a,' '
.code:
    ENDIF
    cp KEY_CLEAR
    jp z,platformExit
    cp KEY_EXIT
    jp z,platformExit
    ret

; Клавиша выхода действует и внутри анимации. Сохранить регистры кадра.
pollExit:
    push af
    ld a,(PC5_MODE-2)          ; В режиме 82h все строки отпущены при PB2..PB7=1.
    or 3
    inc a
    jp z,.done
    push bc
    push de
    push hl
    call gameKey
    pop hl
    pop de
    pop bc
.done:
    pop af
    ret

platformExit:
.stack: ld sp,0                 ; Точка возврата RUN, в том числе из глубины эффекта.
    ld a,PC5_LOW
    ld (PC5_MODE),a
    call toneStop
    COLOR EXIT_COLOR
    IF PROFILE == MX
    ld a,(pitOwned)
    or a
    ret z
    ld a,TIMER_RELEASE
    MXOS_CALL_REGS MXOS_DOS_TIMER
    ret
    ELSE
    IF PROFILE == RF
    jp bios_reboot
    ELSE
    jp mon2_reboot
    ENDIF
    ENDIF

    IF PROFILE == MX
    DEFINE TIMING_PIT_WRITES_ONLY
    INCLUDE "../../sdk/asm/lib/timing-pit.inc"
    ENDIF

; Вывести ASCII-строку из DE в экран с HL (адрес начального байта).
; Шрифт 6×8 KOI8 встроен для всех сред. Все регистры меняются.
; panelText: та же строка внутри HUD. На туче STD чёрные буквы на светлом фоне.
panelText:
    IF !HAS_COLOR_BG
    ld a,(weather)
    cp 3
    jp nz,hudText
    ld a,INACTIVE_INK
    SET_INK
    ld a,0FFh
    ld b,255
    jp textMode
    ENDIF
hudText:
    ld b,255
boundedText:                   ; B — максимум символов (1..255).
    IF !HAS_COLOR_BG
    xor a
textMode:
    ld (textNext.inverse+1),a
    ENDIF
textNext:
    ld a,(de)
    or a
    ret z
    inc de
    push bc
    push de
    push hl
    ex de,hl
    cp 32
    jp c,.unknown
    cp 127
    jp c,.glyphIndex
.unknown:
    ld a,'?'
.glyphIndex:
    sub ' '
    ld l,a
    ld h,0
    ld b,h
    ld c,l
    add hl,hl
    add hl,hl
    add hl,bc
    ld bc,packedFont
    add hl,bc
    ld bc,0880h                ; Восемь строк, маркер конца входного байта.
.glyph:
    push de
    ld de,0500h
.bit:
    ld a,c
    add a,a
    ld c,a
    jp nz,.have
    ld a,(hl)
    inc hl
    rla
    ld c,a
.have:
    ld a,e
    rla
    ld e,a
    dec d
    jp nz,.bit
    pop de
    add a,a
    IF !HAS_COLOR_BG
.inverse: xor 0
    ENDIF
    ld (de),a
    inc e
    dec b
    jp nz,.glyph
    pop hl
    pop de
    pop bc
    inc h
    dec b
    jp nz,textNext
    ret

    INCLUDE "sound.inc"

noiseState: DB 0A7h
pitActive:  DB 0
pitOwned:   DB 0
frameStart: DW 0
