;---------------------------------------------------------------------------
; Открыть меню и залить его фон, рамка толщиной один пиксель.
; Вход: HL — адрес верхнего левого байта VRAM, B — ширина в полосах (3..48),
; C — высота в пикселях (10..255), A — аппаратный атрибут рамки и фона.
; Выход: CF=0, меню активно до следующего menuBox. При выходе за экран
; CF=1, меню закрыто, VRAM сохранена. AF/BC/DE/HL меняются.
;---------------------------------------------------------------------------
menuBox:
    ld e,a
    xor a
    ld (menuWidth),a
    ld a,h
    sub SCREEN_FIRST_PAGE
    cp SCREEN_COLUMNS
    jp nc,.invalid
    add a,b
    jp c,.invalid
    cp SCREEN_COLUMNS+1
    jp nc,.invalid
    ld a,b
    cp 3
    jp c,.invalid
    ld a,c
    cp 10
    jp c,.invalid
    dec a
    add a,l
    jp c,.invalid
    ld a,c
    ld (menuHeight),a
    ld a,b
    ld (menuWidth),a
    ld (menuOrigin),hl
    ld a,e
    ld (menuInk),a
    SET_INK
    ld e,080h
.column:
    push hl
    ld (hl),255
    ld d,c
    dec d
    dec d
.row:
    inc l
    ld (hl),e
    dec d
    jp nz,.row
    inc l
    ld (hl),255
    pop hl
    inc h
    ld e,0
    dec b
    ret z                      ; DEC сохраняет сброшенный перенос проверки высоты.
    ld a,b
    cp 1
    jp nz,.column
    inc e
    jp .column
.invalid:
    scf
    ret

;---------------------------------------------------------------------------
; Вывести строку внутри открытого меню, удалив остаток старой строки справа.
; Вход: B — отступ от левого края в полосах, C — от верхнего в пикселях
; (минимум 1), DE — ASCII с нулём, A — краска текста. Фон берётся из menuBox.
; Выход: пересекающие рамку строки пропускаются, длинные обрезаются справа.
; AF/BC/DE/HL меняются. Физическая карта грунта сохранена.
;---------------------------------------------------------------------------
menuText:
    push af
    ld a,b
    or a
    jp z,.outside
    ld a,(menuWidth)
    sub b
    jp c,.outside
    cp 2
    jp c,.outside
    dec a
    push af                    ; Ёмкость поля в символах.
    ld a,c
    or a
    jp z,.badRow
    ld a,(menuHeight)
    sub c
    jp c,.badRow
    cp 9
    jp c,.badRow
    ld hl,(menuOrigin)
    ld a,l
    add a,c
    ld l,a
    ld a,h
    add a,b
    ld h,a
    pop af
    ld b,a
    pop af
    SKIP8 .textInk
    and 0F0h
    ld c,a
    ld a,(menuInk)
    and 15
    or c
.textInk:
    SET_INK
    push bc
    push hl
    xor a
.clear:
    call fillGlyph
    inc h
    dec b
    jp nz,.clear
    pop hl
    pop bc
    jp boundedText
.badRow:
    pop af
.outside:
    pop af
    ret

;---------------------------------------------------------------------------
; Вывести «название - значение» с общей колонкой значений.
; Вход: B,C,A как у menuText, D — отступ значения в полосах, HL — два слова
; с адресами нуль-терминированных ASCII-строк. Перед значением нужны три
; свободные позиции относительно начала поля. Неверные координаты пропускаются.
; Выход: обе части ограничены рамкой и разделителем. AF/BC/DE/HL меняются.
;---------------------------------------------------------------------------
menuPair:
    push af
    ld a,b
    or a
    jp z,.invalid
    ld a,d
    sub b
    jp c,.invalid
    cp 3
    jp c,.invalid
    ld a,(menuWidth)
    sub d
    jp c,.invalid
    cp 2
    jp c,.invalid
    pop af
    push af
    push bc
    push de
    ld e,(hl)
    inc hl
    ld d,(hl)
    inc hl
    push hl
    call menuText
    pop hl
    pop de
    pop bc
    pop af
    ld b,d
    dec b
    dec b
    dec b
    push af
    push bc
    push hl
    ld de,menuDash
    call menuText
    pop hl
    pop bc
    pop af
    inc b
    inc b
    inc b
    ld e,(hl)
    inc hl
    ld d,(hl)
    jp menuText
.invalid:
    pop af
    ret

menuOrigin: DW 0
menuWidth:  DB 0
menuHeight: DB 0
menuInk:    DB 0
menuDash:   DB " - ",0


;---------------------------------------------------------------------------
; Заполнить знакоместо 8×8. Вход: HL — верхний байт экрана, A — узор.
; Выход: восемь байтов записаны с текущим цветом. Регистры и флаги сохранены.
;---------------------------------------------------------------------------
fillGlyph:
    push hl
    DUP 8
    ld (hl),a
    inc l
    EDUP
    pop hl
    ret
