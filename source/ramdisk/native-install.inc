; Инициализатор исполняется в DOS; F: использует общие службы MEM/CPM16.
; Пул банков и геометрию реестра назначает RAMLIMIT; том создаёт FORMAT.
; AF/BC/DE/HL разрушены. Выбор диска восстанавливается.
; Сообщения — UPPER ENGLISH; установка и раскладка шрифта не меняются.
    call BankPrepare
    ret c
    or a
    ret z
    ; FORMAT работает в main; наш код C000h в DOS остаётся доступен для RET.
    ld hl,bankFormatCommand
    MXOS_CALL_REGS MXOS_DOS_FILE_EXEC_NATIVE
    ret

BankPrepare:
    call mx_memInfo
    ld a,b
    dec a
    jp z,InstallFailed
    ld e,0
    MXOS_CALL_REGS MXOS_DOS_FILE_GET_SET_DRIVE
    ld (bankPreviousDrive),a
    call BankCheckVolume
    push af
    ld a,(bankPreviousDrive)
    MXOS_CALL_REGS MXOS_DOS_FILE_SELECT_DRIVE
    ; Ошибка исходного (возможно, неразмеченного F:) тома не заменяет
    ; результат проверки; физический выбор восстанавливается самим DOS.
    pop af
    ret

; A=0 — готов, A=1 — требуется FORMAT; CF=1 — нельзя форматировать автоматически.

;----------------------------------------------------------------------------
; MXOS
;
; Выбрать F: и повторно проверить состояние тома RAM-диска.
;
; вход:
;   Установлен драйвер F:. Параметров в регистрах нет.
;
; выход:
;   cf = 0, a = 0 для готового тома, a = 1 если требуется FORMAT. При cf = 1
;   автоматическое форматирование запрещено. Процедура меняет выбранный диск.
;----------------------------------------------------------------------------

BankCheckVolume:
    ld c,MEM_RAMDISK_STATUS
    ld a,MEM_OP_RAMDISK
    MXOS_CALL_REGS MXOS_DOS_MEMORY
    ld a,e
    add a,'A'
    ld (bankFormatLetter),a
    ld a,e
    MXOS_CALL_REGS MXOS_DOS_FILE_SELECT_DRIVE
    jp c,BankMountError
    ; Повторная проверка нужна и при исходном текущем F: — не доверяем кэшу BPB.
    MXOS_CALL_REGS MXOS_DOS_MOUNT_VOLUME
    jp c,BankMountError
    xor a
    ret
BankMountError:
    ; Сохраняем исходную ошибку: STATUS — отдельный запрос DOS.
    MXOS_CALL_REGS MXOS_DOS_GET_ERROR
    push af
    ld c,MEM_RAMDISK_STATUS
    ld a,MEM_OP_RAMDISK
    MXOS_CALL_REGS MXOS_DOS_MEMORY
    ld a,d
    or a
    pop bc
    jp nz,BankFormatFresh
    ld a,b
    cp DOS_ERR_UNSUPPORTED
    jp nz,BankReportError
    ; Неизвестная разметка: читаем boot отдельно. Ошибка чтения не означает,
    ; что носитель пуст. Узнаваемый MXOS/FAT-заголовок тоже не стираем.
    call BankReadBoot
    jp c,BankIoError
    ld hl,(bankBootSector+3)
    ld de,'M'+('X' << 8)
    call cmp_hl_de
    jp z,BankSuspectVolume
    ld hl,(bankBootSector+54)
    ld de,'F'+('A' << 8)
    call cmp_hl_de
    jp z,BankSuspectVolume
    ld a,(bankBootSector+38)
    cp 029h
    jp z,BankSuspectVolume
    ; Правдоподобный размер сектора сохраняем даже при испорченном OEM/типе.
    ld hl,(bankBootSector+11)
    ld de,128
    call cmp_hl_de
    jp z,BankSuspectVolume
    ld de,256
    call cmp_hl_de
    jp z,BankSuspectVolume
    ld de,512
    call cmp_hl_de
    jp z,BankSuspectVolume
BankFormatFresh:
    ld hl,bankFormatText
    MXOS_CALL_REGS MXOS_BIOS_PRINT_STRING
    ld a,1
    or a
    ret
BankIoError:
    ld a,DOS_ERR_IO
    jp BankReportError
BankSuspectVolume:
    ld a,DOS_ERR_CORRUPT
BankReportError:
    push af
    ld hl,bankErrorText
    MXOS_CALL_REGS MXOS_BIOS_PRINT_STRING
    pop af
    push af
    ld c,a
    call mx_printHexByte
    ld c,0Ah
    call mx_printChar
    pop af
    scf
    ret

bankPreviousDrive:  DB 0
bankFormatCommand:  DB BOOT_VOLUME_LETTER,':',05Ch,'DOS',05Ch,'FORMAT.COM '
bankFormatLetter:   DB 'A'+RAM_DRIVE,': -R -Y',0
bankFormatText:     DB 'RAMDISK: PREPARING VOLUME',0Ah,0
bankErrorText:      DB 'RAMDISK: VOLUME UNCHANGED, ERROR ',0
bankBootSector:     DS 256,0

BankReadBoot:
    ld b,2
    ld de,0
    ld hl,bankBootSector
    MXOS_CALL_REGS MXOS_DOS_RAW_IO
    ret

