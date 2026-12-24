; Физический обмен выбранного диска. Обычный запрос переносит параметры;
; B=RAW_OP_PREPARE выдаёт точки в странице клиента для прямой серии.
dosRawIO:
    ld a,b
    cp RAW_OP_PREPARE
    jp z,dosRawPrepare
    cp 5
    jp nz,j_diskDriver
    push bc
    ld bc,j_diskDriver
    call dosVerify.diskWriteChecked
    pop bc
    ret nc
    jp dosSetError
    MODULE dosVerify
    DEFINE DWC_NO_ERROR_FLAG
    ; Буфер BPB свободен во время проверяющей записи. Он вмещает сектор D:.
    DEFINE DWC_READ_BUFFER DOS_CACHE_BOOT_ADDR
    DEFINE DWC_BLOCK_SIZE v_diskInfo.blockSize
    INCLUDE "../common/diskWriteChecked.inc"
    UNDEFINE DWC_BLOCK_SIZE
    UNDEFINE DWC_READ_BUFFER
    UNDEFINE DWC_NO_ERROR_FLAG
    ENDMODULE
krRaw:
    ld hl,(kdRegs)
    ld (kdClientObject),hl
    ld a,(kdRegs+5)
    cp RAW_OP_PREPARE
    jp z,krPrepareLocal
    cp 3
    jp z,krSize
    cp 0FFh
    jp z,krInfo
    cp 4
    jp z,krFlush
    cp 5
    jp z,krRawBuffer
    dec a
    cp 2
    jp nc,kdBad
krRawBuffer:
    call krBlockSize
    call kiRange
    jp c,kdBad
    call klEligible
    jp nz,krBuffered
    ld hl,klBlock
    ld (kdEntry),hl
    call kdInvoke
    call kdCapture
    call klGrant
    jp kdFinish
; Подготовить маршрут один раз, до запуска секторного цикла клиента.
krPrepareLocal:
    ld hl,dosRawPrepare
    ld (kdEntry),hl
    call kdInvoke
    call kdCapture
    jp kdFinish
krBuffered:
    ld a,(kdRegs+5)
    cp 2
    jp z,krRead
    ld de,KD_DATA
    call kdFetch
    jp c,kdBad
krRead:
    ; Используем тот же обработчик B=5 и буфер BPB, что и при вызове из DOS.
    ld hl,(v_diskInfo.blockSize)
    ld (krSectorSize),hl
    ld hl,dosRawIO
    jp krBufferedIO
; Flush не содержит указателей и не требует копирования буфера.
krFlush:
    ld hl,j_diskDriver
    ld (kdEntry),hl
    call kdInvoke
    call kdCapture
    jp kdFinish
krSize:
    call registrySize
    call kdCapture
    ld hl,v_diskInfo
    ld bc,DISK_INFO
    jp krStoreInfo
krInfo:
    call registryInfo
    call kdCapture
    ld hl,(kdRegs)
    ld bc,64
krStoreInfo:
    ; Адрес буфера задаёт клиент. При нуле достаточно регистрового ответа.
    ex de,hl
    ld hl,(kdClientObject)
    ld a,h
    or l
    jp z,kdRestorePointer
    ex de,hl
    call kdStore
    jp c,kdBad
    jp kdRestorePointer

;----------------------------------------------------------------------------
; MXOS
;
; Получить размер блока активного диска для ядра.
;
; вход:
;   v_diskInfo.blockSize содержит размер блока в байтах.
;
; выход:
;   bc = размер блока. af, de и hl сохранены.
;----------------------------------------------------------------------------

krBlockSize:
    push hl
    ld hl,(v_diskInfo.blockSize)
    ld b,h
    ld c,l
    pop hl
    ret

; Подтверждение в странице приложения: только FAR-дескриптор назначения.
; Переходник приложения копирует 32 байта на свой стек до вывода диалога.
ktConfirm:
    push hl
    ld hl,(ktHook)
    ld b,h
    ld c,l
    pop hl
ktCallConfirm:
    ld de,FILE_COPY_REQUEST.destination
    add hl,de
    ld (ktRegs),hl
    ld a,DOS_IO_PAGE
    ld (ktRegs+7),a
    ld a,(kdPage)
    ld hl,bankCallback
    ld de,ktRegs
    jp bankCallPacket

; Логический сектор: размер берётся из BPB текущего тома.
krSector:
    ld hl,(v_diskInfo.sectorSize)
    ld (krSectorSize),hl
    ld b,h
    ld c,l
    ld hl,(kdRegs)
    ld (kdClientObject),hl
    call kdRange
    jp c,kdBad
    call klEligible
    jp nz,krSectorBuffered
    ld hl,krSectorDirect
    ld (kdEntry),hl
    call kdInvoke
    call kdCapture
    jp kdFinish
krSectorBuffered:
    ld a,(kdRegs+5)
    cp 1
    jp nz,krSectorRead
    ld de,KD_DATA
    call kdFetch
    jp c,kdBad
krSectorRead:
    ld hl,logicalSectorIO
;----------------------------------------------------------------------------
; MXOS. Выполнить физический или логический обмен между DOS и клиентом.
; вход: HL — обработчик, kdRegs — запрос, krSectorSize — байты (128..512),
;   KD_DATA содержит данные записи, kdClientObject — исходный адрес клиента.
; выход: CF/A и регистры обработчика, HL клиента восстановлен. После успешного
;   чтения блок скопирован клиенту, KD_DATA свободен. При ошибке копии нет.
;----------------------------------------------------------------------------
krBufferedIO:
    ld (kdEntry),hl
    ld hl,KD_DATA
    ld (kdRegs),hl
    call kdInvoke
    call kdCapture
    ld a,(kdRegs+6)
    and 1
    jp nz,kdRestorePointer
    ld a,(kdRegs+5)
    cp 2
    jp nz,kdRestorePointer
    ld hl,(krSectorSize)
    ld b,h
    ld c,l
    ld hl,(kdClientObject)
    ex de,hl
    ld hl,KD_DATA
    call kdStore
    jp c,kdBad
    jp kdRestorePointer
; Полный логический сектор может состоять из нескольких физических блоков.
krSectorDirect:
    ld a,b
    dec a
    cp 2
    jp nc,blockArgument
    push hl
    ld hl,(v_logicalCapacity)
    call cmp_hl_de
    pop hl
    jp c,blockArgument
    jp z,blockArgument
    ld a,1
    ld (ksDirect),a
    call ksSector
    push af
    xor a
    ld (ksDirect),a
    pop af
    ret
