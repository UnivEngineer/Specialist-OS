TITLE_CX    = 384/2
TITLE_CY    = 256/2
PROMPT_LEFT = (48-PROMPT_COLS)/2

;----------------------------------------------------------------------------
; вход: MAIN, скорости в titleVelocity, обычный стек игры, видеопамять доступна.
; выход: после двух отдельных нажатий клавиатура отпущена, phaseSeed
;        установлен. Изменены экран, временные массивы и все регистры.
;----------------------------------------------------------------------------
splash:
    ld hl,extraImages
    ld de,solarField
    ld bc,imageEnd-extraImages
    call copyBytes
    ld a,82h
    ld (KEY_MODE),a
    xor a
    ld (KEY_A),a
    ld (KEY_C),a
    call diskField
    ld hl,titlePoints+TITLE_COUNT
    ld de,TITLE_Y+256
    ld bc,TITLE_COUNT
    call copyBytes
    ld hl,titlePoints
    ld de,TITLE_X+256
    ld bc,TITLE_COUNT
    call copyBytes
    ld hl,TITLE_X
    ld b,TITLE_COUNT
    xor a
.zero:
    ld (hl),a
    ld h,high TITLE_Y
    ld (hl),a
    ld h,high TITLE_X
    inc l
    dec b
    jp nz,.zero
    ld hl,titleVelocity
    ld de,TITLE_VX
    ld bc,1024
    call copyBytes
    ; По X заранее известны и экранная колонка, и маска точки.
    ld c,0
.columns:
    ld a,c
    call letterAddress
    ld a,h
    ld h,high TITLE_COL
    ld l,c
    ld (hl),a
    inc h
    ld (hl),e
    inc c
    jp nz,.columns
    ld hl,TITLE_CX*128
    ld (screenX),hl
    ld hl,TITLE_CY*128
    ld (screenY),hl
    ld a,31
    call setSize
    call clearScreen
    call drawRing
    call protectRing
    call drawStars
    ld c,0
.letters:
    ld l,c
    ld h,high TITLE_X+1
    ld d,(hl)
    ld h,high TITLE_Y+1
    ld e,(hl)
    call letterColor
    call titleXor
    inc c
    ld a,c
    cp TITLE_COUNT
    jp nz,.letters
    call titlePrompt
    call titleRelease
titleWait:
    ld hl,phaseSeed
    inc (hl)
    call z,idleRing
    call titleKey
    jp z,titleWait
    call titlePrompt
    ; Первое нажатие запускает движение сразу. Второе принимаем
    ; только после отпускания первого.
titleFrame:
    call titleMove
    jp c,titleRelease
    call starColors
    jp titleFrame

;----------------------------------------------------------------------------
; вход: MAIN, ожидание первой клавиши, каждые 256 опросов. Параметров нет.
; выход: каждый восьмой вызов меняет кадр диска. Меняются AF, BC, DE, HL.
;----------------------------------------------------------------------------
idleRing:
    ld hl,idleDivider
    inc (hl)
    ld a,(hl)
    and 7
    ret nz
    jp animateRing
idleDivider: db 0

;----------------------------------------------------------------------------
; вход: MAIN, неподвижная заставка, стек игры. Параметров нет.
; выход: первый вызов выводит подсказку, второй восстанавливает фон
;        до движения букв. Меняются цвет, AF, B, DE, HL.
;----------------------------------------------------------------------------
titlePrompt:
    ld a,CYAN
    ld (INK_PORT),a
    ld de,startPrompt
    ld h,high FIELD+PROMPT_LEFT
.column:
    ld l,233
    ld b,7
.line:
    ld a,(de)
    xor (hl)
    ld (hl),a
    inc de
    inc l
    dec b
    jp nz,.line
    inc h
    ld a,h
    cp high FIELD+PROMPT_LEFT+PROMPT_COLS
    jp c,.column
    ret

;----------------------------------------------------------------------------
; вход: заставка в MAIN после движения букв, стек игры. В stars восемь
;       групп по восемь адресов. В байтах кольца маски звёзд и ЧД различны.
; выход: восстановлен синий цвет звёзд, освободившихся от точек надписи.
;        Биты VRAM прежние. AF, B, HL меняются, SP восстановлен.
;----------------------------------------------------------------------------
starColors:
    ld a,BLUE
    ld (INK_PORT),a
    ld hl,0
    add hl,sp
    ld (.restore+1),hl
    ld sp,stars
    ld b,128
.group:
    DUP 8
        pop hl
        ld a,(hl)
        cp b
        jp nz,$+4
        ld (hl),b
    EDUP
    ld a,b
    rrca
    ld b,a
    jp nc,.group
.restore:
    ld sp,0
    ret

    ASSERT titleEnd-titlePoints == 2*TITLE_COUNT

;----------------------------------------------------------------------------
; вход: DI, стек игры. Координаты и скорости букв 8.8. Поле по ячейкам 4×4.
; выход: для каждой буквы обновлена одна точка за раз. Y=0 выключает точку.
;        CY при новом нажатии, остальные флаги и регистры меняются, SP сохранён.
;----------------------------------------------------------------------------
titleMove:
    call animateRing
    call scaleDisk
    ld c,0
.loop:
    ld h,high TITLE_Y+1
    ld l,c
    ld a,(hl)
    or a
    jp z,.next
    ld e,a
    ld h,high TITLE_X+1
    ld d,(hl)
    push de
    call diskStep
    pop de
    call titleXor
    ld h,high TITLE_Y+1
    ld l,c
    ld a,(hl)
    or a
    jp z,.next
    ld e,a
    ld h,high TITLE_X+1
    ld d,(hl)
    call letterColor
    call titleXor
.next:
    inc c
    ld a,c
    and 15
    jp nz,.test
    call animationKey
    ret c
.test:
    ld a,c
    cp TITLE_COUNT
    jp nz,.loop
    ret

;----------------------------------------------------------------------------
; вход: MAIN, D,E — целые X,Y надписи BLACK HOLE в системе поля.
;       X от 1 до 254, Y от 1 до 254. Маска кольца готова.
; выход: точка снята или поставлена. AF, DE, HL меняются, BC сохранён.
;----------------------------------------------------------------------------
titleXor:
    ld h,high TITLE_COL
    ld l,d
    ld d,(hl)
    inc h
    ld a,e
    ld e,(hl)
    ld l,a
    ld h,d
    ; У букв Y от 1 до 254. Кроме четырёх колонок кольца обе строки
    ; можно рисовать сразу, не проверяя границы и размер точки.
    ld a,h
    sub high FIELD+(TITLE_CX-11)/8
    cp 4
    jp c,.guard
    ld a,e
    xor (hl)
    ld (hl),a
    inc l
    ld a,e
    xor (hl)
    ld (hl),a
    dec e
    ret nz
    dec l
    inc h
    ld e,80h
.guard:
    ld d,2
    jp xorColumn
