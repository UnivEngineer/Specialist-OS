; Прочитать восемь центральных строк знакоместа RF 6×10 по координатам C63Eh.
; Возвращает первый печатный код или FFh. BC/DE/HL сохранены. Повторённые
; верх и низ не меняют распознавание, маска отбрасывает упаковку Packed.
readRfPlanes:
    push bc
    push de
    push hl
    ld hl,(0C63Eh)
    ld a,h
    add a,a
    and 7
    ld (.phase+1),a
    ld a,h
    rrca
    rrca
    and 63
    add a,high MX_SCREEN_BASE
    ld h,a
    ld a,l
    sub 7
    ld l,a
    call profile_inverseByte
    add a,0FFh
    sbc a,a
    ld (.inverse+1),a
    ld c,20h
.candidate:
    push hl
    ld e,c
    ld d,high fontData
    ld b,8
.row:
    push hl
    ld a,(hl)
    inc h
    ld l,(hl)
    ld h,a
.phase:
    ld a,0
    or a
    jp z,.bits
.shift:
    add hl,hl
    dec a
    jp nz,.shift
.bits:
    ld a,h
    rrca
    rrca
    ld l,a
    ld a,(de)
    xor l
.inverse:
    xor 0
    and 63
    pop hl
    jp nz,.miss
    inc l
    inc d
    dec b
    jp nz,.row
    pop hl
    ld a,c
    jp .done
.miss:
    pop hl
    inc c
    jp nz,.candidate
    ld a,0FFh
.done:
    pop hl
    pop de
    pop bc
    ret
