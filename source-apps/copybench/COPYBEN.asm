; Автономный тест ROM/main/ДОЗУ и межстраничного копирования. Intel 8080.
; Последние обнаруженные страницы временно используются с полным сохранением
; изменяемых данных, хвоста и общего окна. Файловые вызовы внутри теста запрещены.
    INCLUDE "../../source/common/system.inc"
COPYBEN_READ  = 0FFC0h
COPYBEN_WRITE = 0FFD0h
IMAGE_FLAGS         = IMAGE_FLAG_MAIN
IMAGE_MEMORY_POLICY = IMAGE_POLICY_EXCLUSIVE
PIT_HZ              = 2000000
BACKUP              = 03000h
EXPECTED            = 05000h
LENGTH              = 02000h
IMAGE_MEM_END       = EXPECTED+LENGTH
TARGET              = 04000h
    MACRO LOAD_DE address
    push hl
    ld hl,(address)
    ex de,hl
    pop hl
    ENDM
    ORG 0
;----------------------------------------------------------------------------
; Выполнить тесты копирования ROM, MAIN и дополнительного ОЗУ с ВИ53.
;
; вход:
;   Запуск образа MAIN с политикой EXCLUSIVE. Стек содержит адрес возврата.
;   Для прогона требуются memTop >= 88FFh и доступная страница ОЗУ.
;
; выход:
;   Результаты выводятся на экран. Затронутые данные тестируемой страницы,
;   общее окно и хвосты страниц восстанавливаются. Стек восстановлен.
;   Регистры и флаги результата не задаются.
;----------------------------------------------------------------------------

entry:
    di
    ld hl,0
    add hl,sp
    ld (callerSP),hl
    call mx_getMemTop
    ld de,088FFh
    call mon2_cmp_hl_de
    jp c,noMemory
    ld sp,08000h
    ld a,(bios_upper.koi7)
    ld (callerKoi),a
    xor a
    call FONT_ENGINE_ENCODING
    ld a,(bios_upper.ramPageCount)
    or a
    jp z,noRAM
    dec a
    ld (targetPage),a
    ld hl,title
    call puts
    ld a,(targetPage)
    ld e,a
    ld d,0
    ld b,0
    MXOS_CALL_REGS MXOS_BIOS_PRINT_DEC_WORD
    ld hl,working
    call puts
    ld a,TIMER_RAW
    MXOS_CALL_REGS MXOS_DOS_TIMER
    ld hl,timerMessage
    jp c,messageExit
    ld hl,0FFC0h
    ld de,oldWindow
    ld bc,32
    call localCopy
    ld hl,0FF00h
    ld de,oldMainTail
    ld bc,192
    call localCopy
    call byteMode
    ld hl,TARGET
    ld de,BACKUP
    ld bc,LENGTH
    call bankRead
    ld hl,0FF00h
    ld de,oldBankTail
    ld bc,192
    call bankRead
    call selectROMReader
    call readROM
    ; Устанавливаем одинаковый хвост в основной и целевой памяти.
    call byteMode
    ld hl,0FF00h
    ld de,romTailImage
    ld bc,romTailImageEnd-romTailImage
    call bankWrite
    ld hl,romTailImage
    ld de,0FF00h
    ld bc,romTailImageEnd-romTailImage
    call localCopy
    call pitTimerInit
    jp c,timerFailed
    call timer_probe
    jp z,timerFailed
    call reset_timing
    call directCopy
    call timer_sample
    ld hl,v_elapsed
    ld de,directTicks
    ld bc,4
    call localCopy
    call verify
    ld (directOK),a
    ld hl,directText
    call puts
    ld hl,directTicks
    call print_time_ms
    ld a,(directOK)
    call result
    ; Контрольный путь: сначала ROM -> main, затем встроенный блочный драйвер.
    call reset_timing
    call readROM
    ld hl,builtinBlockImage
    ld de,0FFC0h
    ld bc,32
    call localCopy
    ld hl,EXPECTED
    ld de,TARGET
    ld b,32
blockLoop:
    push bc
    push de
    push hl
    ld a,(targetPage)
    ld c,a
    call COPYBEN_WRITE
    pop hl
    pop de
    pop bc
    inc h
    inc d
    dec b
    jp nz,blockLoop
    call timer_sample
    ld hl,v_elapsed
    ld de,blockTicks
    ld bc,4
    call localCopy
    call verify
    ld (blockOK),a
    ld hl,blockText
    call puts
    ld hl,blockTicks
    call print_time_ms
    ld a,(blockOK)
    call result
    call reset_timing
    call readROM
    call byteMode
    ld hl,TARGET
    ld de,EXPECTED
    ld bc,LENGTH
    call bankWrite
    call timer_sample
    ld hl,v_elapsed
    ld de,byteTicks
    ld bc,4
    call localCopy
    call verify
    ld (byteOK),a
    ld hl,byteText
    call puts
    ld hl,byteTicks
    call print_time_ms
    ld a,(byteOK)
    call result
    call ramTests
    call engineTests
    call bankTests
    xor a
    ld (timerError),a
    jp restore
timerFailed:
    ld a,1
    ld (timerError),a
restore:
    call byteMode
    ld hl,TARGET
    ld de,BACKUP
    ld bc,LENGTH
    call bankWrite
    call restorePrimaryTails
    ld a,(timerError)
    or a
    jp nz,restoreWindow
    call systemTests
    ld a,(bios_upper.ramPageCount)
    cp 2
    jp c,restorePrimary
    sub 2
    ld (targetPage),a
    call byteMode
    ld hl,0FF00h
    ld de,otherTail
    ld bc,192
    call bankWrite
restorePrimary:
    ld a,(bios_upper.ramPageCount)
    dec a
    ld (targetPage),a
    call byteMode
    call restorePrimaryTails
restoreWindow:
    ld hl,oldWindow
    ld de,0FFC0h
    ld bc,32
    call localCopy
restored:
    ld a,TIMER_RELEASE
    MXOS_CALL_REGS MXOS_DOS_TIMER
    ld a,(timerError)
    or a
    ld hl,timerMessage
    jp nz,messageExit
    ld hl,doneText
messageExit:
    call puts
    ld hl,keyText
    call puts
waitKey:
    call mon2_getchOld
    ld hl,exitNewline
    call puts
exit:
    ld a,(callerKoi)
    call FONT_ENGINE_ENCODING
    ld hl,(callerSP)
    ld sp,hl
    ret
noRAM:
    ld hl,noRAMText
    jp messageExit
noMemory:
    ld hl,noMemoryText
    call puts
    ret
;----------------------------------------------------------------------------
; Восстановить хвосты последней страницы и MAIN перед системными вызовами.
; вход: targetPage = последняя физическая страница, установлен byteMode,
;   oldBankTail и oldMainTail содержат исходные 192 байта каждой страницы.
; выход: FF00h–FFBFh восстановлены в обеих страницах, AF/BC/DE/HL изменены.
;----------------------------------------------------------------------------
restorePrimaryTails:
    ld hl,0FF00h
    ld de,oldBankTail
    ld bc,192
    call bankWrite
    ld hl,oldMainTail
    ld de,0FF00h
    ld bc,192
    jp localCopy
result:
    or a
    ld hl,okText
    jp z,puts
    ld hl,failText
    jp puts
puts:
    jp mon2_printStringOld
byteMode:
    ld hl,builtinByteImage
    ld de,0FFC0h
    ld bc,32
    jp localCopy
; HL=адрес банка, DE=main, BC=размер. Разрушает AF/BC/DE/HL.
bankRead:
    push bc
    ld a,(targetPage)
    call COPYBEN_READ
    ld a,c
    ld (de),a
    pop bc
    inc hl
    inc de
    dec bc
    ld a,b
    or c
    jp nz,bankRead
    ret
;----------------------------------------------------------------------------
; Скопировать блок из MAIN в тестируемую страницу.
;
; вход:
;   de = адрес источника MAIN, hl = адрес назначения в странице targetPage,
;   bc = ненулевая длина в байтах.
;
; выход:
;   bc = 0, hl и de указывают за блоки, a = 0. Флаги от проверки счётчика.
;----------------------------------------------------------------------------

bankWrite:
    push bc
    ld a,(de)
    ld c,a
    ld a,(targetPage)
    call COPYBEN_WRITE
    pop bc
    inc hl
    inc de
    dec bc
    ld a,b
    or c
    jp nz,bankWrite
    ret
;----------------------------------------------------------------------------
; Копировать блок вперёд внутри текущей страницы.
;
; вход:
;   hl = источник, de = назначение, bc = ненулевая длина. Перекрытие с началом
;   назначения внутри источника недопустимо.
;
; выход:
;   bc = 0, hl и de указывают за блоки, a = 0. Флаги от проверки счётчика.
;----------------------------------------------------------------------------

localCopy:
    ld a,(hl)
    ld (de),a
    inc hl
    inc de
    dec bc
    ld a,b
    or c
    jp nz,localCopy
    ret
; Сравнение без дополнительного буфера; 0=совпало, 1=ошибка.
verify:
    call byteMode
    ld hl,TARGET
    ld de,EXPECTED
    ld bc,LENGTH
verifyLoop:
    push bc
    ld a,(targetPage)
    call COPYBEN_READ
    ld a,(de)
    cp c
    pop bc
    jp nz,verifyBad
    inc hl
    inc de
    dec bc
    ld a,b
    or c
    jp nz,verifyLoop
    xor a
    ret
verifyBad:
    ld a,1
    ret
    INCLUDE "romcopy.inc"
    INCLUDE "builtin_byte.inc"
    INCLUDE "builtin_block.inc"
    INCLUDE "ramtests.inc"
    INCLUDE "banktests.inc"
    INCLUDE "copyengines.inc"
    INCLUDE "enginetests.inc"
    INCLUDE "systemtests.inc"
inputBuffer: DS 11,0
; Локальные настройки общей измерительной библиотеки приложений.
    INCLUDE "../../sdk/asm/lib/timing-pit.inc"
timer_read   = io_pitRead
timing_print = puts

    MODULE copyMath
    DEFINE MATH_DIV
    INCLUDE "../../sdk/asm/lib/math.inc"
    ENDMODULE
timing_div_hl_de    = copyMath.div_hl_de
TIMING_NUMBER_WIDTH = 8
DECIMAL             = inputBuffer
timing_printChar:
    ld c,a
    jp mon2_printCharOld
    INCLUDE "../../sdk/asm/lib/timing.inc"
    INCLUDE "../../sdk/asm/lib/timing-ms.inc"
callerSP:           DW 0
callerKoi:          DB 0
targetPage:         DB 0
expectedPointer:    DW 0
directOK:           DB 0
blockOK:            DB 0
byteOK:             DB 0
timerError:         DB 0
v_elapsed:          DD 0
v_setup:            DD 0
v_last:             DW 0
directTicks:        DD 0
blockTicks:         DD 0
byteTicks:          DD 0
    INCLUDE "text.inc"
    INCLUDE "COPYBEN.variants.inc"
programEnd:
; Снимки заполняются перед первой подменой окна и хвостов страниц.
oldWindow       = programEnd
oldMainTail     = oldWindow+32
oldBankTail     = oldMainTail+192
otherTail       = oldBankTail+192
IMAGE_BSS_SIZE  = otherTail+192-programEnd
    ASSERT programEnd+IMAGE_BSS_SIZE <= 02000h
