;----------------------------------------------------------------------------
; MXOS. Открыть системный диалог с загрузочного тома, вызвать и выгрузить DLL.
; вход/выход: abi/filepick.inc. Буферы принадлежат вызывающему. BC/DE/HL
; рабочие, C также возвращает первый символ ручного пути. Включать в код
; клиента с его собственным экземпляром пакета. Вызов синхронный.
;----------------------------------------------------------------------------
    INCLUDE "../abi/filepick.inc"
    IFDEF FILEPICK_GFX_BUFFER
    INCLUDE "../abi/ui-gfx.inc"
    DEFINE FILEPICK_GFX_HANDLE fpGraphics
    ENDIF
filePick:
    ld (fpRegs),hl
    ex de,hl
    ld (fpRegs+2),hl
    ld h,b
    ld l,c
    ld (fpRegs+4),hl
    ld (fpRegs+7),a
    IFDEF FILEPICK_GFX_BUFFER
    jp fpStartGraphics
    ENDIF
fpPreferFull:
    IFDEF FILEPICK_GFX_HANDLE
    xor a
    ld (fpResidentPage),a
    call fpFindNc
    jp c,fpLoadFull
    ld (fpResidentPage),a
    xor a
    ld (fpResidentParked),a
    ld a,(fpRegs+7)
    and 07Fh
    cp 8
    jp nc,.invalid
    ld a,(fpRegs+7)
    push af
    and 087h
    jp p,.op
    xor FILEPICK_GRAY|8
.op:
    or NC_PICK_FORM
    ld (fpRegs+7),a
    push hl
    ld de,fpRegs
    call fpCallResident
    jp c,.restoreRequest
    ld a,(fpRegs+6)
    rra
    jp nc,.called
    ld a,(fpRegs+7)
    cp MEM_ERROR_ACTIVE
    jp nz,.called
.restoreRequest:
    pop hl
    pop af
    ld (fpRegs+7),a
    xor a
    ld (fpResidentPage),a
    jp fpLoadFull
.called:
    pop hl
    pop af
    push hl
    jp filePickCall.response
.invalid:
    ld a,DOS_ERR_ARGUMENT
    scf
    ret
fpLoadFull:
    call fpFreeBank
    jp c,fpCompact
    ld hl,fpFullModule
    ld a,MODULE_TARGET_BANK
    call filePickCall
    ret nc
    push af
    ld a,(fpLoaded)
    or a
    jp z,fpLoadFallback
    pop af
    ret
fpLoadFallback:
    pop af
    cp MEM_ERROR_NOMEM
    jp z,fpCompact
    cp MEM_ERROR_BANK
    jp z,fpCompact
    cp MEM_ERROR_UNSUPPORTED
    jp z,fpCompact
    cp RESIDENT_APP_CANT_UNLOAD
    jp z,fpCompact
    cp DOS_ERR_NOT_FOUND
    jp z,fpCompact
    scf
    ret
    ENDIF
fpCompact:
    ld hl,fpModule
    ld a,MODULE_TARGET_DOS
filePickCall:                  ; fpRegs, HL=имя модуля, A=тип размещения.
    push af
    IFDEF FILEPICK_GFX_HANDLE
    xor a
    ld (fpLoaded),a
    ENDIF
    push hl
    ld e,0
    MXOS_CALL_REGS MXOS_DOS_FILE_GET_SET_DRIVE
    ld (fpDrive),a
    pop hl
    pop af
    MXOS_CALL_REGS MXOS_DOS_MODULE_LOAD
    jp c,.restore
    IFDEF FILEPICK_GFX_HANDLE
    inc a
    ld (fpLoaded),a
    ENDIF
    push hl
    ld a,(fpDrive)
    ld e,1
    MXOS_CALL_REGS MXOS_DOS_FILE_GET_SET_DRIVE
    pop hl
    push hl
    ld de,fpRegs
    jp c,.unload
.invoke:
    IFDEF FILEPICK_GFX_HANDLE
    ld a,(fpResidentPage)
    or a
    jp nz,.invokeResident
    ENDIF
    MXOS_CALL_REGS MXOS_DOS_MODULE_CALL
    jp c,.unload
.response:
    ld hl,(fpRegs+6)
    push hl
    pop af
    IFDEF FILEPICK_GFX_HANDLE
    jp c,.unload
    cp FILEPICK_GFX_KEY
    jp z,.key
    cp FILEPICK_GFX_PACKET
    jp nz,.done
    ld a,(fpRegs+MX_REGS.de+1)   ; D=банк пакета до следующего RESUME.
    ld (fpRegs+MX_REGS.af+1),a
    ld hl,(FILEPICK_GFX_HANDLE)
    ld de,fpRegs
    call mx_routeCall
    jp .resume
.key:
    IFDEF FILEPICK_GFX_KEYS
    ld hl,FILEPICK_GFX_KEYS
    call io_bankGetCh
    ELSE
    MXOS_CALL_REGS MXOS_BIOS_GETCH
    ENDIF
    or a
.resume:
    push af
    pop hl
    ld (fpRegs+MX_REGS.de),hl
    ld a,(fpResidentPage)
    or a
    ld a,FILEPICK_GFX_RESUME
    jp z,.saveResume
    ld a,NC_PICK_FORM_RESUME
.saveResume:
    ld (fpRegs+MX_REGS.af+1),a
    pop hl
    push hl
    ld de,fpRegs
    jp .invoke
.invokeResident:
    call fpCallResident
    jp nc,.response
    jp .unload
.done:
    or a
    ENDIF
.unload:
    pop hl
    IFDEF FILEPICK_GFX_HANDLE
    push af
    ld a,(fpResidentPage)
    or a
    jp z,.release
    xor a
    ld (fpResidentPage),a
    pop af
    jp .registers
.release:
    pop af
    ENDIF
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
.registers:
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
    INCLUDE "banked/transport-imports.inc"

; Вызвать рабочую форму уже установленного NC. Если его основной вход
; занят редактором, пользоваться вектором приостановленного NC.
; Вход: HL=дескриптор, DE=fpRegs, fpResidentPage=страница NC.
; Выход: CF/A — сбой транспорта, результат формы — в fpRegs.
fpCallResident:
    ld a,(fpResidentParked)
    or a
    jp nz,.parked
    MXOS_CALL_REGS MXOS_DOS_MODULE_CALL
    ret nc
    cp MEM_ERROR_ACTIVE
    scf
    ret nz
    ld a,1
    ld (fpResidentParked),a
    ld de,fpRegs
.parked:
    ld a,(fpResidentPage)
    ld bc,NC_PICK_SERVICE
    ld hl,bankModuleCallback
    call bankCallPacket
    ld (fpRegs+MX_REGS.hl),hl
    ex de,hl
    ld (fpRegs+MX_REGS.de),hl
    ld h,b
    ld l,c
    ld (fpRegs+MX_REGS.bc),hl
    push af
    pop hl
    ld (fpRegs+MX_REGS.af),hl
    ld a,(bankFrameStatus)
    or a
    ret z
    ld a,MEM_ERROR_STACK
    scf
    ret

; Входов нет. Выход: CF=0, A=страница EXEC, HL=дескриптор; CF=1 при отсутствии.
fpFindNc:
    ld de,NC_BANK_KEY
    ld a,RESIDENT_FIND
    MXOS_CALL_REGS MXOS_DOS_RESIDENT
    ret c
    ld a,c
    or a
    ret nz
    scf
    ret

fpResidentPage:   DB 0
fpResidentParked: DB 0
fpLoaded: DB 0
fpFullModule: DB BOOT_VOLUME_LETTER,":/DOS/PICKGFX.DLL",0
; Полная форма временная. Пробуем загрузку только при целом свободном
; банке, чтобы вызов FilePick не вытеснял резидентную оболочку.
fpFreeBank:
    call mx_memInfo
.query:
    ld a,b
    cp 2
    ret c
    push bc
    ld a,MEM_OP_QUERY
    MXOS_CALL_REGS MXOS_DOS_MEMORY
    ld a,c
    pop bc
    jp c,.next
    or a
    jp z,.unavailable
    ld a,d
    cp high MEM_DATA_LIMIT
    jp nz,.next
    ld a,e
    or a
    ret z
.next:
    dec b
    jp .query
.unavailable:
    scf
    ret
    ENDIF
    IFDEF FILEPICK_RF_CLIENT
fpModule: DB BOOT_VOLUME_LETTER,":/DOS/RFPICK.DLL",0
    ELSE
fpModule: DB BOOT_VOLUME_LETTER,":/DOS/FILEPICK.DLL",0
    ENDIF
    IFDEF FILEPICK_GFX_BUFFER
; Клиент MAIN без графической области предоставляет собственный буфер.
; DOS разрешает загрузку UI_GFX только при совместимой раскладке MAIN.
fpStartGraphics:
    call fpFindNc
    call c,fpFreeBank
    jp c,fpCompact
    ld hl,fpGraphicsName
    ld a,MODULE_TARGET_MAIN
    MXOS_CALL_REGS MXOS_DOS_MODULE_LOAD
    jp c,fpCompact
    ld (fpGraphics),hl
    xor a
    ld (fpGraphicsReady),a
    ld de,fpGraphicsScope
    MXOS_CALL_REGS MXOS_DOS_MODULE_SCOPE
    ld hl,(fpGraphics)
    xor a
    MXOS_CALL_REGS MXOS_DOS_MODULE_UNLOAD
    ld a,(fpGraphicsReady)
    or a
    jp z,fpCompact
    ld hl,(fpGraphicsResult)
    push hl
    pop af
    jp filePickCall.registers
fpGraphicsScope:
    ld hl,(fpGraphics)
    ld de,fpBind
    call mx_routeCall
    ret c
    ld a,1
    ld (fpGraphicsReady),a
    call fpPreferFull
    push af
    pop hl
    ld (fpGraphicsResult),hl
    ret
fpBind:
    DW FILEPICK_GFX_BUFFER,0,FILEPICK_PACKET_BYTES,GFX_BIND*256
fpGraphics:       DW 0
fpGraphicsResult: DW 0
fpGraphicsReady:  DB 0
fpGraphicsName:   DB BOOT_VOLUME_LETTER,":/DOS/UI_GFX.DLL",0
    ENDIF
