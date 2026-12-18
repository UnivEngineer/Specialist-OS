;---------------------------------------------------------------------------
; Реализация ввода, вывода, звука, часов и возврата в ОС «Специалиста».
;---------------------------------------------------------------------------
; Сброс отсчёта с OUT2=0: открывает выход несущей на время эффекта.
; Входа нет, AF меняется. Старые отметки кадра после этого недействительны.
clockRestart:
    ld a,0B0h
    call pitTimerWriteControl
    xor a
    call pitTimerWriteCh2
    call pitTimerWriteCh2
    ret

; Выход HL=защёлкнутое значение CH2. AF меняется, BC и DE сохранены.
counterRead:
    jp readDirect
readDirect:
    ld a,080h
    ld (IO_PIT_CONTROL),a
    ld a,(IO_PIT_CH2)
    ld l,a
    ld a,(IO_PIT_CH2)
    ld h,a
    ret

; Начать отсчёт кадра перед рисованием. Входа нет, AF/HL меняются.
frameBegin:
    call pollExit
    ld a,(pitActive)
    or a
    ret z
    call counterRead
    ld (frameStart),hl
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
    call alarmTick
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
    ld a,(pitActive)
    or a
    ret z
    call clockRestart
    ld a,036h
    call pitTimerWriteControl
.tune:
    ld a,l
    call pitTimerWriteCh0
    ld a,h
    call pitTimerWriteCh0
    ret

; Выключить несущую. AF меняется.
toneStop:
    xor a
    ld (alarmLast),a
    ld a,(pitActive)
    or a
    ret z
.mute:
    ld a,036h
    call pitTimerWriteControl
    ret

; Опрос общей матрицы ВВ55. Входа нет. Выход A=клавиша либо FFh.
; Восстанавливаем режим 82h. BC/DE/HL сохранены, AF меняется.
gameKey:
keyScan:
    ld a,(IO_KEYB_B)
    or 3
    cp 255
    ret z
    push bc
    push hl
    cpl
    ld b,a
    ld a,091h
    ld (IO_KEYB_MODE),a
    ld a,(IO_KEYB_A)
    cpl
    ld l,a
    ld a,(IO_KEYB_C)
    cpl
    and 15
    ld h,a
    ld a,082h
    ld (IO_KEYB_MODE),a
    ld c,0
    ld a,b
    rrca
    rrca
.row:
    rrca
    jp c,.found
    push af
    ld a,c
    add a,12
    ld c,a
    pop af
    jp .row
.found:
    ld b,12
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
.col:
    add hl,hl
    jp c,.read
    inc c
    dec b
    jp nz,.col
    ld a,255
    jp .done
.read:
    ld b,0
    ld hl,keys
    add hl,bc
    ld a,(hl)
.done:
    pop hl
    pop bc
    ret
; Столбцы PC3..PC0, PA7..PA0. Обе позиции I (ЙЦУКЕН и QWERTY).
keys:
    DB 255,255,KEY_UP,KEY_DOWN,KEY_TAB,KEY_EXIT,32,KEY_LEFT,255,KEY_RIGHT,255,13
    DB 255,255,255,255,'I',255,255,255,255,255,255,255
    DS 12,255
    DB 255,255,255,255,255,255,255,'I',255,255,255,255
    DB 255,"1234567890",255
    DB KEY_EXIT,255,255,255,255,255,255,255,255,255,255,KEY_EXIT

; Внутри анимации запомнить запрос меню до ближайшего прицеливания.
; Входа нет. Сохраняет регистры и флаги. Повтор удерживаемого Esc подавлен.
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
    cp KEY_EXIT
    jp nz,.restore
    ld hl,lastKey
    cp (hl)
    jp z,.restore
    ld (menuPending),a
.restore:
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
    ld a,(pitOwned)
    or a
    jp z,.return
    ld a,TIMER_RELEASE
    MXOS_CALL_REGS MXOS_DOS_TIMER
.return:
    jp mon2_reboot
toCaller:
    ret

    DEFINE TIMING_PIT_WRITES_ONLY
    INCLUDE "../../sdk/asm/lib/timing-pit.inc"
    INCLUDE "machine.inc"

;---------------------------------------------------------------------------
; Вход hudText/panelText: DE — строка ASCII со значками 127..140 и нулём,
; HL — первый байт экрана, цвет задан, строка помещается на экране.
; boundedText/panelField дополнительно
; принимают B=лимит 1..255. panelText/panelField инвертируют текст на туче STD.
; Выход: DE указывает за последним выведенным знаком, H на следующую полосу,
; L сохранён. AF/BC меняются. Точки шрифта 6×8 занимают знакоместо 8×8.
;---------------------------------------------------------------------------
panelText:
    ld b,255
panelField:
    SKIP16 boundedText
    ld a,(weather)
    cp 3
    jp nz,boundedText
    ld a,INACTIVE_INK
    SET_INK
    ld a,0FFh
    jp textMode

hudText:
    ld b,255
boundedText:                   ; B — максимум символов (1..255).
    xor a
textMode:
    ld (textNext.evenInk+1),a
    ld (textNext.oddInk+1),a
    ld (textNext.blankInk+1),a
    ld (textNext.symbolInk+1),a
    push hl
    call alarmPoll
    pop hl
textNext:
    ld a,(de)
    or a
    ret z
    inc de
    cp 32
    jp z,.blank
    push bc
    push de
    push hl
    ex de,hl
    cp INFINITY_LEFT
    ld hl,infinityBits
    jp z,.half
    cp INFINITY_RIGHT
    jp nz,.ascii
    ld hl,infinityBits+8
.half:
    ld b,8
.symbol:
    ld a,(hl)
.symbolInk: xor 0
    ld (de),a
    inc hl
    inc e
    dec b
    jp nz,.symbol
    jp .advance
.ascii:
    cp 32
    jp c,.unknown
    cp ICON_BASE
    jp c,.glyphIndex
    ld hl,nukeIcon
    jp z,.half
    dec a                      ; Знак радиации хранится вне упакованной таблицы.
    cp ICON_END-1
    jp c,.glyphIndex
.unknown:
    ld a,'?'
.glyphIndex:
    sub 33
    ld l,a
    ld h,0
    ld b,h
    ld c,l
    add hl,hl
    add hl,hl
    add hl,bc
    ld bc,packedFont
    add hl,bc
    ld c,(hl)                  ; Восемь крайних битов, старший идёт первым.
    ld b,4
.pair:
    inc hl
    ld a,c
    add a,a
    ld c,a
    ld a,(hl)
    rra                        ; Старшая тетрада с битом слева.
    rrca
    rrca
    and 03Eh
.evenInk: xor 0
    ld (de),a
    inc e
    ld a,c
    add a,a
    ld c,a
    ld a,(hl)
    rla                        ; Младшая тетрада с битом справа.
    add a,a
    and 03Eh
.oddInk: xor 0
    ld (de),a
    inc e
    dec b
    jp nz,.pair
.advance:
    pop hl
    pop de
    pop bc
.next:
    inc h
    dec b
    jp nz,textNext
    ret
.blank:
.blankInk: ld a,0
    call fillGlyph
    jp .next

; Две половины знака бесконечности для столбцов Pack и Own.
INFINITY_LEFT  = 1
INFINITY_RIGHT = 2
infinityBits: DB 0,038h,046h,041h,041h,046h,038h,0
              DB 0,01Ch,062h,082h,082h,062h,01Ch,0

    INCLUDE "sound.inc"

noiseState: DB 0A7h
pitActive:  DB 0
pitOwned:   DB 0
frameStart: DW 0
