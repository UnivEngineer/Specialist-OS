;----------------------------------------------------------------------------
; MXOS
; У края экрана сохранить байты невидимых строк и провести обычное ядро.
; Вход: C = код, Y < 8 или Y = 255. Выход как у baseScalar, стек до 16 байт
; для пикселей. Сохраняются два столбца даже для однобайтной фазы.
;----------------------------------------------------------------------------
tallClippedScalar:
    ld hl,(mon2_vars.cursorY)
    ld a,h
    cp 190
    jp c,.position
    push bc
    call biosEngineNewLine
    pop bc
    jp scalar
.position:
    rrca
    rrca
    and 3Fh
    add a,high MX_SCREEN_BASE
    cp 0BFh
    jp nz,.column
    dec a                     ; Последнее знакоместо целиком в BFxxh.
.column:
    ld h,a
    ld a,l
    sub FONT_TOP_OFFSET
    ld l,0
    ld b,1                    ; Y=255: виртуальная последняя строка в нуле.
    jp nc,.save
    ld l,a
    cpl
    inc a
    ld b,a                    ; Y<8: пропущено 8-Y строк в конце страницы.
.save:
    ld a,b
    ld (.count+1),a
.loop:
    ld d,(hl)
    inc h
    ld e,(hl)
    dec h
    push de
    inc l
    dec b
    jp nz,.loop
    push hl
    call baseScalar
    pop hl
.count: ld b,0
.restore:
    dec l
    pop de
    ld (hl),d
    inc h
    ld (hl),e
    dec h
    dec b
    jp nz,.restore
    ret
