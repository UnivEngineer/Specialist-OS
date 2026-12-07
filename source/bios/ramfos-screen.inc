;----------------------------------------------------------------------------
; MXOS
; Установить строку состояния по C82Dh.
; вход: MAIN, HL = адрес идентификатора и следующей за ним строки ASCIIZ.
; выход: при совпадении идентификатора состояние сохранено, Z=1.
; После вывода ID записан, курсор обновлён, HL как после printStringZ.
;----------------------------------------------------------------------------
ramfosBottomLine:
    ld a,(ramfosLineId)
    cp (hl)
    ret z
    ld a,(hl)
    inc hl
    push af
    call printStringZ
    pop af
    ld (ramfosLineId),a
    ret

;----------------------------------------------------------------------------
; MXOS
; Зарегистрировать заголовок и векторы полностью установленного движка.
; вход: HL = база его таблицы JMP в MAIN. Растр уже доступен.
; выход: AF/BC/DE/HL рабочие. Исторические точки ведут сразу к реализации.
;----------------------------------------------------------------------------
fontBind:
    ld a,0FFh                  ; Новый установщик публикует ключ после успешного attach.
    ld (bios_upper.fontTableKey),a
    xor a
    ld (bios_upper.fontTableKey+4),a
    ld (fontImageOrigin),hl
    ld de,FONT_BIOS_VECTORS
    ld bc,51
    call moveBytesForward
    ld hl,(FONT_BIOS_VECTORS+4)
    ld (mon2_printCharOld+1),hl
    ld hl,(FONT_BIOS_VECTORS+10)
    ld (mon2_printStringOld+1),hl
    ld hl,(FONT_BIOS_VECTORS+13)
    ld (biosRawZTarget),hl
    ld hl,fontNoGlyph
    ld (ramfosGetGlyph+1),hl
    ret
