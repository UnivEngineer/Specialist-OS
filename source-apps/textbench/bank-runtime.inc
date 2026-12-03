    IFDEF FONT_CORPUS_TEST
; Нативный запуск BANK COM для прежней матрицы FontLab.
bank_open:
bank_close:
    xor a
    ret
bankInvoke:
    ld hl,bankRegs
    ld de,bankArgument
    ld b,4
bankCommandDigit:
    ld a,h
    rrca
    rrca
    rrca
    rrca
    and 00Fh
    cp 10
    jp c,bankCommandNumber
    add a,7
bankCommandNumber:
    add a,'0'
    ld (de),a
    inc de
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    dec b
    jp nz,bankCommandDigit
    ld hl,bankPath
    MXOS_CALL_REGS MXOS_DOS_FILE_EXEC_NATIVE
    ret c
    ld a,(bankRegs+6)
    rra
    ret
    INCLUDE "../fontbench/module-runtime.inc"
bankGetTime:
    ld hl,(bankRegs)
    ld (v_elapsed),hl
    ld hl,(bankRegs+2)
    ld (v_elapsed+2),hl
    ret
bench_copy:
    ld a,(hl)
    ld (de),a
    inc hl
    inc de
    dec bc
    ld a,b
    or c
    jp nz,bench_copy
    ret
bankRegs:       DW 0,0,0,0
    DW 0,bankImage
bankPageCode: DB 0,0
bankPath: DB 'C:',05Ch,'BENCH',05Ch,'FONTBEN',05Ch,'FONTBANK.COM '
bankArgument: DB '0000',0
    DS MAX_PATH-($-bankPath),0
    ELSE
;----------------------------------------------------------------------------
; MXOS. Загрузить TextBank.dll с диска запуска TextBen в банк EXEC.
; вход: bankPath содержит полный путь, таймер захвачен владельцем TextBen.
; выход: CF=0 и handle записан в bankHandle, CF=1 и A=ошибка DOS.
; Остальные регистры рабочие.
;----------------------------------------------------------------------------
bank_open:
    ld hl,bankPath
    ld a,MODULE_TARGET_BANK
    MXOS_CALL_REGS MXOS_DOS_MODULE_LOAD
    ret c
    ld (bankHandle),hl
    ret
;----------------------------------------------------------------------------
; MXOS. Выгрузить TextBank.dll после прогона или отказа.
; вход: bankHandle содержит handle модуля или 0.
; выход: при успехе bankHandle=0, CF=0. При отказе CF=1, A=ошибка DOS.
; Остальные регистры рабочие.
;----------------------------------------------------------------------------
bank_close:
    ld hl,(bankHandle)
    ld a,h
    or l
    ret z
    xor a
    MXOS_CALL_REGS MXOS_DOS_MODULE_UNLOAD
    ret c
    ld hl,0
    ld (bankHandle),hl
    ret
;----------------------------------------------------------------------------
; MXOS. Измерить один проход TextBank.
; вход: A = режим вывода (0 посимвольно, 1 строкой), TextBank загружен.
; выход: CF=0, v_elapsed содержит число тиков. CF=1, A=ошибка.
; Остальные регистры рабочие.
;----------------------------------------------------------------------------
bank_run:
    ld (bankRegs+4),a
    ld hl,32
    ld (bankRegs+2),hl
    ld hl,(bankHandle)
    ld de,bankRegs
    MXOS_CALL_REGS MXOS_DOS_MODULE_CALL
    ret c
    ld hl,(bankRegs+6)
    ld a,l
    rra
    ld a,h
    ret c
    ld hl,(bankRegs)
    ld (v_elapsed),hl
    ld hl,(bankRegs+2)
    ld (v_elapsed+2),hl
    ret
bankHandle: DW 0
bankRegs:   DS MX_REGS,0
bankPath:   DB 'C:',05Ch,'BENCH',05Ch,'FONTBEN',05Ch,'TEXTBANK.DLL',0
    DS MAX_PATH-($-bankPath),0
    ENDIF
bankErrorText: DB 'Cannot load/call benchmark module',13,10,0
