; Одноразовые данные и код. После заставки их заменяют игровые массивы.
TITLE_VX     = 3A00h
TITLE_VY     = 3C00h
TITLE_FIELD  = 4000h
titlePoints:
    INCBIN "../../bin/blackhole/title.bin"
titleEnd:
TITLE_COUNT  = (titleEnd-titlePoints)/2

;----------------------------------------------------------------------------
; вход: MAIN, обычный стек игры, видеопамять доступна. До prepare.
; выход: после двух отдельных нажатий клавиатура отпущена, phaseSeed
;        установлен. Изменены экран, временные массивы и все регистры.
;----------------------------------------------------------------------------
splash:
    ld a,82h
    ld (IO_KEYB_MODE),a
    xor a
    ld (IO_KEYB_A),a
    ld (IO_KEYB_C),a
    ld hl,small+13
    ld de,dotBits
    ld bc,16
    call copyBytes
    ld hl,titlePoints
    ld de,TITLE_X+256
    ld bc,TITLE_COUNT
    call copyBytes
    ld de,TITLE_Y+256
    ld bc,TITLE_COUNT
    call copyBytes
    ld hl,TITLE_X
    ld b,TITLE_COUNT
    xor a
.zero:
    ld (hl),a
    inc h
    inc h
    ld (hl),a
    dec h
    dec h
    inc l
    dec b
    jp nz,.zero
    ld hl,titleVelocity
    DUP 4, page
        ld de,TITLE_VX+256*page
        ld bc,TITLE_COUNT
        call copyBytes
    EDUP
    call titleField
    ld hl,195*128
    ld (screenX),hl
    ld hl,148*128
    ld (screenY),hl
    ld hl,compactRing+5*54
    ld (drawRing.base+1),hl
    call clearScreen
    call titleDraw
    call titleRelease
titleWait:
    ld hl,phaseSeed
    inc (hl)
    call titleKey
    jp z,titleWait
    ; Первое нажатие запускает движение сразу. Второе принимаем
    ; только после отпускания первого.
titleFrame:
    call titleMove
    call titleErase
    call titleDraw
    call titleKey
    jp nz,.down
    ld a,1
    ld (released),a
    jp titleFrame
.down:
    ld a,(released)
    or a
    jp z,titleFrame
titleRelease:
    call titleKey
    jp nz,titleRelease
    ret

;----------------------------------------------------------------------------
; вход: все колонки выбраны в режиме 82h. Параметров нет.
; выход: Z при отпущенных клавишах. Меняются AF.
;----------------------------------------------------------------------------
titleKey:
    ld a,(IO_KEYB_B)
    cpl
    and 0FCh
    ret

    ; Скорость и координата 8.8. BC содержит индекс в C, B свободен.
    MACRO TITLE_AXIS coord, vel
        ld h,high vel
        ld l,c
        ld a,(hl)
        add a,e
        ld (hl),a
        ld e,a
        inc h
        ld a,(hl)
        adc a,d
        ld (hl),a
        ld d,a
        ld h,high coord
        ld a,(hl)
        add a,e
        ld (hl),a
        inc h
        ld a,(hl)
        adc a,d
        ld (hl),a
    ENDM

;----------------------------------------------------------------------------
; вход: DI, координаты и скорости 8.8. Поле по центрам ячеек 4×4.
; выход: шаг Эйлера с обновлением скорости до координат. Y=0 выключает
;        точку. SP восстановлен, регистры и флаги меняются.
;----------------------------------------------------------------------------
titleMove:
    ld hl,0
    add hl,sp
    ld (.restore+1),hl
    ld c,0
.loop:
    ld h,high TITLE_Y+1
    ld l,c
    ld a,(hl)
    or a
    jp z,.next
    rrca
    rrca
    and 3Fh
    or high TITLE_FIELD
    ld b,a
    ld h,high TITLE_X+1
    ld a,(hl)
    and 0FCh
    ld l,a
    ld h,b
    ld sp,hl
    pop de
    ld a,d
    cp 80h
    jp z,.remove
    TITLE_AXIS TITLE_X,TITLE_VX
    cp 253
    jp nc,.remove
    or a
    jp z,.remove
    pop de
    TITLE_AXIS TITLE_Y,TITLE_VY
    cp 235
    jp c,.next
.remove:
    ld h,high TITLE_Y+1
    ld l,c
    ld (hl),0
.next:
    inc c
    ld a,c
    cp TITLE_COUNT
    jp nz,.loop
.restore:
    ld sp,0
    ret

;----------------------------------------------------------------------------
; вход: до prepare, четверть таблицы проекции X в titleProjection.
; выход: 64×64 пары ускорений 8.8. Метка 8000h вместо ускорения внутри
;        дыры. Меняются AF, BC, DE, HL.
;----------------------------------------------------------------------------
titleField:
    ld hl,titleProjection
    ld bc,TITLE_FIELD+2080h
.cell:
    ld e,(hl)
    inc hl
    ld d,0
    ld a,e
    cp 255
    jp nz,.mirror
    ld e,(hl)
    inc hl
    ld d,(hl)
    inc hl
.mirror:
    ; Слева ускорение положительно, справа знак меняется.
    ld a,c
    xor 0FCh
    ld c,a
    DUP 2, side
        DUP 2
            ld a,e
            ld (bc),a
            inc c
            ld a,d
            ld (bc),a
            dec c
            ld a,b
            xor 3Fh
            ld b,a
        EDUP
        IF side == 0
            ld a,c
            xor 0FCh
            ld c,a
            xor a
            sub e
            ld e,a
            ld a,0
            sbc a,d
            ld d,a
        ENDIF
    EDUP
    ld a,c
    add a,4
    ld c,a
    jp nz,.cell
    ld c,128
    inc b
    ld a,b
    cp 80h
    jp c,.cell
    ; ay(x,y) = ax(y,x). Внутри строки источник движется по столбцу.
    ld bc,TITLE_FIELD+2
.row:
    ld a,b
    add a,a
    add a,a
    ld l,a
    ld h,high TITLE_FIELD
.transpose:
    ld a,(hl)
    ld (bc),a
    inc l
    inc c
    ld a,(hl)
    ld (bc),a
    dec l
    inc h
    inc c
    inc c
    inc c
    ld a,h
    cp 80h
    jp c,.transpose
    inc b
    ld a,b
    cp 80h
    jp c,.row
    ret

released: db 0
titleVelocity:
    INCBIN "../../bin/blackhole/velocity.bin"
titleProjection:
    INCBIN "../../bin/blackhole/projection.bin"
    ASSERT TITLE_COUNT < 256 && TITLE_COUNT*2 == titleEnd-titlePoints
