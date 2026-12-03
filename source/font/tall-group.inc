;----------------------------------------------------------------------------
; MXOS
; Нарисовать пакет у края экрана тем же проходом, что и в середине строки.
; вход: A = 255 при Y=7 или 0 при Y=255, HL/BC как у fast6.tryGroup.
; выход: HL = продолжение строки, CF=1 при пустом пакете. Закрытая строка
; экрана восстановлена до прокрутки. Буфер помещается в выравнивании растра.
;----------------------------------------------------------------------------
tallEdgeGroup:
    ld (.restore+1),a
    ld (.text+1),hl
    ld h,b
    ld l,c
    ld (.length+1),hl
    ld l,a
    ld h,high MX_SCREEN_BASE
    ld de,.buffer
    ld b,48
.save:
    ld a,(hl)
    ld (de),a
    inc de
    inc h
    dec b
    jp nz,.save
    ld a,0C9h
    ld (fontLineEnd),a
.text:   ld hl,0
.length: ld bc,0
    call fast6.tryGroupBody
    push af
    push hl
    ld de,.buffer
    ld b,48
.restore: ld hl,MX_SCREEN_BASE
.row:
    ld a,(de)
    ld (hl),a
    inc de
    inc h
    dec b
    jp nz,.row
    ld a,0C3h
    ld (fontLineEnd),a
    pop hl
    pop af
    ret c
    push hl
    ld hl,(mon2_vars.cursorY)
    ld a,h
    cp 192
    call nc,biosEngineNewLine
    pop hl
    or a
    ret
.buffer: DS 48,0
