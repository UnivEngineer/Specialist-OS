; Резидент SDPVV. Первые пять байтов кода заполняет установщик.
    INCLUDE "../../sdk/asm/mxos.inc"
    INCLUDE "../../sdk/asm/hardware/spec_mx.inc"
    ORG 0
    DW serviceEnd-serviceStart, sdTransfer-serviceStart, (tableEnd-tableStart)/2
    DISP 0
    RELOCATE_START
serviceStart:
sdBase:  DW 0
sdCount: DW 0
sdMode:  DB 0

;----------------------------------------------------------------------------
; MXOS. Обменять сектор раздела SD через шинный контроллер PVV.
; вход: банк DOS, B=1 запись, 2 чтение, 4 синхронизация. DE=LBA раздела
;   от 0 до sdCount-1, HL=буфер 512 байт до возврата, выравнивание любое.
; выход: CF=0/A=0 после завершения, отложенных записей нет. CF=1/A=ошибка
;   DOS, блок мог перейти частично. BC/DE/HL и прочие флаги рабочие.
;----------------------------------------------------------------------------
sdTransfer:
    push hl
    ld hl,2
    add hl,sp
    ld (sdStack),hl
    pop hl
    ld a,b
    cp 4
    jp z,sdSuccess
    dec a
    cp 2
    jp nc,sdArgument
    push hl
    ld hl,(sdCount)
    ld a,d
    cp h
    jp c,sdInRange
    jp nz,sdArgument
    ld a,e
    cp l
    jp nc,sdArgument
sdInRange:
    ld hl,(sdBase)
    add hl,de
    jp c,sdArgument
    ex de,hl
    ld a,(IO_SD_CTRL)
    or a
    jp m,sdMissing
    ld a,b
    dec a
    jp z,sdWrite
    ld a,SD_FAST+SD_SEL+SD_READ
    ld (IO_SD_CTRL),a
    call sdReadStart
    pop hl
    call sdReadData
sdDone:
    call sdRelease
sdSuccess:
    xor a
    ret
sdArgument:
    ld a,DOS_ERR_ARGUMENT
    jp sdFail

    INCLUDE "spi.inc"

sdWrite:
    ld a,SD_FAST+SD_SEL+SD_WRITE
    ld (IO_SD_CTRL),a
    ld a,24
    call sdBlockCmd
    call sdReceive
    pop hl
    call sdWriteData
    ld a,(sdMode)
    or a
    ; В Emu80 4.0.575 сектор записан после CRC. Токена и CMD13 у модели нет.
    jp z,sdDone
    call sdReceive
    and 01Fh
    cp 5
    jp nz,sdError
    ld bc,0
sdBusy:
    call sdReceive
    cp 0FFh
    jp z,sdWriteStatus
    dec bc
    ld a,b
    or c
    jp nz,sdBusy
    jp sdError
sdWriteStatus:
    ; После снятия BUSY карта сообщает ошибки программирования в R2.
    ; Повторное чтение данных запрашивает DOS только в режиме проверки.
    ld a,13
    call sdZeroCommand
    ld d,a
    call sdReceive
    or d
    jp nz,sdError
    jp sdDone

;----------------------------------------------------------------------------
; MXOS. Передать FEh, сектор и два байта CRC.
; вход: HL=буфер 512 байт в DOS, выравнивание любое. Карта выбрана,
;   CMD24 принят, пауза перед FEh выдержана, sdStack задан.
; выход: HL за буфером, AF/BC/DE рабочие. Ответ карты читает sdWrite.
;   При ошибке обмена передача прерывается через sdFail.
;----------------------------------------------------------------------------
sdWriteData:
    ld a,0FEh
    call sdDataStart
    jp p,sdWriteSlow
sdWriteLoop:
    ; Между записями DATA минимум 19 тактов, включая переход DE через xxFFh.
    DUP SD_GROUP
    ld a,(de)
    ld (hl),a
    inc de
    EDUP
    dec b
    jp nz,sdWriteLoop
sdWriteCrc:
    call sdDataEnd
    jp sdReceive
sdWriteSlow:
    call sdWait
    ld bc,2
sdWriteWait:
    ld a,(de)
    call sdByte
    inc de
    dec b
    jp nz,sdWriteWait
    dec c
    jp nz,sdWriteWait
    jp sdWriteCrc
serviceEnd:
    RELOCATE_END
    ENT
tableStart:
    RELOCATE_TABLE serviceStart
tableEnd:
    END
