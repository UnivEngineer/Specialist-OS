; Вход: HL = начало старших таблиц, A = 6 Packed, 7 Hybrid, 8 Fast.
; Промежуточный растр KOI7 содержит строки 0,4,1,5,2,6,3,7 по 128 шестибитовых значений.
prepareSeven:
    cp 6
    jp z,packedSeven
    push hl
    cp 7
    jp nz,.reorder
    ld de,2048
    add hl,de
    ex de,hl
    pop hl
    push hl
    ld bc,1024
    call moveBytesForward      ; Третья таблица Hybrid сохраняет раскладку Rotate.
.reorder:
    pop hl
    ld (sevenBase+1),hl
    ld bc,0102h
    call swapSevenRows
    ld bc,0204h
    call swapSevenRows
    ld bc,0306h
    call swapSevenRows
    ld bc,0506h
    call swapSevenRows
    ; После перестановки строки идут 0..7. Разворачиваем с конца на месте.
    ld hl,(sevenBase+1)
    ld de,2047
    add hl,de
    push hl
    ld de,1024
    call sub_hl_de
    pop de
    ld b,8
.row:
    ld c,128
.byte:
    ld a,(packing)
    cp 7
    ld a,(hl)
    jp nz,.fast
    rlca
    rlca
    rlca
    rlca
    and 0F0h
    ld (de),a
    push de
    call sevenLeft
    ld a,(hl)
    rrca
    rrca
    and 0Fh
    jp .store
.fast:
    ld (de),a
    push de
    call sevenLeft
    ld a,(hl)
    rrca
    rrca
    and 0C0h
.store:
    ld (de),a
    pop de
    dec de
    dec hl
    dec c
    jp nz,.byte
    call sevenLeft
    dec b
    jp nz,.row
    jp finishImage
sevenLeft:
    ld a,e
    sub 128
    ld e,a
    ret nc
    dec d
    ret
; B и C — индексы двух строк. Гостевой буфер может начинаться с любого адреса.
swapSevenRows:
    ld a,b
    call sevenRow
    push hl
    ld a,c
    call sevenRow
    pop de
    ld b,128
.loop:
    ld c,(hl)
    ld a,(de)
    ld (hl),a
    ld a,c
    ld (de),a
    inc hl
    inc de
    dec b
    jp nz,.loop
    ret
sevenRow:
    rrca
    ld e,0
    jp nc,.even
    ld e,128
.even:
    and 3
    ld d,a
sevenBase: ld hl,0
    add hl,de
    ret
packedSeven:
    ; Три раскладки получаются поворотом исходных 6 бит на 2, 4 и 6.
    ; Каждая плоскость находится на 1024 байта дальше предыдущей.
    ld bc,1024
.loop:
    push bc
    ld b,(hl)
    ld a,b
    rlca
    rlca
    rlca
    rlca
    ld c,a
    and 3
    ld e,a
    ld a,b
    add a,a
    add a,a
    or e
    ld (hl),a                 ; (b << 2) | (b >> 4)
    ld de,1024
    add hl,de
    ld a,b
    rrca
    rrca
    and 0Fh
    ld e,a
    ld a,c
    and 0F0h
    or e
    ld (hl),a                 ; (b << 4) | (b >> 2)
    ld de,1024
    add hl,de
    ld a,b
    rrca
    rrca
    and 0C0h
    or b
    ld (hl),a                 ; (b << 6) | b
    ld de,-2047
    add hl,de
    pop bc
    dec bc
    ld a,b
    or c
    jp nz,.loop
    jp finishImage
