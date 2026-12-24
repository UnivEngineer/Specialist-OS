; Одноразовый установщик банковой оболочки в свободном участке DOS.
    INCLUDE "../common/system.inc"
    INCLUDE "../common/versions/nc.inc"
    INCLUDE "bank-api.inc"
    IFNDEF DRIVER_ORIGIN
DRIVER_ORIGIN = 0
    ENDIF
    ORG DRIVER_ORIGIN
    RELOCATE_START

;----------------------------------------------------------------------------
; MXOS
;
; Сделать банковую версию Commander текущей оболочкой.
;
; вход:
;   Запуск из DOS. Диск из командной строки определяет, где искать NC_CORE.DLL. Ключ
;   NC_BANK_KEY идентифицирует уже зарегистрированную оболочку. С ключом -AUTO
;   выбирается MAIN, если после DOS и RAM-диска осталось меньше двух банков.
;
; выход:
;   При успехе a = 0, cf = 0. Ядро оболочки загружено и зарегистрировано либо выбран
;   имеющийся резидент. При отказе выводится код, AF ошибки восстанавливается для
;   возврата.
;----------------------------------------------------------------------------

entry:
    ex de,hl                    ; DE при запуске DRIVER указывает на аргументы.
    call argNext
    jp c,bankShell
    ld a,b
    cp autoOptionEnd-autoOption
    jp nz,bankShell
    ld hl,autoOption
.compare:
    ld a,(de)
    and 0DFh
    cp (hl)
    jp nz,bankShell
    inc hl
    inc de
    dec b
    jp nz,.compare
    ld c,MEM_RAMDISK_STATUS
    ld a,MEM_OP_RAMDISK
    MXOS_CALL_REGS MXOS_DOS_MEMORY
    ret c
    push bc
    call mx_memInfo
    ld a,b
    pop bc
    sub b                       ; В остаток входит сам банк DOS.
    cp 3
    jp nc,bankShell
    ld de,0                     ; BIOS запустит NC_MN.COM после AUTOEXEC.
    jp setShellKey
bankShell:
    ld hl,copyright
    MXOS_CALL_REGS MXOS_BIOS_PRINT_STRING
    ld c,10
    call mx_printChar
    call appProgramDrive
    ld (corePath),a
    ld (registers+7),a
    ld a,1
    ld (registers+5),a
    ld de,NC_BANK_KEY
    ld a,RESIDENT_FIND
    MXOS_CALL_REGS MXOS_DOS_RESIDENT
    ld a,h
    or l
    jp nz,selectCore
    ld hl,corePath
    ld a,MODULE_TARGET_BANK
    MXOS_CALL_REGS MXOS_DOS_MODULE_LOAD
    jp c,failed
    ld (coreHandle),hl
    ld de,registers
    MXOS_CALL_REGS MXOS_DOS_MODULE_CALL
    push af
    ld hl,(coreHandle)
    ld a,1 ; The core retains itself on successful registration.
    MXOS_CALL_REGS MXOS_DOS_MODULE_UNLOAD
    pop af
    jp c,failed
    ld hl,(registers+6)
    push hl
    pop af
    jp c,failed
    jp launcherDone
selectCore:
    ld de,NC_BANK_KEY
setShellKey:
    ld a,RESIDENT_SHELL_SET
    MXOS_CALL_REGS MXOS_DOS_RESIDENT
    jp c,failed
    xor a
    MXOS_CALL_REGS MXOS_DOS_SET_SHELL
    jp c,failed
launcherDone:
    xor a
    ret
failed:
    push af
    ld hl,message
    MXOS_CALL_REGS MXOS_BIOS_PRINT_STRING
    pop af
    push af
    ld c,a
    call mx_printHexByte
    ld c,10
    call mx_printChar
    MXOS_CALL_REGS MXOS_BIOS_GETCH
    pop af
    ret
copyright:      DB 'Commander ',NC_VERSION,'.',VERSION_REVISION,'.',VERSION_BUILD,' BANK (C) Omsk/SPb 1992-2026',0
corePath:       DB 'C:',05Ch,'DOS',05Ch,'NC_CORE.DLL',0
message:        DB 'NC BANK: load/call error ',0
coreHandle:     DW 0
autoOption:     DB '-' & 0DFh,"AUTO"
autoOptionEnd:
    INCLUDE "../common/argNext.inc"
    DEFINE APP_COMMAND_ADDR DOS_BANK_CMD_ADDR
    INCLUDE "../../sdk/asm/lib/app-drive.inc"
registers = $
    RELOCATE_END
; Установщик возвращается в BIOS до первого кадра резидента.
; Интерфейс NC использует действующий шрифт.
IMAGE_BODY_SIZE  = $-entry
IMAGE_MEM_END    = IMAGE_BODY_SIZE+MX_REGS
IMAGE_BSS_SIZE   = MX_REGS
IMAGE_RELOC_KIND = IMAGE_RELOC_WORD16
IMAGE_ALIGN_LOG2 = 0
    RELOCATE_TABLE entry
    END
