; ABI, экран, палитры и порты «Специалиста».
    INCLUDE "../../sdk/asm/mxos.inc"
    INCLUDE "../../sdk/asm/hardware/spec_mx.inc"
APP_ORIGIN        = 00000h
APP_LIMIT         = LEGACY_APP_MEMORY_END
SCREEN_BASE       = MX_SCREEN_BASE
SCREEN_WIDTH      = 384
SCREEN_HEIGHT     = 256
SCREEN_COLUMNS    = SCREEN_WIDTH/8
SCREEN_FIRST_PAGE = HIGH SCREEN_BASE
SCREEN_END_PAGE   = SCREEN_FIRST_PAGE+SCREEN_COLUMNS
HAS_COLOR_BG      = COLORS == 16
KEY_LEFT          = 008h
KEY_TAB           = 009h
KEY_RIGHT         = 018h
KEY_UP            = 019h
KEY_DOWN          = 01Ah
KEY_EXIT          = 01Bh
KEY_CLEAR         = 01Fh
; Четыре левых контакта PC3..PC0. Биты 0..5 кода соответствуют PB2..PB7.
KEY_NEXT_MAP      = 080h | 002h
KEY_CASH          = 080h | 004h
KEY_ARSENAL       = 080h | 008h
PC5_LOW           = 00Ah
PC5_HIGH          = 00Bh
PC5_MODE          = IO_KEYB_MODE
STD_KEYB_C        = IO_KEYB_C
EXE_FLAGS         = 0

    IF !HAS_COLOR_BG
FIELD_COLOR  = 090h            ; Восьмицветный «М-К», зелёный на чёрном.
P1_COLOR     = 010h            ; Жёлтый.
P2_COLOR     = 040h            ; Фиолетовый.
INACTIVE_INK = 000h            ; Белый шрифт неактивной панели «М-К».
SPARK_WHITE  = 000h
HINT_INK     = 010h            ; Жёлтый текст на чёрном фоне.
SPARK_YELLOW = 010h
SPARK_GREEN  = 090h
SPARK_RED    = 050h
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
HUD_COLOR    = 0F1h
EXIT_COLOR   = 070h
    ENDIF
    ASSERT COLORS == 8 || COLORS == 16
    IF HAS_COLOR_BG
SHOT_INK   = 0F0h
    ELSE
SHOT_INK   = 000h
    ENDIF
BLAST_BG   = 0Ch
    MACRO SCENE_PALETTES
        IF HAS_COLOR_BG
playerPairs:  DB 0E0h,0D0h,0B0h,0C0h,0B0h,0D0h,0C0h,0B0h
              DB 0E0h,0B0h,0D0h,0C0h,0B0h,0D0h,0C0h,0D0h
              DB 0D0h,0B0h,0B0h,0D0h,0B0h,0D0h,0D0h,0B0h
              DB 0B0h,0D0h,0D0h,0A0h,0B0h,0D0h,0D0h,0B0h
              DB 0E0h,0C0h,0D0h,0C0h,0D0h,0A0h,0C0h,0D0h
groundColors: DB 0A0h,020h,0E0h,060h,0F0h
skyDayPens:      DB 0,0E0h,0F0h,0F0h,070h
skyNightPens:    DB 0,0E0h,0F0h,070h,070h
skyColors:       DB 0,9,12,1
        ELSE
playerPairs:  DB 010h,040h,080h,040h,080h,040h,010h,040h
              DB 010h,040h,080h,040h,080h,040h,010h,040h
              DB 040h,080h,040h,080h,040h,080h,040h,080h
              DB 080h,040h,040h,080h,040h,080h,040h,080h
              DB 010h,040h,040h,050h,040h,050h,040h,050h
groundColors: DB 090h,090h,010h,010h,000h
skyDayPens:      DB 0,010h,000h,000h,080h
skyNightPens:    DB 0,010h,000h,080h,000h
skyColors:       DB 0,0,0,0
        ENDIF
    ENDM
; При старте в режиме М-К меняются только адреса переходов и константы.
; Оба прохода имеют одинаковые адреса. Переход на следующую инструкцию
; сохраняет все регистры и флаги, в том числе у внутренних циклов.
    MACRO SKIP8 target
        IF HAS_COLOR_BG
            jp $+3
        ELSE
            jp target
        ENDIF
    ENDM
    MACRO SKIP16 target
        IF HAS_COLOR_BG
            jp target
        ELSE
            jp $+3
        ENDIF
    ENDM
    MACRO SET_INK
        IF HAS_COLOR_BG
            ld (IO_COLOR),a
        ELSE
            call ink8
        ENDIF
    ENDM
    MACRO COLOR value
        ld a,value
        SET_INK
    ENDM

; Начало текста в экранном байте col и строке row.
    MACRO HUD_AT col,row
        ld hl,SCREEN_BASE+(col)*SCREEN_HEIGHT+(row)
    ENDM
