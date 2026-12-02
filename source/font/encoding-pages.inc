; Переставляем 31 букву. DEL стирает знакоместо в KOI-7R, FFh хранит Ъ.
setEncoding:
    push af
    push bc
    push de
    push hl
    or a
    jp z,encodingNormalized
    ld a,0FFh
encodingNormalized:
encodingOld: cp 0
    jp z,encodingDone
    ld (encodingOld+1),a
    ld (bios_upper.koi7),a
    ld (0C62Ch),a               ; Флаг KOI исторического ABI RAMFOS.
    IFDEF FONT4_COMPACT
    ld hl,ENCODING_RASTER+0180h
    ld de,ENCODING_RASTER+0380h
    ld c,120
    call swapByte
    ; Последняя запись хранит 7Eh/7Fh и FEh/FFh. Меняем только старшие части.
    ld b,0F0h
    call swapCompactNibbles
    ld b,0Fh
    ld l,0F8h
    ld de,encodingDel
    call swapCompactNibbles
    call refreshCompactReverse
    ELSE
    ld de,encodingDel
    ld h,high ENCODING_RASTER
    ld b,ENCODING_PAGES
    call swapPages
    IF ENCODING_LOWER_SIZE
    ld hl,(ENCODING_LOWER_BASE)
    ld b,ENCODING_LOWER_SIZE/256
    call swapPages
    ENDIF
    ENDIF
encodingDone:
    pop hl
    pop de
    pop bc
    pop af
    ret
    IFNDEF FONT4_COMPACT
; H — первая страница, B — число страниц, DE — сохранённые байты DEL.
swapPages:
    push de
    ld d,h
    ld l,60h
    ld e,0E0h
    ld c,31
    call swapByte
    pop de
    ; HL уже указывает на 7Fh. Обмен сохраняет и восстанавливает DEL.
    ld c,(hl)
    ld a,(de)
    ld (hl),a
    ld a,c
    ld (de),a
    inc de
    inc h
    dec b
    jp nz,swapPages
    ret
    ENDIF
swapByte:
    ld a,(de)
    ld (swapSaved+1),a
    ld a,(hl)
    ld (de),a
swapSaved: ld (hl),0
    inc l
    inc e
    dec c
    jp nz,swapByte
    ret

    IFDEF FONT4_COMPACT
; HL/DE указывают на восьмибайтные записи, B — маска обмена.
swapCompactNibbles:
    ld a,(de)
    xor (hl)
    and b
    ld c,a
    xor (hl)
    ld (hl),a
    ld a,(de)
    xor c
    ld (de),a
    inc de
    inc l
    jp nz,swapCompactNibbles
    ret

; Дубликат занимает 1 КиБ в выравнивании кода перед основным шрифтом.
; В каждой записи пары глифов строки идут от нижней к верхней.
refreshCompactReverse:
    IFDEF FONT_BENCH_STREAM
    ld a,(benchStream)
    or a
    ret nz
    ENDIF
    ld hl,ENCODING_RASTER
    ld de,FONT4_REVERSE_ADDR+7
    ld b,128
compactCopyPair:
    DUP 7
    ld a,(hl)
    ld (de),a
    inc hl
    dec e
    EDUP
    ld a,(hl)
    ld (de),a
    inc hl
    ld a,e
    add a,15
    ld e,a
    jp nc,compactCopyNext
    inc d
compactCopyNext:
    dec b
    jp nz,compactCopyPair
    ret
    ENDIF
encodingDel: DS ENCODING_PAGES+ENCODING_LOWER_SIZE/256,0
