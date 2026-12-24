;----------------------------------------------------------------------------
; вход: MAIN, flash — оставшиеся кадры вспышки, стек игры.
; выход: после белой и голубой фаз восстановится жёлтый цвет кольца.
;        Установлен INK_PORT, уменьшен ненулевой flash. Меняются AF.
;----------------------------------------------------------------------------
ringInk:
    ld a,(flash)
    or a
    ld a,YELLOW
    jp z,.set
    ld a,(flash)
    dec a
    ld (flash),a
    cp 2
    ld a,CYAN
    jp c,.set
    ld a,WHITE
.set:
    ld (INK_PORT),a
    ret

;----------------------------------------------------------------------------
; вход: MAIN, неподвижная ЧД на заставке или в HIGH SCORES. protectRing
;       сохранила исходную маску, oldRing — левый верхний угол. Стек игры.
; выход: следующий кадр в занятых кольцом байтах. Соседние точки XOR
;        сохраняются. Меняются AF, BC, DE, HL и цвет.
;----------------------------------------------------------------------------
animateRing:
    call ringInk
    ld hl,(oldRing)
    ld d,high RING_SHADOW
    ld b,4
.column:
    ld e,l
    push hl
    ld c,18
.line:
    ld a,(de)
    or a
    jp z,.empty
    ld (hl),a
.empty:
    inc e
    inc l
    dec c
    jp nz,.line
    pop hl
    inc h
    inc d
    dec b
    jp nz,.column
    ld a,(ringPhase)
    inc a

;----------------------------------------------------------------------------
; вход: A — номер кадра по модулю 8. MAIN, DI, стек игры. drawRing задала
;       сдвиг и oldRing, setSize — размер. Рисовать до восстановления тел.
; выход: две движущиеся дуги и блик на диске. Меняются AF, BC, DE, HL,
;        ringPhase и цвет. Каждый блик расширяет только занятый байт.
;        На время чтения пяти пар координат SP перенесён и восстановлен.
;----------------------------------------------------------------------------
ringGlints:
    and 7
    ld (ringPhase),a
    ld b,a
    ld a,(ringLevel)
    add a,a
    add a,a
    add a,a
    or b
    ld l,a
    ld h,0
    add hl,hl
    ld d,h
    ld e,l
    add hl,hl
    add hl,hl
    add hl,de
    ld de,glintBits
    add hl,de
    ex de,hl
    ld hl,0
    add hl,sp
    ld (.restore+1),hl
    ex de,hl
    ld sp,hl
    ld a,WHITE
    ld (INK_PORT),a
    ld hl,(oldRing)
    ld b,h
    ld c,l
    DUP 5
        pop de
        ld a,(ringShift)
        add a,e
        ld e,a
        and 7
        add a,low glintMasks
        ld l,a
        ld h,high glintMasks
        ld l,(hl)
        ld a,e
        rrca
        rrca
        rrca
        and 3
        add a,b
        ld h,a
        ld e,l
        ld a,d
        add a,c
        ld l,a
        ld a,(hl)
        or e
        ld (hl),a
    EDUP
.restore:
    ld sp,0
    ret

ringPhase: db 0
ringShift: db 0
    ALIGN 8
glintMasks:
    DUP 8, bit
        db (1C0h >> bit) & 255
    EDUP
