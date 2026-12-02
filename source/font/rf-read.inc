;----------------------------------------------------------------------------
; MXOS
; Прочитать символ под курсором RAMFOS, включая прямо нарисованный игрой.
; вход: MAIN, установлен FNT1, C63Eh = координаты нижнего левого пикселя.
; выход: A = первый совпавший печатный код или FFh. BC/DE/HL сохранены,
; флаги изменены. Видеопамять, цвет, курсор и состояние шрифта сохранены.
;----------------------------------------------------------------------------
ramfosGetGlyph:
    push bc
    push de
    push hl
    ld hl,(0C63Eh)
    ld b,6
    ld a,h
    add a,a
    and 7
    ld c,a                    ; Смещение от старшего бита видеобайта
    ld a,h
    rrca
    rrca
    and 3Fh
    add a,high MX_SCREEN_BASE
    ld h,a
    ld a,l
    sub 7
    ld l,a
    ld de,ramfosScreenRows
.row:
    push bc
    push hl
    ld a,(hl)
    inc h
    ld l,(hl)
    ld h,a
    ld a,c
    or a
    jp z,.bits
.shift:
    add hl,hl
    dec c
    jp nz,.shift
.bits:
    xor a
.bit:
    add hl,hl
    rla
    dec b
    jp nz,.bit
    ld (de),a
    inc de
    pop hl
    pop bc
    inc l
    ld a,e
    cp low (ramfosScreenRows+8)
    jp nz,.row
    ld a,(mon2_vars.inverse)
    add a,0FFh                ; CF=1 для любого ненулевого значения.
    sbc a,a
    ld (.inverse+1),a
    ld c,20h
.candidate:
    ld hl,ramfosScreenRows
    ld b,0
.compare:
    push hl
    call ramfosGlyphRow
.inverse: xor 0
    and 03Fh
    pop hl
    cp (hl)
    inc hl
    jp nz,.miss
    inc b
    ld a,b
    cp 8
    jp nz,.compare
    ld a,c
    jp .done
.miss:
    inc c
    jp nz,.candidate
    ld a,0FFh
.done:
    pop hl
    pop de
    pop bc
    ret

; B = строка 0..7, C = код. Вернуть в A биты текущего глифа FNT1.
; За страницей карты SmallRF лежат последовательные восьмибайтные глифы.
ramfosGlyphRow:
    ld hl,(bios_upper.charGen)
    dec h
    ld l,c
    ld a,(hl)
    inc h
    ld l,0
    ld d,0
    ld e,a
    ex de,hl
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,de
    ld d,0
    ld e,b
    add hl,de
    ld a,(hl)
    ret

ramfosScreenRows: DS 8,0
