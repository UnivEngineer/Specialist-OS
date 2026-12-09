;----------------------------------------------------------------------------
; MXOS
;
; Расшифровать код матрицы с учётом раскладки и модификаторов.
;
; вход:
;   b = сырой код последнего сканирования, d = режим КОИ-7, e = состояние переключателей.
;   keyDecodeCurrent читает D/E из текущих переменных BIOS. Вход Shift
;   читается с платы клавиатуры.
;
; выход:
;   z = 1 при переключении раскладки, без символа. При z = 0 в a код события, cf
;   означает Ctrl. b сохранён, e содержит обновлённые переключатели.
;----------------------------------------------------------------------------

keyDecodeCurrent:
    ld a,(bios_upper.koi7)
    ld d,a
    call profile_keyLocks
    ld e,a
keyDecode:
    ld a,b
    cp 081h
    jp z,keyToggle
    cp 021h
    jp c,keyModifiers
    cp 07Fh
    jp nc,keyModifiers
    ld a,KEYMAP_JCUKEN
keyMapMode = $-1
    or a
    ld a,b
    jp nz,keyMapDecode
keyHistorical:
    cp 040h
    jp c,keyPunctuation
    call biosKeyRows
    and 2
    rrca
    rrca                    ; bit 7 = Shift released
    xor e
    and 080h
    rrca
    rrca                    ; bit 5 = change case
    xor b
    ld c,a
    ld a,e
    rrca                    ; carry = Russian layout
    ld a,c
    jp nc,keyModifiers
    ld a,d
    or a
    ld a,c
    jp nz,keyRussianCode    ; keep the historical KOI-7 mapping
    xor 020h                ; KOI8-R Cyrillic lowercase starts at C0h
keyRussianCode:
    xor 080h
    jp keyModifiers
keyPunctuation:
    call biosKeyRows
    and 2
    ld a,b
    jp nz,keyModifiers
    xor 010h
    cp 020h
    jp nz,keyModifiers
    ld a,05Fh
keyModifiers:
    ld c,a
    call biosKeyCtrl
    ld a,1
    or a
    ld a,d
    rrca
    rrca
    rrca
    ld a,c
loc_C311:                   ; key ready in A, profiling breakpoint
    ret
keyToggle:
    call biosKeyRows
    and 2
    jp z,keyCaps
    ld a,d
    or a
    ld a,1
    jp z,keyToggleLock
keyCaps:
    ld a,080h
keyToggleLock:
    xor e
    ld e,a
    xor a
    ret

;----------------------------------------------------------------------------
; MXOS. Декодировать банковое событие и определить задержку повтора.
; Вход: B = скрыть курсор, C = предыдущий сырой код (FFh для нового
; нажатия), D/E = кодировка и фиксаторы. Исполняется в MAIN.
; Выход: AF от keyDecode, B = сырой код, C/HL = маски ряда и столбца,
; D = порог повтора, E = фиксаторы. При отпускании B=FFh, Z=1, CF=0.
;----------------------------------------------------------------------------
bankKeyEvent:
    call keyScan2
    push bc
    ld b,a
    cp 0FFh
    call nz,keyDecode
    pop hl                  ; H = запрос скрытия, L = предыдущий код.
    push af
    jp z,keySwitchCoords
    ld a,h
    or a
    call nz,bankCursorHide
keySwitchCoords:
    ld a,b
    ld d,KEY_REPEAT_FIRST
    cp l                    ; Полный скан мог поймать уже другую клавишу.
    jp nz,keyEventCoords
    ld d,KEY_REPEAT_NEXT
keyEventCoords:
    ld a,(keyRow)
    ld c,a
    ld a,1
keyEventRowMask:
    rrca
    dec c
    jp nz,keyEventRowMask
    ld c,a
    ld hl,(keyColumn)
    pop af
    ret

;----------------------------------------------------------------------------
; MXOS
;
; Скрыть курсор до изменения его геометрии или перерисовки под ним.
; Погасить показанный банковый текстовый курсор.
;
; вход:
;   Размещение курсора BIOS должно ещё соответствовать видимому курсору. Значение b
;   вызывающей программы произвольно.
;
; выход:
;   a = фактическая видимость после обработки (0), bc сохранён. При смене видимости
;   обновлены видеопамять и bankCaretVisible.
;----------------------------------------------------------------------------

bankCursorHide:
    push bc
    ld b,0
    call bankCursorSet
    pop bc
    ret
bankCursorSet:
    ld a,(bankCaretVisible)
    cp b
    ret z
    ld a,b
    or a
    jp z,keyDrawCaret
    ld a,(bios_upper.cursorCfg)
    and 08Fh
    jp z,keyNoCaret
    jp m,keyNoCaret
keyDrawCaret:
    ld a,b
    ld (bankCaretVisible),a
    push af
    call drawCursor2
    pop af
    ret
keyNoCaret:
    xor a
    ret
keyColumn:          DW 0
keyRow:             DB 0
bankCaretVisible:   DB 0
