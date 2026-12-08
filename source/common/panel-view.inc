; Клавиши панели NC и FilePick. A=клавиша, B=строк в колонке,
; C=абсолютный индекс курсора, D=последний индекс непустого каталога.
; CF=1 и A=новый индекс для клавиши навигации. Иначе CF=0, A сохранён.
panelViewKey:
    cp 0Ch
    jp z,.first
    cp 0Ah
    jp z,.last
    cp 08h
    jp z,.back
    cp 18h
    jp z,.forward
    ld b,1
    cp 19h
    jp z,.back
    cp 1Ah
    jp z,.forward
    or a
    ret
.back:
    ld a,c
    sub b
    jp nc,.ready
.first:
    xor a
    jp .ready
.forward:
    ld a,c
    add a,b
    jp c,.last
    cp d
    jp c,.ready
.last:
    ld a,d
.ready:
    scf
    ret

;----------------------------------------------------------------------------
; MXOS
;
; Получить абсолютные координаты базовой линии ячейки.
;
; вход: HL=PANEL_VIEW, A=индекс видимой ячейки (0..lines*columns-1).
; выход: DE=координаты BIOS (X/2, Y), BC/HL сохранены, AF разрушены.
;----------------------------------------------------------------------------
    IFNDEF PICK_RF_ONLY
panelViewSlotPosition:
    push bc
    push hl
    push af
    ld e,(hl)
    inc hl
    ld d,(hl)
    ld a,d
    sub high MX_SCREEN_BASE
    add a,a
    add a,a
    ld d,a
    ld a,8
    add a,e
    ld e,a
    ld bc,PANEL_VIEW.lines-1
    add hl,bc
    ld b,(hl)
    inc hl
    inc hl
    ld a,(hl)
    add a,a
    add a,a
    ld c,a
    inc hl
    inc hl
    pop af
.column:
    cp b
    jp c,.row
    sub b
    push af
    ld a,d
    add a,c
    ld d,a
    pop af
    jp .column
.row:
    ld b,a
    or a
    jp z,.done
    ld c,(hl)
    ld a,e
.next:
    add a,c
    dec b
    jp nz,.next
    ld e,a
.done:
    pop hl
    pop bc
    ret

; MXOS. Найти ячейку по адресу в VRAM.
; Вход: HL=PANEL_VIEW, DE=абсолютный адрес внутри занятой ячейки.
; Выход: A=индекс (сверху вниз, слева направо), BC/DE/HL и флаги рабочие.
panelViewSlotAt:
    ld a,e
    sub (hl)
    ld e,a
    inc hl
    ld a,d
    sub (hl)
    ld d,a
    inc hl
    inc hl
    inc hl
    ld b,(hl)
    inc hl
    inc hl
    ld c,(hl)
    inc hl
    inc hl
    ld a,d
    ld d,0
.column:
    sub c
    jp c,.row
    push af
    ld a,d
    add a,b
    ld d,a
    pop af
    jp .column
.row:
    ld a,e
.next:
    sub (hl)
    jp c,.done
    inc d
    jp .next
.done:
    ld a,d
    ret
    ENDIF

;----------------------------------------------------------------------------
; MXOS
;
; Минимально сдвинуть окно, чтобы выбранная запись стала видимой.
;
; вход: HL=абсолютный индекс выбранной записи, DE=текущий первый индекс,
; B=вместимость видимого окна (1..255). Индексы беззнаковые 16-битные.
; выход: HL=новый первый индекс, A=индекс ячейки, DE сохранён, BC/флаги рабочие.
;----------------------------------------------------------------------------
panelViewReveal:
    ld a,l
    sub e
    ld c,a
    ld a,h
    sbc a,d
    jp c,.before
    jp nz,.after
    ld a,c
    cp b
    jp nc,.after
    ld h,d
    ld l,e
    ret
.before:
    xor a
    ret
.after:
    dec b
    ld a,l
    sub b
    ld l,a
    ld a,h
    sbc a,0
    ld h,a
    ld a,b
    ret

    IFDEF PANEL_VIEW_SCROLL
;----------------------------------------------------------------------------
; MXOS
;
; Сдвинуть общую часть списка в пределах RECT и между его колонками.
;
; вход: HL=PANEL_VIEW, A=сдвиг в строках (1..lines), B=1 вперёд / 2 назад,
; DE=растровый колбэк HL/BC=абсолютные адреса, D/E=ширина/высота; он сохраняет
; BC/DE/HL. Колбэк не должен повторно вызывать panelViewScroll.
; выход: AF/BC/DE/HL разрушены; вызывающий дорисовывает новые ячейки.
;----------------------------------------------------------------------------
panelViewScroll:
    ex de,hl
    ld (panelViewCopy+1),hl
    ex de,hl
    push bc
    push af
    ld e,(hl)
    inc hl
    ld d,(hl)
    push de
    ld bc,PANEL_VIEW.height-1
    add hl,bc
    ld a,(hl)
    ld (panelBitmapHeight),a
    inc hl
    inc hl
    ld b,(hl)
    inc hl
    ld c,(hl)
    inc hl
    ld d,(hl)
    inc hl
    ld e,(hl)
    pop hl
    ; Стек содержит число строк и направление. Умножаем на шаг Y.
    pop af
    push bc
    ld b,a
    xor a
.pixels:
    add a,e
    dec b
    jp nz,.pixels
    ld e,a
    pop bc
    ld a,b
    ex (sp),hl
    ld b,h
    pop hl
    jp panelScrollColumns
panelViewCopy:
    jp 0
    DEFINE PANEL_BITMAP_COPY panelViewCopy
    INCLUDE "panel-bitmap-scroll.inc"
    ENDIF
