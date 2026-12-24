HUD_MAP     = CYAN
HUD_LEFT    = WHITE
HUD_EATEN   = GREEN
HUD_LOST    = MAGENTA
HUD_SCORE   = YELLOW

;----------------------------------------------------------------------------
; Очистка перед раундом, заставкой или показом рекордов.
; вход: MAIN, стек игры, параметров нет.
; выход: очищена видеопамять. Меняются AF и HL.
;----------------------------------------------------------------------------
clearScreen:
    ld a,DEFAULT_INK
    ld (INK_PORT),a
    ld hl,FIELD
    xor a
.clear:
    ld (hl),0
    inc hl
    ld a,h
    cp high MX_SCREEN_END
    jp nz,.clear
    ret

;----------------------------------------------------------------------------
; вход: стек игры, mapIndex от 0 до MAP_COUNT−1 и текущие счётчики.
; выход: экран очищен, выведены имя карты и счётчики. Меняются AF, BC, DE, HL.
;----------------------------------------------------------------------------
drawHud:
    call clearScreen
    ld hl,PREVIOUS
    ld b,4*BH_N
.clear:
    ld (hl),0
    inc l
    dec b
    jp nz,.clear
    ld hl,headerBits
    ld de,12*7
    ld a,(mapIndex)
    or a
    jp z,.start
.name:
    add hl,de
    dec a
    jp nz,.name
.start:
    ex de,hl
    ld hl,FIELD+13
    ld a,CYAN
    ld (INK_PORT),a
    ld (hl),0FFh
    inc h
.column:
    ld a,h
    cp high FIELD+13
    jp nz,.labels
    ld de,headerBits+MAP_COUNT*12*7
.labels:
    ld a,HUD_MAP
    jp c,.ink
    ld a,h
    cp high FIELD+21
    ld a,HUD_LEFT
    jp c,.ink
    ld a,h
    cp high FIELD+30
    ld a,HUD_EATEN
    jp c,.ink
    ld a,h
    cp high FIELD+38
    ld a,HUD_LOST
    jp c,.ink
    ld a,HUD_SCORE
.ink:
    ld (INK_PORT),a
    ld l,3
    ld b,7
.line:
    ld a,(de)
    ld (hl),a
    inc de
    inc l
    dec b
    jp nz,.line
    ld a,CYAN
    ld (INK_PORT),a
    ld l,13
    ld (hl),0FFh
    inc h
    ld a,h
    cp high MX_SCREEN_END
    jp nz,.column
    jp drawScore

;----------------------------------------------------------------------------
; вход: три счётчика 0..BH_N, очки 0..254, стек игры.
; выход: обновлены четыре поля панели. Все регистры меняются.
;----------------------------------------------------------------------------
drawScore:
    ld a,HUD_LEFT
    ld (INK_PORT),a
    ld h,high FIELD+19
    ld a,(remaining)
    call .pair
    ld a,HUD_EATEN
    ld (INK_PORT),a
    ld h,high FIELD+28
    ld a,(eaten)
    call .pair
    ld a,HUD_LOST
    ld (INK_PORT),a
    ld h,high FIELD+36
    ld a,(lost)
    call .pair
    ld a,HUD_SCORE
    ld (INK_PORT),a
    ld a,(score)
    call formatScore
    ld b,l
    ld c,h
    ld h,high FIELD+45
    call .digit
    ld a,b
    call .digit
    ld a,c
    jp .digit
.pair:
    add a,low decimal
    ld l,a
    ld b,h
    ld h,high decimal
    ld a,(hl)
    ld h,b
    push af
    rrca
    rrca
    rrca
    rrca
    call .digit
    pop af
.digit:
    and 15
    add a,a
    add a,a
    add a,a
    add a,low digitBits
    ld e,a
    ld d,high digitBits
    ld l,3
    DUP 8
        ld a,(de)
        ld (hl),a
        inc e
        inc l
    EDUP
    inc h
    ret
    ASSERT (low digitBits)+80 <= 256
    ALIGN 64
decimal:
    DUP BH_N+1, num
        db (num/10)*16+num%10
    EDUP

    ; Сдвиг камеры кратен четырём пикселям. Внутри окна игрок движется
    ; свободно. У границы мира камера останавливается раньше игрока.
    MACRO FOLLOW coordinate, origin, center, nearEdge, farEdge, minOrg, maxOrg
        ld hl,(coordinate)
        ld a,(origin)
        ld b,a
        ld a,h
        sub b
        jp c,.low
        cp nearEdge
        jp c,.low
        cp farEdge
        jp c,.done
        ld a,h
        sub farEdge-1
        cp maxOrg
        jp c,.set
        ld a,maxOrg
        jp .set
.low:
        ld a,h
        sub nearEdge
        cp minOrg
        jp nc,.set
        ld a,minOrg
.set:
        ld (origin),a
        ld b,a
        ld a,h
        sub b
.done:
        ld h,a
        add hl,hl
        ld (center),hl
    ENDM

;----------------------------------------------------------------------------
; вход: координаты ЧД в мире 10.6 и начало окна в единицах 4 пикселя.
; выход: обновлены камера и центр кольца 9.7. Меняются AF, B, HL.
;----------------------------------------------------------------------------
camera:
    FOLLOW PLAYER_X, cameraX, screenX, 12, 84, 32, 128
    FOLLOW PLAYER_Y, cameraY, screenY, 11, 56, 28, 164
    ret

;----------------------------------------------------------------------------
; вход: экранный центр ЧД и oldRing. Видеопамять доступна.
; выход: стёрты только полосы старого кольца за пределами нового.
;        Меняются AF, BC, DE и HL.
;----------------------------------------------------------------------------
eraseField:
    ld a,DEFAULT_INK
    ld (INK_PORT),a
    call ringPosition
    jp trimRing

;----------------------------------------------------------------------------
; вход: камера обновлена. В PREVIOUS на тело четыре байта — Y, колонка,
;       маска и цвет. Бит 6 колонки отмечает точку 1×1. У стрелок снят
;       бит 7, вместо маски записано смещение в странице arrows.
; выход: каждое тело заменено на месте. После кольца восстановлены биты
;        пересечений, затем звёзды. Меняются AF, BC, DE и HL.
;----------------------------------------------------------------------------
drawField:
    ld hl,0
    add hl,sp
    ld (.restore+1),hl
    ld sp,PREVIOUS+4*BH_N
    IF BH_N == 40
        ld a,(starBytes)
        ld (.stars+1),a
        add a,16
        ld (.planets+1),a
        cp 16
        ld hl,.large
        jp z,.target
        ld hl,.solar
.target:
        ld (.paint+1),hl
    ENDIF
    ld a,(cameraX)
    ld (.cx+1),a
    ld a,(cameraY)
    ld (.cy+1),a
    ; Идём с конца, чтобы PUSH записал новый адрес точно поверх старого.
    ld c,2*(BH_N-1)
.dot:
    ld a,c
    add a,a
    ld l,a
    ld h,high PREVIOUS
    ld e,(hl)
    inc l
    ld d,(hl)
    ld a,d
    or a
    jp z,.locate
    inc l
    or a
    ld a,(hl)
    ex de,hl
    jp p,.removeArrow
    cpl
    ld e,a
    ld a,h
    and 40h
    jp nz,.removePixel
    ld a,e
    and (hl)
    ld (hl),a
    inc l
    ld a,e
    and (hl)
    ld (hl),a
    ld a,e
    cp 0FEh
    jp nz,.locate
    ld a,h
    cp 0BFh
    jp z,.locate
    inc h
    ld a,(hl)
    and 7Fh
    ld (hl),a
    dec l
    ld a,(hl)
    and 7Fh
    ld (hl),a
    jp .locate
.removePixel:
    ld a,h
    and 0BFh
    ld h,a
    ld a,e
    and (hl)
    ld (hl),a
    jp .locate
.removeArrow:
    ld e,a
    ld d,high arrows
    ld a,h
    or 80h
    ld h,a
    DUP 5
        ld a,(de)
        cpl
        and (hl)
        ld (hl),a
        inc e
        inc l
    EDUP
.locate:
    ld h,high BH_X
    ld l,c
    inc l
    ld a,(hl)
    or a
    jp z,.empty
.cx:
    sub 0
    cp 96
    jp nc,.outsideX
    ld d,a
    inc h
    ld a,(hl)
.cy:
    sub 0
    cp 64
    jp nc,.outsideY
    cp 4
    jp c,.top
    add a,a
    add a,a
    ld e,a
    dec l
    ld a,(hl)
    rlca
    rlca
    and 3
    or e
    cp 255
    jp nz,.inside
    dec a
.inside:
    ld e,a
    dec h
    ld a,d
    rrca
    ld b,a
    ld a,(hl)
    rra
    rlca
    rlca
    rlca
    and 7
    ld l,a
    ld a,b
    and 7Fh
    add a,high FIELD
    ld d,a
    IF BH_N == 40
.paint:
        jp .large
.solar:
        ld a,c
.planets:
        cp 18
        jp c,.planet
        ld a,l
        add a,low pixelBits
        ld l,a
        ld h,high pixelBits
        ld l,(hl)
        ld a,d
        or 40h
        ld d,a
        ld a,CYAN
        ld (INK_PORT),a
        ld h,a
        push hl
        push de
        ex de,hl
        jp .pixel
.planet:
        ld a,l
        add a,a
        add a,low dotBits
        ld l,a
        ld h,high dotBits
        ld l,(hl)
        ld a,c
.stars:
        cp 2
        ld a,YELLOW
        jp c,.wide
        ld a,WHITE
        jp .wide
    ENDIF
.large:
    ld a,l
    add a,a
    add a,low dotBits
    ld l,a
    ld h,high dotBits
    ld l,(hl)
    ld a,c
    and 4
    ld a,CYAN
    jp z,.wide
    ld a,WHITE
.wide:
    ld (INK_PORT),a
    ld h,a
    push hl
    push de
    ex de,hl
    ld a,e
    or (hl)
    ld (hl),a
    inc l
    ld a,e
    or (hl)
    ld (hl),a
    ld a,e
    cp 1
    jp nz,.done
    ld a,h
    cp 0BFh
    jp z,.done
    inc h
    ld a,(hl)
    or 80h
    ld (hl),a
    dec l
    ld a,(hl)
    or 80h
    ld (hl),a
    jp .done
.pixel:
    ld a,h
    and 0BFh
    ld h,a
    ld a,e
    or (hl)
    ld (hl),a
    jp .done
.empty:
    ld hl,0
    push hl
    push hl
    jp .done
.outsideY:
    ld a,(cameraY)
    cp (hl)
    jp c,.bottom
.top:
    ld e,16
    ld hl,arrows
    jp .vertical
.bottom:
    ld e,251
    ld hl,arrows+5
.vertical:
    ld a,d
    or a
    rra
    add a,high FIELD
    ld d,a
    jp .mark
.outsideX:
    ld a,(cameraX)
    cp (hl)
    jp c,.right
    ld de,900Ah
    jp .side
.right:
    ld de,0BF0Fh
.side:
    inc h
    ld a,(cameraY)
    ld l,(hl)
    ld h,a
    ld a,l
    sub h
    jp c,.upper
    cp 4
    jp c,.upper
    cp 64
    jp nc,.lower
    cp 63
    ld h,a
    ld a,251
    jp z,.sideY
    ld a,h
    add a,a
    add a,a
    jp .sideY
.upper:
    ld a,16
    ld h,a
    ld a,e
    add a,10
    ld e,a
    ld a,h
    jp .sideY
.lower:
    ld a,e
    add a,20
    ld e,a
    ld a,251
.sideY:
    ld h,0
    ld l,e
    ld e,a
    push de
    ld de,arrows
    add hl,de
    pop de
.mark:
    ld a,d
    and 7Fh
    ld d,a
    ld a,ARROW_INK
    ld (INK_PORT),a
    ld h,a
    push hl
    push de
    ex de,hl
    ld a,h
.paintArrow:
    or 80h
    ld h,a
    ld d,high arrows
    DUP 5
        ld a,(de)
        or (hl)
        ld (hl),a
        inc e
        inc l
    EDUP
.done:
    dec c
    dec c
    jp p,.dot
.restore:
    ld sp,0
    call drawRing
    ; Восемь кадров за 16 шагов игры, независимо от движения камеры.
    ld a,(frames)
    rrca
    call ringGlints
    ld hl,PREVIOUS
    ld b,BH_N
    call repairDots
    jp drawStars

    ALIGN 64
squares:
    DUP 13, idx
        db (idx-6)*(idx-6)
    EDUP
dotBits:
    DUP 8, idx
        db (0C000h >> idx) >> 8, (0C000h >> idx) & 255
    EDUP
    ALIGN 64
arrows:
    db 018h,03Ch,07Eh,018h,018h
    db 018h,018h,07Eh,03Ch,018h
    db 020h,060h,0FEh,060h,020h
    db 004h,006h,07Fh,006h,004h
    db 07Ch,070h,058h,00Ch,006h
    db 03Eh,00Eh,01Ah,030h,060h
    db 006h,00Ch,058h,070h,07Ch
    db 060h,030h,01Ah,00Eh,03Eh

;----------------------------------------------------------------------------
; вход: screenX и screenY в формате 9.7, стек игры.
; выход: BC — экранный адрес, HL — X левого края в 9.7. AF и DE меняются.
;----------------------------------------------------------------------------
ringPosition:
    ld hl,(screenY)
    add hl,hl
    ld a,h
    sub 8
    ld c,a
    ld hl,(screenX)
    ld de,-11*128
    add hl,de
    ld a,h
    rrca
    rrca
    and 3Fh
    add a,high FIELD
    ld b,a
    ret

;----------------------------------------------------------------------------
; вход: BC — новый верхний левый угол, oldRing — предыдущий адрес.
; выход: очищена разность старого и нового прямоугольников 4×18 байт.
;        BC сохранён. AF, DE и HL меняются. Записей при покое нет.
;----------------------------------------------------------------------------
trimRing:
    ld hl,(oldRing)
    ld a,h
    cp b
    jp nz,.move
    ld a,l
    cp c
    ret z
.move:
    push bc
    ld a,c
    sub l
    jp nc,.down
    cpl
    inc a
    ld l,c
    ld e,a
    ld a,18
    add a,l
    ld l,a
    ld a,e
    cp 18
    jp c,.short
    ld hl,(oldRing)
.down:
    cp 18
    jp c,.short
    ld a,18
.short:
    ; L — начало открывшихся строк. Для боковых полос стираем все 18.
    ld d,l
    ld e,a
    ld c,4
.column:
    ld a,h
    sub b
    cp 4
    jp nc,.side
    ld a,e
    or a
    jp z,.next
    ld l,d
    jp .strip
.side:
    ld a,(oldRing)
    ld l,a
    ld a,18
.strip:
    ld (hl),0
    inc l
    dec a
    jp nz,.strip
.next:
    inc h
    dec c
    jp nz,.column
    pop bc
    ret

;----------------------------------------------------------------------------
; вход: центр дыры, смещение размера в .base, flash задаёт цвет вспышки.
; выход: прямоугольник 32×18 в VRAM и адрес oldRing. В стеке нет вызовов
;        между LD SP,HL и восстановлением SP. Регистры и флаги меняются.
;----------------------------------------------------------------------------
drawRing:
    call ringInk
    call ringPosition
    add hl,hl
    ld a,h
    and 7
    ld (ringShift),a
    ld l,a
    ld h,0
    add hl,hl
    add hl,hl
    add hl,hl
    ld d,h
    ld e,l
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,de                   ; Сдвиг × 72 байта.
.base:
    ld de,ringBits
    add hl,de
    ex de,hl
    ld hl,0
    add hl,sp
    ld (.restore+1),hl
    ex de,hl
    ld sp,hl
    ld h,b
    ld l,c
    ld (oldRing),hl
    DUP 4
        ld l,c
        DUP 9
            pop de
            ld (hl),e
            inc l
            ld (hl),d
            inc l
        EDUP
        inc h
    EDUP
.restore:
    ld sp,0
    ret


    INCLUDE "glints.inc"

;----------------------------------------------------------------------------
; вход: HL — список четырёхбайтовых записей, B — их число, 0 означает 256.
; выход: дорисованы только недостающие биты, если предыдущее место другой
;        точки или кольцо задело новое. SP и DI сохранены, меняются AF, BC, DE, HL.
;----------------------------------------------------------------------------
repairDots:
    ex de,hl
    ld hl,0
    add hl,sp
    ld (.restore+1),hl
    ex de,hl
    ld sp,hl
.loop:
    pop hl
    pop de
    ld a,h
    or a
    jp z,.next
    jp p,.arrow
    and 40h
    jp nz,.pixel
.rows:
    ld a,(hl)
    inc l
    and (hl)
    and e
    cp e
    jp z,.skip
    ld a,d
    ld (INK_PORT),a
    ld a,(hl)
    or e
    ld (hl),a
    dec l
    ld a,(hl)
    or e
    ld (hl),a
    inc l
.skip:
    ld a,e
    cp 1
    jp nz,.next
    ld a,h
    cp 0BFh
    jp z,.next
    inc h
    dec l
    ld e,80h
    jp .rows
.pixel:
    ld a,h
    and 0BFh
    ld h,a
    ld a,(hl)
    or e
    cp (hl)
    jp z,.next
    ld a,d
    ld (INK_PORT),a
    ld a,(hl)
    or e
    ld (hl),a
    jp .next
.arrow:
    or 80h
    ld h,a
    ld a,d
    ld (INK_PORT),a
    ld d,high arrows
    ld c,5
.line:
    ld a,(de)
    or (hl)
    cp (hl)
    jp z,.same
    ld (hl),a
.same:
    inc e
    inc l
    dec c
    jp nz,.line
.next:
    dec b
    jp nz,.loop
.restore:
    ld sp,0
    ret

;----------------------------------------------------------------------------
; вход: MAIN, DI, стек игры. На заставке и в игре один звёздный фон.
; выход: добавлены звёзды только в пустые экранные байты, чтобы сохранить
;        цвет переднего плана. SP восстановлен. Меняются AF, B, HL.
;----------------------------------------------------------------------------
drawStars:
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
        or a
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
stars:
    INCBIN "../../bin/blackhole/stars.bin"


    ALIGN 8
pixelBits:
    DUP 8, bit
        db 128 >> bit
    EDUP
