;----------------------------------------------------------------------------
; RAMFOS. Границы заданы в пикселях, HL — курсор. Копирование всех строк
; и 48 байтовых столбцов выполняет BIOS. Выход — как у saveCursorPosX0.
;----------------------------------------------------------------------------
scrollUp:
    push hl
    ld a,l
    add a,2
    ld hl,(v_topLineHeight)
    ld e,h
c_scrolUpEx:
    jp c,rfScrollDone           ; 9Ah в нижней служебной строке: Y+12 вышло за экран.
    sub e
    jp c,rfScrollDone           ; 92h над началом рабочей области.
    and 0FEh
    ld c,l                      ; Y назначения
    ld l,e                      ; Y источника
    ld e,a                      ; высота
    add a,c
    jp rfMoveRect
scrollDownX0:
    ld h,0
scrollDown:
    push hl
    ld a,l
    sub 8
    inc h
    dec h
    jp z,.start
    add a,10
.start:
    ld l,a
    ld a,(v_screenHeight+1)
    sub l
    jp c,rfScrollDone
    and 0FEh                    ; Оригинал копирует пары от нижней границы.
    ld e,a
    ld a,(v_screenHeight+1)
    sub e
    ld l,a
    add a,10
    ld c,a
    ld a,l
rfMoveRect:
    push af                     ; Y освобождённой полосы
    ld a,e
    or a
    jp z,.fill
    ld h,090h
    ld b,h
    ld d,48
    call ctrlCopyRect
.fill:
    pop af
    call ctrlFillTen
rfScrollDone:
    pop hl
saveCursorPosX0:
    ld h,0
    jp saveCursorPos

; Очистка рабочей области и двойной 1Fh следуют правилам RAMFOS.
; BIOS заполняет каждую полосу высотой 10; видимые служебные строки сохраняются.
rfClear:
    ld a,INIT_SCREEN_COLOR
    call setColor
    ld c,10
.next:
    push bc
    ld a,c
    call ctrlFillTen
    pop bc
    ld a,c
    add a,10
    ld c,a
    cp 240
    jp c,.next
    ld hl,v_dblClear
    ld a,01Fh
    cp (hl)
    call z,bottomLineHide
    ld (v_dblClear),a
    ld a,(v_topLineHeight)
    or a
    call z,clearTopLine2
    ld a,(v_screenHeight)
    cp 250
    jp nz,loc_CE4B
    ld a,240
    call ctrlFillTen
    ld a,246
    call ctrlFillTen
loc_CE4B:
    ld a,(v_topLineHeight+1)
    sub 2
    ld l,a
    jp saveCursorPosX0
clearTopLine2:
    xor a
    jp ctrlFillTen
clearLine:
    ld a,d
    sub e
    jp ctrlFillTen
