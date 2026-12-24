; Адреса и цвета для MXOS2, «М-К» с Монитором-2 и исходного RAMFOS.
APP_ORIGIN    = 0000h
STACK_TOP     = 3900h
IMAGE_MEM_END = LEGACY_APP_MEMORY_END
ringBits      = 8400h
solarField    = ringBits+576
CLEAR_END     = ringBits

; Вторая сборка нужна только для вычисления замен в game.py.
    IFDEF STD_PALETTE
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
