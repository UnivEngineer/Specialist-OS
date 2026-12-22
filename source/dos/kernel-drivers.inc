; Локальная таблица физического обмена. FAT не обращается к данным main BIOS.
j_diskDriver:
    jp diskDriver
    INCLUDE "../bios/blockIO.inc"

;----------------------------------------------------------------------------
; MXOS
; Передать запрос текущему физическому драйверу.
; вход: B=1/2 обмен, 3 ёмкость, 4 flush, FFh свойства, DE=LBA, HL=буфер.
; выход: CF/A — статус, при обмене BC/DE/HL сохранены. Обе дискеты используют
; один вход службы, номер механизма передаётся в A.
;----------------------------------------------------------------------------
diskDriver:
    ld a,b
    cp 3
    jp z,registrySize
    inc a
    jp z,registryInfo
    push bc
    push de
    push hl
    call dosPhysicalDrive
    ASSERT FLOPPY_DRIVE == 0 && FLOPPY_SECOND == 1
    cp FLOPPY_SECOND+1
    jp c,kernelFloppyIO
    cp SD_DRIVE
    jp z,diSdCall
    cp EXTERNAL_DRIVE
    jp z,kernelExternalIO
    cp SYSTEM_DRIVE
    jp nz,kernelRamIO
    call dosSystemDriver
    jp kernelDiskDone
kernelFloppyIO:
diFloppyCall:
    call DOS_FLOPPY_ADDR     ; Операнд заменяет diCopyFloppy при установке драйвера.
    jp kernelDiskDone
diSdCall:
    call 0                   ; Вход SD публикуется после переноса службы.
    jp kernelDiskDone
kernelExternalIO:
    call fastDriver
    jp kernelDiskDone
kernelRamIO:
    call dosRamDriver
kernelDiskDone:
    pop hl
    pop de
    pop bc
    ret nc
    cp DOS_ERR_NO_MEDIA
    jp z,dosMediaMissing
    scf
    ret
diskDriverDummy:
    ld de,0
    ld bc,0
    ld hl,v_diskInfo
    or a
    ret
;----------------------------------------------------------------------------
; MXOS
; Получить физический селектор текущего диска.
; вход: v_drive — логическая буква. Выход: A=0/1 для ВГ93, 3 для SD, 2/5/7 для
; системного, RAM и внешнего дисков, FFh для отсутствующего. BC/DE/HL сохранены.
;----------------------------------------------------------------------------
dosPhysicalDrive:
    push hl
    ld a,(v_drive)
    ld hl,kernelRamDrive
    cp (hl)
    jp nz,dosPhysicalExternal
    ld a,RAM_DRIVE
    jp dosPhysicalDone
dosPhysicalExternal:
    ld hl,kernelSdDrive
    cp (hl)
    ld a,SD_DRIVE
    jp z,dosPhysicalDone
    ld a,(v_drive)
    ld hl,kernelExternalDrive
    cp (hl)
    jp nz,dosPhysicalFloppy
    ld a,EXTERNAL_DRIVE
    pop hl
    ret
dosPhysicalFloppy:
    ASSERT kernelFloppyDrive+1 == kernelExternalDrive
    dec hl
    cp (hl)
    jp z,dosPhysicalIsFloppy
    ld hl,kernelFloppyB
    cp (hl)
    jp z,dosPhysicalDone
    cp SYSTEM_DRIVE
    jp z,dosPhysicalDone
    ld a,0FFh
    jp dosPhysicalDone
dosPhysicalIsFloppy:
    ld a,FLOPPY_DRIVE
dosPhysicalDone:
    pop hl
    ret
;----------------------------------------------------------------------------
; MXOS
; Проверить принадлежность буквы общей дисковой службе.
; вход: A=0..7. Выход: Z=1 для зарегистрированной дискеты, регистры сохранены.
;----------------------------------------------------------------------------
dosIsFloppy:
    push hl
    ld hl,kernelFloppyDrive
    cp (hl)
    jp z,dosPhysicalDone
    ld hl,kernelFloppyB
    cp (hl)
    jp dosPhysicalDone
kernelFloppyB: DB 0FFh
    INCLUDE "ramdisk.inc"
    INCLUDE "romproxy.inc"
