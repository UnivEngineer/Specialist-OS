;----------------------------------------------------------------------------
; MXOS. Выбрать латинскую раскладку резидентной клавиатуры.
; вход: A = KEYMAP_JCUKEN или KEYMAP_QWERTY, HL = 64 байта соответствующих
; печатных рядов в MAIN (по 12 кодов и 4 нуля). При KEYMAP_QUERY HL произволен.
; выход: CF=0, A = выбранная раскладка. CF=1, A = DOS_ERR_ARGUMENT при неверном режиме.
; BC/DE/HL рабочие. Замена касается четырёх печатных рядов Монитора-2.
;----------------------------------------------------------------------------
biosKeymap:
    cp KEYMAP_QUERY
    jp z,.query
    cp KEYMAP_QWERTY+1
    jp nc,sysBadPacket
    ld (keyMapMode),a
    ld de,v_keybTbl+16
    ld bc,64
    call moveBytesForward
.query:
    ld a,(keyMapMode)
    or a
    ret
