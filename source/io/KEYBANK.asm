; MX keyboard. Only an edge, a due repeat, or a requested caret change enters MAIN.
    INCLUDE "../common/system.inc"
    INCLUDE "timer-hardware.inc"
    INCLUDE "banked/transport-imports.inc"
    INCLUDE "banked/key-imports.inc"
    ORG BANK_MOVE_BACKWARD
    INCLUDE "../mem/local-backward.inc"
    ASSERT moveBytesBackward == BANK_MOVE_BACKWARD
keyClickSettle:
    ld a,16
.wait:
    dec a
    jp nz,.wait            ; Дать ВИ53 принять новый отсчёт на фронте CLK2.
    pop hl
    ret
    ASSERT $ <= IO_BANK_KEYS
    DS IO_BANK_KEYS-$,0
    jp keyGet
    jp keyPoll
    jp keyRaw
    jp keyGetCursor
    ASSERT $ == io_bankKeyModifiers
    jp keyReadModifiers
    ASSERT $ == io_bankKeyShift
    ; Shift is wired directly to active-low PB1. Normal keyboard mode has B as input.
    ld a,(IO_KEYB_B)
    cpl
    rrca
    and IO_KEY_MOD_SHIFT
    ret

    ASSERT $ == io_bankKeyTicks
    jp keyTicks
    ASSERT $ == io_bankClockRead
keyClockRead:
    push de
    ; Поправка хранится в операнде LXI, локальном для текущей страницы.
    ld de,0
keyBias = $-2
    call io_pitRead
    add hl,de
    pop de
    ret
; Local elapsed-time clock, modulo 256. No bank switch, no timer setup.
keyTicks:
    push hl
    push de
    ld de,IO_KEY_STATE.timed
    add hl,de
    ld a,(hl)
    or a
    jp z,keySoftwareClock
    call keyClockRead
    ld a,h
    cpl
    jp keyClockDone
keySoftwareClock:
    inc hl
    inc (hl)
    inc hl
    jp nz,keySoftRead
    inc (hl)
keySoftRead:
    ld a,(hl)
keyClockDone:
    pop de
    pop hl
    ret

;----------------------------------------------------------------------------
; MXOS
;
; ПС подключён к контакту PA3/PB2.
; Опросить контакты Shift и ПС в одной выборке клавиатуры.
;
; вход:
;   Параметров нет. Доступны порты ВВ55 в текущей странице.
;
; выход:
;   a = маска IO_KEY_MOD_SHIFT и IO_KEY_MOD_CTRL, z = 1 при нулевой маске, cf = 0.
;   Восстановлен режим 82h. bc, de и hl сохранены.
;----------------------------------------------------------------------------

keyReadModifiers:
    ld a,083h
    ld (IO_KEYB_MODE),a
    ld a,0F7h
    ld (IO_KEYB_A),a
    ld a,(IO_KEYB_B)
    cpl
    rrca
    and IO_KEY_MOD_SHIFT | IO_KEY_MOD_CTRL
    push af
    call keyMode82
    pop af
    ret

; Mode 82 selects all columns. FF means no ordinary key (Shift is independent).

;----------------------------------------------------------------------------
; MXOS
;
; Перевести ВВ55 клавиатуры в штатный режим опроса.
;
; вход:
;   Параметров нет.
;
; выход:
;   IO_KEYB_MODE получает 82h, a = 82h. bc, de, hl и флаги сохранены.
;----------------------------------------------------------------------------

keyMode82:
    ld a,082h
    ld (IO_KEYB_MODE),a
    ret
keyPresent:
    call keyMode82
    ld a,(IO_KEYB_B)
    or 3
    cp 0FFh
    ret z
    cp 0FBh
    ret nz
    ; Row 2 alone may be the Ctrl/ПС contact. Leave all other columns
    ; selected to detect a real key in that row, even with Ctrl held.
    ld a,8
    ld (IO_KEYB_A),a
    ld a,(IO_KEYB_B)
    or 3
    cp 0FFh
    push af
    call keyMode82
    pop af
    ret

keyRaw:
    call keyPresent
    ret z
    push hl
    ld hl,ioKeyScan2         ; Сканер сохраняет BC и DE.
    xor a
    call bankCall
    pop hl
    ret

; HL = caller's IO_KEY_STATE. NZ = event (including F1=0), CF = Ctrl.
keyGet:
    call keyPoll
    jp z,keyGet
    ret
; Like keyPoll but ask BIOS to hide a visible caret when it delivers a key.
keyPollCursor:
    push bc
    ld b,e
    jp keySample

keyPoll:
    push bc
    ld b,0
keySample:
    push hl
    push de
    call keyPresent
    jp z,keyReleased
    ld a,(hl)
    inc a
    jp z,keyNew
    ; Test just the previously held physical switch. If it was replaced
    ; between two polls, dispatch the new press without waiting for repeat.
    push hl
    ld de,IO_KEY_STATE.column+1
    add hl,de
    ld a,(hl)
    ld (IO_KEYB_C),a
    dec hl
    ld a,(hl)
    ld (IO_KEYB_A),a         ; Тот же порядок выбора столбца, что и в сканере MAIN.
    inc hl
    inc hl
    ld a,(IO_KEYB_B)
    and (hl)
    call keyMode82
    inc hl                  ; repeatStart follows rowMask
    ld d,(hl)
    pop hl
    jp nz,keyNew
    call keyTicks
    sub d
    inc hl
    cp (hl)
    dec hl
    jp c,keyEmpty
    ld a,(hl)
    cp 081h
    jp z,keyEmpty
    cp 09h
    jp z,keyEmpty           ; Tab переключает панель или фокус один раз.
    jp keyRequest
keyNew:
    ld (hl),0FFh
keyRequest:
    ld c,(hl)               ; Предыдущий контакт для классификации в MAIN.
    push hl
    inc hl
    inc hl
    ld e,(hl)               ; E = private lock bits, D = KOI7 mode
    inc hl
    ld d,(hl)
    ld hl,bankKeyEvent
    xor a
    call bankCall
    ; HL = physical column, C = row number, B = raw key, E = locks.
    ex (sp),hl
    ld (hl),b
    inc hl
    ld (hl),d
    inc hl
    ld (hl),e
    pop de
    push af
    inc b
    jp z,keyResult
    inc hl
    inc hl
    ld (hl),e
    inc hl
    ld (hl),d
    inc hl
    ld (hl),c               ; row mask supplied by the decoder
    inc hl
    push hl
    inc hl                  ; timed
    ld a,(hl)
    or a
    ld de,IO_KEY_STATE.repeatCount-IO_KEY_STATE.timed
    add hl,de
    jp z,keyStamp
    ld a,(hl)
    cp KEY_REPEAT_FIRST
    call z,keyClick
keyStamp:
    dec hl
    call keyTicks
    pop hl
    ld (hl),a
keyResult:
    pop af
    jp keyReturn
keyReleased:
    ld (hl),a
keyEmpty:
    xor a
keyReturn:
    pop de
    pop hl
    pop bc
    ret

; Optional built-in blink at the current BIOS text position. E holds actual
; visibility, so a disabled/zero-height cursor never leads to periodic calls.
keyGetCursor:
    push bc
    push hl
    push de
    ld e,0
    call keyTicks
    sub KEY_CURSOR_HALF
    ld c,a
keyCursorWait:
    call keyPollCursor
    jp nz,keyReturn
    call keyTicks
    sub c
    cp KEY_CURSOR_HALF
    jp c,keyCursorWait
    push hl
    ld a,e
    xor 1
    ld b,a
    ld hl,bankCursorSet
    xor a
    call bankCall
    pop hl
    ld e,a
    cp b
    jp nz,keyCursorOff
    call keyTicks
    ld c,a
    jp keyCursorWait
keyCursorOff:
    call keyGet
    jp keyReturn
keyClick:
    push hl
    call keyClockRead
    ld de,-KEY_CLICK_TICKS
    add hl,de
    ld (keyBias),hl
    ld hl,IO_TIMER_CH2      ; reload mode 0, OUT2 goes low until terminal count
    KEY_CLICK_RELOAD
    jp keyClickSettle
    INCLUDE "pit-tail.inc"
