; Клиент UI_GFX с очередью. UI_KEY_WATCH_STATE задаёт его IO_KEY_STATE.
    DEFINE COMMAND_QUEUE_DLL_CALL uiKeyWatchCall

;----------------------------------------------------------------------------
; MXOS
;
; Отключить проверку контакта в следующем пакете UI_GFX.
; вход: параметры отсутствуют.
; выход: DE пакета обнулён, HL = 0, остальные регистры и флаги сохранены.
;----------------------------------------------------------------------------
uiKeyWatchReset:
    ld hl,0
    ld (cqPacket+2),hl
    ret

;----------------------------------------------------------------------------
; MXOS
;
; Во время рисования следить за отпусканием стрелки, доставленной из EXEC.
; вход: A = код io_bankKeyPoll, состояние потока содержит координаты контакта.
; выход: для стрелки в пакет UI_GFX записан контакт и применён KEY_REPEAT_ARROW
;   после первого повтора. Для остальных клавиш контакт сброшен.
;   BC и DE сохранены, AF и HL рабочие.
;----------------------------------------------------------------------------
uiKeyWatchArrow:
    call uiKeyWatchReset
    cp 08h                  ; Влево
    jp z,uiKeyWatchArm
    sub 18h                 ; Вправо, вверх, вниз
    cp 3
    ret nc
uiKeyWatchArm:
    ld a,(UI_KEY_WATCH_STATE+IO_KEY_STATE.repeatCount)
    cp KEY_REPEAT_FIRST
    jp z,uiKeyWatchPack
    ld a,KEY_REPEAT_ARROW
    ld (UI_KEY_WATCH_STATE+IO_KEY_STATE.repeatCount),a
uiKeyWatchPack:
    ld hl,(UI_KEY_WATCH_STATE+IO_KEY_STATE.column)
    ld a,(UI_KEY_WATCH_STATE+IO_KEY_STATE.rowMask)
    ; Старшая тетрада D содержит номер бита ряда, младшая — маску PC.
    push bc
    ld b,0
uiKeyWatchBit:
    rrca
    jp c,uiKeyWatchRow
    inc b
    jp uiKeyWatchBit
uiKeyWatchRow:
    ld a,b
    pop bc
    DUP GFX_KEY_ROW_SHIFT
        add a,a
    EDUP
    or h
    ld h,a
    ld (cqPacket+2),hl
    ret

;----------------------------------------------------------------------------
; MXOS
;
; Начать опрос после отрисовки. Задержка первого повтора стрелки отсчитывается
; с этого момента, чтобы время обработки предыдущего нажатия не засчиталось.
; вход: HL = UI_KEY_WATCH_STATE.
; выход: A = текущий тик, BC, DE и HL сохранены. Флаги рабочие.
;----------------------------------------------------------------------------
uiKeyWatchTicks:
    call io_bankKeyTicks
    push af
    ld a,(cqPacket+3)
    or a
    jp z,uiKeyWatchTicksDone
    ld a,(UI_KEY_WATCH_STATE+IO_KEY_STATE.repeatCount)
    cp KEY_REPEAT_FIRST
    jp nz,uiKeyWatchTicksDone
    pop af
    ld (UI_KEY_WATCH_STATE+IO_KEY_STATE.repeatStart),a
    ret
uiKeyWatchTicksDone:
    pop af
    ret

;----------------------------------------------------------------------------
; MXOS
;
; Выполнить пакет UI_GFX и отметить размыкание контакта во время рисования.
; вход: HL = привязанный UI_GFX, DE = пакет командной очереди.
; выход: CF/A ошибки mx_routeCall. После отпускания следующее замыкание того
;   же контакта считается новым нажатием. BC, DE и HL рабочие.
;----------------------------------------------------------------------------
uiKeyWatchCall:
    call mx_routeCall
    ret c
    ld a,d
    or a
    ret nz
    dec e
    ret nz
    call uiKeyWatchReset
    ld a,0FFh
    ld (UI_KEY_WATCH_STATE+IO_KEY_STATE.lastKey),a
    xor a
    ret
