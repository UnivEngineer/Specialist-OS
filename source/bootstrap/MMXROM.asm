; Сменный резидент C: для MX2/MMX. B=2 читает сектор DE в буфер HL,
; B=3 возвращает ёмкость, B=FFh возвращает возможности. CF=1 при ошибке.
    INCLUDE "../common/system.inc"
    INCLUDE "bios-copy-imports.inc"
    ORG 0
    RELOCATE_START
Driver:
    ld a,b
    cp 2
    jp z,read
    cp 3
    jp z,size
    inc a
    jp z,info
    ld a,1
    ld (bios_upper.diskWriteErr),a
    scf
    ret
size:
    ld hl,(romBlocks)
    ld (romInfo+DISK_INFO.totalSectors),hl
    ex de,hl
    ld hl,romInfo
    ld bc,0
    or a
    ret
info:
    ld bc,DISK_TECH_MX_SYSTEM_ROM*256+DISK_CAP_READ
    ld hl,0
    or a
    ret
read:
    push hl
    ld hl,(romBlocks)
    ld a,d
    cp h
    jp c,.rangeOk
    jp nz,.rangeError
    ld a,e
    cp l
    jp c,.rangeOk
.rangeError:
    pop hl
    ld a,DOS_ERR_ARGUMENT
    scf
    ret
.rangeOk:
    pop hl
    push hl
    push bc
    push de
    ld c,0
    IF ROM_64K == 0
            jp      romBankRead
    ENDIF

    IF ROM_64K
            ; Том от 128 КБ использует линейные MX-банки, а не STD-половину MX2.
            ld      a, (romBlocks + 1)
            cp      2
            jp nc,  romBankRead
            ld      a, 080h
            xor     e
            jp m,   romMXRead

            ld      d, a
            ld      e, 0
            inc     de
            inc     de
            inc     de
            inc     de

            xor     a
            ld      (IO_MX2_STD), a
            ld      a, h
            or      a
            jp p,   romStdReadLow
            ; В STD F000h–F7FFh отображаются устройства, а не RAM.
            ; Сектор EF00h ещё помещается целиком; EF01h уже пересекает границу.
            cp      0EFh
            jp c,   romStdCheckEnd
            jp nz,  romStdReadLow
            ld      a, l
            or      a
            jp nz,  romStdReadLow
romStdCheckEnd:
            ; Последний STD-сектор неполон: 7F04h..8003h. Сохраняем
            ; прежнее побайтовое поведение и на границе отображения.
            ld      a, d
            cp      07Fh
            jp nz,  romStdMappedRead
romStdReadLow:
            xor     a
romStdReadLoop:
            ld      (IO_PAGE_STD), a
            ld      a, (de)
            ld      (IO_PAGE_RAM-800h), a
            ld      (hl), a
            inc     hl
            inc     de
            ld      a, 4
            cp      e
            jp nz,  romStdReadLoop

romStdReadExit:
            ld      a, COLOR_BIOS
            ld      (IO_MX2_STD), a
            jp      readDone
    ENDIF

; Линейный ROM/flash до 512 КБ: банк = DE >> 7, адрес = (E & 7Fh) << 8.
; 14 байт, 57 тактов настройки; горячий цикл ниже остаётся общим.
romBankRead:
            ld      a, e
            add     a, a              ; CF = бит 7 младшего байта сектора
            ld      a, d
            rla
            ld      c, a              ; D0-D3 номера 32-КБ банка для FFFEh
            ld      a, e
            and     07Fh
            ld      d, a
            ld      e, 0
            jp      romMXReadBuffer

romMXRead:
            ld      d, e
            ld      e, 0
romMXReadBuffer:
            ld      a, h
            or      a
            jp m,   romMappedRead
            jp      romBufferedRead

; Верхнее назначение: HL>=8000h, DE=ROM-адрес, C=MX-банк.
; Стек и резидент остаются доступны выше окна ROM.
romMappedRead:
            ld      a, c
            ld      (IO_PAGE_ROM), a
            call    romCopySector
            ld      (IO_PAGE_RAM), a
            jp      readDone

; Нижнее назначение: C=ROM-банк. Общий секторный буфер только в MAIN.
romBufferedRead:
            push    hl
            ld      hl, BIOS_DISK_BUFFER
            ld      a, c
            ld      (IO_PAGE_ROM), a
            call    romCopySector
            ld      (IO_PAGE_RAM), a
            pop     de
            ld      hl, BIOS_DISK_BUFFER
            ld      bc, 256
            call    bios_copyForward
            jp      readDone

    IF ROM_64K
romStdMappedRead:
            xor     a
            ld      (IO_PAGE_STD), a
            call    romCopySector
            ld      (IO_PAGE_RAM-800h), a
            jp      romStdReadExit
    ENDIF

; Вход HL=верхнее назначение, DE=источник; длина ровно 256 байт.
; AF/BC/DE/HL и флаги разрушены. Маппер восстанавливает вызывающий.
; Области не пересекаются: используем прямой вход без выбора направления.
romCopySector:
            ex      de, hl
            ld      bc, 256
            jp      bios_copyForward

readDone:
    pop de
    pop bc
    pop hl
    or a
    ret
driverEnd:
    RELOCATE_END
    RELOCATE_TABLE Driver
    END
