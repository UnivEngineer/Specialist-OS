; Выбор палитры разрешён до первого раунда, пока свободны страницы взрывов.
; Таблица из build.py содержит старший байт адреса, число пар, затем пары
; (младший байт, XOR). Страница 00h содержит начало игры, конец отмечен FFh.
; Повторное применение восстанавливает исходную палитру.
; Входа нет. Выход — изменены палитра и адреса переходов, все регистры.
PATCH_END_PAGE = 0FFh
switchColors:
    ld a,(colors8)
    xor 1
    ld (colors8),a
    ld de,colorPatch
.page:
    ld a,(de)
    cp PATCH_END_PAGE
    ret z
    ld h,a
    inc de
    ld a,(de)
    ld b,a
    inc de
.byte:
    ld a,(de)
    ld l,a
    inc de
    ld a,(de)
    xor (hl)
    ld (hl),a
    inc de
    dec b
    jp nz,.byte
    jp .page
colors8:    DB 0
hardwareMX: DB 0

; Вход A=цвет М-К. Выход — выставлен цвет, регистры и флаги сохранены.
; На MX отдельный переход переводит восемь красок в палитру на чёрном фоне.
ink8:
    ld (STD_KEYB_C),a
    ret
previewInk:
    push af
    push hl
    push de
    rrca
    rrca
    rrca
    rrca
    and 15
    ld e,a
    ld d,0
    ld hl,mkInks
    add hl,de
    ld a,(hl)
    ld (IO_COLOR),a
    pop de
    pop hl
    pop af
    ret
mkInks: DB 0F0h,0E0h,0F0h,0E0h,0D0h,0C0h,0D0h,0C0h
        DB 0B0h,0A0h,0B0h,0A0h,090h,000h,090h,000h
