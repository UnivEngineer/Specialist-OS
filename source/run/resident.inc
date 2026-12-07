;----------------------------------------------------------------------------
; MXOS
;
; Проверить диапазон приложения, выбрать совместимый профиль и заявить
; память верхней утилиты, если она занимает часть кэша глифов.
;
; вход:
;   appLoad/appMemoryEnd проверены на переполнение. Открытый курсор runHandle
;   стоит перед телом. mode = MX или STD.
;
; выход:
;   Переход к подготовке чтения, при отказе — диагностика RUN. Для нижней программы
;   за границей профиля возврат в вызывающий стек заменяется автономным входом.
;----------------------------------------------------------------------------
residentRange:
    xor a
    ld (residentExclusive),a
    ld (residentUpper),a
    ld hl,(appLoad)
    ld de,MX_SCREEN_END
    call mon2_cmp_hl_de
    jp nc,.upper
    ld hl,(appMemoryEnd)
    call mon2_cmp_hl_de
    jp c,.lower
    jp nz,badImage
.lower:
    ld a,(mode)
    or a
    ld de,APP_MEMORY_END
    jp z,.limit
    ld de,MON2_MEMORY_END
.limit:
    call mon2_cmp_hl_de
    jp c,.explicit
    jp nz,.exclusive
.explicit:
    ld a,(explicitExclusive)
    or a
    jp nz,.exclusive
    jp .profile
.exclusive:
    ld a,MEM_OP_BOOT_TAKEOVER
    MXOS_CALL_REGS MXOS_DOS_MEMORY
    jp c,badImage
    ld a,1
    ld (residentExclusive),a
    jp .profile
.upper:
    ld a,(mode)
    or a
    jp nz,badImage
    ld hl,(rksHeader+IMAGE_MEMORY_BEGIN)
    ld de,SYSTEM_PROGRAM_ADDR
    call mon2_cmp_hl_de
    jp c,badImage
    ld hl,(appMemoryEnd)
    ld de,SYSTEM_PROGRAM_END
    call mon2_cmp_hl_de
    jp c,.markUpper
    jp nz,badImage
.markUpper:
    ld a,1
    ld (residentUpper),a
.profile:
    ld a,(mode)
    or a
    ld a,BIOS_PROFILE_MON2
    jp nz,.setProfile
    ld a,(residentProfile)
.setProfile:
    push af
    MXOS_CALL_REGS MXOS_BIOS_PROFILE
    jp c,.profileFailed
    pop af
    dec a
    ld hl,runHandle
    ld de,biosCtrlBase+3
    call z,runFontFileName
    ld a,(launchKoi)
    or a
    call nz,FONT_ENGINE_ENCODING
    xor a
    MXOS_CALL_REGS MXOS_BIOS_PRINT_LAUNCH_FONT
    ld a,(residentUpper)
    or a
    jp nz,.checkUpper
    ld a,(residentExclusive)
    or a
    jp nz,cacheRangeReady
    call mx_getMemTop
    inc hl
    ex de,hl
    ld hl,(appMemoryEnd)
    call mon2_cmp_hl_de
    jp c,cacheRangeReady
    jp z,cacheRangeReady
    jp mainMemoryError
.checkUpper:
    xor a
    MXOS_CALL_REGS MXOS_BIOS_GLYPH_CACHE
    ld hl,(appMemoryEnd)
    call mon2_cmp_hl_de
    jp c,.upperClaim
    jp nz,badImage
.upperClaim:
    ld hl,(rksHeader+IMAGE_MEMORY_BEGIN)
    ld a,1
    MXOS_CALL_REGS MXOS_BIOS_GLYPH_CACHE
    jp c,badImage
    ex de,hl
    ld (cacheToken),hl
    jp cacheRangeReady
.profileFailed:
    pop hl
    jp profileError

; Установить короткое продолжение, которое выполняется после закрытия файла.
installResident:
    ld hl,residentArgsSave
    call mx_memcpyFar
    jp c,badImage
    ld a,(callerDrive)
    ld (loadStageDrive+1),a
    ld hl,RUN_RESIDENT_FINISH
    ld (loadStageBridge+1),hl
    ld a,(mode)
    ld (residentMode+1-residentFinish+residentImage),a
    ld a,(residentExclusive)
    ld (residentReturn+1-residentFinish+residentImage),a
    ld a,(mode)
    or a
    ld hl,STACK_ADDR
    jp z,.stack
    ld hl,MON2_STACK
    ld a,(residentExclusive)
    or a
    jp z,.stack
    ld hl,RUN_STAGE_SP
.stack:
    ld (residentStack+1-residentFinish+residentImage),hl
    ld hl,(appEntry)
    ld (residentEntry+1-residentFinish+residentImage),hl
    ld hl,residentImage
    ld de,RUN_RESIDENT_FINISH
    ld bc,residentFinishEnd-residentFinish
    call copyBytes
    ld a,(mode)
    or a
    jp z,.stage
    ld hl,residentStdImage
    ld de,RUN_STD_HANDOFF
    ld bc,residentStdEnd-residentStd
    call copyBytes
.stage:
    ld hl,loadStage
    ld de,RUN_LOAD_STAGE
    ld bc,loadStageEnd-loadStage
    call copyBytes
    jp runBodyReady

residentExclusive: DB 0
residentUpper:     DB 0
residentArgsSave:  DB 0
                   DW appArgs
                   DB DOS_BANK_PAGE
                   DW DOS_RUN_ARGS,128
RUN_RESIDENT_FINISH = biosRunWorkspace

; Здесь файл уже закрыт и сумма проверена. Стек и код видны в STD.
residentImage:
    DISP RUN_RESIDENT_FINISH
residentFinish:
    ld sp,RUN_FILE_SP
    ld hl,residentArgsRestore
    call mx_memcpyFar
    jp c,residentArgsError
residentMode:
    ld a,0
    or a
    jp nz,RUN_STD_HANDOFF
residentStack:
    ld sp,0
residentReturn:
    ld a,0
    or a
    jp nz,residentEntry
    ld hl,mon2_init
    push hl
residentEntry:
    ld hl,0
    ld de,MAIN_COMMAND_ADDR
    jp (hl)
residentArgsError:
    xor a
    ld (IO_PAGE_ROM),a
    jp 0
residentArgsRestore:
    DB DOS_BANK_PAGE
    DW DOS_RUN_ARGS
    DB 0
    DW MAIN_COMMAND_ADDR,128
residentFinishEnd:
    ASSERT $ <= RUN_RESIDENT_FINISH+RUN_WORKSPACE_SIZE
    ENT

; После переключения портов стек MAIN/F800h скрыт. Продолжение меняет SP
; до следующего обращения к стеку.
residentStdImage:
    DISP RUN_STD_HANDOFF
residentStd:
    ld a,0B6h
    ld (IO_TIMER_MODE),a
    ld a,076h
    ld (IO_TIMER_MODE),a
    ld a,036h
    ld (IO_TIMER_MODE),a
    ld a,00Ah
    ld (IO_KEYB_MODE),a
    ld a,3
    ld (IO_PAGE_STD),a
    ld (IO_MX2_STD-0800h),a
    ld a,082h
    ld (0F803h),a
    xor a
    ld (0F802h),a
    jp residentStack
residentStdEnd:
    ASSERT $ <= 0F000h
    ENT
