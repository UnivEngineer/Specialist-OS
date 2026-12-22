; SDPVV.COM — установка карты в реестр DOS без изменения таблицы разделов.
    INCLUDE "../common/system.inc"
IMAGE_FLAGS = IMAGE_FLAG_DRIVER
    IFNDEF DRIVER_ORIGIN
DRIVER_ORIGIN = 0
    ENDIF
    ORG DRIVER_ORIGIN
    RELOCATE_START
driverBody:
;----------------------------------------------------------------------------
; MXOS. Найти FAT12/16 на SD и передать службе границы тома.
; вход: банк DOS, DE=строка аргументов с ключами [-LETTER A..H] [-AUTO].
; выход: CF=0 после установки или пропуска неподходящей карты с -AUTO.
;   CF=1/A=ошибка DOS, прежний реестр сохранён. Все регистры рабочие.
;   Установщик использует свой буфер, сектора карты не меняет.
;----------------------------------------------------------------------------
    ex de,hl
    ld c,SD_DRIVE
    call driverLetter
    ret c
    ld (registration+DRIVER_INSTALL.drive),a
    call argNext
    jp c,sdInstall
    ld a,b
    cp 5
    jp nz,driverLetterBad
    push hl
    ld hl,sdAutoKey
sdAutoLoop:
    ld a,(de)
    and 0DFh
    cp (hl)
    jp nz,sdBadKey
    inc hl
    inc de
    dec b
    jp nz,sdAutoLoop
    pop hl
    call argNext
    jp nc,driverLetterBad
    ; Сбой опроса необязательного устройства не должен прерывать AUTOEXEC.
    call sdInstall
    ret nc
    cp DOS_ERR_NO_MEDIA
    jp z,sdSkip
    cp DOS_ERR_UNSUPPORTED
    jp z,sdSkip
    scf
    ret
sdSkip:
    xor a
    ret
sdBadKey:
    pop hl
    jp driverLetterBad
sdAutoKey: DB 0Dh,"AUTO"

;----------------------------------------------------------------------------
; MXOS. Опросить карту и установить резидент для выбранной буквы.
; вход: registration.drive задан, страница DOS. Выход: CF=0 после установки,
;   CF=1/A=ошибка DOS. Регистры рабочие, временный сектор занят до возврата.
;----------------------------------------------------------------------------
sdInstall:
    ld hl,0
    add hl,sp
    ld (sdStack),hl
    ld a,(IO_SD_CTRL)
    or a
    jp m,sdMissing
    MXOS_CALL_REGS MXOS_DOS_FLUSH_VOLUME
    ret c
    call sdInit
    ld de,0
    call sdBoot
    ld hl,(boot+11)
    ld a,h
    cp 2
    jp nz,sdMbr
    ld a,l
    or a
    jp z,sdBpb
sdMbr:
    ; Первая запись MBR, тип FAT12 / FAT16 / FAT16 LBA.
    ld a,(boot+446+4)
    cp 1
    jp z,sdPartition
    cp 4
    jp z,sdPartition
    cp 6
    jp z,sdPartition
    cp 0Eh
    jp nz,sdFormat
sdPartition:
    ld hl,(boot+446+10)
    ld a,h
    or l
    jp nz,sdFormat
    ld hl,(boot+446+14)
    ld a,h
    or l
    jp nz,sdFormat
    ld hl,(boot+446+12)
    ld (limit),hl
    ld hl,(boot+446+8)
    ld a,h
    or l
    jp z,sdFormat
    ld (sdBase),hl
    ex de,hl
    call sdBoot
sdBpb:
    ld hl,(boot+11)
    ld a,h
    cp 2
    jp nz,sdFormat
    ld a,l
    or a
    jp nz,sdFormat
    ld hl,(boot+17)         ; Фиксированный корень обязателен.
    ld a,h
    or l
    jp z,sdFormat
    ld hl,(boot+22)
    ld a,h
    or l
    jp z,sdFormat
    ld hl,(boot+19)
    ld a,h
    or l
    jp nz,sdSize
    ld hl,(boot+34)
    ld a,h
    or l
    jp nz,sdFormat
    ld hl,(boot+32)
    ld a,h
    or l
    jp z,sdFormat
sdSize:
    ld (registration+DRIVER_INSTALL.blocks),hl
    ld (sdCount),hl
    ex de,hl
    ld hl,(limit)
    ld a,l
    sub e
    ld a,h
    sbc a,d
    jp c,sdFormat
    dec de
    ld hl,(sdBase)
    add hl,de
    jp c,sdFormat
    ld hl,registration
    MXOS_CALL_REGS MXOS_DOS_DRIVER_INSTALL
    ret
sdFormat:
    ld a,DOS_ERR_UNSUPPORTED
    scf
    ret

;----------------------------------------------------------------------------
; MXOS. Прочитать и проверить сигнатуру MBR или загрузочного сектора.
; вход: DE=абсолютный LBA, карта инициализирована, sdStack задан.
; выход: boot содержит сектор до следующего чтения, все регистры рабочие.
;   Отказ возвращает ошибку DOS непосредственно из установщика.
;----------------------------------------------------------------------------
sdBoot:
    ld a,SD_FAST+SD_SEL
    ld (IO_SD_CTRL),a
    call sdReadStart
    ld hl,boot
    call sdReadData
    call sdRelease
    ld hl,(boot+510)
    ld a,h
    cp 0AAh
    jp nz,sdBadBoot
    ld a,l
    cp 055h
    ret z
sdBadBoot:
    ld a,DOS_ERR_UNSUPPORTED
    jp sdFail

;----------------------------------------------------------------------------
; MXOS. Ввести SD в SPI при 250 кГц, согласовать адресацию и перейти на 2 МГц.
; вход: карта установлена, sdStack задан. Регистровых параметров нет.
; выход: sdMode записан в пакет службы. AF/BC/DE/HL рабочие. При отказе
;   CF=1/A=ошибка DOS сразу из установщика. Все ожидания ограничены.
;----------------------------------------------------------------------------
sdInit:
    xor a
    ld (IO_SD_CTRL),a
    ld b,10
sdClocks:
    call sdReceive
    dec b
    jp nz,sdClocks
    ld a,SD_SEL
    ld (IO_SD_CTRL),a
    ld bc,0
    ld de,0
    ld l,095h
    xor a
    call sdCommand
    cp 1
    jp nz,sdError
    ld a,8
    ld bc,0
    ld de,01AAh
    ld l,087h
    call sdCommand
    ; Emu80 4.0.575 отвечает 04h без idle и зависает на CMD55/CMD16.
    cp 4
    jp z,sdEmulator
    cp 5
    jp z,sdOld
    cp 1
    jp nz,sdError
    call sdReceive
    call sdReceive
    call sdReceive
    cp 1
    jp nz,sdError
    call sdReceive
    cp 0AAh
    jp nz,sdError
    ld a,040h
    ld (hcs),a
sdOld:
    ld hl,2048
sdActivate:
    push hl
    ld a,55
    call sdZeroCommand
    cp 2
    jp nc,sdError
    ld a,(hcs)
    ld b,a
    ld a,41
    call sdCommand
    pop hl
    or a
    jp z,sdOcr
    cp 1
    jp nz,sdError
    dec hl
    ld a,h
    or l
    jp nz,sdActivate
    jp sdError
sdOcr:
    ld a,58
    call sdZeroCommand
    or a
    jp nz,sdError
    call sdReceive
    ld b,a
    call sdReceive
    call sdReceive
    call sdReceive
    ld a,(hcs)
    and b
    ld a,SD_BLOCK
    jp nz,sdSetMode
    ld a,16
    ld bc,0
    ld de,512
    ld l,0FFh
    call sdCommand
    or a
    jp nz,sdError
    ld a,SD_BYTE
    jp sdSetMode
sdEmulator:
    ld a,1
    call sdZeroCommand
    or a
    jp nz,sdError
    ld a,SD_EMU
sdSetMode:
    ld (sdMode),a
    xor a
    ld (IO_SD_CTRL),a
    call sdReceive
    jp sdRelease

    INCLUDE "spi.inc"
    INCLUDE "../common/argNext.inc"
    INCLUDE "../common/driver-letter.inc"
hcs:         DB 0
limit:       DW 0FFFFh
registration:
    DB DRIVER_SERVICE_RELOC,SD_DRIVE,DRIVER_KIND_SD,9
    DW 0,0
    DB DISK_CAP_READ+DISK_CAP_WRITE+DISK_CAP_VERIFY,DISK_TECH_SD
    DW serviceImage,serviceEnd-serviceImage,description
description: DB "SDPVV",0,"SPI / PVV 512 B",0
serviceImage:
    INCBIN "SDPVVSVC.bin"
serviceEnd:
sdBase  = serviceImage+6
sdCount = sdBase+2
sdMode  = sdCount+2
boot:
    RELOCATE_END
IMAGE_BODY_SIZE  = $-driverBody
IMAGE_MEM_BEGIN  = 0
IMAGE_BSS_SIZE   = 512
IMAGE_MEM_END    = IMAGE_BODY_SIZE+IMAGE_BSS_SIZE
IMAGE_RELOC_KIND = 0
IMAGE_ALIGN_LOG2 = 0
    RELOCATE_TABLE driverBody
    END
