; FONT profile survives destructive MAIN applications and hardware Reset.
; REGISTER receives a NEAR command; PREPARE returns it to a caller buffer.
; Only BIOS restores it, before entering a shell. No saved renderer bitmap.
FONT_CONFIG_REGISTER = 0
FONT_CONFIG_PREPARE  = 1
FONT_CONFIG_FINISH   = 2
fontConfigService:
    ld hl,(kdRegs)
    ld a,(kdRegs+7)
    cp FONT_CONFIG_PREFER_FAST
    jp z,.fast
    cp FONT_CONFIG_MATCH
    jp z,fontConfigMatch
    cp FONT_CONFIG_SKIP_BOOT_DEFAULT
    jp z,fontConfigSkipBootDefault
    cp FONT_CONFIG_RAMFOS
    jp c,.ordinary
    cp FONT_CONFIG_KEEP_RF+1
    jp nc,kdBad
    call fontSelectProfile
    jp kdError
.fast:
    ld a,IMAGE_OPTION_FONT_FAST
    call keFontPreference
    jp kdError
.ordinary:
    or a
    jp z,.register
    dec a
    jp nz,.finish
    ld a,FONT_CONFIG_CTRL_MXOS
    call fontSelectProfile
    call nc,fontConfigPrepare
    jp c,kdError
    or a
    jp z,kdError
    ld hl,(kdRegs)
    ex de,hl
    ld hl,fontConfigCommand
    ld a,(fontConfigSize)
    ld c,a
    ld b,0
    call kdStore
    jp c,kdBad
    ld a,1
    jp kdError
.register:
    call kdFetchPath
    jp c,kdBad
    ld a,e
    sub low KD_PATH
    ld c,a
    call fontConfigRegister
    call kdCapture
    jp kdFinish
.finish:
    call fontConfigFinish
    jp kdError

;----------------------------------------------------------------------------
; MXOS. Проверить, должен ли загрузочный AUTOEXEC пропустить ProfileMXOS.
; вход: операция FONT_CONFIG_SKIP_BOOT_DEFAULT, аргументов нет.
; выход: CF=0, A=1 при действующем AUTOEXEC и сохранённой команде шрифта,
; иначе A=0. BC/DE/HL из пакета сохраняются. Состояние DOS не меняется.
;----------------------------------------------------------------------------
fontConfigSkipBootDefault:
    ld a,(v_bootAutoexec)
    ld hl,fontConfigValid
    and (hl)
    jp kdError

; MXOS. HL = команда в странице клиента. Возвращает A=1 при совпадении
; команды и контекста относительных путей, A=0 при необходимости установки.
; CF=1 при недоступной строке. Файловых обращений нет.
fontConfigMatch:
    ld hl,(fontConfigValid)
    ld a,l
    dec a
    or h
    jp nz,.miss
    ld a,(fontConfigRestoring)
    or a
    jp nz,.miss
    ld hl,kdRegs+5
    or (hl)
    jp nz,.command
    ld a,(v_drive)
    ld hl,fontConfigDrive
    cp (hl)
    jp nz,.miss
    ld hl,fontConfigDirectory
    ld de,v_directory
    ld c,18
    call strcmp
    jp nz,.miss
.command:
    ld hl,(kdRegs)
    call kdFetchPath
    jp c,kdBad
    ld a,(fontConfigSize)
    ld c,a
    ld hl,KD_PATH
    ld de,fontConfigCommand
    call stricmp
    jp nz,.miss
    ; Прямой attach через BIOS также сбрасывает действующую регистрацию.
    ld hl,bios_upper.fontTableKey+4
    ld b,0
    ld a,MEM_OP_GET8
    call mx_memory
    jp c,kdError
    ld a,e
    jp kdError
.miss:
    xor a
    jp kdError
fontConfigRegister:
    ld hl,ctrlSelected
    ld a,(hl)
    cp FONT_CONFIG_CTRL_RF
    jp nz,.control
    inc (hl)                   ; FONT сменил шрифт, но CtrlRF по-прежнему активен.
.control:
    ld a,(fontConfigRestoring)
    or a
    jp nz,fontConfigReinstall
    ld hl,KD_PATH
    ld a,(hl)
    or a
    jp z,blockArgument
    ld a,c
    ld (fontConfigSize),a
    ld b,0
    ld de,fontConfigCommand
    call moveBytesForward
    ld de,fontConfigDrive
    call fontSaveContext
    ld a,1
    ld (fontConfigValid),a
    xor a
    ld (fontConfigPending),a
    ld (fontModeScope),a
    ld (fontModeTier),a
    ld b,a
    ret
fontConfigReinstall:
    ld b,1
    xor a
    ld (fontModeTier),a
    ret
fontConfigPrepare:
    ld a,(fontConfigPending)
    or a
    ret z
    xor a
    ld (fontConfigPending),a
    ld de,fontConfigReturnDrive
    call fontSaveContext
    ld hl,fontConfigDrive
    call fontLoadContext
    ret c
    ld a,1
    ld (fontConfigRestoring),a
    ret
fontConfigFinish:
    ld a,(fontConfigRestoring)
    or a
    ret z
    xor a
    ld (fontConfigRestoring),a
    ld hl,fontConfigReturnDrive
fontLoadContext:
    ld a,(hl)
    inc hl
    push hl
    call fileSelectDrive
    pop hl
    ret c
    ld de,v_directory
    jp fontCopyDirectories
fontSaveContext:
    ld a,(v_drive)
    ld (de),a
    inc de
    ld hl,v_directory
fontCopyDirectories:
    ASSERT v_directory+2 == v_directories
    ld bc,18
    call moveBytesForward
    xor a
    ret
fontConfigReset:
    xor a
    ld (fontModeScope),a
    ld (fontModeTier),a
    ld a,(fontConfigValid)
    ld (fontConfigPending),a
    xor a
    ld (fontConfigRestoring),a
    ld a,FONT_CONFIG_CTRL_MXOS
    ld (ctrlSelected),a
    jp memoryResidentReset
fontConfigValid             = DOS_FONT_STATE_ADDR
fontConfigPending           = fontConfigValid+1
fontConfigRestoring         = fontConfigValid+2
fontConfigDrive             = fontConfigValid+3
fontConfigDirectory         = fontConfigValid+4
fontConfigDirectories       = fontConfigValid+6
fontConfigReturnDrive       = fontConfigValid+22
fontConfigReturnDirectory   = fontConfigValid+23
fontConfigReturnDirectories = fontConfigValid+25
fontConfigCommand           = fontConfigValid+41
    ASSERT fontConfigCommand+MAX_PATH <= DOS_MODULE_GUARD_ADDR
fontConfigSize              = DOS_MODULE_GUARD_ADDR+MODULE_MAX+1
    ASSERT fontConfigSize < DOS_BANK_OBJECT_ADDR

; MXOS. A = операция профиля 3..7. При совпадении служба завершается в DOS.
; Выход: CF=0/A=0 либо CF=1/A=ошибка загрузки. AF/BC/DE/HL рабочие.
fontSelectProfile:
    ; 3 и 6 ставят выбранный в FONT.CFG шрифт и CtrlRF. Для 7 достаточно CtrlRF.
    cp FONT_CONFIG_RAMFOS
    jp nz,.selected
    ld a,FONT_CONFIG_CTRL_RF
.selected:
    ld e,a
    ld d,0
    ld a,(ctrlSelected)
    cp e
    jp z,.ready
    ; Состояние 6 уже включает CtrlRF, которого требует операция 7.
    cp FONT_CONFIG_CTRL_RF
    jp nz,.load
    inc a
    cp e
    jp z,.ready
.load:
    push de
    call loadFontProfile
    pop de
    ret c
    ld a,e
    ld (ctrlSelected),a
.ready:
    xor a
    ret
ctrlSelected: DB FONT_CONFIG_CTRL_MXOS

fontTrackMode:
    ld a,(fontModeScope)
    or a
    ret nz
    ld a,(fontModePrevious)
    ld (fontModeScope),a
    xor a
    ret
fontModeFloor    = fontConfigSize+1
fontModeScope    = fontModeFloor+2
fontModePrevious = fontModeScope+1
fontModeTier     = fontModePrevious+1
    ASSERT fontModeTier < DOS_BANK_OBJECT_ADDR
