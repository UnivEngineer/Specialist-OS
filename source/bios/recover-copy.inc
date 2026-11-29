; Восстановление общего кода MEM после классической программы.
; Вход: main/MX, DI, исправная DOS в банке 0, установленный стек BIOS.
; Выход: переход к biosBankReturnFinish с признаком повреждения в PSW на стеке.
; До восстановления не вызываем ни транспорт, ни FAR-копировщик.
biosRecoverCopyTail:
    ld hl,biosRecoveryWindow
    ld de,biosRecoveryWindowEnd
    ld bc,BANK_WINDOW
    call moveBiosLow
    ; Эталон сигнатуры находится в DOS; инструкции копировщика идут после неё.
    ld hl,DOS_BIOS_RECOVERY_IMAGE
    ld de,BIOS_TEMP_BUFFER
    ld b,biosRecoveryStageEnd-biosRecoveryStage
.copy:
    call BANK_WINDOW
    ld a,c
    ld (de),a
    inc de
    inc hl
    dec b
    jp nz,.copy
    jp BIOS_TEMP_BUFFER
biosRecoveryWindow:
    xor a
    ld (IO_PAGE_RAMD),a
    ld c,(hl)
    ld (IO_PAGE_RAM),a
    ret
biosRecoveryWindowEnd:
    ASSERT BANK_TRANSPORT_BYTES-0300h <= 0C0h
    ASSERT biosRecoveryWindowEnd-biosRecoveryWindow <= 32
