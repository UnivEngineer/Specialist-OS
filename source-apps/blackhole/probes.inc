;----------------------------------------------------------------------------
; вход: все колонки выбраны в режиме 82h, параметров нет.
; выход: клавиши отпущены, меняются AF.
;----------------------------------------------------------------------------
titleRelease:
    call titleKey
    jp nz,titleRelease
    ret

;----------------------------------------------------------------------------
; вход: все колонки выбраны в режиме 82h. Параметров нет.
; выход: Z при отпущенных клавишах. Меняются AF.
;----------------------------------------------------------------------------
titleKey:
    ld a,(KEY_B)
    cpl
    and 0FCh
    ret

;----------------------------------------------------------------------------
; вход: режим 82h, все колонки выбраны. released=0 до отпускания клавиши.
; выход: CY означает новое нажатие. Меняются AF и защёлка, BC, DE, HL сохранены.
;----------------------------------------------------------------------------
animationKey:
    call titleKey
    jp nz,.down
    ld a,1
    ld (released),a
    ret
.down:
    ld a,(released)
    rrca
    ret
released: db 0

    ; Скорость и координата в формате 8.8 или 9.7. Индекс в C.
    MACRO DISK_AXIS coord, vel
        ld l,a
        ld h,high DISK_PULL
        ld e,(hl)
        inc h
        ld d,(hl)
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
        ; При отрицательной скорости сложение должно дать перенос.
        rra
        xor d
        jp m,.lost
        ld a,(hl)
        dec a
        cp 254
        jp nc,.lost
    ENDM

;----------------------------------------------------------------------------
; вход: A — X от левой границы букв (64), L — строка экрана.
; выход: HL — адрес точки, DE — маска и размер. BC сохранён, AF меняются.
;----------------------------------------------------------------------------
letterAddress:
    ld d,a
    rrca
    rrca
    rrca
    and 31
    add a,98h
    ld h,a
    ld a,d
    and 7
    jp wideMask

;----------------------------------------------------------------------------
; вход: C — номер точки заголовка.
; выход: установлен белый или голубой цвет. Меняются AF.
;----------------------------------------------------------------------------
letterColor:
    ld a,c
    and 2
    ld a,CYAN
    jp z,.set
    ld a,WHITE
.set:
    ld (INK_PORT),a
    ret


;----------------------------------------------------------------------------
; вход: MAIN, DI, стек игры. Параметров нет. Таблица из четверти поля
;       хранит корни модулей ускорений по X, 80h обозначает захват.
; выход: в 4000h–5FFFh поле 64×64 пар кодов. Начальная масса восстановлена,
;        перед первым шагом вызвать scaleDisk. Меняются AF, BC, DE, HL.
;----------------------------------------------------------------------------
diskField:
    ld hl,0
    ld (scaleDisk.previous+1),hl
    ld l,DISK_MASS
    ld (diskMass),hl
    ld de,titleProjection
    ld hl,TITLE_FIELD
.cell:
    ld a,(de)
    inc de
    ld b,a
    ; Верхняя и нижняя половины строки данных разделены битом 7 L.
    DUP 2, side
        DUP 2
            ld (hl),b
            ld a,h
            xor 1Fh
            ld h,a
            ld a,l
            xor 80h
            ld l,a
        EDUP
        ld a,l
        xor 7Eh
        ld l,a
        IF side == 0
            xor a
            sub b
            ld b,a
        ENDIF
    EDUP
    inc l
    inc l
    ld a,l
    cp 64
    jp c,.cell
    ld l,0
    inc h
    ld a,h
    cp high TITLE_FIELD+32
    jp c,.cell
    ; ay(x,y) = ax(y,x). Бит 6 исходного L становится битом 7 нового L.
    ld bc,TITLE_FIELD
.transpose:
    ld a,c
    rrca
    and 31
    or high TITLE_FIELD
    ld h,a
    ld a,b
    and 31
    add a,a
    inc a
    ld l,a
    ld a,c
    and 80h
    rrca
    or l
    ld l,a
    ld a,c
    and 40h
    add a,a
    or l
    ld l,a
    ld a,(bc)
    ld (hl),a
    inc c
    inc c
    jp nz,.transpose
    inc b
    ld a,b
    cp high TITLE_FIELD+32
    jp c,.transpose
    ret

;----------------------------------------------------------------------------
; вход: MAIN, перед проходом. diskMass от 64 до 320. Параметров нет.
; выход: в DISK_PULL ускорения для кодов от −64 до 64. При неизменной
;        массе таблица остаётся прежней. Меняются AF, BC, DE, HL.
;----------------------------------------------------------------------------
scaleDisk:
    ld hl,(diskMass)
.previous:
    ld de,0
    ld a,h
    xor d
    jp nz,.update
    ld a,l
    xor e
    ret z
.update:
    ld (.previous+1),hl
    ; A:HL = масса × i² + 128. Первая разность BC растёт на 2 массы.
    ld b,h
    ld c,l
    add hl,hl
    ld (.second+1),hl
    ld hl,128
    ld de,DISK_PULL
    xor a
.next:
    push bc
    ld b,a
    ld a,h
    ld (de),a
    inc d
    ld a,b
    ld (de),a
    ld a,e
    cpl
    inc a
    ld e,a
    dec d
    xor a
    sub h
    ld (de),a
    inc d
    ld a,0
    sbc a,b
    ld (de),a
    dec d
    xor a
    sub e
    inc a
    ld e,a
    cp 65
    ld a,b
    pop bc
    ret z
    add hl,bc
    adc a,0
    push hl
.second:
    ld hl,0
    add hl,bc
    ld b,h
    ld c,l
    pop hl
    jp .next

;----------------------------------------------------------------------------
; вход: MAIN, C — номер живой точки, D,E — старшие байты X,Y.
;       Поле и таблица ускорений готовы. Один шаг на точку за проход.
; выход: новые координаты и скорости. При захвате масса увеличена на 1,
;        выход за поле массы не даёт. Нулевой старший байт Y выключает
;        точку. Меняются AF, B, DE, HL. C и SP сохранены.
;----------------------------------------------------------------------------
diskStep:
    ld a,e
    rrca
    rrca
    and 31
    or high TITLE_FIELD
    ld h,a
    ld a,e
    add a,a
    ld a,d
    rra
    and 0FEh
    ld l,a
    ld a,(hl)
    cp 80h
    jp z,.capture
    inc l
    ld b,(hl)
    DISK_AXIS TITLE_X,TITLE_VX
    ld a,b
    DISK_AXIS TITLE_Y,TITLE_VY
    ret
.capture:
    ld hl,(diskMass)
    inc hl
    ld (diskMass),hl
    ld a,3
    ld (flash),a
.lost:
    ld h,high TITLE_Y+1
    ld l,c
    ld (hl),0
    ret

diskMass: dw 0
