; HL — текст ASCIIZ (до 1023 байт), DE — ключ в верхнем регистре.
; При успехе HL указывает на непустое значение до конца строки. CR/LF и LF равноправны.
findDefault:
    push de
.next:
    pop de
    push de
.match:
    ld a,(de)
    or a
    jp z,.value
    and 0DFh
    ld b,a
    ld a,(hl)
    and 0DFh
    cp b
    jp nz,.skip
    inc de
    inc hl
    jp .match
.skip:
    ld a,(hl)
    or a
    jp z,.bad
    inc hl
    cp 10
    jp nz,.skip
    jp .next
.value:
    ld a,(hl)
    cp '='
    jp z,.advance
    cp ' '
    jp z,.advance
    cp 9
    jp nz,.skip
.advance:
    inc hl
    ld a,(hl)
    cp ' '
    jp z,.advance
    cp 9
    jp z,.advance
    cp '='
    jp z,.advance
    push hl
    ld b,MAX_PATH-1
.path:
    ld a,(hl)
    or a
    jp z,.end
    cp 13
    jp z,.end
    cp 10
    jp z,.end
    inc hl
    dec b
    jp nz,.path
    pop hl
    jp .bad
.end:
    ld (hl),0
    pop hl
    ld a,(hl)
    or a
    jp z,.bad
    pop de
    ret
.bad:
    pop de
    jp imageError
