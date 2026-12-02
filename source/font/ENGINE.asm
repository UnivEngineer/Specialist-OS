; Резидентные движки 6×8 с общим входом FONT_ENGINE_INIT.
; FONT_MODE=0 (Rotate): повороты на лету, нижняя память не требуется.
; FONT_MODE=1 (Packed): 4096 байт нижних таблиц; FONT_MODE=2 (Fast): 10240.
; Перед Attach DE = база подготовленных страниц MAIN или 0 для Rotate.
; Attach подключает входы BIOS, выбирает KOI-8 и возвращает A=0, CF=0.
    DEFINE FONT_MODULE
    IFDEF FONT_DEFAULT
    DEFINE FONT_ROTATE_SHARED
    ENDIF
    INCLUDE "../common/system.inc"
    INCLUDE "bios-imports.inc"
    INCLUDE "geometry.inc"
IMAGE_FLAGS = IMAGE_FLAG_MAIN
    IFNDEF FONT_MODE
FONT_MODE = 0
    ENDIF
    IF FONT_MODE == 2
FONT_LOWER_BYTES = 5*FONT_ROWS*256
    ELSE
FONT_LOWER_BYTES = FONT_MODE*2*FONT_ROWS*256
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
    IFDEF FONT_TALL
    jp printStringRawLim
    ELSE
    jp fontPseudoDraw
    ENDIF
    ASSERT $ == FONT_ENGINE_TEXT_EXT
    DW fontModuleStart+48
    ASSERT $ == FONT_ENGINE_HEADER
    DB "FNT1",FONT_ENGINE_VERSION,6,FONT_ROWS,FONT_MODE
    DW imageEnd-fontModuleStart,fontData
    DW FONT_LOWER_BYTES
    DW initializerName
    ASSERT $ == FONT_ENGINE_TEXT_LIM
    jp printStringLim
    IFDEF FONT_TALL
    IFDEF FONT_SPLIT
fontRfSource: DB 0              ; Устанавливается из описателя до attach.
    ASSERT fontRfSource-fontModuleStart == FONT_PRESET_RF_FLAG
    ENDIF
initializerName: DB "Init6x10.dll",0
    ELSE
initializerName: DB "Init6.dll",0
    ENDIF
printChar2     = biosEngineControl
printCharBody  = biosEngineControl
calcCursorAd_0 = biosEnginePosition
    INCLUDE "char.inc"
printChar_real2:
printCharRawHelper:
    ld hl,(bios_upper.charGen)
    call scalar
    ld hl,(mon2_vars.cursorY)
    ld a,h
    cp 192
    ret c
    jp fontLineEnd
    IFDEF FONT_DEFAULT
    INCLUDE "default-strings.inc"
    ELSE
    INCLUDE "string.inc"
    IF FONT_MODE != 0
    INCLUDE "string-lim.inc"
    ENDIF
    INCLUDE "packet6.inc"
    ENDIF
    IFDEF FONT_BENCH_STREAM
    INCLUDE "stream.inc"
    ENDIF
    IF FONT_MODE
; C — код символа. Общая подготовка для скаляров с готовыми фазами.
scalarCursorWrap:
    push bc
    ld c,10
    call biosEngineControl
    pop bc
baseScalar:
    ld hl,(mon2_vars.cursorY)
    ld a,h
    cp 190
    jp nc,scalarCursorWrap
    and 3
    ld b,a
    ld a,h
    rrca
    rrca
    and 3Fh
    add a,high MX_SCREEN_BASE
    ld d,a
    ld a,l
    sub FONT_TOP_OFFSET
    ld e,a
    inc h
    inc h
    inc h
    ld (mon2_vars.cursorY),hl
    ; DE — экран, C — код, A — фаза X. Инициализация указателей сохраняет Z.
    ld a,b
    or a
    IF FONT_MODE == 2
    INCLUDE "full-scalar.inc"
    ELSE
    INCLUDE "packed-scalar.inc"
    ENDIF
    ELSE
    INCLUDE "rotate-address.inc"
    INCLUDE "rotate-scalar.inc"
    ENDIF
    INCLUDE "install.inc"
    INCLUDE "bench.inc"
    IFDEF FONT_TALL
fontLineEnd: jp biosEngineNewLine
    INCLUDE "tall-group.inc"
scalar:
    ld a,(mon2_vars.cursorY)
    cp FONT_TOP_OFFSET
    jp c,tallClippedScalar
    inc a
    jp nz,baseScalar
    IF FONT_MODE == 0
    INCLUDE "tall-clip.inc"
    ELSE
    jp tallClippedScalar
    ENDIF
    ELSE
scalar = baseScalar
PSEUDO_STEP = 3
PSEUDO_WRAP = 190
    INCLUDE "pseudo.inc"
    FONT_PSEUDO_ENTRY
    ENDIF
    IFDEF FONT_SPLIT
fontData = FONT_RASTER_ADDR+(FONT_TOP_OFFSET-7)*256
    IFNDEF FONT_TALL
    FONT_PSEUDO_TAIL
    ENDIF
    ELSE
    IFDEF FONT_BENCH_INLINE_RASTER
    ALIGN 256,0
    ELSE
    IFDEF FONT_DEFAULT
    ALIGN 256,0
defaultPages:
    ELSE
    ASSERT $ <= FONT_RASTER_ADDR
    DS FONT_RASTER_ADDR-$,0
    ENDIF
    ENDIF
    IFDEF FONT_TALL
fontData = $+256
    IF FONT_MODE == 1
    INCBIN "fonts/packed-6x10.bin"
    ELSE
    INCBIN "fonts/paged-6x10.bin"
    ENDIF
    ELSE
fontData:
    IF FONT_MODE == 1
    INCBIN "fonts/packed-font.bin"
    ELSE
    INCBIN "fonts/paged-font.bin"
    ENDIF
    FONT_PSEUDO_TAIL
    ENDIF
    ENDIF
    IFNDEF FONT_DEFAULT
    IF FONT_MODE == 0
    INCLUDE "string-lim.inc"
    ENDIF
    ENDIF
    IFDEF FONT_TALL
    IF FONT_MODE
    INCLUDE "tall-clip.inc"
    ENDIF
    ENDIF
    IFDEF FONT_SPLIT
    IFDEF FONT_TALL
    INCLUDE "rf-read-planes.inc"
    ENDIF
    ENDIF
imageEnd:
    ASSERT $ <= FONT_ENGINE_END

    IFDEF FONT_BENCH_MAIN
    IFDEF FONT_MODE
    IF FONT_MODE
    ALIGN 256,0
benchPre:
    IF FONT_MODE == 1
    INCBIN "fonts/Packed6K.pre"
    ELSE
    INCBIN "fonts/Fast12K.pre"
    ENDIF
    ENDIF
    ENDIF
    ASSERT $ <= 07C00h
    ENDIF
