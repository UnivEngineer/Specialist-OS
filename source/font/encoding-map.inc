; Установить KOI-8 (A=0) или KOI-7 (A!=0), сохранив AF/BC/DE/HL.
; Переставляются индексы, плоскости глифов сохраняют физический порядок.
setEncoding:
    push af
    push bc
    push de
    push hl
    or a
    jp z,encodingReady
    ld a,0FFh
encodingReady:
    IFDEF RF_COMPACT_PROFILE
    ld (0C62Ch),a               ; Переменная KOI7 исходного RAMFOS.
    ENDIF
encodingOld: cp 0
    jp z,encodingDone
    ld (encodingOld+1),a
    ld (bios_upper.koi7),a
encodingMapFirst:
    ld hl,glyphMap+060h
encodingMapSecond:
    ld de,glyphMap+0E0h
    ld b,31
encodingSwap:
    ld c,(hl)
    ld a,(de)
    ld (hl),a
    ld a,c
    ld (de),a
    inc hl
    inc de
    dec b
    jp nz,encodingSwap
    ; HL указывает на 7Fh. Не меняем глиф-заполнитель пропущенных кодов.
    ld a,(encodingDel)
    ld c,(hl)
    ld (hl),a
    ld a,c
    ld (encodingDel),a
encodingDone:
    pop hl
    pop de
    pop bc
    pop af
    ret
