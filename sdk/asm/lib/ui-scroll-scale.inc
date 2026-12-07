; Floor(A * BC / DE) for BC <= DE and DE != 0. Accumulate the remainder
; against DE-BC before adding BC, so the 16-bit sum cannot overflow.
scrollScale:
    or a
    ret z
    push af
    ld a,e
    sub c
    ld e,a
    ld a,d
    sbc a,b
    ld d,a
    ld hl,0
    xor a
    ld (scrollQuotient),a
    pop af
scrollScaleStep:
    push af
    ld a,l
    sub e
    ld a,h
    sbc a,d
    jp c,scrollScaleAdd
    ld h,a
    ld a,l
    sub e
    ld l,a
    ld a,(scrollQuotient)
    inc a
    ld (scrollQuotient),a
    jp scrollScaleNext
scrollScaleAdd:
    add hl,bc
scrollScaleNext:
    pop af
    dec a
    jp nz,scrollScaleStep
    ld a,(scrollQuotient)
    ret
scrollQuotient: DB 0
