; Открытые файлы: A=FILE_OP_*, HL=FILE_HANDLE в памяти вызывающего.
; Все параметры и результаты, кроме CF/A, находятся в структуре.
; AF/BC/DE/HL разрушены. Нереентерабельно; активным остаётся диск файла.

;----------------------------------------------------------------------------
; MXOS
;
; Выполнить операцию открытия, ввода-вывода, позиционирования или закрытия файла.
;
; вход:
;   a = FILE_OP_*, hl = доступный для записи FILE_HANDLE. Поля режима, буфера и длины
;   задаёт вызывающий. Внутренний вход работает с локальной структурой и выбранным для
;   файла томом.
;
; выход:
;   cf = 1 при ошибке, a = статус операции. Состояние курсора и объём фактического
;   обмена находятся в структуре. Активным остаётся диск файла, af, bc, de и hl
;   рабочие. Повторный вход во время операции не допускается.
;----------------------------------------------------------------------------

fileHandle:
            ld (v_handleOp),a
            ld (v_handle),hl
            ld bc,FILE_HANDLE
            call streamBufferRange
            jp nc,handleRangeOk
            ; Недопустимый объект не трогаем даже ради записи кода ошибки.
            ld a,(v_dosError)
            scf
            ret
handleRangeOk:
            xor a
            ld (v_dosError),a
            ld (fatWriteError),a
            ld hl,0
            ld (v_handleNew),hl
            ld a,(v_handleOp)
            cp FILE_OP_OPTIONS
            jp z,handleOptions
            ld a,(v_handleOp)
            cp FILE_OP_OPEN_PATH
            jp nz,handleShortName
            ld a,FH_STATE
            call handleField
            ld a,(hl)
            cp 046h
            jp z,handleArgument
            ; A path is parsed once, in DOS. Keep the resolved parent while
            ; opening; the handle remembers the exact directory entry.
            ld a,FH_BUFFER
            call handleField
            ld e,(hl)
            inc hl
            ld d,(hl)
            ex de,hl
            push hl
            ld hl,(v_handle)
            ex de,hl
            pop hl
            call fileNamePrepare
            jp c,handleExit
            ld a,(v_drive)
            ld hl,(v_handle)
            ld de,FH_DRIVE
            add hl,de
            ld (hl),a
            xor a
            ld (v_handleOp),a
            jp handleVolumeReady
handleShortName:
            ld a,FH_DRIVE
            call handleField
            ld a,(hl)
            call fileChangeDrive
            jp c,handleExit
handleVolumeReady:
            ld a,(v_handleOp)
            cp FILE_OP_OPEN_AT
            jp nz,handleOpenContextReady
            ld hl,(v_handle)
            ld de,FH_SEEK
            add hl,de
            ld e,(hl)
            inc hl
            ld d,(hl)
            ld a,d
            or e
            call nz,fatCheckCluster
            jp c,handleExit
            ex de,hl
            ld (v_directory),hl
            xor a
            ld (v_handleOp),a
handleOpenContextReady:
            ld a,(v_handleOp)
            or a
            jp z,handleOpen
            cp FILE_OP_CLOSE+1
            jp nc,handleArgument
            ld a,FH_STATE
            call handleField
            ld a,(hl)
            cp 046h
            jp nz,handleArgument
            ld a,(v_handleOp)
            dec a
            jp z,handleRead
            dec a
            jp z,handleWrite
            dec a
            jp z,handleSeek
            call handleFlush
            jp c,handleExit
            ld a,(v_handleOp)
            cp FILE_OP_CLOSE
            jp nz,handleSuccess
            ld a,FH_STATE
            call handleField
            ld (hl),0
handleSuccess:
            or a
            jp handleExit

;----------------------------------------------------------------------------
; MXOS
;
; Найти поле текущего FILE_HANDLE по байтовому смещению.
;
; вход:
;   a = смещение внутри FILE_HANDLE, v_handle указывает на начало структуры.
;
; выход:
;   hl = адрес поля. bc, de и a сохранены. cf определяется сложением адресов.
;----------------------------------------------------------------------------

handleField:
            push de
            ld hl,(v_handle)
            ld e,a
            ld d,0
            add hl,de
            pop de
            ret
handleArgument:
            call blockArgument
handleExit:
            call c,dosIoError
            ld a,(v_dosError)
            or a
            ret z
            push af
            call handleRollback
            ld a,FH_ERROR
            call handleField
            pop af
            ld (hl),a
            ld (v_dosError),a
            scf
            ret
handleDenied:
            ld a,DOS_ERR_ACCESS
            call dosSetError
            jp handleExit

handleOpen:
            ld a,FH_STATE
            call handleField
            ld a,(hl)
            cp 046h
            jp z,handleArgument
            ld a,FH_MODE
            call handleField
            ld a,(hl)
            and 080h
            jp nz,handleArgument
            ld a,(hl)
            and 3
            jp z,handleArgument
            ld a,(hl)
            and FILE_MODE_WRITE
            jp nz,handleOpenModeOk
            ld a,(hl)
            and 07Ch
            jp nz,handleArgument
handleOpenModeOk:
            call handleCheckMode
            jp c,handleExit
            ld a,FH_ALLOC_SEED
            call handleField
            ld (hl),0E1h
            inc hl
            ld (hl),0ACh
            ld a,FH_STATE
            call handleField
            ld (hl),0
            inc hl
            ld (hl),0
            inc hl
            ld (hl),0
            ld hl,(v_handle)
            call fileFind
            jp nc,handleOpenFound
            ld a,(v_dosError)
            cp DOS_ERR_NOT_FOUND
            jp nz,handleExit
            ld a,FH_MODE
            call handleField
            ld a,(hl)
            and FILE_MODE_CREATE
            jp z,handleExit
            jp handleCreate
handleOpenFound:
            ld a,FH_MODE
            call handleField
            ld a,(hl)
            and FILE_MODE_WRITE
            jp z,handleOpenCopy
            ld a,(v_tmpFileDescr+FILE_DESCRIPTOR.attrib)
            and 1
            jp nz,handleDenied
            ld a,(hl)
            and FILE_MODE_TRUNCATE
            jp z,handleOpenCopy
;----------------------------------------------------------------------------
; MXOS
;
; Создать или обнулить запись файла, уведомив кэш каталогов.
;
; вход:
;   v_handle указывает на локальный FILE_HANDLE с готовым именем 8.3.
;   v_drive и v_directory задают родительский каталог.
;
; выход:
;   Как у fileHandle для OPEN. Счётчик изменений диска обновлён перед записью,
;   поскольку создание или замена могут завершиться частично.
;----------------------------------------------------------------------------
handleCreate:
            ; Имя уже подготовлено вызывающим: 11 байт 8.3 без преобразования KOI.
            ld a,11
            call handleField
            ex de,hl
            ld b,21
            xor a
            call memset_de_a_b
            ld hl,(v_handle)
            call cliChanged
            call fatFileCreatePrepare
            jp c,handleExit
            ld hl,(v_handle)
            call fileFind
            jp c,handleExit
handleOpenCopy:
            ; fileFind уже проверил старшее слово номера кластера.
            ld hl,(v_handle)
            ld de,v_tmpFileDescr
            call copyDescriptor
            ld a,FH_DIR_SECTOR
            call handleField
            ex de,hl
            ld hl,(v_cachedSector)
            ex de,hl
            ld (hl),e
            inc hl
            ld (hl),d
            inc hl
            ex de,hl
            ld hl,(v_cachedDescrOffset)
            ex de,hl
            ld (hl),e
            inc hl
            ld (hl),d
            ld a,FH_POSITION
            call handleField
            ex de,hl
            ld b,8
            xor a
            call memset_de_a_b
            ld a,FH_VALID
            call handleField
            ld (hl),0
            ld a,FH_STATE
            call handleField
            ld (hl),046h
            xor a
            ld (v_dosError),a
            jp handleExit

handleRead:
            ld b,FILE_MODE_READ
            jp handleIO
handleWrite:
            ld b,FILE_MODE_WRITE
handleIO:
    IFDEF BANKED_DOS_BUILD
            ; Маршрутизатор отличает отказ до начала I/O от частичного обмена.
            ld a,1
            ld (kdIOStarted),a
    ENDIF
            push bc
            ld a,FH_COUNT
            call handleLoadWord
            ld (v_handleLeft),hl
            ld a,FH_COUNT
            call handleField
            ld (hl),0
            inc hl
            ld (hl),0
            pop bc
            ld a,FH_MODE
            call handleField
            ld a,(hl)
            and b
            jp z,handleDenied
            ld hl,(v_handleLeft)
            ld b,h
            ld c,l
            ld a,FH_BUFFER
            call handleLoadWord
            ld (v_handleBuffer),hl
    IFDEF BANKED_DOS_BUILD
            ; NEAR клиента и пересечение с FILE_HANDLE проверены в kdHandleIO.
            ; KD_DATA здесь лишь локальная заглушка, не буфер всего запроса.
            ld a,(kdFarActive)
            or a
            jp nz,handleBufferOk
    ENDIF
            call streamBufferRange
            jp c,handleExit
            ; Пересечение буфера с дескриптором запрещено.
            push hl
            ld hl,(v_handle)
            ex de,hl
            pop hl
            add hl,bc
            call cmp_hl_de
            jp c,handleBufferOk
            jp z,handleBufferOk
            ld a,FILE_HANDLE
            call handleField
            ex de,hl
            ld hl,(v_handleBuffer)
            call cmp_hl_de
            jp c,handleArgument
handleBufferOk:
            call handleWritePolicy
            jp c,handleExit
            ld hl,(v_handleLeft)
            ld a,h
            or l
            jp z,handleExit
            xor a
            ld (v_handleEOF),a
            ld a,(v_handleOp)
            cp FILE_OP_WRITE
            jp nz,handleReadLimit
            ld a,FH_MODE
            call handleField
            ld a,(hl)
            and FILE_MODE_APPEND
            jp z,handleReadLimit
            ; Каждый append пишет в конец, независимо от предшествующего seek.
            ld a,FILE_DESCRIPTOR.size
            call handleField
            ex de,hl
            ld a,FH_POSITION
            call handleField
            call handleCopy4
            ld a,FH_VALID
            call handleField
            ld (hl),0
handleReadLimit:
            ld hl,(v_handleLeft)
            ld a,h
            or l
            jp z,handleIOEnd
            ld a,(v_handleOp)
            cp FILE_OP_WRITE
            jp z,handleIOLoop
            ; Только чтению нужна разность size-position перед обменом.
            ld a,FH_POSITION
            call handleField
            ex de,hl
            ld a,FILE_DESCRIPTOR.size
            call handleField
            call handleDifference
            jp c,handleEOF
            ld hl,(v_handleDelta+2)
            ex de,hl
            ld hl,(v_handleDelta)
            ld a,d
            or e
            jp nz,handleReadCountOk
            ld a,h
            or l
            jp z,handleEOF
            ex de,hl
            ld hl,(v_handleLeft)
            call cmp_hl_de
            jp c,handleReadCountOk
            jp z,handleReadCountOk
            ld a,1
            ld (v_handleEOF),a
            ex de,hl
            ld (v_handleLeft),hl
handleReadCountOk:
; EOF ограничивает весь READ один раз; внутри запроса меняется только остаток.
handleIOLoop:
            ld hl,(v_handleLeft)
            ld a,h
            or l
            jp z,handleIOEnd
handleWritePosition:
            call handleLocate
            jp c,handleExit
handleTransfer:
            ld a,FH_CURSOR
            call handleLoadWord
            push hl
            ld a,FH_PREVIOUS
            call handleField
            pop de
            ld (hl),e
            inc hl
            ld (hl),d
            ex de,hl
            ld (v_streamPrevious),hl
            ; Поток сам готовит/выделяет цепочку пачками до физического обмена.
            ld hl,(v_handleLeft)
handleChunkReady:
            ld (v_handleChunk),hl
            ld b,h
            ld c,l
            ld a,FH_CURSOR+2
            call handleLoadWord
            ld (v_streamOffset),hl
            ld a,FH_CURSOR
            call handleLoadWord
            ex de,hl
            ld hl,(v_handleBuffer)
            ld a,(v_handleOp)
            xor 3                 ; FILE_OP_READ=1 -> 2, WRITE=2 -> 1.
            ; Буфер/объект проверены один раз на весь запрос: повторная
            ; проверка публичного FileStream для каждого кластера не нужна.
            push af
            ld a,(v_handleOp)
            dec a
            ld (v_streamFileWrite),a
            ld a,(v_handleChecked)
            ld (v_streamChecked),a
            pop af
            call fatStream
            push af
            xor a
            ld (v_streamChecked),a
            ld (v_streamFileWrite),a
            ld (v_handleBuffer),hl
            ld a,FH_CURSOR
            call handleStoreWord
            ld hl,(v_streamPrevious)
            ex de,hl
            ld a,FH_PREVIOUS
            call handleStoreWord
            ld hl,(v_streamOffset)
            ex de,hl
            ld a,FH_CURSOR+2
            call handleStoreWord
            ld hl,(v_streamRemaining)
            ex de,hl
            ld hl,(v_handleChunk)
            call sub_hl_de
            ld b,h
            ld c,l
            ld (v_handleDone),hl
            ld a,b
            or c
            jp z,handleNoCommit
            pop af
            push af
            call c,handleTrimPending
            push hl
            ld hl,0
            ld (v_handleNew),hl
            pop hl
handleNoCommit:
            ; Обновляем позицию и число байтов даже при частичном отказе.
            ld a,FH_POSITION
            call handleField
            call handleAddCount
            ld a,FH_COUNT
            call handleField
            ld e,(hl)
            inc hl
            ld d,(hl)
            ex de,hl
            add hl,bc
            ex de,hl
            ld (hl),d
            dec hl
            ld (hl),e
            ld hl,(v_handleLeft)
            ld d,b
            ld e,c
            call sub_hl_de
            ld (v_handleLeft),hl
            ; Для READ size-position пересчитывается только в конце запроса.
            ; EOF уже ограничил длину; промежуточный кластер её не меняет.
            ld a,(v_handleOp)
            cp FILE_OP_WRITE
            jp z,handleUpdateSize
            ld a,h
            or l
            jp nz,handleTransferResult
handleUpdateSize:
            ld a,FH_POSITION
            call handleField
            ex de,hl
            ld a,FILE_DESCRIPTOR.size
            call handleField
            call handleDifference
            push af
            ld a,(v_handleOp)
            cp FILE_OP_WRITE
            jp nz,handleReadFinish
            pop af
            jp nc,handleTransferResult
            ld a,FH_POSITION
            call handleField
            ex de,hl
            ld a,FILE_DESCRIPTOR.size
            call handleField
            call handleCopy4
            jp handleTransferResult
handleReadFinish:
            pop af
            ld hl,(v_handleDelta)
            ld a,h
            or l
            ld hl,(v_handleDelta+2)
            or h
            or l
            jp nz,handleTransferResult
            ld a,FH_CURSOR
            call handleLoadWord
            ex de,hl
            call fatStreamFinish
            jp c,handleTransferFailed
handleTransferResult:
            pop af
            jp c,handleExit
            jp handleIOLoop
handleTransferFailed:
            pop af
            jp handleExit
handleEOF:
            ld a,FH_EOF
            call handleField
            ld (hl),1
            xor a
            ld (v_dosError),a
            jp handleExit
handleIOEnd:
            ld a,(v_handleEOF)
            or a
            jp nz,handleEOF
            jp handleExit

; Восстановить курсор после seek. Внутри последовательного обмена он готов.
handleLocate:
            ld a,FH_VALID
            call handleField
            ld a,(hl)
            or a
            jp nz,handleEnsureCluster
            ld a,FH_POSITION
            call handleField
            ex de,hl
            ld hl,v_handleDelta
            call handleCopy4
            ld a,FILE_DESCRIPTOR.firstCluster
            call handleLoadWord
            ld (v_handleCluster),hl
            ld hl,0
            ld (v_handlePrevious),hl
            ld hl,(v_diskInfo.dataClusters)
            inc hl
            inc hl
            ld (v_handleWalk),hl
handleLocateLoop:
            ld hl,(v_handleWalk)
            dec hl
            ld (v_handleWalk),hl
            ld a,h
            or l
            jp z,dosCorrupt
            call handleEnsureCurrent
            ret c
            ld hl,(v_handleDelta+2)
            ld a,h
            or l
            jp nz,handleLocateNext
            ld hl,(v_diskInfo.clusterBytes)
            ex de,hl
            ld hl,(v_handleDelta)
            call cmp_hl_de
            jp c,handleLocated
handleLocateNext:
            ld hl,(v_diskInfo.clusterBytes)
            ex de,hl
            ld hl,v_handleDelta
            ld bc,0
            call handleSubtractWord
            ld hl,(v_handleCluster)
            ld (v_handlePrevious),hl
            ex de,hl
            call fatReadCluster
            ret c
            ex de,hl
            ld (v_handleCluster),hl
            jp handleLocateLoop
handleLocated:
            ld a,FH_PREVIOUS
            call handleField
            ex de,hl
            ld hl,(v_handlePrevious)
            ex de,hl
            ld (hl),e
            inc hl
            ld (hl),d
            ld a,FH_CURSOR
            call handleField
            ex de,hl
            ld hl,(v_handleCluster)
            ex de,hl
            ld (hl),e
            inc hl
            ld (hl),d
            inc hl
            ex de,hl
            ld hl,(v_handleDelta)
            ex de,hl
            ld (hl),e
            inc hl
            ld (hl),d
            ld a,FH_VALID
            call handleField
            ld (hl),1
            ret
handleEnsureCluster:
            ld a,FH_PREVIOUS
            call handleLoadWord
            ld (v_handlePrevious),hl
            ld a,FH_CURSOR
            call handleLoadWord
            ld (v_handleCluster),hl
            call handleEnsureCurrent
            ret c
            ld a,FH_CURSOR
            call handleField
            ex de,hl
            ld hl,(v_handleCluster)
            ex de,hl
            ld (hl),e
            inc hl
            ld (hl),d
            ret
handleEnsureCurrent:
            ld hl,(v_handleCluster)
            ex de,hl
            ld a,d
            or e
            jp z,handleAllocate
            ld a,d
            cp 0FFh
            jp nz,fatCheckCluster
            ld a,e
            cp 0F8h
            jp c,fatCheckCluster
handleAllocate:
            ld a,(v_handleOp)
            cp FILE_OP_WRITE
            jp nz,dosCorrupt
            ld a,FH_MODE
            call handleField
            ld a,(hl)
            and FILE_MODE_SCATTER
            jp nz,handleAllocateScatter
            ld hl,(v_handlePrevious)
            ld a,h
            or l
            jp nz,handleAllocateNext
            call fatFindClusterFirst
            jp handleAllocateFound
handleAllocateNext:
            ld (v_findCluster),hl
            call fatFindClusterNext
handleAllocateFound:
            ret c
            push de
            ex de,hl
            ld de,0FFFFh
            call fatWriteCluster
            pop de
            ret c
            ld hl,(v_handleNew)
            ld a,h
            or l
            jp nz,handleAllocateTracked
            ex de,hl
            ld (v_handleNew),hl
            ex de,hl
            ld hl,(v_handlePrevious)
            ld (v_handleOldTail),hl
handleAllocateTracked:
            push de
            ld hl,(v_handlePrevious)
            ld a,h
            or l
            jp z,handleAllocateFirst
            call fatWriteCluster
            jp handleAllocateLinked
handleAllocateFirst:
            ld a,FILE_DESCRIPTOR.firstCluster
            call handleField
            pop de
            push de
            ld (hl),e
            inc hl
            ld (hl),d
handleAllocateLinked:
            pop hl
            ld (v_handleCluster),hl
            ret

; После частичного I/O-отказа сохраняем записанный префикс, освобождаем
; только ещё не записанное продолжение новой цепочки. Регистры сохранены.
handleTrimPending:
            push bc
            push de
            push hl
            ld hl,(v_handleNew)
            ld a,h
            or l
            jp z,handleTrimDone
            ld hl,(v_streamCluster)
            ex de,hl
            ld hl,(v_streamOffset)
            ld a,h
            or l
            ld hl,(v_streamPrevious)
            jp z,handleTrimTail
            ld h,d
            ld l,e
            push hl
            call fatReadCluster
            pop hl
            jp c,handleTrimDone
handleTrimTail:
            ld (v_handleOldTail),hl
            ex de,hl
            ld a,h
            cp 0FFh
            jp nz,handleTrimChain
            ld a,l
            cp 0F8h
            jp nc,handleTrimDone
handleTrimChain:
            ld (v_handleNew),hl
            call handleRollback
handleTrimDone:
            pop hl
            pop de
            pop bc
            ret

; Не оставляем цепочку, выделенную для ещё не записанного промежутка/хвоста.
; Исходный код ошибки сохраняется; аппаратный отказ отката не транзакционен.
handleRollback:
            ld hl,(v_handleNew)
            ld a,h
            or l
            ret z
            ex de,hl
handleRollbackLoop:
            call fatCheckCluster
            jp c,handleRollbackEnd
            call fatFreeCluster
            jp c,handleRollbackEnd
            ld a,d
            cp 0FFh
            jp nz,handleRollbackLoop
            ld a,e
            cp 0F8h
            jp c,handleRollbackLoop
            ld hl,(v_handleOldTail)
            ld a,h
            or l
            jp z,handleRollbackFirst
            ld de,0FFFFh
            call fatWriteCluster
            jp handleRollbackEnd
handleRollbackFirst:
            ld a,FILE_DESCRIPTOR.firstCluster
            call handleField
            ld (hl),0
            inc hl
            ld (hl),0
handleRollbackEnd:
            ld a,FH_VALID
            call handleField
            ld (hl),0
            ret

; Seek использует signed int32 displacement, SET/CUR/END; файл не расширяет.
handleSeek:
            ld a,FH_ORIGIN
            call handleField
            ld a,(hl)
            cp 3
            jp nc,handleArgument
            or a
            jp z,handleSeekSet
            dec a
            ld a,FH_POSITION
            jp z,handleSeekBase
            ld a,FILE_DESCRIPTOR.size
handleSeekBase:
            call handleField
            ex de,hl
            ld a,FH_SEEK
            call handleField
            push hl
            ld bc,3
            add hl,bc
            ld a,(hl)
            and 080h
            ld (v_handleSign),a
            pop hl
            ld b,4
            or a
handleSeekAdd:
            ld a,(de)
            adc a,(hl)
            ld (hl),a
            inc hl
            inc de
            dec b
            jp nz,handleSeekAdd
            ld a,0
            adc a,0
            ld b,a
            ld a,(v_handleSign)
            rlca
            and 1
            cp b
            jp nz,handleArgument
            jp handleSeekSave
handleSeekSet:
            ld a,FH_SEEK+3
            call handleField
            ld a,(hl)
            and 080h
            jp nz,handleArgument
handleSeekSave:
            ld a,FH_SEEK
            call handleField
            ex de,hl
            ld a,FH_POSITION
            call handleField
            call handleCopy4
            ld a,FH_VALID
            call handleField
            ld (hl),0
            ld a,FH_EOF
            call handleField
            ld (hl),0
            jp handleExit

;----------------------------------------------------------------------------
; MXOS
;
; Сбросить данные файла и опубликовать изменившиеся кластер и размер.
;
; вход:
;   v_handle указывает на открытый FILE_HANDLE, v_drive — диск файла.
;   Родительский каталог может отличаться от текущего.
;
; выход:
;   CF = 1 при ошибке DOS. AF, BC, DE и HL рабочие. Изменение метаданных
;   отмечено для всего диска, поскольку FILE_HANDLE хранит сектор записи.
;----------------------------------------------------------------------------
handleFlush:
            ld a,FH_MODE
            call handleField
            ld a,(hl)
            and FILE_MODE_WRITE
            ret z
            ; Сначала данные/FAT, потом публикация firstCluster и размера.
            call saveSectorCache
            ret c
            call fatFinishWrite
            ret c
            ld a,FH_DIR_SECTOR
            call handleLoadWord
            ld (v_cachedSector),hl
            ld a,FH_DIR_OFFSET
            call handleLoadWord
            ld (v_cachedDescrOffset),hl
            ld hl,(v_cachedSector)
            ex de,hl
            xor a
            call getSectorAddressInCache
            ret c
            ex de,hl
            ld hl,(v_cachedDescrOffset)
            add hl,de
            ; Остальные поля каталога не перезаписываем устаревшей копией.
            ld de,FILE_DESCRIPTOR.firstCluster
            add hl,de
            push hl
            ld a,FILE_DESCRIPTOR.firstCluster
            call handleField
            ex de,hl
            pop hl
            ld b,6
            ld c,0
handleFlushCopy:
            ld a,(de)
            cp (hl)
            jp z,handleFlushUnchanged
            inc c
            ld (hl),a
handleFlushUnchanged:
            inc de
            inc hl
            dec b
            jp nz,handleFlushCopy
            ; Кэш уже сброшен выше: неизменные метаданные не пачкаем.
            ld a,c
            or a
            ret z
            call cliChangedDisk
            call markDirSectorAsModified
            ret c
            call saveSectorCache
            ret c
            jp fatFinishWrite

; Вспомогательная арифметика little-endian; не вызывает DOS.

;----------------------------------------------------------------------------
; MXOS
;
; Записать слово в поле текущего FILE_HANDLE.
;
; вход:
;   a = смещение поля, de = значение. Начиная с указанного поля доступны два байта.
;
; выход:
;   Младший байт записан первым. hl указывает на старший байт поля, bc, de и a
;   сохранены. Флаги определяет адресная арифметика.
;----------------------------------------------------------------------------

handleStoreWord:
            call handleField
            ld (hl),e
            inc hl
            ld (hl),d
            ret

;----------------------------------------------------------------------------
; MXOS
;
; Прочитать двухбайтное поле текущего FILE_HANDLE.
;
; вход:
;   a = смещение начала поля относительно v_handle.
;
; выход:
;   hl = прочитанное слово, de = адрес старшего байта поля. bc и a сохранены.
;----------------------------------------------------------------------------

handleLoadWord:
            call handleField
            ld e,(hl)
            inc hl
            ld d,(hl)
            ex de,hl
            ret
handleCopy4:
            ld b,4
handleCopyLoop:
            ld a,(de)
            ld (hl),a
            inc de
            inc hl
            dec b
            jp nz,handleCopyLoop
            ret
;----------------------------------------------------------------------------
; MXOS
;
; Вычислить разность двух беззнаковых четырёхбайтных величин.
;
; вход:
;   hl = адрес уменьшаемого, de = адрес вычитаемого; оба числа хранятся младшим байтом
;   вперёд.
;
; выход:
;   v_handleDelta содержит младшие 32 бита разности, cf = заём. hl, de, b и a меняются,
;   c сохраняется.
;----------------------------------------------------------------------------

handleDifference:
            or a
            ld a,(de)
            ld b,a
            ld a,(hl)
            sbc a,b
            ld (v_handleDelta+0),a
            inc hl
            inc de
            ld a,(de)
            ld b,a
            ld a,(hl)
            sbc a,b
            ld (v_handleDelta+1),a
            inc hl
            inc de
            ld a,(de)
            ld b,a
            ld a,(hl)
            sbc a,b
            ld (v_handleDelta+2),a
            inc hl
            inc de
            ld a,(de)
            ld b,a
            ld a,(hl)
            sbc a,b
            ld (v_handleDelta+3),a
            inc hl
            inc de
            ret
; HL=32-битный счётчик, BC=прибавляемые байты; BC сохранён.
handleAddCount:
            ld a,(hl)
            add a,c
            ld (hl),a
            inc hl
            ld a,(hl)
            adc a,b
            ld (hl),a
            ret nc
            inc hl
            inc (hl)
            ret nz
            inc hl
            inc (hl)
            ret
;----------------------------------------------------------------------------
; MXOS
;
; Вычесть беззнаковое слово из четырёхбайтного счётчика файла.
;
; вход:
;   hl = адрес младшего байта счётчика, de = вычитаемое значение.
;
; выход:
;   На месте записана разность по модулю 2^32; cf = заём. hl указывает на старший байт,
;   b = 0, c и de сохранены.
;----------------------------------------------------------------------------

handleSubtractWord:
            ld a,(hl)
            sub e
            ld (hl),a
            inc hl
            ld a,(hl)
            sbc a,d
            ld (hl),a
            ld b,2
handleSubtractHigh:
            inc hl
            ld a,(hl)
            sbc a,0
            ld (hl),a
            dec b
            jp nz,handleSubtractHigh
            ret

    INCLUDE "handle-options.inc"
