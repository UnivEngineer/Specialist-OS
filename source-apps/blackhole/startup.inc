ringBits    = 2280h
squares     = 3860h
dotBits     = 3880h
initial     = 3900h
headerBits  = 3D00h
digitBits   = 3F70h
    ASSERT ringBits+6*576 <= BH_X
    ASSERT $ <= ringBits

;----------------------------------------------------------------------------
; вход: MAIN, прерывания выключены, стек игры 8800h–89FFh, параметров нет.
; выход: таблицы и графика готовы, BH_X временно занят. Все регистры меняются.
;        Начальный снимок облака и группы устанавливаются кодом resetScene.
;----------------------------------------------------------------------------
prepare:
    ld hl,0
    add hl,sp
    ld (.stack+1),hl
    ld sp,8800h
    ld hl,0
    ld b,0
.clear:
    DUP 44
        push hl
    EDUP
    dec b
    jp nz,.clear
.stack:
    ld sp,0
    ld bc,quadrant
    ld hl,BH_CENTER
    ld de,96
    call half
    ld bc,quadrant
    ld hl,BH_CENTER
    ld de,-96
    call half
    ; Смещения строк с учётом сдвига начала координат на (10,10).
    ld hl,96-970
    ld bc,BH_ROWS+2
    ld de,96
.rows:
    ld a,l
    ld (bc),a
    inc c
    ld a,h
    ld (bc),a
    inc c
    add hl,de
    ld a,c
    or a
    jp nz,.rows
    ld hl,small
    ld de,squares
    ld bc,13
    call copyBytes
    ld de,dotBits
    ld bc,16
    call copyBytes
    ld de,headerBits
    ld bc,704
    call copyBytes
    DUP 4, axis
        ld de,initial+256*axis
        ld bc,2*BH_N+2
        call copyBytes
    EDUP
    ; Сохраняем исходники до того, как кадры перекроют хвост файла.
    ld de,BH_X
    ld bc,6*54
    call copyBytes
ringStart:
    ld hl,BH_X
    ld de,ringBits
    ld a,6
.size:
    push af
    ld bc,54
    call copyBytes
    push hl
    xor a
    ld b,18
.pad:
    ld (de),a
    inc de
    dec b
    jp nz,.pad
    ld h,d
    ld l,e
    ld bc,-72
    add hl,bc
    ld a,7
.shift:
    push af
    ld b,h
    ld c,l
    ld a,l
    add a,72
    ld (.last+1),a
    ld a,18
.left:
    push af
    ld a,(hl)
    or a
    rra
    ld (de),a
    inc hl
    inc de
    pop af
    dec a
    jp nz,.left
.right:
    ld a,(bc)
    rra
    ld a,(hl)
    rra
    ld (de),a
    inc bc
    inc hl
    inc de
    ld a,l
.last:
    cp 0
    jp nz,.right
    pop af
    dec a
    jp nz,.shift
    pop hl
    pop af
    dec a
    jp nz,.size
    ret

;----------------------------------------------------------------------------
; вход: HL — центр, DE — шаг по Y, BC — модуль силы на четверти поля.
; выход: записаны 12 строк с отражением по X, меняются все регистры и флаги.
;----------------------------------------------------------------------------
half:
    ld a,12
.row:
    push af
    push de
    push hl
    ld d,h
    ld e,l
    dec de
    inc hl
.cell:
    ld a,(bc)
    ld (hl),a
    inc hl
    cpl
    inc a
    ld (de),a
    dec de
    inc bc
    ld a,l
    and 31
    cp 12
    jp nz,.cell
    pop hl
    pop de
    add hl,de
    pop af
    dec a
    jp nz,.row
    ret
    ASSERT $ <= ringBits
quadrant:
    INCBIN "../../bin/blackhole/q.bin"
small:
    DUP 13, idx
        db (idx-6)*(idx-6)
    EDUP
    DUP 8, idx
        db (0C000h >> idx) >> 8, (0C000h >> idx) & 255
    EDUP
    INCBIN "../../bin/blackhole/header.bin"
    INCBIN "../../bin/blackhole/digits.bin"
    INCBIN "../../bin/blackhole/compact-cloud.bin"
compactRing:
    INCBIN "../../bin/blackhole/compact-ring.bin"
    defs 18
    ASSERT $ <= BH_X
