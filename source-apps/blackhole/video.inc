;----------------------------------------------------------------------------
; Очистка перед раундом, вводом имени или показом рекордов.
; вход: MAIN, стек игры, параметров нет.
; выход: очищена видеопамять. Меняются AF и HL.
;----------------------------------------------------------------------------
clearScreen:
    ld a,70h
    ld (IO_COLOR),a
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
; вход: стек игры, текущие счётчики. Начало раунда.
; выход: очищен экран, выведена панель. Все регистры меняются.
;----------------------------------------------------------------------------
drawHud:
    call clearScreen
    ld de,headerBits
    ld h,high FIELD
.column:
    ld a,h
    cp 0A8h
    ld a,0B0h
    jp c,.ink
    ld a,h
    cp 0B2h
    ld a,0F0h
    jp c,.ink
    ld a,70h
.ink:
    ld (IO_COLOR),a
    ld l,0
    ld b,13
.line:
    ld a,(de)
    ld (hl),a
    inc de
    inc l
    dec b
    jp nz,.line
    ld a,0B0h
    ld (IO_COLOR),a
    ld (hl),0FFh
    inc h
    ld a,h
    cp high MX_SCREEN_END
    jp nz,.column
    jp drawScore

;----------------------------------------------------------------------------
; вход: три двоичных счётчика 0..BH_N, стек игры.
; выход: обновлены три пары цифр в панели. Все регистры меняются.
;----------------------------------------------------------------------------
drawScore:
    ld a,0F0h
    ld (IO_COLOR),a
    ld h,0A5h
    ld a,(remaining)
    call .pair
    ld a,0B0h
    ld (IO_COLOR),a
    ld h,0AFh
    ld a,(score)
    call .pair
    ld a,0E0h
    ld (IO_COLOR),a
    ld h,0B8h
    ld a,(lost)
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
; вход: экранный центр ЧД и PREVIOUS, в адресах стрелок снят бит 15.
; выход: стёрты точки, стрелки и только вышедшие из нового прямоугольника
;        полосы старого кольца. Регистры и флаги меняются.
;----------------------------------------------------------------------------
eraseField:
    ld a,70h                    ; После вывода цифр фон снова чёрный.
    ld (IO_COLOR),a
    call ringPosition
    call trimRing
    ld d,b
    ld e,c
    ; Читаем список старых адресов по два байта за команду POP HL.
    ld hl,0
    add hl,sp
    ld (.restore+1),hl
    ld sp,PREVIOUS
    ld b,BH_N
.erase:
    pop hl
    ld a,h
    or a
    jp z,.skip
    jp p,.arrow
    ; Байты внутри будущего спрайта заменит копировщик. Если обе
    ; строки точки лежат внутри него, не стираем затронутую колонку.
    ld a,h
    sub d
    inc a
    cp 5
    jp nc,.ordinary
    ld a,l
    sub e
    cp 17
    jp nc,.ordinary
    ld a,h
    sub d
    cp 3
    jp c,.skip
    jp z,.last
    xor a
    ld (hl),a
    inc l
    ld (hl),a
    jp .skip
.last:
    inc l
    jp .nextColumn
.ordinary:
    xor a
    ld (hl),a
    inc l
    ld (hl),a
.nextColumn:
    ld a,h
    cp 0BFh
    jp z,.skip
    xor a
    inc h
    ld (hl),a
    dec l
    ld (hl),a
.skip:
    dec b
    jp nz,.erase
    jp .restore
.arrow:
    or 80h
    ld h,a
    xor a
    DUP 5
        ld (hl),a
        inc l
    EDUP
    jp .skip
.restore:
    ld sp,0
    ret

;----------------------------------------------------------------------------
; вход: камера обновлена. Скрытые слоты имеют нулевые координаты.
; выход: PREVIOUS, oldRing, flash, экран обновлены. Все регистры меняются.
;----------------------------------------------------------------------------
drawField:
    call drawStars
    call drawRing
    ld a,(cameraX)
    ld (.cx+1),a
    ld a,(cameraY)
    ld (.cy+1),a
    ld bc,BH_N*256
.dot:
    ld h,high BH_X
    ld l,c
    inc l
    ld a,(hl)
    or a
    jp z,.empty
.cx:
    sub 0
    jp c,.left
    cp 96
    jp nc,.right
    ld d,a
    inc h
    ld a,(hl)
.cy:
    sub 0
    jp c,.top
    cp 4
    jp c,.top
    cp 64
    jp nc,.bottom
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
    ld a,(hl)
    rlca
    rlca
    and 3
    ld l,a
    ld a,d
    rra
    and 7Fh
    add a,high FIELD
    ld h,a
    ld a,d
    and 1
    add a,a
    add a,a
    or l
    add a,a
    add a,low dotBits
    ld d,h
    ld l,c
    ld h,high PREVIOUS
    ld (hl),e
    inc l
    ld (hl),d
    ex de,hl
    ld e,a
    ld d,high dotBits
    ld a,c
    and 4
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
    ld a,h
    cp 0BFh
    jp z,.done
    ld a,(de)
    inc h
    or (hl)
    ld (hl),a
    dec l
    ld a,(de)
    or (hl)
    ld (hl),a
.done:
    inc c
    inc c
    dec b
    jp nz,.dot
    ret
.empty:
    ld h,high PREVIOUS
    ld (hl),0
    jp .done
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
.left:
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
    push hl
    ld h,high PREVIOUS
    ld l,c
    ld (hl),e
    inc l
    ld a,d
    and 7Fh
    ld (hl),a
    pop hl
    ld a,0D0h
    ld (IO_COLOR),a
    DUP 5
        ld a,(de)
        or (hl)
        ld (de),a
        inc hl
        inc e
    EDUP
    jp .done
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
    ld a,(flash)
    or a
    ld a,0E0h
    jp z,.ring
    ld a,(flash)
    dec a
    ld (flash),a
    ld a,0F0h
.ring:
    ld (IO_COLOR),a
    call ringPosition
    add hl,hl
    ld a,h
    and 7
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


;----------------------------------------------------------------------------
; вход: MAIN, параметров нет. На заставке и в игре один звёздный фон.
; выход: добавлены точки без сброса уже зажжённых битов. Меняются AF, B, HL.
;----------------------------------------------------------------------------
drawStars:
    ld a,090h
    ld (IO_COLOR),a
    INCLUDE "../../bin/blackhole/stars.inc"
    ret


;----------------------------------------------------------------------------
; вход: HL — адрес экранного байта, A — номер пикселя 0..7 слева.
;       Цвет уже установлен. Допускается наложение нескольких точек.
; выход: установлен один бит. Меняются AF и DE, сохранены BC и HL.
;----------------------------------------------------------------------------
plotPixel:
    add a,low pixelBits
    ld e,a
    ld d,high pixelBits
    ld a,(de)
    or (hl)
    ld (hl),a
    ret
    ALIGN 8
pixelBits:
    DUP 8, bit
        db 128 >> bit
    EDUP
