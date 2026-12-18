;----------------------------------------------------------------------------
; MXOS
;
; Передать один сектор DD между ВГ93 и буфером текущего банка.
; вход: b=1 для записи, 2 для чтения, 4 для flush, de=LBA 0..1439,
;   hl=буфер 512 байт с любым выравниванием, доступный до возврата.
;   В резиденте A=0 или 1, ранний загрузчик MX всегда читает привод 0.
; выход: cf=0, a=0 — обмен завершён, отложенной записи нет. При cf=1
;   a=ошибка DOS, для NOT READY — DOS_ERR_NO_MEDIA, данные могли перейти
;   частично. Остальные флаги, bc/de/hl разрушены, их сохраняет diskDriver.
;----------------------------------------------------------------------------
fdTransfer:
    IFDEF FDD_TWO_DRIVES
    cp 2
    jp nc,fdArgument
    ld c,a
    ENDIF
    ld a,b
    cp 4
    jp z,fdSuccess           ; Контроллер завершает запись синхронно.
    dec a
    cp 2
    jp nc,fdArgument
    IFNDEF FDD_TWO_DRIVES
    or a                     ; Ранний загрузчик MX может только читать.
    jp z,fdArgument
    ENDIF
    ld a,d
    cp 5
    jp c,fdRangeOk
    jp nz,fdArgument
    ld a,e
    cp 0A0h                  ; Исключающая граница 05A0h = 1440.
    jp nc,fdArgument
fdRangeOk:
    push bc
    push hl
    ex de,hl
    ; По восемь цилиндров за шаг. После заёма остаток 0..143
    ; восстанавливается по одному младшему байту.
    ld de,-144
    ld b,0
fdOctet:
    add hl,de
    jp nc,fdRemainder
    ld a,b
    add a,8
    ld b,a
    jp fdOctet
fdRemainder:
    ld a,l
    add a,144
fdCylinder:
    sub 18
    jp c,fdHead
    inc b
    jp fdCylinder
fdHead:
    add a,18
    IFDEF FDD_TWO_DRIVES
    ld hl,fdTracks
    ld d,a
    ld a,c
    ld (IO_FDD_DRIVE),a
    add a,a
    ld e,a                   ; E = 2 * привод, флаг Z выбирает его дорожку.
    jp z,fdTrackSlot
    inc hl
fdTrackSlot:
    ld (fdForget+1),hl       ; При ошибке сбрасываем только этот механизм.
    ld c,d
    xor a
    ELSE
    ld c,a
    xor a
    ld e,a
    ld (IO_FDD_DRIVE),a
    ENDIF
    ld (IO_FDD_DENSITY),a
    ld a,c
    cp 9
    ld a,0
    jp c,fdSelectSide
    ld a,c
    sub 9
    ld c,a
    ld a,1
fdSelectSide:
    ld (IO_FDD_SIDE),a
    add a,e
    ld d,a                   ; D = 2 * привод + сторона.
    ld e,084h                ; По умолчанию ждём установку головки.
    ; После сброса регистр дорожки может не совпадать с положением головки.
    IFDEF FDD_TWO_DRIVES
    ld a,(hl)                ; Храним цилиндр + 1, ноль означает неизвестный.
    or a
    jp z,fdRestore
    dec a
    ld (IO_FDD_TRACK),a      ; Оба привода используют один регистр ВГ93.
    jp fdSeek
fdTracks:
    DB 0,0
fdRestore:
    ELSE
fdTrackKnown:
    ld a,0
    or a
    jp nz,fdSeek
    ENDIF
    ld a,009h                ; RESTORE, загрузка головки, шаг 12 мс.
    call fdPosition
    jp c,fdPositionFailed
    IFNDEF FDD_TWO_DRIVES
    ld a,1
    ld (fdTrackKnown+1),a
    ENDIF
    jp fdCheckTrack
fdSeek:
    ld a,(IO_FDD_TRACK)
    cp b
    jp nz,fdMove
    ; Быстрый переход разрешён только на той же поверхности без SEEK.
    ; C = R-1, поэтому предыдущее значение R должно совпасть с C.
    ld a,(fdLastSurface)
    cp d
    jp nz,fdSector
    ld a,c
    or a
    jp z,fdSector
    ld hl,IO_FDD_SECTOR
    cp (hl)
    jp nz,fdSector
    inc (hl)
    ld e,080h
    jp fdCommand
fdLastSurface:
    DB 0FFh
fdCheckTrack:
    ld a,(IO_FDD_TRACK)
    cp b
    jp z,fdMarkTrack
fdMove:
    ld a,b
    ld (IO_FDD_DATA),a
    ld a,019h                ; SEEK, загрузка головки, шаг 12 мс.
    call fdPosition
    jp c,fdPositionFailed
fdMarkTrack:
    IFDEF FDD_TWO_DRIVES
    ld (hl),b
    inc (hl)
    ENDIF
fdSector:
    ld a,c
    inc a                    ; В ID сектора нумерация с 1.
    ld (IO_FDD_SECTOR),a
fdCommand:
    ld a,d
    ld (fdLastSurface),a     ; Ошибка команды сбросит признак продолжения.
    ld a,e
    pop hl
    pop bc
    IFDEF FDD_TWO_DRIVES
    dec b
    jp z,fdWriteCommand
    ENDIF
    push hl
    ld hl,IO_FDD_CMD
    ld (hl),a                ; READ SECTOR, 80h или 84h.
    ld de,IO_FDD_DATA
    ld bc,0
    ld a,3                   ; BUSY + DRQ у готового к чтению сектора.
fdReadWait:
    ; Два опроса на отсчёт дают около 1,6 с на 2 МГц (8 оборотов дискеты).
    DUP 2
    cp (hl)
    jp z,fdReadFirst
    EDUP
    dec c
    jp nz,fdReadWait
    cp (hl)                  ; При C=0 не прибавляем CP C к длинному пути.
    jp z,fdReadFirst
    ld c,(hl)                ; На обороте счётчика проверяем и ошибки.
    cp c
    jp z,fdReadFirst
    cp (hl)                  ; Ограничиваем паузу в опросе при C=0.
    jp z,fdReadFirst
    dec c                    ; Статус 01h (ещё BUSY) возвращает C в ноль.
    jp nz,fdReadFailed
    cp (hl)
    jp z,fdReadFirst
    dec b
    jp nz,fdReadWait
    pop hl
    jp fdAbort
fdReadFailed:
    ld a,c
    inc a                    ; Восстановить статус для кода ошибки DOS.
    pop hl
    rrca
    jp nc,fdEarlyEnd
    rlca
    jp fdForceInterrupt
fdReadFirst:
    ld a,(de)                ; DRQ уже выставлен, сразу забираем первый байт.
    pop hl
    ld (hl),a
    ld a,l
    or a                     ; Z сохраняется до приёма второго байта.
    inc hl
    ld bc,IO_FDD_REQ
    ld (bc),a
    ld a,(de)
    ld (hl),a
    inc hl
    jp z,fdReadPair
    ld bc,0FE02h             ; Произвольный адрес, осталось 254 + 256.
fdReadUnaligned:
    ld (IO_FDD_REQ),a
    ld a,(de)
    ld (hl),a
    inc hl
    dec b
    jp nz,fdReadUnaligned
    dec c
    jp nz,fdReadUnaligned
    jp fdFinish
fdReadLo:
    DUP 2
    ld (bc),a
    ld a,(de)
    ld (hl),a
    inc l
    EDUP
fdReadPair:
    ; После двух первых байтов дочитываем четвёрку, затем ещё 63.
    DUP 2
    ld (bc),a
    ld a,(de)
    ld (hl),a
    inc l
    EDUP
    jp nz,fdReadLo
    ld (bc),a
    ld a,(de)                ; Сначала принять байт 257, затем сменить H.
    inc h
    ld (hl),a
    inc l
fdReadHi:
    DUP 3                    ; Осталось ровно 85 троек.
    ld (bc),a
    ld a,(de)
    ld (hl),a
    inc l
    EDUP
    jp nz,fdReadHi
    IFDEF FDD_TWO_DRIVES
    jp fdFinish
fdWriteCommand:
    or 020h                  ; WRITE SECTOR, A0h или A4h.
    ld (IO_FDD_CMD),a
    ld de,IO_FDD_DATA
    call fdWaitWriteDrq
    ret c
    ld a,l
    or a
    jp z,fdWriteAligned
    ld bc,2
fdWriteUnaligned:
    ld a,(hl)
    ld (IO_FDD_REQ),a
    ld (de),a
    inc hl
    dec b
    jp nz,fdWriteUnaligned
    dec c
    jp nz,fdWriteUnaligned
    jp fdFinish
fdWriteAligned:
    ld bc,IO_FDD_REQ
fdWriteLo:
    DUP 3
    ld a,(hl)
    ld (bc),a
    ld (de),a
    inc l
    EDUP
    ld a,(hl)
    inc l                    ; Переносим 5 тактов перед выдачей байта 256.
    ld (bc),a
    ld (de),a
    jp nz,fdWriteLo
    inc h
fdWriteHi:
    DUP 4
    ld a,(hl)
    ld (bc),a
    ld (de),a
    inc l
    EDUP
    jp nz,fdWriteHi
    ENDIF
fdFinish:
    call fdWaitIdle
    ret c
    and 0FCh                 ; NOT READY, WP, fault, RNF, CRC, lost data.
    jp nz,fdStatusError
fdSuccess:
    xor a
    ret
fdPositionFailed:
    pop hl
    pop bc
    ret
fdArgument:
    ld a,DOS_ERR_ARGUMENT
    scf
    ret

;----------------------------------------------------------------------------
; MXOS
;
; Выполнить RESTORE/SEEK. Ожидание ограничено, в том числе без носителя.
; вход: a=команда типа I; для SEEK номер дорожки уже в регистре данных.
; выход: cf/a — статус. bc, de, hl сохранены.
;----------------------------------------------------------------------------
fdPosition:
    ld (IO_FDD_CMD),a
    nop
    nop
    call fdWaitIdle
    ret c
    and 098h                 ; Дорожка 0 и загруженная головка — обычные биты.
    ret z
    jp fdStatusError

;----------------------------------------------------------------------------
; MXOS
;
; Дождаться первого DRQ записи перед включением побайтной синхронизации.
; вход: выдана команда WRITE SECTOR.
; выход: cf=0 — DRQ; cf=1, a=ошибка DOS. bc разрушается, de и hl сохранены.
;----------------------------------------------------------------------------
    IFDEF FDD_TWO_DRIVES
fdWaitWriteDrq:
    ld bc,0
fdWaitDrq:
    ld a,(IO_FDD_CMD)
    or a
    jp m,fdStatusError
    rrca
    jp nc,fdEarlyEnd
    rrca
    jp c,fdSuccess
    dec bc
    ld a,b
    or c
    jp nz,fdWaitDrq
    jp fdAbort
    ENDIF
fdEarlyEnd:
    rlca
    jp fdStatusError

;----------------------------------------------------------------------------
; MXOS
;
; Дождаться сброса BUSY или прервать зависшую команду ВГ93.
; вход: команда уже записана; первый опрос после задержки принятия команды.
; выход: cf=0, a=статус ВГ93; cf=1, a=No media при NOT READY или I/O при тайм-ауте.
;   bc, de, hl сохранены.
;----------------------------------------------------------------------------
fdWaitIdle:
    push bc
    ld bc,0
fdBusy:
    ld a,(IO_FDD_CMD)
    or a
    jp m,fdUnready
    rrca
    jp nc,fdIdle
    dec bc
    ld a,b
    or c
    jp nz,fdBusy
    pop bc
fdAbort:
    ld a,(IO_FDD_CMD)
    and 080h
fdForceInterrupt:
    push af
    ld a,0D0h
    ld (IO_FDD_CMD),a
    pop af
fdStatusError:
    push af
    ld a,0FFh
    ld (fdLastSurface),a
    xor a
    IFDEF FDD_TWO_DRIVES
fdForget:
    ld (fdTracks),a
    ELSE
    ld (fdTrackKnown+1),a
    ENDIF
    pop af
    or a
    jp m,fdNoMedia
    and 040h
    ld a,DOS_ERR_IO
    jp z,fdError
    ld a,DOS_ERR_WRITE_PROTECTED
fdError:
    scf
    ret
fdUnready:
    pop bc
    jp fdStatusError
fdNoMedia:
    ld a,DOS_ERR_NO_MEDIA
    jp fdError
fdIdle:
    rlca
    pop bc
    or a
    ret
