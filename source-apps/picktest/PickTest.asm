WarpRendering    INCLUDE "../../sdk/asm/mxos.inc"
    INCLUDE "../../sdk/asm/abi/filepick.inc"
    ORG 0
;----------------------------------------------------------------------------
; MXOS. Пример MAIN-клиента FILEPICK. Вход: обычный запуск из DOS.
; Выход: печатает путь, отмену или код ошибки и возвращается в оболочку.
;----------------------------------------------------------------------------
start:
    ld a,(bios_upper.koi7)
    push af
    xor a
    ld (filename),a            ; Загрузчик резервирует BSS без обнуления.
    MXOS_CALL_REGS MXOS_BIOS_SET_FONT_ENCODING
    ex de,hl
    MXOS_CALL_REGS MXOS_BIOS_ARG_NEXT
    jp c,.query
    ld a,(de)
    and 0DFh
    ld (option),a
.query:
    ld a,FILEPICK_QUERY
    call filePick
    jp c,.error
    ld hl,FILEPICK_PIXELS
    ld a,h
    cp d
    jp c,.large
    jp nz,.open
    ld a,l
    cp e
    jp nc,.open
.large:
    ld a,MEM_ERROR_RANGE
    jp .error
.open:
    ld b,0
    ld hl,pixels
    ld de,FILEPICK_PIXELS
    ld a,MEM_OP_MAINREGISTER
    MXOS_CALL_REGS MXOS_DOS_MEMORY
    jp c,.error
    ld hl,filename
    ld de,pixels
    ld bc,0F0h
    ld a,(option)
    cp 'N'
    jp nz,.mode
    ld de,0
.mode:
    cp 'S'
    ld a,FILEPICK_SAVE
    jp z,.run
    xor a
.run:
    call filePick
    jp c,.error
    or a
    ld hl,cancelText
    jp z,.print
    ld hl,filename
    jp .print
.error:
    push af
    ld hl,errorText
    MXOS_CALL_REGS MXOS_BIOS_PRINT_STRING_RAW_Z
    pop af
    call mx_printHexByte
    jp .end
.print:
    MXOS_CALL_REGS MXOS_BIOS_PRINT_STRING_RAW_Z
.end:
    ld c,13
    call mx_printChar
    ld c,10
    call mx_printChar
    pop af
    MXOS_CALL_REGS MXOS_BIOS_SET_FONT_ENCODING
    ret
cancelText: DB "Cancelled",0
option:     DB 0
errorText:  DB "File picker error ",0
    DEFINE FILEPICK_GFX_BUFFER gfxPacket
    INCLUDE "../../sdk/asm/lib/filepick.inc"
filename = $
gfxPacket = filename+MAX_PATH
pixels    = 04000h
IMAGE_FLAGS     = IMAGE_FLAG_MAIN
IMAGE_BSS_SIZE  = MAX_PATH+FILEPICK_PACKET_BYTES
IMAGE_MEM_END   = gfxPacket+FILEPICK_PACKET_BYTES
    END
