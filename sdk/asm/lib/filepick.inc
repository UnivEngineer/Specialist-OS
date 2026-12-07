;----------------------------------------------------------------------------
; MXOS. Открыть системный диалог с загрузочного тома, вызвать и выгрузить DLL.
; вход/выход: abi/filepick.inc. Буферы принадлежат вызывающему. BC/DE/HL
; рабочие, C также возвращает первый символ ручного пути. Включать в код
; клиента с его собственным экземпляром пакета. Вызов синхронный.
;----------------------------------------------------------------------------
    INCLUDE "../abi/filepick.inc"
filePick:
    ld (fpRegs),hl
    ex de,hl
    ld (fpRegs+2),hl
    ld h,b
    ld l,c
    ld (fpRegs+4),hl
    ld (fpRegs+7),a
    ld hl,fpModule
filePickCall:                  ; Готовый пакет fpRegs, HL = имя модуля на загрузочном томе.
    push hl
    ld e,0
    MXOS_CALL_REGS MXOS_DOS_FILE_GET_SET_DRIVE
    ld (fpDrive),a
    pop hl
    ld a,MODULE_TARGET_DOS
    MXOS_CALL_REGS MXOS_DOS_MODULE_LOAD
    jp c,.restore
    push hl
    ld a,(fpDrive)
    ld e,1
    MXOS_CALL_REGS MXOS_DOS_FILE_GET_SET_DRIVE
    pop hl
    push hl
    ld de,fpRegs
    jp c,.unload
.invoke:
    MXOS_CALL_REGS MXOS_DOS_MODULE_CALL
    jp c,.unload
    ld hl,(fpRegs+6)
    push hl
    pop af
    IFDEF FILEPICK_GFX_HANDLE
    jp c,.unload
    cp FILEPICK_GFX_KEY
    jp z,.key
    cp FILEPICK_GFX_PACKET
    jp nz,.done
    ld a,1                      ; Пакет находится в DOS до следующего RESUME.
    ld (fpRegs+MX_REGS.af+1),a
    ld hl,(FILEPICK_GFX_HANDLE)
    ld de,fpRegs
    call mx_routeCall
    jp .resume
.key:
    ld hl,FILEPICK_GFX_KEYS
    call io_bankGetCh
    or a
.resume:
    push af
    pop hl
    ld (fpRegs+MX_REGS.de),hl
    ld a,FILEPICK_GFX_RESUME
    ld (fpRegs+MX_REGS.af+1),a
    pop hl
    push hl
    ld de,fpRegs
    jp .invoke
.done:
    or a
    ENDIF
.unload:
    pop hl
    push af
    xor a
    MXOS_CALL_REGS MXOS_DOS_MODULE_UNLOAD
    jp nc,.result
    pop hl
    jp .restore
.result:
    pop af
.restore:
    push af
    ld a,(fpDrive)
    ld e,1
    MXOS_CALL_REGS MXOS_DOS_FILE_GET_SET_DRIVE
    pop af
    ld hl,(fpRegs+4)
    ld b,h
    ld c,l
    ld hl,(fpRegs+2)
    ex de,hl
    ld hl,(fpRegs)
    ret
fpRegs:   MX_REGS
fpDrive:  DB 0
    IFDEF FILEPICK_GFX_HANDLE
fpModule: DB BOOT_VOLUME_LETTER,":/DOS/PICKGFX.DLL",0
    ELSE
    IFDEF FILEPICK_RF_CLIENT
fpModule: DB BOOT_VOLUME_LETTER,":/DOS/RFPICK.DLL",0
    ELSE
fpModule: DB BOOT_VOLUME_LETTER,":/DOS/FILEPICK.DLL",0
    ENDIF
    ENDIF
