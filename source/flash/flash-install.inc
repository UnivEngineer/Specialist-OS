; Нерезидентный установщик, COM загружается с 0000h. Резидент копируется
; только после успешного ID; при отказе прежний драйвер остаётся установлен.
; Пока системное ПЗУ отображено в нижнюю память, проба ID исполняется в общем временном буфере BIOS.
; Выход CF=0: установлен либо сохранена прежняя служба без подходящего ID.
; CF=1: ошибка аргументов, flush или регистрации.
Install:
    IF SYSTEM_FLASH
    ex de,hl
    ld c,SYSTEM_DRIVE
    call driverFixedLetter
    ret c
    ENDIF
    ld a,(bios_upper.koi7)
    push af
    xor a
    call FONT_ENGINE_ENCODING
    call InstallBody
    pop bc
    push af
    ld a,b
    call FONT_ENGINE_ENCODING
    pop af
    ret
InstallBody:
    MXOS_CALL_REGS MXOS_DOS_FLUSH_VOLUME
    ret c
    call ProbeDelay                  ; завершить ранее запущенное программирование
    IF SYSTEM_FLASH
    ld hl,sys_probe_file
    ld de,sys_probe_file_end
    ld bc,BIOS_TEMP_BUFFER
    call mon2_memcpy_bc_hl
    call SysProbe
    call DecodeSystemID
    jp c,InstallSkipped             ; Системный том может находиться в обычном ПЗУ.
    ld (resident_file+FuncSize+1-Driver),hl
    ld (resident_file+SectorLimit+1-Driver),a
    ld a,c
    ld (resident_file+v_halfPage-Driver),a
    ex de,hl
    ld bc,DriverDescription
    ld d,h
    ld e,l
    inc de
    inc de
    inc de
    call mon2_memcpy_bc_hl
    ELSE
    ld b,0
    ld hl,resident_file+v_chipMap-Driver
    ld (mapTarget),hl
    xor a
    ld (chipCount),a
probeSocket:
    push bc
    call ParallelProbe
    ld a,b
    cp 0FFh                         ; пустое гнездо: шина данных отпущена
    jp z,probeAbsent
    cp 01Fh
    jp nz,probeUnsupported
    ld a,c
    cp 0A4h                         ; внешняя плата рассчитана на AT29C040A
    jp nz,probeUnsupported
    pop bc
    ld hl,(mapTarget)
    ld (hl),b
    inc hl
    ld (mapTarget),hl
    ld hl,chipCount
    inc (hl)
    jp probeNext
probeAbsent:
    pop bc
probeNext:
    ld a,b
    add a,8
    ld b,a
    cp 020h
    jp nz,probeSocket
    ld a,(chipCount)
    or a
    jp z,InstallFailed
    add a,'0'
    ld (resident_file+DriverDescription-Driver),a
    ld a,(chipCount)
    add a,a
    add a,a
    add a,a
    ld (resident_file+FuncSize+2-Driver),a
    ld (resident_file+SectorLimit+1-Driver),a
    ENDIF
    IF SYSTEM_FLASH
    ; Тело COM уже целиком в нижней RAM. Вносим поправки до замены C:.
    ld hl,(systemDriverEntry)
    ld (previousEntry),hl
    ld hl,RESIDENT_ADDRESS
    ld de,RESIDENT_ADDRESS+SYSTEM_DRIVER_CAPACITY
    ld bc,previousBody
    call mon2_memcpy_bc_hl
    ld hl,resident_file_end
    ld b,(fixupsEnd-resident_file_end)/2
    ASSERT (fixupsEnd-resident_file_end)/2 > 0 && (fixupsEnd-resident_file_end)/2 <= 255
.fix:
    ld e,(hl)
    inc hl
    ld d,(hl)
    inc hl
    push hl
    ld hl,resident_file
    add hl,de
    ld e,(hl)
    inc hl
    ld d,(hl)
    push hl
    ld hl,RESIDENT_ADDRESS
    add hl,de
    ex de,hl
    pop hl
    ld (hl),d
    dec hl
    ld (hl),e
    pop hl
    dec b
    jp nz,.fix
    ENDIF
    ld hl,resident_file
    ld de,resident_file_end
    ld bc,RESIDENT_ADDRESS
    call mon2_memcpy_bc_hl
    ld a,DRIVE
    ld hl,RESIDENT_ADDRESS
    MXOS_CALL_REGS MXOS_BIOS_INSTALL_DRIVER
    ld (RESIDENT_ADDRESS+FuncSize-Driver+4),hl
    IF SYSTEM_FLASH
    ld hl,DriverInfo
    ld a,SYSTEM_DRIVE
    MXOS_CALL_REGS MXOS_DOS_DRIVER_REFRESH
    jp nc,InstallSkipped
    push af
    ld hl,previousBody
    ld de,previousBody+SYSTEM_DRIVER_CAPACITY
    ld bc,RESIDENT_ADDRESS
    call mon2_memcpy_bc_hl
    ld hl,(previousEntry)
    ld a,DRIVE
    MXOS_CALL_REGS MXOS_BIOS_INSTALL_DRIVER
    pop af
    ret
InstallSkipped:
    ENDIF
    xor a
    ret
    IF !SYSTEM_FLASH
probeUnsupported:
    pop bc
InstallFailed:
    ld hl,txtIDError
    call mon2_printStringOld
    scf
    ret
txtIDError: DB "FLASH: UNSUPPORTED / MISSING CHIP",00Ah,0
    ENDIF
    IF SYSTEM_FLASH
    INCLUDE "../common/argNext.inc"
    INCLUDE "../common/driver-letter.inc"
    ENDIF

; 30720 тактов цикла (15,36 мс при 2 МГц, 12,288 мс при 2,5 МГц).
; HL/AF разрушены; BC/DE сохраняются. Нужна пауза 10 мс входа/выхода ID.
ProbeDelay:
    ld hl,1280
probeDelayLoop:
    dec hl
    ld a,h
    or l
    jp nz,probeDelayLoop
    ret

    IF !SYSTEM_FLASH
chipCount: DB 0
mapTarget: DW 0
    INCLUDE "flash-probe.inc"
    ELSE
; B=manufacturer/C=device. HL=секторы, A=старший байт ёмкости,
; C=конец первой полустраницы (80h для 128-КБ чипа, иначе 0).
DecodeSystemID:
    ld a,b
    cp 01Fh
    jp nz,decodeBad
    ld a,c
    ld hl,0200h
    ld de,txt128
    ld c,080h
    cp 0D5h
    jp z,decodeGood
    ld hl,0400h
    ld de,txt256
    ld c,0
    cp 0DAh
    jp z,decodeGood
    ld hl,0800h
    ld de,txt512
    cp 0A4h
    jp nz,decodeBad
decodeGood:
    ld a,h
    or a
    ret
decodeBad:
    scf
    ret
txt128: DB "128"
txt256: DB "256"
txt512: DB "512"

sys_probe_file:
    DISP BIOS_TEMP_BUFFER
SysProbe:
    xor a
    ld (IO_PAGE_ROM),a
    ld c,090h
    call SysCommand
    call SysDelay
    ld a,(0)
    ld b,a
    ld a,(1)
    ld c,a
    push bc
    ld c,0F0h
    call SysCommand
    call SysDelay
    pop bc
    ld (IO_PAGE_RAM),a
    ret

;----------------------------------------------------------------------------
; MXOS
;
; Послать команду системной flash после двух байтов разблокировки.
;
; вход:
;   c = код команды, 5555h и 2AAAh отображают командные адреса чипа.
;
; выход:
;   Последовательно записаны 0AAh, 55h и c. a = c; bc, de, hl и флаги сохранены.
;   Ожидание готовности в этот вход не входит.
;----------------------------------------------------------------------------

SysCommand:
    ld a,0AAh
    ld (05555h),a
    ld a,055h
    ld (02AAAh),a
    ld a,c
    ld (05555h),a
    ret
SysDelay:
    ld hl,1280
sysDelayLoop:
    dec hl
    ld a,h
    or l
    jp nz,sysDelayLoop
    ret
    ASSERT $ <= BIOS_TEMP_BUFFER_END
    ENT
sys_probe_file_end:
    ENDIF
