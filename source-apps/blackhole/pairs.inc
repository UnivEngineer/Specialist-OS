;----------------------------------------------------------------------------
; вход: MAIN, таблицы PAIR_KEEP..PAIR_ODD свободны, параметров нет.
; выход: для каждой маски два варианта выбора через бит среди единиц,
;        число единиц и его нечётность. Меняются AF, BC, DE, HL.
;----------------------------------------------------------------------------
pairTables:
    ld hl,PAIR_KEEP
.byte:
    ld a,l
    ld bc,0
.bit:
    or a
    jp z,.save
    ; Снимаем младшую единицу, затем вторую. Первую оставляем в C.
    inc b
    ld e,a
    dec a
    and e
    ld d,a
    xor e
    or c
    ld c,a
    ld a,d
    or a
    jp z,.save
    inc b
    dec a
    and d
    jp .bit
.save:
    ld (hl),c
    inc h
    ld a,l
    xor c
    ld (hl),a
    inc h
    ld (hl),b
    inc h
    ld a,b
    and 1
    ld (hl),a
    ld h,high PAIR_KEEP
    inc l
    jp nz,.byte
    ret

;----------------------------------------------------------------------------
; вход: HIGH SCORES после ввода, MAIN, готовы pairTables, режим клавиатуры 82h.
; выход: в TEXT_COPY пиксели имён и цифр с учётом места под заголовок.
;        Экран без изменений. CY при нажатии, меняются AF, BC, DE, HL.
;----------------------------------------------------------------------------
pairText:
    xor a
    ld (trimPending),a
    ld de,FLOW_LIMIT-SCORE_DOTS
    ld b,high PAIR_COUNT
    ld l,47
.row:
    call animationKey
    ret c
    ld h,0A1h
.copy:
    ld a,(hl)
    ld c,a
    ld a,h
    sub 0A1h-high TEXT_COPY
    ld h,a
    ld (hl),c
    ld a,(bc)
    ld c,a
    ld a,e
    sub c
    ld e,a
    jp nc,.next
    dec d
.next:
    ld a,h
    add a,0A1h-high TEXT_COPY+1
    ld h,a
    cp 0B1h
    jp c,.copy
    inc l
    ld a,l
    inc a
    and 8
    jp z,.row
    ld a,l
    add a,8
    ld l,a
    cp 207
    jp c,.row
    ld a,d
    or a
    ret p
    ld (trimPending),a
    ; DE — отрицательное число лишних точек. В каждой ячейке 16×8
    ; соединяем соседей попарно, оставляя первую точку каждой пары.
    ; Непарная переходит в следующий проход. Даже у сплошной заливки
    ; после семи проходов остаётся по одной точке в 80 ячейках.
    ld l,47
.group:
    call animationKey
    ret c
    ld h,high TEXT_COPY
.cell:
    ld b,high PAIR_KEEP
.line:
    ld c,(hl)
    ld a,c
    or a
    jp z,.advance
    ld a,(bc)
    ld (hl),a
    xor c
    jp z,.odd
    push bc
    ld c,a
    ld b,high PAIR_COUNT
    ld a,(bc)
    add a,e
    ld e,a
    jp nc,.more
    inc d
    jp z,.enough
.more:
    pop bc
    push de
    ld d,b
    ld b,high PAIR_ODD
    ld a,(bc)
    xor d
    ld b,a
    pop de
    jp .advance
.odd:
    ; Не убрали ни одной точки из непустого байта. Единица была одна.
    inc b
.advance:
    inc l
    ld a,l
    inc a
    and 7
    jp nz,.line
    ld a,l
    sub 8
    ld l,a
    inc h
    ld a,h
    and 1
    jp nz,.line
    ld a,h
    cp high TEXT_COPY+16
    jp c,.cell
    ; Шаг в семь строк таблицы распределяет последний неполный проход.
.step:
    ld a,l
    cp 47+48
    jp nc,.wrap
    add a,160
.wrap:
    sub 48
    ld l,a
    jp .group
.enough:
    ; В последнем байте могли удалить на E единиц больше нужного.
    ld a,c
    pop bc
    ld b,a
    ld c,80h
.restore:
    ld a,e
    or a
    ret z
    ld a,b
    and c
    jp z,.skip
    or (hl)
    ld (hl),a
    dec e
.skip:
    ld a,c
    rrca
    ld c,a
    jp .restore

;----------------------------------------------------------------------------
; вход: первая точка заголовка уже сдвинулась. В TEXT_COPY сохранены
;       маски имён и счёта. Строки текста ещё не двигались.
; выход: только изменённые байты перенесены в VRAM, trimPending сброшен.
;        CY при нажатии, меняются AF, BC, DE, HL.
;----------------------------------------------------------------------------
trimText:
    xor a
    ld (trimPending),a
    ld l,47
.row:
    call animationKey
    ret c
    ld a,l
    sub 47
    and 8
    jp nz,.advance
    ld h,high TEXT_COPY
    ld d,0A1h
    ld e,l
.column:
    ld a,(de)
    cp (hl)
    jp z,.next
    ld a,d
    cp 0ACh
    ld a,WHITE
    jp c,.paint
    ld a,YELLOW
.paint:
    ld (INK_PORT),a
    ld a,(hl)
    ld (de),a
.next:
    inc h
    inc d
    ld a,d
    cp 0B1h
    jp c,.column
.advance:
    ; Убирать лишние биты вразброс по всей таблице.
    ld a,l
    add a,17
    cp 207
    jp c,.same
    sub 160
.same:
    ld l,a
    cp 47
    jp nz,.row
    ret

trimPending: db 0
