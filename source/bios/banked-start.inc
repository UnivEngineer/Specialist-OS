; Bootstrap уже установил транспорт и образ DOS; повторного чтения DOS нет.
biosBootFinish:
    call biosBootExec
biosBootShellReady:
    ld c,0
    ld a,1
    ld hl,BANK_DOS_GATE+9
    call bankCall
    jp biosBankShell
; Имя загрузочного сценария выводится до запуска. Ошибка не скрывается,
; но не мешает входу в оболочку (B: может отсутствовать).
biosBootExec:
    call biosPrintBootCommand
    MXOS_CALL_REGS MXOS_DOS_FILE_EXEC
    ret nc
biosBootCommandFailed:
    MXOS_CALL_REGS MXOS_DOS_GET_ERROR
biosReportBootError:
    ld hl,biosBootError
    ; A — код ошибки. CF=1 возвращает управление в ветку восстановления.
    push af
    call printStringZ
    pop af
    call printHexByte
    ld c,0Ah
    call printChar
    ld hl,biosBootWaitText
    call printStringZ
biosBootWaitEnter:
    call getch
    cp 0Dh
    jp nz,biosBootWaitEnter
    ld c,0Ah
    call printChar
    scf
    ret
biosBootError:      DB 'BOOT ERROR ',0
biosBootWaitText:   DB 'Press Enter',0

;----------------------------------------------------------------------------
; MXOS. Напечатать команду загрузки с фактической буквой загрузочного тома.
; вход: HL — строка ASCIIZ в MAIN, доступен DOS.
; выход: строка и перевод строки на экране. HL и строка сохранены.
; AF, BC и DE рабочие.
;----------------------------------------------------------------------------
biosPrintBootCommand:
    push hl
    ld e,DRIVE_GET_BOOT
    MXOS_CALL_REGS MXOS_DOS_FILE_GET_SET_DRIVE
    add a,'A'
    ld b,a
.next:
    ld a,(hl)
    or a
    jp z,.done
    ld c,a
    inc hl
    cp BOOT_VOLUME_LETTER
    jp nz,.print
    ld a,(hl)
    cp ':'
    jp nz,.print
    ld c,b
.print:
    call printChar
    jp .next
.done:
    pop hl
    ld c,0Ah
    jp printChar

biosBankShell:
    call biosRestoreFont
    call biosRunShell
    jp nc,biosBankShell
    ; A failed preferred shell must never be retried without a prompt.
    ld a,3
    MXOS_CALL_REGS MXOS_DOS_SET_SHELL
    xor 1
    MXOS_CALL_REGS MXOS_DOS_SET_SHELL
    call biosRunShell
    jp nc,biosBankShell
    jp biosRecoveryStart
biosRunShell:
    ld a,3
    MXOS_CALL_REGS MXOS_DOS_SET_SHELL
    or a
    ld hl,biosCliPath
    jp nz,biosTryShell
    ld a,RESIDENT_SHELL_RESUME
    MXOS_CALL_REGS MXOS_DOS_RESIDENT
    ret nc
    or a
    jp nz,biosReportBootError
    ld a,h
    or l
    ld hl,biosNcPath
    jp nz,biosTryShell
    ld hl,biosNcMainPath
    jp biosTryShell
biosNcPath:         DB BOOT_VOLUME_LETTER,':',05Ch,"DOS",05Ch,"NC.COM",0
biosNcMainPath:     DB BOOT_VOLUME_LETTER,':',05Ch,"DOS",05Ch,"NC_MN.COM",0
biosCliPath:        DB BOOT_VOLUME_LETTER,':',05Ch,"DOS",05Ch,"CLI.COM",0
biosBootRomBlocks:   DW 2048
biosBootPages:      DB 16
biosBootWarm:       DB 0
; Секторный ABI основной памяти обслуживает драйвер выбранного тома DOS.
sysDiskDriver:
    push af
    ld a,(v_dosBanked)
    or a
    jp z,sysDiskNative
    ; После подготовки серии регистры уже имеют контракт драйвера.
    ; Не упаковываем их в MX_REGS ради вызова в этой же странице.
    ld a,(MAIN_RAW_LEASE)
    or a
    jp z,sysDiskRequest
    ld a,b
    dec a
    cp 2
    jp nc,sysDiskRequest
    pop af
    jp sysRawBlock
sysDiskRequest:
    ld a,b
    cp 3
    jp z,sysDiskMetadata
    inc a
    jp nz,sysDiskDispatch
sysDiskMetadata:
    ld hl,MAIN_RAW_INFO
sysDiskDispatch:
    pop af
    MXOS_CALL_REGS MXOS_DOS_RAW_IO
    ret
sysDiskNative:
    pop af
j_diskDriver:
    jp systemDriverBase

; Программный возврат без перезагрузки BIOS/DOS и переустановки драйверов.
; Старые кадры вызовов main -> DOS -> приложение больше не будут возвращены.
; Сначала сбрасываем контекст main, затем пять байт контекста DOS через FAR,
; не затрагивая её код, кэш, драйверы и выбранную оболочку.
; Вход/выход: нет возврата. Все регистры и прежние стеки уничтожаются.
biosBankReturn:
    ; The installed renderer and system-owned font resources survive app exit.
    jp biosRecoverCopyTail

;----------------------------------------------------------------------------
; MXOS. Очистить экран перед восстановлением шрифта и входом в оболочку.
; вход: MAIN, аппаратура MX, установлен профиль BIOS по умолчанию.
; выход: очищен экран, курсоры MXOS и RAMFOS в начале. AF/HL рабочие.
;----------------------------------------------------------------------------
biosClearReturnScreen:
    ld a,COLOR_BIOS
    ld (IO_COLOR),a
    ld hl,0
    ld (mon2_vars.inverse),hl
    ld l,8                     ; Базовая линия первой строки, как у кода 0Ch.
    ld (mon2_vars.cursorY),hl
    ld (ramfos_cursorPos),hl
    jp clearScreen

bios_reset_sound:
    call ioResetSound
    ld hl,BIOS_BEEP_DURATION_DEFAULT*256+BIOS_BEEP_FREQ_DEFAULT
    ld (mon2_vars.beepFreq),hl
    ret
    ASSERT mon2_vars.beepDuration == mon2_vars.beepFreq+1

; В банковой системе BIOS обслуживает только физический C:. B:/H:
; принадлежат DOS; старый BIOS-драйвер B: иначе затёр бы её страницу.
; A сохранён, BC/DE/HL сохранены; CF=1 при недопустимом диске.
biosPhysicalDriveCheck:
    push bc
    ld b,a
    ld a,(v_dosBanked)
    or a
    ld a,b
    pop bc
    jp z,biosPhysicalNative
    cp SYSTEM_DRIVE
    ret z
    scf
    ret
biosPhysicalNative:
    cp 8
    ccf
    ret

;----------------------------------------------------------------------------
; MXOS. Напечатать параметры запуска, пока MAIN доступна в режиме MX.
; вход: A=0 — шрифт и KOI, A=1 — BIOS, аппаратура и шрифт, A=2 — BIOS и аппаратура.
; выход: BC/DE/HL сохранены, AF рабочий. Имя FNT в IO занимает ровно 8 байт.
;----------------------------------------------------------------------------
biosPrintLaunchFont:
    push hl
    push bc
    or a
    jp z,.font
    push af
    ld a,(biosProfile)
    cp BIOS_PROFILE_MON2
    ld hl,.ramfos
    jp nz,.core
    ld hl,.mon2
.core:
    call .text
    ld hl,.hardware
    call .text
    pop af
    dec a
    jp nz,.done
.font:
    ld hl,.label
    call printStringZ
    ld hl,io_vars.fontName
    ld b,8
    ld a,(hl)
    cp ' '+1
    jp nc,.name
    ld c,'?'
    call printChar
    jp .encoding
.name:
    call .ascii
    inc hl
    dec b
    jp z,.encoding
    ld a,(hl)
    cp ' '+1
    jp nc,.name
.encoding:
    ld hl,.koi
    call printStringZ
    ld a,(bios_upper.koi7)
    or a
    ld c,'8'
    jp z,.digit
    dec c
.digit:
    call printChar
    ld c,10
    call printChar
.done:
    pop bc
    pop hl
    ret
.text:
    ld a,(hl)
    or a
    ret z
    call .ascii
    inc hl
    jp .text
.ascii:
    ld c,a
    ld a,(bios_upper.koi7)
    or a
    jp z,printChar
    ld a,c
    call upperCase
    ld c,a
    jp printChar
.ramfos:   DB "BIOS: RAMFOS core",10,0
.mon2:     DB "BIOS: Monitor-2 core",10,0
.hardware: DB "Hardware: MX",10,0
.label:    DB "FONT: ",0
.koi:      DB "  KOI-",0
