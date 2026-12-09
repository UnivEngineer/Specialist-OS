; KEYMAP.COM — выбор латинской раскладки резидентного BIOS.
    INCLUDE "../../sdk/asm/mxos.inc"
    ORG 0
IMAGE_FLAGS = IMAGE_FLAG_MAIN

;----------------------------------------------------------------------------
; MXOS. Показать раскладку или выбрать JCUKEN/QWERTY для текущего сеанса.
; вход: DE = хвост команды в MAIN, пробел отделяет слова, байт <20h завершает строку.
; выход: CF=0 после запроса или установки, CF=1 при ошибке. Режим шрифта
; восстановлен, остальные флаги и регистры рабочие. Утилита освобождается целиком.
;----------------------------------------------------------------------------
start:
    ld a,(bios_upper.koi7)
    push af
    xor a
    MXOS_CALL_REGS MXOS_BIOS_SET_FONT_ENCODING
    ex de,hl
    MXOS_CALL_REGS MXOS_BIOS_ARG_NEXT
    jp c,.query
    ld a,b
    cp 6
    jp nz,.usage
    push de
    MXOS_CALL_REGS MXOS_BIOS_ARG_NEXT
    pop hl
    jp nc,.usage
    push hl
    ld de,qwertyName
    ld c,6
    MXOS_CALL_REGS MXOS_BIOS_STRICMP
    pop hl
    ld a,KEYMAP_QWERTY
    jp z,.setQwerty
    ld de,jcukenName
    ld c,6
    MXOS_CALL_REGS MXOS_BIOS_STRICMP
    jp nz,.usage
    ld a,KEYMAP_JCUKEN
    ld hl,jcukenRows
    jp .apply
.setQwerty:
    ld hl,qwertyRows
    jp .apply
.query:
    ld a,KEYMAP_QUERY
.apply:
    MXOS_CALL_REGS MXOS_BIOS_KEYMAP
    jp c,.failed
    push af
    ld hl,installed
    call mon2_printStringOld
    pop af
    or a
    ld hl,jcukenName
    jp z,.print
    ld hl,qwertyName
.print:
    call mon2_printStringOld
    or a
    jp .done
.usage:
    ld hl,usage
    call mon2_printStringOld
    ld a,DOS_ERR_ARGUMENT
.failed:
    scf
.done:
    push af
    pop bc
    pop af
    MXOS_CALL_REGS MXOS_BIOS_SET_FONT_ENCODING
    push bc
    pop af
    ret

installed:  DB "KEY MAP INSTALLED: ",0
jcukenName: DB "JCUKEN",10,0
qwertyName: DB "QWERTY",10,0
usage:      DB "Usage: KEYMAP [JCUKEN|QWERTY]",10,0
jcukenRows:
    INCLUDE "../bios/key-jcuken.inc"
qwertyRows:
    DB "zxcvbnm,./=",07Fh,0,0,0,0
    DB "asdfghjkl;",027h,05Ch,0,0,0,0
    DB "qwertyuiop[]",0,0,0,0
    DB 060h,"1234567890-",0,0,0,0
    ASSERT qwertyRows-jcukenRows == 64
    ASSERT $-qwertyRows == 64
    END
