; Заставка и рекорды делят временные страницы. В игре здесь нулевая
; окраина поля сил. До старта её очищает prepare, при повторе — flyScores.
TITLE_X      = 8000h
TITLE_Y      = 8200h
TITLE_OLD    = 8400h
    ASSERT TITLE_OLD+2*256+2 <= 8800h

;----------------------------------------------------------------------------
; вход: адреса точек прошлого кадра, последний адрес нулевой.
;       Если старший бит адреса снят, размер точки 1×1.
; выход: очищены затронутые байты. SP восстановлен, меняются AF, HL.
;----------------------------------------------------------------------------
titleErase:
    ld hl,0
    add hl,sp
    ld (.restore+1),hl
    ld sp,TITLE_OLD
.loop:
    pop hl
    ld a,h
    or a
    jp z,.restore
    jp p,.pixel
    xor a
    ld (hl),a
    inc l
    ld (hl),a
    inc h
    ld (hl),a
    dec l
    ld (hl),a
    jp .loop
.pixel:
    or 80h
    ld h,a
    ld (hl),0
    jp .loop
.restore:
    ld sp,0
    ret

;----------------------------------------------------------------------------
; вход: координаты заставки, подготовленные маски точки и большого кольца.
; выход: экран и список адресов TITLE_OLD обновлены. Все регистры меняются.
;----------------------------------------------------------------------------
titleDraw:
    call drawStars
    call drawRing
;----------------------------------------------------------------------------
; вход: старшие байты координат, смещения .x, .y и .column, число точек
;       в .count (0 означает 256). Видеопамять уже подготовлена.
; выход: добавлены точки и список стирания TITLE_OLD. Меняются AF, BC, DE, HL.
;----------------------------------------------------------------------------
titlePlot:
    ld de,TITLE_OLD
    ld c,0
.loop:
    ld h,high TITLE_Y+1
    ld l,c
    ld a,(hl)
    or a
    jp z,.next
.y:
    add a,20
    ld (de),a
    inc de
    ld b,a
    ld h,high TITLE_X+1
    ld a,(hl)
.x:
    add a,3
    ld l,a
    rrca
    rrca
    rrca
    and 31
.column:
    add a,98h
    ld (de),a
    inc de
    ld h,a
    ld a,l
    ld l,b
    and 7
    add a,a
    add a,low dotBits
    push de
    ld e,a
    ld d,high dotBits
    ld a,c
    and 2
    ld a,0B0h
    jp z,.color
    ld a,0F0h
.color:
    ld (IO_COLOR),a
    ld a,(de)
    or (hl)
    ld (hl),a
    inc l
    ld a,(de)
    or (hl)
    ld (hl),a
    inc e
    ld a,(de)
    or a
    jp z,.done
    inc h
    or (hl)
    ld (hl),a
    dec l
    ld a,(de)
    or (hl)
    ld (hl),a
.done:
    pop de
.next:
    inc c
    ld a,c
.count:
    cp TITLE_COUNT
    jp nz,.loop
.finish:
    xor a
    ld (de),a
    inc de
    ld (de),a
    ret
