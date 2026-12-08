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

; MXOS. A = длина хода, HL = всего, DE = видно, BC = начало окна.
; CF=1 при отсутствии прокрутки, иначе A = смещение движка. Регистры рабочие.
uiCompactPosition:
    push af
    ld a,l
    sub e
    ld e,a
    ld a,h
    sbc a,d
    ld d,a
    jp c,uiCompactEmpty
    or e
    jp z,uiCompactEmpty
    ld a,b
    cp d
    jp c,uiCompactScale
    jp nz,uiCompactLast
    ld a,c
    cp e
    jp c,uiCompactScale
uiCompactLast:
    pop af
    or a
    ret
uiCompactScale:
    pop af
    call scrollScale
    or a
    ret
uiCompactEmpty:
    pop af
    scf
    ret
