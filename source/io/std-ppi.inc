; Один сканер в защищённом BIOS. biosBindPpi выбирает младшие байты портов.
;----------------------------------------------------------------------------
; MXOS. Программный звук через PC5, исторические входы RAMFOS и Монитора-2.
; вход: параметры RAMFOS по C64Eh либо Монитора-2 в mon2_vars.beepFreq.
; выход: все регистры и флаги сохранены, PC5 сброшен, ВИ53 сохранён.
;----------------------------------------------------------------------------
ramfosOldBeep:
    push hl
    ld hl,(ramfos_oldBeep)
    jp ppiBeep
mon2OldBeep:
    push hl
    ld hl,(mon2_vars.beepFreq)
ppiBeep:
    push af
    push bc
.pulse:
    ld a,0Bh
ppiSoundOn:
    ld (IO_KEYB_MODE),a
    call delay_l
    ld a,0Ah
ppiSoundOff:
    ld (IO_KEYB_MODE),a
    call delay_l
    dec h
    jp nz,ppiBeep.pulse
    pop bc
    pop af
    pop hl
    ret

;----------------------------------------------------------------------------
; MXOS. Прочитать контакт ПС и вернуть ВВ55 в режим опроса матрицы.
; вход: нет параметров. biosBindPpi выбрал порты текущей карты.
; выход: D = инверсная выборка строк, A = 82h. BC/E/HL и флаги сохранены.
;----------------------------------------------------------------------------
ioKeyReadCtrl:
    ld a,083h
ctrlModePort:
    ld (IO_KEYB_MODE),a
    ld a,0F7h
ctrlColumnPort:
    ld (IO_KEYB_A),a
    call biosKeyRows
    cpl
    ld d,a
    jp setKeybMode82

    INCLUDE "key-scan.inc"
