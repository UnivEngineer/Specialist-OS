; Zidane, print6x8-2.asm, ZX-PK, сообщение 1225147 от 25.04.2026.
; В исходнике X задан в знакоместах, Y в строках по восемь пикселей.
; Здесь обе координаты и перенос строки подчиняются ABI FontBen.
    IFNDEF FONT_TAPE
    INCLUDE "../../sdk/asm/mxos.inc"
IMAGE_FLAGS = IMAGE_FLAG_MAIN
    ORG 02000h
    jp initialize
descriptor:
    DB 6,1
    DW scalar,batch,empty,scalar

;----------------------------------------------------------------------------
; MXOS
; Открыть движок. Вход: параметры отсутствуют, оба состояния PRE допустимы.
; Выход: HL = дескриптор, A = 0, CF = 0. BC и DE сохранены.
; empty вызывается перед этапом без параметров и сохраняет все регистры.
;----------------------------------------------------------------------------
initialize:
    ld hl,descriptor
    xor a
empty:
    ret
    ENDIF

;----------------------------------------------------------------------------
; MXOS
; Нарисовать глиф в MAIN. Вход: C = код 0..255, курсор BIOS указывает
; на нижнюю строку знакоместа, X задан в парах пикселей.
; Выход: записаны восемь строк, X увеличен на 3. Перенос выполняет
; вызывающий фронтенд. AF, BC, DE и HL разрушаются.
;----------------------------------------------------------------------------
scalar:
    ld h,0
    ld l,c
    ld de,font
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,de
    ex de,hl
    ld hl,(mon2_vars.cursorY)
    ld a,l
    sub 7
    ld l,a
    ld a,h
    add a,3
    ld (mon2_vars.cursorX),a
    ld a,h
    rrca
    rrca
    and 03Fh
    add a,090h
    ld b,h
    ld h,a
    ld a,b
    and 3
    jp z,phase0
    cp 2
    jp c,phase3
    jp z,phase2

; Строка шрифта занимает старшие шесть битов. Записываем каждый
; столбец отдельным циклом из восьми строк, как в print_symbol.
    MACRO COLUMN keep,field,rotations,throughCarry
    ld b,8
.nextRow:
    ld a,(hl)
    and keep
    ld c,a
    ld a,(de)
    IF field != 0FFh
    and field
    ENDIF
    IF rotations < 0
    DUP -rotations
    rrca
    EDUP
    ELSE
    DUP rotations
    IF throughCarry
    rla
    ELSE
    rlca
    ENDIF
    EDUP
    ENDIF
    or c
    ld (hl),a
    inc hl
    inc de
    dec b
    jp nz,.nextRow
    ENDM
phase1:
    push hl
    push de
    COLUMN 0FCh,0C0h,2,0
    pop de
    pop hl
    inc h
    COLUMN 00Fh,03Ch,2,0
    ret
phase2:
    push hl
    push de
    COLUMN 0F0h,0F0h,4,0
    pop de
    pop hl
    inc h
    COLUMN 03Fh,00Ch,4,1
    ret
phase3:
    COLUMN 0C0h,0FFh,-2,0
    ret
phase0:
    COLUMN 003h,0FFh,0,0
    ret

;----------------------------------------------------------------------------
; MXOS
; Нарисовать серию в MAIN. Вход: HL = текст, C = число глифов до
; правого края, 1..64. Выход: экран и курсор обновлены, AF/BC/DE/HL
; и флаги сохранены. Сканирование управляющих кодов выполняет фронтенд.
;----------------------------------------------------------------------------
batch:
    push af
    push bc
    push de
    push hl
    ld b,c
.next:
    push bc
    push hl
    ld c,(hl)
    call scalar
    pop hl
    pop bc
    inc hl
    dec b
    jp nz,.next
    pop hl
    pop de
    pop bc
    pop af
    ret
    IFDEF FONT_TAPE
font = TAPE_ZIDANE_FONT
    ELSE
font:
    INCBIN "../../bin/FONTBEN.shifts.bin",0,0800h
    ENDIF
