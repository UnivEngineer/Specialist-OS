; Автономный стенд Специалиста-МХ с RAMFOS и каскадом каналов 1/2 ВИ53.
ROM_RESTART      = 0F800h
ROM_KEY          = 0C803h
ROM_CHAR         = 0C809h
ROM_STRING       = 0C818h
ROM_POSITION     = 0C83Ch
    INCLUDE "../../sdk/asm/hardware/spec_mx.inc"
PAGED_FONT_BASE  = 04800h
PAGED_PRE_BASE   = 05000h
TAPE_ZIDANE_FONT = 07800h
ROWS             = 24
COLUMNS          = 40
PIT_HZ           = 2000000

    ORG 0
;----------------------------------------------------------------------------
; Вход из файловой панели RAMFOS. Входных параметров нет. Стек и рабочие
; таблицы находятся в ОЗУ. По Q управление передаётся RAMFOS через F800h.
;----------------------------------------------------------------------------
start:
    ld sp,08800h
    call preparePages
    jp menu
timerMissing:
    ld hl,noTimer
    call ROM_STRING
    call ROM_KEY
    jp ROM_RESTART
menu:
    call clearDisplay
    ld hl,menuText
    call ROM_STRING
waitKey:
    call ROM_KEY
    cp 'Q'
    jp z,ROM_RESTART
    cp 'A'
    ld b,1
    jp z,startAll
    sub '0'
    cp 10
    jp nc,waitKey
    ld b,0
    jp saveMode
startAll:
    xor a
saveMode:
    push af
    ld a,b
    ld (allMode),a
    pop af
selectEngine:
    ld (choice),a
    add a,a
    ld e,a
    ld d,0
    ld hl,rowsTable
    add hl,de
    ld e,(hl)
    inc hl
    ld d,(hl)
    ex de,hl
    ld (drawRow+1),hl
    ld a,(choice)
    sub 7
    call nc,font4Prepare
    call clearDisplay
    ; Щелчок клавиатуры RAMFOS использует тот же ВИ53.
    call configureTimer
    call timer_probe
    jp z,timerMissing
    call reset_timing
timedStart:
    ld hl,fontCorpus
    ld de,0900Bh
    ld b,1
nextRow:
    push bc
    push hl
    ld h,b
    ld l,0
    call ROM_POSITION
    push de
    ld a,e
    add a,7
    ld l,a
    ld h,0
    ld (mon2_vars.cursorY),hl
    pop de
    pop hl
    push de
    push hl
    ld c,COLUMNS
drawRow:
    call 0
    call timer_sample
    pop hl
    ld de,COLUMNS
    add hl,de
    pop de
    ld a,e
    add a,10
    ld e,a
    pop bc
    inc b
    ld a,b
    cp ROWS+1
    jp nz,nextRow
    call timer_sample
timedEnd:
    ld a,(choice)
    add a,a
    add a,a
    ld e,a
    ld d,0
    ld hl,results
    add hl,de
    ex de,hl
    ld hl,v_elapsed
    ld bc,4
    call bench_copy
    ld a,(allMode)
    or a
    jp z,oneResult
    ld a,(choice)
    inc a
    cp 10
    jp c,selectEngine
    xor a
oneResult:
    ld (choice),a
    call clearDisplay
    ld hl,resultTitle
    call ROM_STRING
resultRow:
    ld a,(choice)
    add a,a
    ld e,a
    ld d,0
    ld hl,names
    add hl,de
    ld e,(hl)
    inc hl
    ld d,(hl)
    ex de,hl
    call ROM_STRING
    ld a,(choice)
    add a,a
    add a,a
    ld e,a
    ld d,0
    ld hl,results
    add hl,de
    call ticks_to_ms
    call print_number
    ld hl,units
    call ROM_STRING
    ld a,(allMode)
    or a
    jp z,done
    ld a,(choice)
    inc a
    ld (choice),a
    cp 10
    jp c,resultRow
done:
    ld hl,doneText
    call ROM_STRING
    call ROM_KEY
    jp menu

;----------------------------------------------------------------------------
; Очистить все 384×256 точек и атрибуты текущим цветом. Входных параметров
; нет. Устанавливает светлый текст на чёрном и курсор RAMFOS в (0,0).
; Изменяет AF, HL. Стек остаётся в основной памяти.
;----------------------------------------------------------------------------
clearDisplay:
    ld a,0F0h
    ld (IO_COLOR),a
    ld hl,MX_SCREEN_BASE
.column:
    ld (hl),0
    inc l
    jp nz,.column
    inc h
    ld a,h
    cp MX_SCREEN_END >> 8
    jp nz,.column
    ld hl,0
    jp ROM_POSITION

;----------------------------------------------------------------------------
; Вход: HL — строка из COLUMNS байт. Выход: строка напечатана выбранной
; скалярной процедурой. Все рабочие регистры и флаги могут измениться.
;----------------------------------------------------------------------------
    MACRO SCALAR_ROW name, renderer
name:
    ld b,COLUMNS
.next:
    push bc
    push hl
    ld c,(hl)
    call renderer
    pop hl
    pop bc
    inc hl
    dec b
    jp nz,.next
    ret
    ENDM
    SCALAR_ROW romRow,ROM_CHAR
    SCALAR_ROW monRow,historical.monitor2
    SCALAR_ROW ramfosRow,historical.ramfos
    SCALAR_ROW zidaneRow,zidane.scalar

;----------------------------------------------------------------------------
; Входных параметров нет. Строит шесть построчных плоскостей и линейную
; таблицу Zidane в RAM из одного шрифта. Изменяет все регистры и флаги.
;----------------------------------------------------------------------------
preparePages:
    ld hl,tapeFont
    ld de,TAPE_ZIDANE_FONT
    ld bc,2048
.shift:
    ld a,(hl)
    add a,a
    add a,a
    ld (de),a
    inc de
    inc hl
    dec bc
    ld a,b
    or c
    jp nz,.shift
    ld hl,tapeFont
    ld de,PAGED_FONT_BASE
.glyph:
    ld b,8
.row:
    push de
    ld c,(hl)
    ld a,c
    ld (de),a
    MACRO NEXT_PLANE
    ld a,d
    add a,8
    ld d,a
    ld a,c
    ENDM
    NEXT_PLANE
    add a,a
    add a,a
    ld (de),a
    NEXT_PLANE
    rrca
    rrca
    and 00Fh
    ld (de),a
    NEXT_PLANE
    rrca
    rrca
    and 0C0h
    ld (de),a
    NEXT_PLANE
    rrca
    rrca
    rrca
    rrca
    and 3
    ld (de),a
    NEXT_PLANE
    rlca
    rlca
    rlca
    rlca
    and 0F0h
    ld (de),a
    pop de
    inc hl
    inc d
    dec b
    jp nz,.row
    ld d,PAGED_FONT_BASE >> 8
    inc e
    jp nz,.glyph
    ret

rowsTable:
    DW romRow,monRow,ramfosRow,zidaneRow,paged.raw6Helper,paged.pre6Helper
    DW paged.raw8Helper,font4Batch,font4Batch,font4Batch
choice:     DB 0
allMode:    DB 0
results:    DS 40,0
mon2_vars.cursorY: DB 0
mon2_vars.cursorX: DB 0
mon2_vars.inverse: DW 0
names: DW biosName,monName,rfName,zidaneName,row6Name,row6PreName,row8Name,raw4Name,pack4Name,dup4Name
biosName:   DB 'RF BIOS  ',0
monName:    DB 'MON2     ',0
rfName:     DB 'RF CORE  ',0
zidaneName: DB 'ZIDANE   ',0
row6Name:   DB 'ROW6     ',0
row6PreName:DB 'ROW6 PRE ',0
row8Name:   DB 'ROW8     ',0
raw4Name:   DB '4RAW     ',0
pack4Name:  DB '4PACK    ',0
dup4Name:   DB '4DUP     ',0
menuText:
    DB 'FONTBEN - RAMFOS / PIT 2 MHZ',0Dh,0Ah
    DB '0 RF BIOS 1 MON2    2 RF CORE  3 ZIDANE',0Dh,0Ah
    DB '4 ROW6    5 ROW6PRE 6 ROW8',0Dh,0Ah
    DB '7 4RAW    8 4PACK   9 4DUP',0Dh,0Ah,'A ALL     Q EXIT',0Dh,0Ah,0
resultTitle: DB 'FONTBEN / 960 CHARS',0Dh,0Ah,0
units: DB ' MS',0Dh,0Ah,0
noTimer: DB 'PIT NOT COUNTING - PRESS KEY',0
doneText:  DB 'DONE - PRESS KEY',0
;----------------------------------------------------------------------------
; Настраивает каскад OUT1 → CLK2. Входных параметров нет, меняется AF.
;----------------------------------------------------------------------------
configureTimer:
    ld a,074h
    ld (IO_PIT_CONTROL),a
    xor a
    ld (IO_PIT_CH1),a
    inc a
    ld (IO_PIT_CH1),a
    ld a,0B4h
    ld (IO_PIT_CONTROL),a
    xor a
    ld (IO_PIT_CH2),a
    ld (IO_PIT_CH2),a
    ret

;----------------------------------------------------------------------------
; Защёлкнуть канал 2. Входных параметров нет. HL = счётчик, AF изменён.
;----------------------------------------------------------------------------
timer_read:
    ld a,080h
    ld (IO_PIT_CONTROL),a
    ld a,(IO_PIT_CH2)
    ld l,a
    ld a,(IO_PIT_CH2)
    ld h,a
    ret
timing_print = ROM_STRING
DECIMAL:     DS 11,0
v_elapsed:   DD 0
v_setup:     DD 0
v_last:      DW 0
    MACRO LOAD_DE address
    push hl
    ld hl,(address)
    ex de,hl
    pop hl
    ENDM
    INCLUDE "../../sdk/asm/lib/timing.inc"

    MODULE zidane
    INCLUDE "ZIDANE.asm"
    ENDMODULE
    INCLUDE "engines/historical-scalar.inc"
    INCLUDE "engines/paged.inc"
    INCLUDE "engines/font4.inc"

; Копирует BC ненулевых байт из HL в DE, изменяет AF/BC/DE/HL.
bench_copy:
    ld a,(hl)
    ld (de),a
    inc hl
    inc de
    dec bc
    ld a,b
    or c
    jp nz,bench_copy
    ret
font4Source: INCBIN "../../bin/FontBen-tape.4bit"
FONT_CORPUS_SIZE = ROWS*COLUMNS
    INCLUDE "corpus.inc"
    ASSERT $ <= 02800h
    DS 02800h-$,0
tapeFont: INCBIN "../../assets/system-rom/fonts/6x8/KOI8.pf"
    ASSERT tapeFont == 02800h  ; Линейный шрифт ядер MON2 и RF CORE.
    ASSERT $ == 03000h
    ASSERT PAGED_PRE_BASE+5*2048 == TAPE_ZIDANE_FONT
    ASSERT TAPE_ZIDANE_FONT+2048 <= 08400h
