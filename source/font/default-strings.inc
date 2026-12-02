; Скаляры загрузочного FNT1 обходят строку один раз, без пакетного ядра.
    MACRO DEFAULT_STRING name,draw,limited
name:
    push af
    push bc
    push de
.next:
    IF limited
    ld a,b
    or c
    ELSE
    ld a,(hl)
    or a
    ENDIF
    jp z,defaultStringEnd
    push bc
    push hl
    ld c,(hl)
    call draw
    pop hl
    pop bc
    inc hl
    IF limited
    dec bc
    ENDIF
    jp .next
    ENDM
    DEFAULT_STRING printStringZ,printCharBody,0
    DEFAULT_STRING printStringRawZ,printCharRawHelper,0
    DEFAULT_STRING printStringLim,printCharBody,1
    DEFAULT_STRING printStringRawLim,printCharRawHelper,1
defaultStringEnd:
    pop de
    pop bc
    pop af
    ret
