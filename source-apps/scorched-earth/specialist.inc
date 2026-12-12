; Профили машины, ABI, экран, палитра и порты «Специалиста».
    INCLUDE "../../sdk/asm/mxos.inc"
    INCLUDE "../../sdk/asm/hardware/spec_mx.inc"
MX                = 1
STD               = 2
RF                = 4
APP_ORIGIN        = 00400h
APP_LIMIT         = LEGACY_APP_MEMORY_END
SCREEN_BASE       = MX_SCREEN_BASE
SCREEN_WIDTH      = 384
SCREEN_HEIGHT     = 256
SCREEN_COLUMNS    = SCREEN_WIDTH/8
SCREEN_FIRST_PAGE = HIGH SCREEN_BASE
SCREEN_END_PAGE   = SCREEN_FIRST_PAGE+SCREEN_COLUMNS
HAS_COLOR_BG      = PROFILE != STD
HAS_PIT           = PROFILE != STD
KEY_LEFT          = 008h
KEY_RIGHT         = 018h
KEY_UP            = 019h
KEY_DOWN          = 01Ah
KEY_EXIT          = 01Bh
KEY_CLEAR         = 01Fh
PC5_LOW           = 00Ah
PC5_HIGH          = 00Bh
    IF PROFILE == MX
EXE_FLAGS = 4
    ELSE
EXE_FLAGS = 0
    ENDIF
    IF PROFILE == RF
keyScan = 0F81Bh
    ELSE
keyScan = mon2_keyScan
    ENDIF

    IF PROFILE == STD
FIELD_COLOR  = 090h            ; Восьмицветный «М-К», зелёный на чёрном.
P1_COLOR     = 010h            ; Жёлтый.
P2_COLOR     = 040h            ; Фиолетовый.
INACTIVE_INK = 000h            ; Белый шрифт неактивной панели «М-К».
SPARK_WHITE  = 000h
HINT_INK     = 010h            ; Жёлтый текст на чёрном фоне.
SPARK_YELLOW = 010h
SPARK_GREEN  = 090h
SPARK_RED    = 050h
STD_KEYB_C   = 0FF02h
PC5_MODE     = 0FF03h
HUD_COLOR    = 080h            ; Голубой.
EXIT_COLOR   = 000h            ; Белый.
    ELSE
FIELD_COLOR  = 0A1h            ; Светло-зелёный на тёмно-синем.
P1_COLOR     = 0E1h
P2_COLOR     = 0D1h
INACTIVE_INK = 070h
SPARK_WHITE  = 0F0h
HINT_INK     = 0E1h            ; Жёлтый текст на тёмно-синей полосе.
SPARK_YELLOW = 0E0h
SPARK_GREEN  = 0A0h
SPARK_RED    = 0C0h
PC5_MODE     = IO_KEYB_MODE
HUD_COLOR    = 0F1h
EXIT_COLOR   = 070h
    ENDIF
    ASSERT PROFILE == MX || PROFILE == STD || PROFILE == RF
    IF HAS_COLOR_BG
SHOT_INK   = 0F0h
BLAST_BG   = 0Ch
    ELSE
SHOT_INK   = 000h
    ENDIF
    MACRO SCENE_PALETTES
; Две палитры на материал (чётная и нечётная строки), в порядке MAT_* из landscape.py.
; На М-К указан цвет единиц. У MX старшая тетрада окрашивает единицы, младшая — нули.
        IF HAS_COLOR_BG
playerPairs:  DB 0E0h,0D0h,0B0h,0C0h,0B0h,0D0h,0C0h,0B0h
              DB 0E0h,0B0h,0D0h,0C0h,0B0h,0D0h,0C0h,0D0h
              DB 0D0h,0B0h,0B0h,0D0h,0B0h,0D0h,0D0h,0B0h
              DB 0B0h,0D0h,0D0h,0A0h,0B0h,0D0h,0D0h,0B0h
              DB 0E0h,0C0h,0D0h,0C0h,0D0h,0A0h,0C0h,0D0h
rockEdgeInks:    DB 07Ah,072h,07Eh,076h,07Fh
materialInks:    DB 0A2h,02Ah,0A6h,0E6h,0E4h,064h,07Eh,0FBh,0B7h,078h,087h,078h
materialOddInks: DB 0A0h,026h,0A2h,0E7h,0ECh,062h,07Fh,0F7h,0B9h,070h,080h,070h
skyDayPens:      DB 0,0E0h,0F0h,0F0h,070h
skyNightPens:    DB 0,0E0h,0F0h,070h,070h
skyColors:       DB 0,9,12,1
        ELSE
playerPairs:  DB 010h,040h,080h,040h,080h,040h,010h,040h
              DB 010h,040h,080h,040h,080h,040h,010h,040h
              DB 040h,080h,040h,080h,040h,080h,040h,080h
              DB 080h,040h,040h,080h,040h,080h,040h,080h
              DB 010h,040h,040h,050h,040h,050h,040h,050h
rockEdgeInks:    DB 000h,000h,000h,000h,080h
materialInks:    DB 090h,090h,010h,010h,010h,050h,000h,000h,080h,000h,000h,080h
materialOddInks: DB 090h,090h,090h,010h,050h,010h,000h,000h,000h,000h,000h,080h
skyDayPens:      DB 0,010h,000h,000h,080h
skyNightPens:    DB 0,010h,000h,080h,000h
skyColors:       DB 0,0,0,0
        ENDIF
    ENDM
    MACRO SET_INK
        IF PROFILE == STD
            ld (STD_KEYB_C),a
        ELSE
            ld (IO_COLOR),a
        ENDIF
    ENDM
    MACRO COLOR value
        IF PROFILE == STD
            ld a,082h
            ld (PC5_MODE),a
            ld a,value
            ld (STD_KEYB_C),a
        ELSE
            ld a,value
            ld (IO_COLOR),a
        ENDIF
    ENDM

; Начало текста в экранном байте col и строке row.
    MACRO HUD_AT col,row
        ld hl,SCREEN_BASE+(col)*SCREEN_HEIGHT+(row)
    ENDM
