; Высота растра, отступ его первой строки от Y BIOS и начало страниц.
    IFDEF FONT_TALL
FONT_ROWS        = 10
FONT_TOP_OFFSET  = 8
FONT_RASTER_ADDR = FONT_ADDR-0200h
    ELSE
FONT_ROWS        = 8
FONT_TOP_OFFSET  = 7
    IFDEF FONT_BENCH_INLINE_RASTER
    DEFINE FONT_RASTER_ADDR fontData
    ELSE
    IFDEF FONT_DEFAULT
    DEFINE FONT_RASTER_ADDR defaultPages
    ELSE
FONT_RASTER_ADDR = FONT_ADDR
    ENDIF
    ENDIF
    ENDIF

; В десятистрочном ядре переход FFh → 00h остаётся в той же видеоколонке.
    MACRO FONT_STEP_SCREEN pair,lowReg
    IFDEF FONT_TALL
    inc lowReg
    ELSE
    inc pair
    ENDIF
    ENDM
