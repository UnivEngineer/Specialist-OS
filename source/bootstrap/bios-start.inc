; Старт из BOOTBANK после установки локальных сегментов.
; До AUTOEXEC код выполняется из временной ступени 8000h, затем
; управление окончательно переходит в резидентный BIOS.
bootBiosStart:
    xor a
    ld (IO_PAGE_RAM),a
    call bios_reset_sound
    call bootInitVars
    ld hl,8
    ld (mx_cursorY),hl
    ld a,BIOS_PROFILE_DEFAULT
    call biosApplyProfile
    ld de,0
    call FONT_ENGINE_BASE
    ld a,3
    call glyphCacheService
    IFDEF ORIGINAL_MX
    ld a,(mxBootDisplayFlags)
    rrca
    call nc,clearScreen
    ELSE
    call clearScreen
    ENDIF
    ld hl,biosVersion
    call printString
    ld a,(biosBootPages)
    ld (bios_upper.ramPageCount),a
    ld a,(biosBootWarm)
    or a
    call z,bootPrintPhysicalRam
    ld a,SYSTEM_DRIVE
    ld (v_drive),a
    call sysInstall

    ld a,(biosBootWarm)
    or a
    jp nz,bootBiosWarm
    ld hl,APP_MEMORY_END-1
    call setMemTop
    ld a,1
    ld hl,BANK_DOS_GATE+6
    call bankCall
    jp c,biosLoadHalt
    jp bootAutoexec
bootBiosWarm:
    ld c,1
    ld a,1
    ld hl,BANK_DOS_GATE+9
    call bankCall
    ld hl,bootDosPrefix
    call printString
    ld hl,biosVersionNumber
    call printString
    ld hl,APP_MEMORY_END-1
    call setMemTop
    ; Восстановленный BIOS использует встроенный драйвер, согласуем с DOS.
    ld hl,0
    ld a,SYSTEM_DRIVE
    call mx_callRegs
    DW MXOS_DOS_DRIVER_REFRESH
bootAutoexec:
    ld hl,bootAutoexecPath
    jp biosBootFinish
bootAutoexecPath:
    IFDEF ORIGINAL_MX
    DB "A:"
    ELSE
    DB "C:"
    ENDIF
    DB 05Ch,"AUTOEXEC.BAT",0

; Физический объём включает зарезервированный банк DOS.
bootPrintPhysicalRam:
    ld hl,bootRamText
    call printString
    call bootBankCount
    DUP 6
        add hl,hl
    EDUP
    call bootPrintNumber
    ld hl,bootRamBanksText
    call printString
    call bootBankCount
    call bootPrintNumber
    ld hl,bootRamEndText
    jp printString
; Общая подготовка текстового вывода до установки MEM и при входе в BIOS.
bootInitVars:
    ld hl,bootBiosVars
    ld de,bootTextVars
    ld bc,mx_vars
    call memcpy_bc_hl
    ld hl,bootTextVars
    ld de,bootTextVarsEnd
    ld bc,bios_upper.charGen
    call memcpy_bc_hl
    ld a,COLOR_BIOS
    ld (IO_COLOR),a
    ret
bootCounterSuffix: DB '    / ',0
bootPrintNumber:
    ex de,hl
    ld b,0
    jp printDecWord
bootBankCount:
    ld a,(biosBootPages)
bootExpandCount:
    dec a
    ld l,a
    ld h,0
    inc hl
    ret
biosVersion:        DB "BIOS "
biosVersionNumber:  INCBIN "DOS.sys",BOOT_VERSION_OFFSET,BOOT_VERSION_BYTES
                    DB 10,0
bootDosPrefix:      DB 'DOS ',0
bootRamText:        DB 'RAM: ',0
bootRamBanksText:   DB ' KiB, ',0
bootRamEndText:     DB ' banks',10,0
bootBiosVars:
    INCBIN "BIOS.defaults.bin"
bootTextVars = bootBiosVars+MON2_VARIABLES
bootTextVarsEnd:
