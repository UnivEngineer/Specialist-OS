;----------------------------------------------------------------------------
; RAMFOS. Прокрутка только видимой рабочей области.
; Вход: HL — курсор. Для c_scrolUpEx: A — нижняя граница, L/E —
;   начала приёмника и источника, на стеке сохранён HL курсора.
; Выход: курсор в прежней строке в X=0. AF/BC/DE/HL рабочие.
;----------------------------------------------------------------------------
scrollUp:
    push hl
    ld a,l
    add a,2
    ld hl,(v_topLineHeight)
    ld e,h
c_scrolUpEx:
    jp c,rfScrollDone           ; 9Ah в нижней служебной строке: Y+12 вышло за экран.
    ld d,a
    ld a,l
    ld hl,v_topLineHeight
    cp (hl)
    jp c,rfScrollDone
    ld l,a
    ld a,(v_screenHeight)
    cp d
    jp c,rfScrollDone           ; Перенос в нижней служебной строке не двигает текст.
    ld a,d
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
    ld a,(v_topLineHeight)
    cp l
    jp c,.top
    ld l,a
.top:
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

;----------------------------------------------------------------------------
; RAMFOS. Очистить рабочую область. Два 1Fh подряд скрывают служебные строки.
; Вход: параметры отсутствуют, границы заданы в v_topLineHeight/v_screenHeight.
; Выход: курсор в начале рабочей области. AF/BC/DE/HL рабочие.
;----------------------------------------------------------------------------
rfClear:
    ld a,INIT_SCREEN_COLOR
    call setColor
    ld hl,v_dblClear
    ld a,01Fh
    cp (hl)
    call z,bottomLineHide
    ld (v_dblClear),a
    ld a,(v_topLineHeight)
.next:
    push af
    call ctrlFillTen
    pop af
    add a,10
    ld hl,v_screenHeight
    cp (hl)
    jp c,.next
    cp 250
    jp nz,loc_CE4B
    ld a,246                    ; Хвост экрана при скрытых служебных строках.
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
