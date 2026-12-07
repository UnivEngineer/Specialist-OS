; MXOS. Получить EDITCORE с тома, указанного в полном пути HL.
; Вход: HL = ASCIIZ вида C:\DOS\EDITCORE.DLL. Выход: HL = дескриптор,
; CF/A = ошибка загрузки. Ключ резидента различает системные тома.
loadEditorCore:
    push hl
    ld e,(hl)
    ld d,'E'
    ld a,RESIDENT_FIND
    MXOS_CALL_REGS MXOS_DOS_RESIDENT
    ld a,h
    or l
    pop de
    ret nz
    ex de,hl
    ld a,MODULE_TARGET_BANK
    MXOS_CALL_REGS MXOS_DOS_MODULE_LOAD
    ret
