;----------------------------------------------------------------------------
; MXOS
; FIN1. Построить десятистрочные плоскости RAMFOS в зарезервированной MAIN.
; вход: A = FONT_INIT_GENERATE, HL = FONT_INIT_REQUEST, engine и lower
; заданы установщиком. Встроенный растр содержит десять страниц по 256 кодов.
; выход: CF=0, A=0, таблицы готовы. При другой операции CF=1,
; A=DOS_ERR_UNSUPPORTED. Регистры рабочие.
;----------------------------------------------------------------------------
    INCLUDE "../../sdk/asm/mxos.inc"
    INCLUDE "../../sdk/asm/formats/font.inc"
    INCLUDE "../../sdk/asm/formats/font-init.inc"
    ORG FONT_INIT_ADDR
    jp initialize
    DB 'FIN1',1
initialize:
    cp FONT_INIT_GENERATE
    jp z,.generate
    ld a,DOS_ERR_UNSUPPORTED
    scf
    ret
.generate:
    ld e,(hl)
    inc hl
    ld d,(hl)
    inc hl
    inc hl
    inc hl
    ld c,(hl)
    inc hl
    ld b,(hl)
    push bc
    ld hl,32+10
    add hl,de
    ld c,(hl)
    inc hl
    ld b,(hl)
    inc hl
    inc hl
    ld a,(hl)                 ; Старший байт размера нижней таблицы.
    ld hl,-FONT_ENGINE_BASE
    add hl,bc
    add hl,de
    dec h                     ; Перед восемью строками тела лежит верхний край.
    ld (source+1),hl
    ld hl,packed
    cp high (5*256*10)
    jp nz,.planes
    ld hl,full
.planes:
    pop de
.plane:
    ld a,(hl)
    cp 255
    jp z,.done
    ld c,a
    inc hl
    ld a,(hl)
    inc hl
    push hl
    ld (mask+1),a
    ld b,0
    ld hl,mask
    ld a,l
    sub c
    ld l,a
    ld a,h
    sbc a,b
    ld h,a
    ld (turn+1),hl
source: ld hl,0
    ld b,10
.row:
    ld c,0
.glyph:
    ld a,(hl)
turn: jp mask
    DUP 6
    rlca
    EDUP
mask: and 0
    ld (de),a
    inc hl
    inc de
    dec c
    jp nz,source.glyph
    dec b
    jp nz,source.row
    pop hl
    jp initialize.plane
initialize.done:
    xor a
    ret
packed: DB 4,0FFh, 6,0FFh, 255
full:   DB 2,0FCh, 4,003h, 4,0F0h, 6,00Fh, 6,0C0h, 255
    ASSERT $ <= FONT_INIT_END
