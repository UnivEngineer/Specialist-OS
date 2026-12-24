;----------------------------------------------------------------------------
; вход: MAIN, DI, стек игры. Параметров нет.
; выход: CY при нехватке памяти MXOS2, иначе платформа настроена.
;        Меняются AF, BC, DE, HL. На STD к ВИ53 не обращаемся.
;----------------------------------------------------------------------------
platformInit:
    call gameDetectPlatform
    cp IMAGE_MODE_MXOS
    jp nz,selectPlatform
    call selectPlatform
    call mx_getMemTop
    ld (availableTop),hl
    ld de,IMAGE_MEM_END-1
    jp mon2_cmp_hl_de

;----------------------------------------------------------------------------
; вход: A — IMAGE_MODE_MXOS, IMAGE_MODE_RF или IMAGE_MODE_STD, ВВ55 в режиме 82h.
; выход: выбраны порты и процедуры для текущей системы. CY=0.
;        Однократный вызов до splash. Меняются AF, BC, DE, HL.
;----------------------------------------------------------------------------
selectPlatform:
    ld (machineMode),a
    cp IMAGE_MODE_MXOS
    ret z
    ld hl,bios_reboot
    cp IMAGE_MODE_RF
    jp z,.legacy
    ; Адреса относятся к файлу в ОЗУ до переноса кода монитора.
    ld de,patchTable
.next:
    ld a,(de)
    ld l,a
    inc de
    ld a,(de)
    inc de
    cp 0FFh
    jp z,.std
    ld h,a
    ld a,(de)
    ld (hl),a
    inc de
    jp .next
.std:
    ld hl,mon2_reboot
.legacy:
    ld (exitTarget+1),hl
    ld a,0C3h
    ld (exitTarget),a
    ld a,7
    ld (controls.escape+1),a
    ld hl,legacyImage
    ld de,mxOverlay
    ld bc,legacySize
    jp copyBytes
