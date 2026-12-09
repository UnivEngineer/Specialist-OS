    INCLUDE "ui-help-file.inc"

; HL = путь ASCIIZ, DE = свободный буфер, BC = его ёмкость в байтах (>= 2).
; CF=0, HL = начало блока DW размер, затем исходный текст справки.
; CF=1, A = код DOS; содержимое буфера рабочее. BC/DE рабочие.
; Дескриптор закрыт при любом возврате после успешного OPEN.
uiHelpLoad:
    dec bc
    dec bc
    push de
    push bc
    call uiHelpOpenFile
    pop bc
    pop de
    ret c
    push de
    ld d,b
    ld e,c
    ld hl,(flHandle+FILE_DESCRIPTOR.size+2)
    ld a,h
    or l
    jp nz,uiHelpLoadTooLarge
    ld hl,(flHandle+FILE_DESCRIPTOR.size)
    call mon2_cmp_hl_de
    jp c,uiHelpLoadRead
    jp nz,uiHelpLoadTooLarge
uiHelpLoadRead:
    ld (flHandle+FH_COUNT),hl
    pop bc
    push bc
    ld a,l
    ld (bc),a
    inc bc
    ld a,h
    ld (bc),a
    inc bc
    ld h,b
    ld l,c
    ld (flHandle+FH_BUFFER),hl
    ld a,FILE_OP_READ
    call flCall
    call flClose
    pop hl
    ret
uiHelpLoadTooLarge:
    pop bc
    ld a,DOS_ERR_ARGUMENT
    scf
    jp flClose
