;----------------------------------------------------------------------------
; MXOS
; Установить фиксированные векторы F800h в MAIN и сохранить эталоны в банке DOS.
; вход: MAIN и банк DOS доступны, общий шаблон MEM уже установлен.
; выход: векторы установлены, эталон лежит перед кодом DOS. AF, BC, DE и HL
; изменены, SP восстановлен, выбран MAIN. Общее окно затем ставит BOOTBANK.
;----------------------------------------------------------------------------

installBiosVectors:
    ld de,bootBiosVectors
    ld hl,BOOT_BIOS_VECTORS_DOS
    ld bc,bootBiosVectorsEnd-bootBiosVectors
    xor a
    call install
    ; В MAIN устанавливается только публичная таблица RAMFOS F800h–F85Fh.
    ld hl,bootBiosVectors
    ld de,0F800h
    ld b,060h
.copy:
    ld a,(hl)
    ld (de),a
    inc hl
    inc de
    dec b
    jp nz,.copy
    ret

bootBiosVectors:
    INCBIN "../../bin/BIOS.vectors.bin"
bootBiosVectorsEnd:
