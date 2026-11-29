; Два голоса оригинальной партитуры. Одна пара команд PC5 соответствует
; одному шагу счётчиков ZX. Длина ноты в 7B72h выражена в 256 таких шагах.
music_source EQU STREAM_BASE+$-stream
    DISP 07335h
music_note:
    push de
    ld a,d
    ld hl,08B00h
    call music_wave
    ex de,hl
    ld (music_a_minus+1),hl
    pop de
    ld a,e
    ld hl,0E100h
    call music_wave
    ex de,hl
    ld (music_b_minus+1),hl
    ld hl,08B00h
    ld de,0E100h
    ld a,(07B72h)
    ld (music_units),a
.unit:
    ld a,4
    ld (music_blocks),a
.block:
    ld a,8
    ld (music_groups+1),a
    ld bc,0FFE3h
music_loop:
    DUP 8,i
        ld a,(de)
        ld (bc),a
        inc de
        nop
        ld a,(hl)
        ld (bc),a
        inc hl
        IF i < 2
            nop
        ENDIF
    EDUP
music_groups:
    ld a,8
    dec a
    ld (music_groups+1),a
    jp nz,music_loop
    ; Обе таблицы имеют хвост в 64 байта. В конце блока вернуть адреса в период.
    push de
music_a_minus:
    ld de,0
.a:
    add hl,de
    ld a,h
    cp 08Bh
    jp nc,.a
    ld a,l
    sub e
    ld l,a
    ld a,h
    sbc a,d
    ld h,a
    ex (sp),hl
music_b_minus:
    ld de,0
.b:
    add hl,de
    ld a,h
    cp 0E1h
    jp nc,.b
    ld a,l
    sub e
    ld l,a
    ld a,h
    sbc a,d
    ld h,a
    ex de,hl
    pop hl
    ld a,(music_blocks)
    dec a
    ld (music_blocks),a
    jp nz,music_note.block
    ld a,(music_units)
    dec a
    ld (music_units),a
    jp nz,music_note.unit
    ld a,00Ah
    ld (0FFE3h),a
    ret
music_units:  db 0
music_blocks: db 0
music_end:
    ASSERT music_end <= 07413h
    ENT

music_wave_source EQU STREAM_BASE+$-stream
    DISP 07A7Fh
; HL — начало таблицы, A — значение счётчика из 7300h. После двух полупериодов
; добавляем 64 байта начала волны, включая повторное чтение коротких периодов.
music_wave:
    push hl
    cpl
    inc a
    ld b,a
    ld c,a
.low:
    ld (hl),00Ah
    inc hl
    dec b
    jp nz,.low
    ld b,c
.high:
    ld (hl),00Bh
    inc hl
    dec b
    jp nz,.high
    ex de,hl
    pop hl
    ld b,64
.tail:
    ld a,(hl)
    ld (de),a
    inc hl
    inc de
    dec b
    jp nz,.tail
    xor a
    sub c
    ld e,a
    ld d,0FFh
    ex de,hl
    add hl,hl
    ex de,hl
    ret
; Та же длительность единицы 256 отсчётов для паузы. Клавиатуру опрашивает
; исходный проигрыватель перед следующей нотой.
music_rest:
    ld a,00Ah
    ld (0FFE3h),a
    ld a,(07B72h)
    ld c,a
.outer:
    ld b,64
.inner:
    DUP 57
        nop
    EDUP
    dec b
    jp nz,.inner
    dec c
    jp nz,.outer
    ret
music_wave_end:
    ASSERT music_wave_end <= 07B70h
    ENT
