; RAMDISK -P n: ограничение F: перед его первоначальным форматированием.
; Готовый том с иной геометрией и выделенные FAR-блоки не изменяются.

;----------------------------------------------------------------------------
; MXOS
;
; Выбрать количество страниц RAM-диска F: перед его первым форматированием.
;
; вход:
;   hl = строка аргументов. Допускается ключ -P с десятичным числом страниц.
;
; выход:
;   При принятом размере управление передаётся BankInstallVolume. Без -P
;   и банков данных возвращает A=0, CF=0. Ошибка возвращается с CF=1.
;----------------------------------------------------------------------------

BankArguments:
    call argNext
    jp c,BankNoArguments
    ld a,b
    cp 2
    jp nz,BankArgumentError
    ld a,(de)
    cp '-'
    jp nz,BankArgumentError
    inc de
    ld a,(de)
    MXOS_CALL_REGS MXOS_BIOS_UPPERCASE
    cp 'P'
    jp nz,BankArgumentError
    call argNext
    jp c,BankArgumentError
    ld a,b
    cp 4
    jp nc,BankArgumentError
    ld c,0
BankPageDigits:
    ld a,c
    cp 26
    jp nc,BankArgumentError
    ld a,(de)
    sub '0'
    cp 10
    jp nc,BankArgumentError
    push af
    ld a,c
    add a,a
    add a,a
    add a,c
    add a,a
    ld c,a
    pop af
    add a,c
    jp c,BankArgumentError
    ld c,a
    inc de
    dec b
    jp nz,BankPageDigits
    push bc
    call argNext
    pop bc
    jp nc,BankArgumentError
    ld a,c
    or a
    jp z,BankArgumentError
    ld b,c
BankSetLimit:
    ld a,MEM_OP_RAMLIMIT
    MXOS_CALL_REGS MXOS_DOS_MEMORY
    jp nc,BankInstallVolume
    cp DOS_ERR_NO_MEDIA
    jp z,InstallFailed
BankArgumentError:
    ld hl,bankArgumentText
    MXOS_CALL_REGS MXOS_BIOS_PRINT_STRING
    scf
    ret
BankNoArguments:
    ld c,MEM_RAMDISK_STATUS
    ld a,MEM_OP_RAMDISK
    MXOS_CALL_REGS MXOS_DOS_MEMORY
    ret c
    ld a,c
    or a
    jp nz,BankInstallVolume     ; Повторный запуск сохраняет размер тома.
    ld a,b                     ; Начальный пул включает все банки, кроме DOS.
    or a
    ret z                      ; Единственный банк занят DOS.
    cp MEM_ALLOC_RECORDS+4     ; Сверх 32 банков DATA увеличиваем F:.
    jp c,.small
    sub MEM_ALLOC_RECORDS      ; По банку на каждый слот ALLOC.
    jp BankAutoSize
.small:
    sub 3                      ; По возможности оставляем два банка для NC и EDIT.
    jp nc,BankAutoCap
    xor a
BankAutoCap:
    inc a                      ; Минимум один банк для F:.
    cp 5
    jp c,BankAutoSize
    ld a,4
BankAutoSize:
    ld b,a
    ld a,d
    or a
    jp nz,BankSetLimit
    ; После перезагрузки DOS прежний размер F: может отличаться от расчётного.
    ; Для сохранившегося тома берём геометрию из его загрузочного сектора.
    push bc
    push de
    ld e,0
    MXOS_CALL_REGS MXOS_DOS_FILE_GET_SET_DRIVE
    ld (bankPreviousDrive),a
    pop de
    ld a,e
    call BankMountedSize
    pop bc
    jp c,.restore
    ld b,a
.restore:
    push bc
    ld a,(bankPreviousDrive)
    MXOS_CALL_REGS MXOS_DOS_FILE_SELECT_DRIVE
    pop bc
    ret c
    jp BankSetLimit

; A = диск. CF=0, A = число банков в смонтированном томе с секторами 256 байт.
BankMountedSize:
    MXOS_CALL_REGS MXOS_DOS_FILE_SELECT_DRIVE
    ret c
    MXOS_CALL_REGS MXOS_DOS_MOUNT_VOLUME
    ret c
    call BankReadBoot
    ret c
    ld hl,(bankBootSector+11)
    ld de,256
    call cmp_hl_de
    jp nz,.invalid
    ld hl,(bankBootSector+19)
    ld a,l
    or a
    jp nz,.invalid
    ld a,h
    sub 1
    ret c
    inc a
    ret
.invalid:
    scf
    ret
bankArgumentText:   DB 'RAMDISK: INVALID -P OR RAM DISK IS IN USE',0Dh,0Ah,0

InstallFailed:
    ld a,DOS_ERR_NO_MEDIA
    scf
    ret
    INCLUDE "../common/cmp_hl_de.inc"
    INCLUDE "../common/argNext.inc"
    INCLUDE "../common/driver-letter.inc"
