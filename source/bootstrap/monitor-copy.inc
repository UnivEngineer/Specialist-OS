;----------------------------------------------------------------------------
; MXOS
; Скопировать файл монитора из системного ПЗУ в MAIN с C000h.
; вход: DI, карта MX ROM, банк 0. HL — адрес в линейном ПЗУ MX или окне
;   банка MMX, A — номер банка (0 на MX). Для A=80h HL — логическое смещение
;   MX2 с учётом обеих страниц. BC — проверенная ненулевая длина, конец
;   назначения не выше E000h. На MX2 последние четыре байта недоступны.
; выход: MAIN, JP E000h. AF/BC/DE/HL/SP рабочие. Экран и область игры целы.
;----------------------------------------------------------------------------
    INCLUDE "monitor-abi.inc"
    INCLUDE "../../sdk/asm/hardware/spec_mx.inc"
    ASSERT $ <= BOOT_MON_SIGNATURE
    DS BOOT_MON_SIGNATURE-$,0FFh
    DW BOOT_MON_MAGIC_LO,BOOT_MON_MAGIC_HI
    ASSERT $ == BOOT_MON_ENTRY
    ld sp,BOOT_MON_STACK
    push af
    push hl
    push bc
    ld hl,bootMonBody
    ld de,BOOT_MON_COPY
    ld bc,bootMonEnd-bootMonBody
    call bootMonStageCopy
    pop bc
    pop hl
    pop af
    ld de,0C000h
    or a
    jp nz,BOOT_MON_COPY
    ; На исходном MX и в нулевом банке MMX код остаётся виден в ПЗУ.
    call bootMonStageCopy
    jp bootMonDone
bootMonStageCopy:
    ld a,(hl)
    ld (de),a
    inc hl
    inc de
    dec bc
    ld a,b
    or c
    jp nz,bootMonStageCopy
    ret
bootMonBody:
    DISP BOOT_MON_COPY
    cp BOOT_MON_MX2
    jp z,bootMonMx2
    ld (IO_PAGE_ROM),a          ; MX либо выбранный банк MMX
    call bootMonCopy
bootMonDone:
    ld (IO_PAGE_RAM),a
    jp BOOT_MON_RESUME
bootMonMx2:
    ld a,h
    or a
    jp m,bootMonStd
    ld a,(hl)
    ld (de),a
    inc hl
    inc de
    dec bc
    ld a,b
    or c
    jp nz,bootMonMx2
    jp bootMonDone
bootMonStd:
    ld a,h
    sub 080h
    ld h,a
    push de
    ld de,4                     ; вход сброса в начале физической STD-половины
    add hl,de
    pop de
    xor a
    ld (IO_MX2_STD),a           ; REN=0 открывает нижнее ПЗУ в STD
    ld (IO_PAGE_STD),a
    call bootMonCopy
    ld (IO_PAGE_RAM-0800h),a    ; регистр маппера виден в F000h–F7FFh
    jp BOOT_MON_RESUME
bootMonCopy:
    ld a,(hl)
    ld (de),a
    inc hl
    inc de
    dec bc
    ld a,b
    or c
    jp nz,bootMonCopy
    ret
    ENT
bootMonEnd:
    ASSERT BOOT_MON_COPY+bootMonEnd-bootMonBody <= BOOT_MON_GAME_MAP
    ASSERT $ <= 0100h
