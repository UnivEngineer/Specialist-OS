; Вывод 16×16 использует построчные страницы в native-hero.inc.
; Общий опрос клавиатуры. 1+2 передают управление загрузчику системного ROM.
native_keys:
    ld (079EFh),a
    push af
    and 15
    cp 9
    jp z,native_reboot
    pop af
    ret
native_reboot:
    di
    xor a
    ld (0FFFEh),a
    jp 0
; Вход 01A9h: A = номер, D = Y, E = X. Горизонтальные фазы уже есть в игре.
; Сохраняем тот же стек, что и 01A9h, чтобы вернуться через 74B9h.
native_small:
    push af
    push bc
    push de
    push hl
    cp 9
    jp nc,001ADh               ; Вне банка продолжаем штатный вход после PUSH HL.
    cp 2
    jp z,particle_test
small_general:
    ld b,a
    ld hl,0
    add hl,sp
    ld (small_done+1),hl
    ld a,e
    and 3
    ld c,a
    ld a,b
    add a,a
    add a,a
    or c
    ld l,a
    ld h,HIGH SPRITE_PTR_LO
    ld a,(hl)
    inc h
    ld h,(hl)
    ld l,a
    ld sp,hl
    ld a,d
    and 7
    add a,a
    add a,LOW column_table
    ld l,a
    ld h,HIGH column_table
    ld a,(hl)
    inc l
    ld h,(hl)
    ld l,a
    ld (next_column+1),hl
    ld a,(001A5h)
    or a
    jp p,.tile_color
    add a,a
    add a,a
    ld a,0F0h
    jp nc,.color_ready
    ld a,0C0h
    jp p,.color_ready
    ld a,0A0h
    jp .color_ready
.tile_color:
    add a,028h
    ld l,a
    ld h,080h
    ld a,(hl)
.color_ready:
    ld (074C7h),a
    ld a,d
    add a,020h
    ld l,a
    ld a,d
    rrca
    rrca
    rrca
    and 01Fh
    ld c,a
    ld a,e
    and 07Ch
    rrca
    rrca
    add a,098h
    ld h,a
    ld b,a
    inc a
    ld (last_column+1),a
; Запись неизменённого байта экрана MX также меняет его цвет.
    MACRO COLUMN_COLOR
        ld a,(bc)
        or a
        jp nz,$+6
        ld a,(074C7h)
        ld (0FFF8h),a
    ENDM
write_column:
    COLUMN_COLOR
next_column:
    jp 0

    MACRO SMALL_ROW line_no
        IF (line_no & 1) == 0
            pop de
            ld a,e
        ELSE
            ld a,d
        ENDIF
        or a
        jp z,$+5
        xor (hl)
        ld (hl),a
        inc l
    ENDM
    MACRO SMALL_COLUMN phase, tail
        DUP 8-phase,row
            SMALL_ROW row
        EDUP
        inc c
        COLUMN_COLOR
        jp tail
    ENDM
    ALIGN 2
column_table:
    ASSERT LOW column_table <= 0F0h
    dw column0,column1,column2,column3,column4,column5,column6,column7
column0: SMALL_COLUMN 0,column_end
column1: SMALL_COLUMN 1,tail1
column2: SMALL_COLUMN 2,tail2
column3: SMALL_COLUMN 3,tail3
column4: SMALL_COLUMN 4,tail4
column5: SMALL_COLUMN 5,tail5
column6: SMALL_COLUMN 6,tail6
column7: SMALL_COLUMN 7,tail7
; После границы плитки оставшиеся строки у всех восьми фаз совпадают.
tail7: SMALL_ROW 1
tail6: SMALL_ROW 2
tail5: SMALL_ROW 3
tail4: SMALL_ROW 4
tail3: SMALL_ROW 5
tail2: SMALL_ROW 6
tail1: SMALL_ROW 7
column_end:
    ld a,b
last_column:
    cp 0
    jp z,small_done
    ld de,00F8h
    add hl,de
    ld a,h
    cp 0B8h
    jp nc,small_done
    inc b
    dec c
    jp write_column
small_done:
    ld sp,0
    jp 074B9h
native_runtime_end:
SMALL_PHASES  EQU 9*4
SPRITE_PTR_LO EQU 0EE00h
    ASSERT SMALL_PHASES+4*SPRITE_COUNT <= 256
    ASSERT native_runtime_end <= HERO_ROWS
    ASSERT SPRITE_PTR_LO+512 == 0F000h
