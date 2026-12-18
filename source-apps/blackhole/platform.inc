; Адреса и цвета для MXOS2, «М-К» с Монитором-2 и исходного RAMFOS.
    IFNDEF PROFILE
    DEFINE PROFILE IMAGE_MODE_MXOS
    ENDIF
IS_MXOS   = PROFILE == IMAGE_MODE_MXOS
IS_STD    = PROFILE == IMAGE_MODE_STD
IS_RF     = PROFILE == IMAGE_MODE_RF
    ASSERT IS_MXOS || IS_STD || IS_RF
    IF IS_MXOS
APP_ORIGIN          = 0000h
STACK_TOP           = 8A00h
IMAGE_MEM_END       = MX_SCREEN_BASE
IMAGE_FLAGS         = IMAGE_FLAG_MAIN
IMAGE_MEMORY_POLICY = IMAGE_POLICY_EXCLUSIVE
IMAGE_COMPAT_MODE   = IMAGE_MODE_MXOS
ringBits            = 85C0h
solarField          = STACK_TOP
CLEAR_END           = 8800h
readClock           = io_pitRead
    ELSE
; Без файловых служб хвост страницы PREVIOUS свободен под стек.
; Область 8C00h и выше остаётся в распоряжении загрузчика и монитора.
APP_ORIGIN          = 0100h
STACK_TOP           = 3900h
IMAGE_MEM_END       = LEGACY_APP_MEMORY_END
ringBits            = 8400h
solarField          = ringBits+576
CLEAR_END           = ringBits
    ASSERT BH_COUNT == 40
    ENDIF

    IF IS_STD
KEY_A       = 0FF00h
KEY_B       = 0FF01h
KEY_C       = 0FF02h
KEY_MODE    = 0FF03h
; На «М-К» цвет единиц задают инверсные PC7, PC6, PC4. PC5 и все
; колонки клавиатуры остаются в нуле при выводе любого цвета.
INK_PORT    = KEY_C
WHITE       = 000h
YELLOW      = 010h
MAGENTA     = 040h
ARROW_INK   = 050h           ; Красный.
CYAN        = 080h
GREEN       = 090h
BLUE        = 0C0h
DEFAULT_INK = WHITE
    ELSE
KEY_A       = IO_KEYB_A
KEY_B       = IO_KEYB_B
KEY_C       = IO_KEYB_C
KEY_MODE    = IO_KEYB_MODE
INK_PORT    = IO_COLOR
WHITE       = 0F0h
YELLOW      = 0E0h
MAGENTA     = 0D0h
ARROW_INK   = MAGENTA
CYAN        = 0B0h
GREEN       = 0A0h
BLUE        = 090h
DEFAULT_INK = 070h
    ENDIF
