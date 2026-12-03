; Движок KOI-7R 6×8. После распознавания управляющих кодов старший бит
; глифа отбрасывается. Вход псевдографики совпадает с RawLim.
; K7_MODE 0/1/2 выбирает Rotate/Packed/Hybrid без нижней резервации;
; режим 3 хранит 2 КиБ в резиденте и 4 КиБ в страницах MAIN. Attach возвращает
; A=0, CF=0. Вход SET_FONT_ENCODING сохраняет регистры и флаги;
; раскладка остаётся KOI-7R.
    DEFINE FONT_MODULE
    INCLUDE "../common/system.inc"
    INCLUDE "bios-imports.inc"
    INCLUDE "geometry.inc"
IMAGE_FLAGS = IMAGE_FLAG_MAIN
    DEFINE FONT_KOI7
    IF K7_MODE == 0 || K7_MODE == 3
K7_TABLES = FONT_ADDR
K7_RAW    = FONT_ADDR
    ELSE
K7_TABLES = FONT_ADDR-0400h
K7_RAW    = FONT_ADDR+0400h
    ENDIF
    IF K7_MODE == 3
    IFDEF FONT_BENCH_MAIN
K7_LOWER = 05000h
    ELSE
    DEFINE K7_DYNAMIC_LOWER
K7_LOWER = 0                  ; Номер страницы относительно базы, полученной от MEM.
    ENDIF
    MACRO K7_LOAD_PAGE page
    IFDEF K7_DYNAMIC_LOWER
    IF (page) < 16
    ld a,(k7LowerPages+(page))
    ld h,a
    ELSE
    ld h,page
    ENDIF
    ELSE
    ld h,page
    ENDIF
    ENDM
    ENDIF
    IFDEF K7_DYNAMIC_LOWER
K7_LOWER_BYTES = 01000h
    ELSE
K7_LOWER_BYTES = 0
    ENDIF
    IFDEF FONT_SPLIT
    ORG ENGINE_LINK_ORIGIN
    ELSE
    ORG FONT_ENGINE_BASE
    ENDIF
fontModuleStart:
    IFDEF FONT_BENCH_MAIN
    jp benchInitialize
    ELSE
    jp attach
    ENDIF
    jp printChar
    jp printCharRaw
    jp printStringZ
    jp printStringRawZ
    jp printStringRawLim
    jp setEncoding
    jp scalar
    jp service
    jp printStringRawLim ; fixed KOI-7R has no pseudographic extension
    ASSERT $ == FONT_ENGINE_TEXT_EXT
    DW fontModuleStart+48
    ASSERT $ == FONT_ENGINE_HEADER
    DB "FNT1",FONT_ENGINE_VERSION,6,8,FONT_FORMAT_KOI7+K7_MODE
    DW imageEnd-fontModuleStart,K7_RAW,K7_LOWER_BYTES,initializerName
    ASSERT $ == FONT_ENGINE_TEXT_LIM
    jp printStringLim
initializerName: DB 'Init7.dll',0

printChar2     = biosEngineControl
printCharBody  = biosEngineControl
calcCursorAd_0 = biosEnginePosition
fontLineEnd    = biosEngineNewLine
    INCLUDE "char.inc"
printChar_real2:
printCharRawHelper:
    call scalar
    ld hl,(mon2_vars.cursorY)
    ld a,h
    cp 192
    ret c
    jp fontLineEnd
    INCLUDE "string.inc"
    IF K7_MODE != 2
    INCLUDE "string-lim.inc"
    ENDIF
    INCLUDE "packet6.inc"
scalar:
    ld d,K7_RAW/256
    ld a,c
    and 7Fh
    ld e,a
    call printChar_position
    jp scalar6.scalar6Draw
    IF K7_MODE != 1
    INCLUDE "scalar-position.inc"
    ENDIF
    INCLUDE "rotate-scalar.inc"

    IF K7_MODE != 1
    INCLUDE "koi7-install.inc"
    ENDIF
codeEnd:
    IFNDEF FONT_SPLIT
    ASSERT $ <= K7_TABLES
    DS K7_TABLES-$,0
    IF K7_MODE == 0
    INCBIN "fonts/koi7-rotate.bin"
    ELSE
    IF K7_MODE == 1
    INCBIN "fonts/koi7-packed.bin"
    ELSE
    IF K7_MODE == 2
    INCBIN "fonts/koi7-hybrid.bin"
    ELSE
    INCBIN "fonts/koi7-fast.bin",01000h,0800h
    ENDIF
    ENDIF
    ENDIF
    ENDIF
    IF K7_MODE == 1
    ; The page-aligned tables leave a short tail for independent routines.
    INCLUDE "scalar-position.inc"
    INCLUDE "koi7-install.inc"
    ENDIF
    IF K7_MODE == 2
    INCLUDE "string-lim.inc"
    ENDIF
imageEnd:
    IFDEF FONT_BENCH_MAIN
    ASSERT $ <= 04C00h
    ELSE
    ASSERT $ <= FONT_ENGINE_END
    ENDIF
    IF K7_MODE == 3
    IFDEF FONT_BENCH_MAIN
    DS      K7_LOWER-$,0
    INCBIN  "fonts/koi7-fast.bin",0,01000h
    ENDIF
    ENDIF
