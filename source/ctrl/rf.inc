; Выбран штатный вывод RAMFOS без эха на принтер. Координаты общие с движком.
NO_PRINTER = 1
COLOR_SUPPORT = 1
INIT_SCREEN_COLOR = 0F1h
NICE = 1
v_cursorPos = mx_cursorY
v_inverse   = mx_vars.inverse
v_koi8      = bios_upper.koi7
keySound    = biosBeep
    INCLUDE "rf-abi.inc"
    jp printChar_pol
    ASSERT $-ctrlBase == RF_CTRL_NAME
v_header2_name: DS 12,020h
    ASSERT $-ctrlBase == RF_CTRL_GLYPH
    jp readRfPlanes             ; Чтение глифа из совместимого растра 6x8.
    ASSERT $-ctrlBase == RF_CTRL_OPEN
    jp ctrlFileOpen
    jp ctrlFileSave
    jp ctrlFileType
    ASSERT $-ctrlBase == RF_CTRL_INPUT
    jp input
printChar_pol:
    jp printChar_int
    DEFINE RF_CLEAR_SCREEN rfClear
    DEFINE RF_CLEAR_STREAK
    INCLUDE "../ramfos/console-dispatch.inc"
    UNDEFINE RF_CLEAR_STREAK
    UNDEFINE RF_CLEAR_SCREEN
fast:
    ld a,c
    cp 087h
    jp c,printChar_0
    cp 0C0h
    jp nc,.cyrillic
    sub 07Fh
    jp printChar2
.cyrillic:
    ld a,(v_koi8)
    and c
    inc a
    cp 0E1h
    jp c,printChar_0
    ld a,c
    sub 080h
    ld c,a
printChar_0:
    ld a,h
    cp 190
    push bc
    call nc,cursorCrLf
    pop bc
    ld a,(v_screenHeight)
    cp l
    jp c,.serviceLine
    ld a,(v_topLineHeight)
    cp l
    jp c,FONT_ENGINE_SCALAR
.serviceLine:
    ld hl,(v_inverse)
    push hl
    ld hl,0FFFFh
    ld (v_inverse),hl
    call FONT_ENGINE_SCALAR
    pop hl
    ld (v_inverse),hl
    ret
    INCLUDE "../ramfos/console-esc.inc"
    INCLUDE "../ramfos/printChar2.inc"
setCursorPos = ctrlSetCells
saveCursorPos = ctrlSetPixels
    INCLUDE "../ramfos/cursor.inc"
    INCLUDE "rf-screen.inc"
FAST_PRINT = 1
DATE_IN_RAM = 1
NO_PRINT_STATUS_BUG = 1
v_rusLat = ramfos_rusLat
printString = mon2_printStringOld
printHex = ctrlPrintHex
    DEFINE RF_FIXED_DATE
    DEFINE RF_NO_DEVICES
    INCLUDE "../ramfos/topLine.inc"
    UNDEFINE RF_NO_DEVICES
    UNDEFINE RF_FIXED_DATE
    jp changeInverse
    INCLUDE "../ramfos/console-bottom.inc"
    INCLUDE "../ramfos/pushPopCursor.inc"
    INCLUDE "../ramfos/pushColor.inc"
    INCLUDE "../ramfos/popColor.inc"
    INCLUDE "../ramfos/setColorChar.inc"
inverseColor:
    ld a,(v_color)
    cpl
setColor:
    ld (v_color),a
    jp ctrlSetColor
changeInverse:
    ld a,(v_inverse)
setInverseNeg:
    cpl
setInverse:
    ld (v_inverse),a
    ld (v_inverse+1),a
    ret
    INCLUDE "../ramfos/printFileName.inc"
printCharA:
    push bc
    ld c,a
    call printChar
    pop bc
    ret
printChar = mon2_printCharOld
c_koi7:
    ld a,0FFh
    jp changeKoi
c_koi8:
    xor a
changeKoi:
    ld (ramfos_koi7),a
    jp FONT_ENGINE_ENCODING
v_color:         DB INIT_SCREEN_COLOR
v_pushColor:     DW 0
v_pushCursorLn:  DW 8
v_pushCursor:    DW 8
v_screenHeight:  DW 0F0FAh
v_topLineHeight: DW 0A00h
v_dblClear:      DB 0
v_bottomLineId:  DB 0
v_escRow:        DB 0
v_header2_date: DB 01h,11h,13h   ; Исходная дата автономного RAMFOS.
a_lat:          DB "LAT",0
a_rus:          DB 0F2h,0F5h,0F3h,0

fontData = FONT_ADDR
    INCLUDE "../font/rf-read-planes.inc"
    INCLUDE "rf-files.inc"
; В редактируемой строке BIOS выдаёт DEL и ESC. Ввод RAMFOS ожидает ВК и 1Fh.
keyWait:
    call 0F803h
    cp 07Fh
    jp nz,.escape
    ld a,8
    ret
.escape:
    cp 01Bh
    ret nz
    ld a,01Fh
    ret
    INCLUDE "../ramfos/input.inc"
    ASSERT $-ctrlBase <= RF_CONTROL_CAPACITY
