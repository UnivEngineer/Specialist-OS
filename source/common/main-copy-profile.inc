; Установить код MAIN из защищённого эталона банка DOS. Временное байтовое окно
; читает страницу 0 по HL в C. Стек в MAIN; AF/BC/DE/HL разрушены.
    ld hl,MAIN_PATCH_DOS
    ld de,bankLocalForward
    ld b,MAIN_CLIENT_PATCH_BYTES
    call mainCopyProfileRange
    ld de,bankMoveFullEntry
    ld b,MAIN_MOVE_PATCH_BYTES
    call mainCopyProfileRange
    jp mainCopyProfileReady
mainCopyProfileRange:
    xor a
    call MAIN_PATCH_READ
    ld a,c
    ld (de),a
    inc de
    inc hl
    dec b
    jp nz,mainCopyProfileRange
    ret
mainCopyProfileReady:
