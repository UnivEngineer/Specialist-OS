; MXOS. Вертикальный индикатор в правом байте двойной рамки для вывода плиткой.
; HL = буфер C байтов, A = смещение движка или FFh для пустой рамки.
; Длина движка UI_COMPACT_THUMB. AF/BC/DE/HL рабочие.
uiCompactFrameColumn:
    ld b,a
    push hl
    ld a,UI_COMPACT_FRAME_MASK
    call uiCompactFill
    pop hl
    ld a,b
    cp 0FFh
    ret z
    ld e,a
    ld d,0
    add hl,de
    ld a,UI_COMPACT_THUMB_MASK
    ld c,UI_COMPACT_THUMB
uiCompactFill:
    ld (hl),a
    inc hl
    dec c
    jp nz,uiCompactFill
    ret
