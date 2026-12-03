;----------------------------------------------------------------------------
; MXOS
; Подключить KOI-7R. Вход: DE = база 16 выровненных страниц MAIN для
; полных таблиц FastK7, у остальных профилей параметров нет.
; Выход: A = 0, CF = 0, активны шрифт, векторы и кодировка KOI-7R.
; HL, B и флаги изменяются, DE и C сохранены.
;----------------------------------------------------------------------------
attach:
    IFDEF K7_DYNAMIC_LOWER
    ld hl,k7LowerPages
    ld a,d
    ld b,K7_LOWER_BYTES/256
.page:
    ld (hl),a
    inc hl
    inc a
    dec b
    jp nz,.page
    ENDIF
    ld hl,K7_RAW
    ld (bios_upper.charGen),hl
    ld a,0FFh
    ld (bios_upper.koi7),a
    INCLUDE "bind.inc"
    xor a
; Фиксированная кодировка. SET_ENCODING принимает любое A и сохраняет регистры и флаги.
setEncoding:
    ret
;----------------------------------------------------------------------------
; MXOS
; Запрос ресурсов движка, A = FONT_RENDER_QUERY. Возвращает CF = 0,
; DE = верхний шрифт, HL = база нижней таблицы, BC = размер в байтах,
; A = 1 при наличии нижней таблицы. Без нижних страниц HL, BC и A равны 0.
; FastK7 отвергает смену режима. Остальные профили принимают BUILD и DISABLE
; с тем же результатом. Неизвестная операция: CF = 1, A = DOS_ERR_UNSUPPORTED.
;----------------------------------------------------------------------------
service:
    IFDEF K7_DYNAMIC_LOWER
    or a
    jp nz,unsupported
    ld a,(k7LowerPages)
    ld h,a
    ld l,0
    ld de,K7_RAW
    ld bc,K7_LOWER_BYTES
    ld a,1
    ret
k7LowerPages: DS K7_LOWER_BYTES/256,0
    ELSE
    cp FONT_RENDER_DISABLE+1
    jp nc,unsupported
    ld hl,0
    ld de,K7_RAW
    ld bc,0
    xor a
    ret
    ENDIF
unsupported:
    ld a,DOS_ERR_UNSUPPORTED
    scf
    ret
    INCLUDE "bench.inc"
