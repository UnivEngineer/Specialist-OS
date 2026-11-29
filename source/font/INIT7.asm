; Инициализатор резидентных движков с фиксированным шрифтом KOI-7R.
    INCLUDE "../../sdk/asm/mxos.inc"
    INCLUDE "../../sdk/asm/formats/font.inc"
    INCLUDE "../../sdk/asm/formats/font-init.inc"
    ORG FONT_INIT_ADDR
    jp initialize
    DB 'FIN1',1

;----------------------------------------------------------------------------
; MXOS
;
; Подготовить таблицы движка шрифта по протоколу FIN1.
;
; вход:
;   A = FONT_INIT_GENERATE, HL = FONT_INIT_REQUEST в MAIN. Для FastK7 поле
;   lower указывает на 4 КиБ страниц MAIN, поле engine — на тело FNT1.
;
; выход:
;   A = 0, CF = 0. Для FastK7 заполнены 16 страниц. У остальных вариантов
;   таблицы встроены. При отказе A = DOS_ERR_UNSUPPORTED, CF = 1.
;   При генерации AF/BC/DE/HL рабочие.
;----------------------------------------------------------------------------

initialize:
    cp FONT_INIT_GENERATE
    jp z,generate
    ld a,DOS_ERR_UNSUPPORTED
    scf
    ret
generate:
    ld e,(hl)
    inc hl
    ld d,(hl)
    inc hl
    inc hl
    inc hl
    push hl
    ld hl,FONT_ENGINE_HEADER-FONT_ENGINE_BASE+7
    add hl,de
    ld a,(hl)
    cp FONT_FORMAT_KOI7+3
    pop hl
    jp nz,ready
    ld a,(hl)
    inc hl
    ld h,(hl)
    ld l,a
    ex de,hl
    ; Во второй половине каждой верхней страницы хранится исходный глиф.
    ld bc,FONT_ADDR-FONT_ENGINE_BASE+128
    add hl,bc
    push hl
    MACRO BUILD_PAIR middle
    ld b,8
.row:
    ld c,128
.glyph:
    ld a,(hl)
    IF middle
    rrca
    rrca
    and 00Fh
    ELSE
    add a,a
    add a,a
    ENDIF
    ld (de),a
    ld a,e
    or 080h
    ld e,a
    ld a,(hl)
    DUP 4
    rlca
    EDUP
    IF middle
    and 0F0h
    ELSE
    and 003h
    ENDIF
    ld (de),a
    ld a,e
    and 07Fh
    ld e,a
    inc e
    inc hl
    dec c
    jp nz,.glyph
    ld e,0
    inc d
    ld a,l
    add a,128
    ld l,a
    jp nc,.next
    inc h
.next:
    dec b
    jp nz,.row
    ENDM
    BUILD_PAIR 0
    pop hl
    BUILD_PAIR 1
ready:
    xor a
    ret
    ASSERT $ <= FONT_INIT_END
