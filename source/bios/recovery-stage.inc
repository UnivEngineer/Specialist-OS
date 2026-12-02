; Исполняется в BIOS_TEMP_BUFFER основной памяти до возобновления оболочки.
; Эталон хранится сразу после входов DOS.SYS. Для загрузки достаточно
; пяти регистров процессора и короткого читателя в общем окне.
biosRecoveryStage:
    ld hl,BANK_COPY_GUARD_ADDR
    ld b,4
biosRecoveryCheck:
    call BANK_WINDOW
    ld a,(hl)
    cp c
    jp nz,biosRecoveryBad
    inc hl
    dec b
    jp nz,biosRecoveryCheck
    xor a
    jp biosRecoveryFlag
biosRecoveryBad:
    ld a,1
biosRecoveryFlag:
    push af
    ; Общий MEM берём из DOS; контексты и фиксированные векторы BIOS восстановим отдельно.
    ld hl,MEM_IMAGE_LOCAL_START
    ; MAIN: не затирать установленный AT512KS локальными службами DOS/EXEC.
    ld de,BANK_MAIN_LOCAL_BYTES
    call biosRecoverRange
    ld hl,mx_callPacket
    ; Общий CLIENT включает таблицу вызовов и текстовый шлюз. F800h–F85Fh не копируются.
    ld de,BANK_MAIN_CLIENT_BYTES
    call biosRecoverRange
    ld hl,BANK_LANDING
    ld de,BANK_TRANSPORT_BYTES
    call biosRecoverRange
    ; Полная подмена ядра могла изменить фиксированные векторы RAMFOS.
    ld hl,DOS_RAMFOS_HIGH
    ld de,0F800h
    ld b,060h
.highVector:
    call BANK_WINDOW
    ld a,c
    ld (de),a
    inc hl
    inc de
    dec b
    jp nz,.highVector
    DEFINE MAIN_PATCH_READ BANK_WINDOW
    INCLUDE "../common/main-copy-profile.inc"
    UNDEFINE MAIN_PATCH_READ
    call sysInstall
    ld a,2
    call glyphCacheService
    xor a
    ld (bankDepth),a
    ld (bankPage),a
    ld hl,BIOS_BANK_STACK_BOTTOM+64
    ld (bankStackFloor),hl
    ld hl,0
    ld (bankOwner),hl
    ld hl,BIOS_BANK_STACK_TOP
    ld (bankServiceSP),hl
biosBankReturnFinish:
    ld a,BIOS_PROFILE_DEFAULT
    call biosApplyProfile
    call biosClearReturnScreen
    pop af
    or a
    call nz,biosMemWarning
    ld hl,biosResetDosContext
    call bankCopyFar
    jp c,biosLoadHalt
    call bios_reset_sound
    jp biosBootShellReady
; HL=общий адрес main/DOS, DE=длина>0. Никаких стековых команд в банке DOS.
biosRecoverRange:
    call BANK_WINDOW
    ld (hl),c
    inc hl
    dec de
    ld a,d
    or e
    jp nz,biosRecoverRange
    ret
biosRecoveryStageEnd:
    ASSERT biosRecoveryStageEnd <= BIOS_TEMP_BUFFER_END
    ASSERT biosRecoveryStageEnd-biosRecoveryStage <= 255
