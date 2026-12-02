    INCLUDE "../../sdk/asm/mxos.inc"
    INCLUDE "bios-imports.inc"
    INCLUDE "../../sdk/asm/formats/font.inc"
    INCLUDE "geometry.inc"
    INCLUDE "../../sdk/asm/formats/font-init.inc"
    ORG FONT_INIT_ADDR
    jp initialize
    DB 'FIN1',1

;----------------------------------------------------------------------------
; MXOS
;
; Подготовить таблицы движка шрифта по протоколу FIN1 для 6×8.
;
; вход:
;   a = FONT_INIT_IMPORT или FONT_INIT_GENERATE. hl = адрес FONT_INIT_REQUEST в MAIN.
;   Для импорта flat указывает на 256 глифов по 8 строк.
;
; выход:
;   При IMPORT обновлены восемь страниц глифов в промежуточном образе
;   движка, при GENERATE подготовлены нижние плоскости Packed или Fast
;   (Rotate обходится без них). a = 0, cf = 0. Остальные регистры меняются.
;----------------------------------------------------------------------------

initialize:
    ld (operation),a
    ld e,(hl)
    inc hl
    ld d,(hl)
    inc hl
    push de
    ld e,(hl)
    inc hl
    ld d,(hl)
    inc hl
    ex de,hl
    ld (flatSource),hl
    ex de,hl
    ld e,(hl)
    inc hl
    ld d,(hl)
    ex de,hl
    ld (lowerBase),hl
    ex de,hl
    pop hl
    push hl
    ld de,39
    add hl,de
    ld a,(hl)
    ld (mode),a
    inc hl
    inc hl
    inc hl
    ld e,(hl)
    inc hl
    ld d,(hl)
    ex de,hl
    ld a,(operation)
    cp FONT_INIT_RESIDENT
    jp nc,.resident
    ld bc,FONT_ENGINE_BASE
    push de
    ld d,b
    ld e,c
    call biosEngineSubtract
    pop de
    pop bc
    add hl,bc
    jp .source
.resident:
    pop bc                  ; HL уже содержит физический адрес растра в MAIN.
.source:
    ld (source),hl
    ld a,(operation)
    cp FONT_INIT_RESIDENT_IMPORT
    jp z,importFlat
    or a
    jp z,importFlat
    ld a,(mode)
    cp 2
    jp z,generateFull
    cp 1
    jp z,generatePacked
    xor a
    ret
generateFull:
    call prepareFull
    xor a
    ret
generatePacked:
    call prepareLower
    xor a
    ret
importFlat:
    ; Transpose glyph-major c*8+y to row pages y*256+c. This conversion
    ; belongs to the initializer: FONT does not know engine bitmap layouts.
    ld hl,(source)
    ex de,hl
    ld hl,(flatSource)
    ld c,8
importRow:
    push hl
    ld b,0
importGlyph:
    ld a,(hl)
    and 63
    push bc
    ld b,a
    ld a,(mode)
    cp 1
    ld a,b
    jp nz,importStore
    rrca
    rrca
    and 0C0h
    or b
importStore:
    ld (de),a
    ld bc,8
    add hl,bc
    pop bc
    inc e
    dec b
    jp nz,importGlyph
    inc d
    pop hl
    inc hl
    dec c
    jp nz,importRow
    IFDEF FONT_TALL
    ld hl,(source)
    ld d,h
    dec d
    call importMargin
    ld hl,(source)
    ld a,h
    add a,7
    ld h,a
    inc a
    ld d,a
    call importMargin
    ; Две точки Ё в верхнем поле, затем просвет и семь полных строк буквы Е.
    ld hl,(source)
    ld l,0B3h
    ld a,(hl)
    dec h
    ld (hl),a
    inc h
    ld (hl),0
    ld d,h
    inc d
    ld e,l
    ld l,0E5h
    ld b,7
.yo:
    ld a,(hl)
    ld (de),a
    inc h
    inc d
    dec b
    jp nz,.yo
    ENDIF
    xor a
    ret
    IFDEF FONT_TALL
;----------------------------------------------------------------------------
; MXOS
; При импорте повторить край рамок и блоков KOI8-R в соседнем поле.
; вход: H = страница крайней строки тела, D = страница поля, обе в MAIN.
; выход: записаны 256 байтов, сохранён BC, изменены AF, HL, DE.
;----------------------------------------------------------------------------
importMargin:
    ld l,0
    ld e,l
.code:
    ld a,l
    cp 80h
    jp c,.blank
    cp 93h
    jp c,.copy
    cp 0A0h
    jp c,.blank
    cp 0BFh
    jp nc,.blank
    cp 0A3h
    jp z,.blank
    cp 0B3h
    jp z,.blank
.copy:
    ld a,(hl)
    jp .store
.blank:
    xor a
.store:
    ld (de),a
    inc e
    inc l
    jp nz,.code
    ret
    ENDIF
prepareSource:
    ld hl,(source)
    IFDEF FONT_TALL
    dec h
    ENDIF
    ret
    INCLUDE "prepare-packed.inc"
    INCLUDE "prepare-full.inc"
source:         DW 0
flatSource:     DW 0
lowerBase:      DW 0
mode:           DB 0
operation:      DB 0
    ASSERT $ <= packedP3
