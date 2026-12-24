;----------------------------------------------------------------------------
; вход: STD или RAMFOS, MAIN, режим 82h. Параметров нет. Предыдущую
;       клавишу отпускают до следующего ввода, курсор рисует игра.
; выход: A — код Монитора-2 или RAMFOS. Режим 82h, все столбцы выбраны.
;        Меняются флаги, BC, DE, HL.
;----------------------------------------------------------------------------
legacyMenuKey:
    call titleRelease
.wait:
    call titleKey
    jp z,.wait
    ld a,(machineMode)
    cp IMAGE_MODE_STD
    jp z,.std
    ; Нижний Esc в раскладке RAMFOS совпадает по коду с пробелом.
    ld a,0Fh
    ld (KEY_C),a
    ld a,0BFh
    ld (KEY_A),a
    ld a,(KEY_B)
    and 4
    push af
    xor a
    ld (KEY_A),a
    ld (KEY_C),a
    pop af
    ld a,1Bh
    ret z
    call 0F81Bh
    jp .check
.std:
    call mon2_keyScan
.check:
    cp 80h
    jp nc,legacyMenuKey
    ret

;----------------------------------------------------------------------------
; вход: HL — X/2, нижняя строка Y. DE — ASCII с нулём. Строка 6×8
;       умещается на экране. MAIN, цвет выбран, стек игры.
; выход: строка заменила прежние пиксели, DE указывает на ноль.
;        AF и HL изменены, BC сохранён. Каждый байт шрифта — столбец.
;----------------------------------------------------------------------------
legacyLabelAt:
    push bc
    ld a,h
    add a,a
    ld b,a
    rra
    rrca
    rrca
    and 3Fh
    add a,high FIELD
    ld h,a
    ld a,l
    sub 7
    ld l,a
    ld a,b
    and 7
    ld b,a
    ld a,80h
    jp z,.ready
.shift:
    rrca
    dec b
    jp nz,.shift
.ready:
    ld b,a
.next:
    ld a,(de)
    or a
    jp z,.end
    inc de
    push de
    push hl
    sub ' '
    ld l,a
    ld h,0
    ld d,h
    ld e,l
    add hl,hl
    add hl,hl
    add hl,de
    ld de,scoreFont
    add hl,de
    ex de,hl
    pop hl
    ld c,6
.column:
    ld a,c
    dec a
    jp z,.blank
    ld a,(de)
    inc de
.blank:
    push de
    ld d,a
    ld e,8
.bit:
    ld a,d
    add a,a
    ld d,a
    ld a,b
    jp c,.set
    cpl
    and (hl)
    jp .paint
.set:
    or (hl)
.paint:
    ld (hl),a
    inc l
    dec e
    jp nz,.bit
    pop de
    ld a,l
    sub 8
    ld l,a
    ld a,b
    rrca
    ld b,a
    jp nc,.same
    inc h
.same:
    dec c
    jp nz,.column
    pop de
    jp .next
.end:
    pop bc
    ret

scoreFont:
    INCBIN "../../bin/blackhole/font.bin"
    ASSERT $-scoreFont == 95*5
