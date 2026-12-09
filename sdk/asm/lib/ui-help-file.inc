    IFNDEF UI_HELP_FILE
    DEFINE UI_HELP_FILE

; HL = абсолютный путь ASCIIZ. CF/A — результат открытия flHandle.
; BC/DE/HL рабочие.
uiHelpOpenFile:
    push hl
    call flClear
    pop hl
    ld (flHandle+FH_BUFFER),hl
    ld a,FILE_MODE_READ
    ld (flHandle+FH_MODE),a
    ld a,FILE_OP_OPEN_PATH
    jp flCall
    ENDIF
