    ASSERT $ == BANK_DOS_GATE
    jp kernelDispatch
    jp kernelLocalDispatch
;----------------------------------------------------------------------------
; MXOS
;
; Таблица входов запуска DOS из банкового транспорта.
;
; вход:
;   Выбрана страница DOS и установлен стек. dosBoot вызывает kernelCold,
;   dosBoot+3 вызывает kernelWarm с режимом в c.
;
; выход:
;   Управление возвращается вызывающему с результатом выбранной подпрограммы.
;----------------------------------------------------------------------------

dosBoot:
    jp kernelCold
    jp kernelWarm
    ASSERT $ == DOS_FAST_ERROR_ENTRY
    jp kdLeafGetError
    ASSERT $ == DOS_BIOS_RECOVERY_IMAGE
    INCBIN "BIOS.recovery.bin"
;----------------------------------------------------------------------------
; MXOS
;
; Холодный запуск файлового ядра и выбор загрузочного тома.
;
; вход:
;   Образ DOS загружен, транспорт и стек установлены. memoryRamFresh
;   содержит признак состояния RAM-диска. Bootstrap передал число банков и границу службы A:.
;
; выход:
;   cf = 0: a = 0, выбран загрузочный том, v_dosModuleReady = 1, AUTOEXEC разрешён.
;   cf = 1: a = ошибка подготовки драйверов или выбора загрузочного тома.
;   Начальное состояние памяти, модулей и кэша установлено заново.
;   bc, de, hl и прочие флаги не сохраняются.
;----------------------------------------------------------------------------

kernelCold:
    call dosInitVariables
    call batDiscard             ; BAT_HANDLE находится вне блока переменных DOS.
    call resetAllSectorCaches
    ld a,1
    ld (v_bootAutoexec),a
    xor a
    ld (fontModeScope),a
    ld (fontModeTier),a
    ld (fontConfigValid),a
    ld (fontConfigPending),a
    ld (fontConfigRestoring),a
    ld a,(bankPageCount)
    dec a
    jp nz,.shellReady
    ld hl,0
    ld (residentShellKey),hl
.shellReady:
    call memoryInit
    call moduleInit
    call registryBoot
    ret c
    ld a,(kernelBootVolume)
    add a,'A'
    ld (v_cliPath),a
kernelNoFlash:
    ld hl,kernelVersion
    call bankDosPrintString
    ld a,(kernelBootVolume)
    call fileChangeDrive
    ret c
    ld a,1
    ld (v_dosModuleReady),a
    xor a
    ret
;----------------------------------------------------------------------------
; MXOS
;
; Начальная установка блока переменных DOS при холодном запуске.
;
; вход:
;   Страница DOS доступна для записи. Шаблон начинается по dosColdDefaults.
;
; выход:
;   [dosWorkStart, dosDefaultsEnd) содержит копию шаблона,
;   [dosDefaultsEnd, dosZeroEnd) заполнен нулями. memoryRamFresh сохранён.
;   a = 0, bc = 0, hl = dosZeroEnd, z = 1, cf = 0. de изменяется.
;----------------------------------------------------------------------------

dosInitVariables:
    ld hl,dosColdDefaults
    ld de,dosWorkStart
    ld bc,dosDefaultsEnd-dosWorkStart
    call moveBytesForward
    ld hl,v_cliPath
    ld bc,MAX_PATH
    call cliZero
    ld hl,dosInitialPath
    ld de,v_cliPath
    ld bc,7
    call moveBytesForward
    ld hl,DOS_RESIDENT_WORK
    ld bc,dosResidentWorkEnd-DOS_RESIDENT_WORK
    call cliZero
    ld hl,dosFileState
    ld bc,dosFileStateEnd-dosFileState
    call cliZero
    ld hl,dosStreamWork
    ld bc,dosStreamEnd-dosStreamWork
    call cliZero
    ld hl,DOS_ARENA_WORK
    ld bc,dosArenaWorkEnd-DOS_ARENA_WORK
    call cliZero
    ld hl,dosDefaultsEnd
    ld bc,dosZeroEnd-dosDefaultsEnd
    jp cliZero

j_reboot3:
    jp dosBoot
kernelVersion:      DB "DOS ",MXOS_VERSION,'.',MXOS_REVISION,'.',VERSION_BUILD,0Dh,0Ah,0

;----------------------------------------------------------------------------
; MXOS
;
; Возврат в окружение DOS после отбрасывания стеков программ.
;
; вход:
;   c = 1 перед AUTOEXEC, c = 0 при входе в оболочку. Ядро и тома
;   уже инициализированы, вызывающий предоставил рабочий стек.
;
; выход:
;   cf = 0: сброшены текущая очередь, контекст BAT и обработчик CLI,
;   завершён сброс файлового кэша на носитель.
;   cf = 1: отказ при возврате владения драйвером или сбросе кэша.
;   af, bc, de, hl не сохраняются.
;----------------------------------------------------------------------------

kernelWarm:
    ; Очередь со старого стека нужно отвязать до физического копирования.
    ld hl,0
    call mx_queueBind
    xor a
    ld (v_batDepth),a
    call batDiscard
    ld hl,BAT_BUFFER-BAT_FRAME_SIZE
    ld (v_batFrame),hl
    ld a,c
    ld (v_bootAutoexec),a
    or a
    jp nz,.resetLegacyError
    call legacyReportError
.resetLegacyError:
    xor a
    ld (dosLegacyRamfosError),a
    call legacyReleaseOnReset
    call klReclaim
    ret c
    call klInvalidate
    xor a
    ld (kdBusy),a
    ld (kdFarActive),a
    ld (ksDirect),a
    ld (diActive),a
    call moduleWarmAfterPageRelease
    xor a
    ld (pressureCommandReady),a
    ld (pressureBusy),a
    call pressureRestore
    ld a,(v_bootAutoexec)
    or a
    call nz,fontConfigReset
    call memoryPublishTop
    ld hl,0
    call cliSetObserver
    jp flushVolume

;----------------------------------------------------------------------------
; MXOS
;
; Сообщить об отказе выделения страницы RAMFOS перед возвратом из игры.
;
; вход:
;   legacyReportOwner вызывается при обычном RET, appOwner ещё указывает
;   на выходящую программу. legacyReportError вызывается после сброса её
;   стеков при возврате в оболочку. DOS имеет действующий стек и транспорт.
;
; выход:
;   После сообщения и Enter отложенная ошибка погашена. При отсутствии
;   ошибки или возврате другой программы вывода нет. AF, BC, DE, HL рабочие.
;----------------------------------------------------------------------------
legacyReportOwner:
    ld a,(dosLegacyRamfosErrorOwner)
    ld hl,appOwner
    cp (hl)
    ret nz
legacyReportError:
    ld hl,dosLegacyRamfosError
    ld a,(hl)
    or a
    ret z
    ld (hl),0
    push af
    ld hl,legacyPageMessage
    call bankDosPrintString
    pop af
    MXOS_CALL_REGS MXOS_BIOS_PRINT_HEX_BYTE
    ld hl,legacyEnterMessage
    call bankDosPrintString
.wait:
    call bankDosGetch
    cp 0Dh
    jp nz,.wait
    ld c,0Ah
    jp bankDosPrintChar

legacyPageMessage:  DB 0Dh,0Ah,"RAMFOS PAGE UNAVAILABLE, ERROR ",0
legacyEnterMessage: DB "H",0Dh,0Ah,"PRESS ENTER",0
