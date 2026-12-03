;----------------------------------------------------------------------------
; Один вызов после всех игровых объектов (7005h), перед выводом с 7500h.
; До двух заявок в кадре разрушения, затем до шести за кадр.
; Для каждой заявки запускает исходный конструктор 061Fh:
; выбор скорости, занятие свободного слота и первый XOR. Остаток ждёт
; следующего кадра. Сохраняет BC, DE, HL и цвет текущего спрайта.
;----------------------------------------------------------------------------
explosion_frame:
    ld a,(explosion_pending)
    or a
    jp z,07500h
    push bc
    push de
    push hl
    ld a,(001A5h)
    push af
    ld hl,006F6h
    ld (00627h),hl
    ld b,EXPLOSION_QUOTA
    ld a,(explosion_new)
    or a
    jp z,.loop
    xor a
    ld (explosion_new),a
    ld b,EXPLOSION_FIRST_QUOTA
.loop:
    ld a,(explosion_read)
    ld l,a
    ld h,HIGH EXPLOSION_X
    ld e,(hl)
    inc h
    ld d,(hl)
    dec h
    add a,EXPLOSION_CAPACITY
    ld l,a
    ld c,(hl)
    ld a,c
    and 7                     ; CY=0 сохраняется штатным конструктором при успехе.
    ld (001A5h),a
    call 0061Fh
    jp c,.done                ; Оставить заявку, пока в пуле не освободится место.
    ld a,(explosion_read)
    call explosion_next
    ld (explosion_read),a
    ld hl,explosion_pending
    dec (hl)
    jp z,.done
    dec b
    jp nz,.loop
.done:
    pop af
    ld (001A5h),a
    pop hl
    pop de
    pop bc
    jp 07500h
