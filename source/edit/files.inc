; Дисковые операции, ввод имени и дескриптор файла
; Порядок включения задан главным .asm; см. README.md.

;----------------------------------------------------------------------------
; MXOS. Открытие, вставка или сохранение через FILEPICK. При отмене документ и история
; сохраняются. Банковый EDIT использует рабочую подложку в MAIN.
; вход: A=FILEPICK_OPEN, FILEPICK_INSERT или FILEPICK_SAVE. выход: editorFileCancelled, при успехе inputBuf.
; AF/BC/DE/HL рабочие.
;----------------------------------------------------------------------------
editorPickDocument:
        PUSH AF
        XOR A
        LD (editorFileCancelled),A
        CALL editorRecallDocumentPath
    IF EDIT_BANKED
        CALL ebFlush
        LD DE,EDIT_MAIN_PIXELS
        ASSERT FILEPICK_PIXELS <= EDIT_MAIN_END-EDIT_MAIN_PIXELS
        LD A,(ebNumber)
        LD B,A
    ELSE
        ; В MAIN свободный зазор документа может принять временный растр.
        CALL gapFree
        LD DE,FILEPICK_PIXELS+1
        CALL mon2_cmp_hl_de
        LD DE,0
        JP C,.buffer
        LD HL,(v_gapLo)
        INC HL
        EX DE,HL
.buffer:
        LD B,0
    ENDIF
        LD C,COLOR_TEXT
        LD HL,inputBuf
        EX DE,HL
        LD (editorPickerBitmap),HL
        EX DE,HL
        POP AF
        OR FILEPICK_GRAY
        CALL filePick
        PUSH AF
        LD HL,(editorPickerBitmap)
        LD A,H
        OR L
        JP NZ,.restored
        LD A,(hexActive)
        OR A
        JP NZ,.hex
        CALL clearTextViewport
        CALL redrawPreservingCursor
        JP .restored
.hex:
        CALL hexRefresh
.restored:
    IF EDIT_BANKED
        CALL ebFlush
    ENDIF
        POP AF
        JP C,.failed
        OR A
        RET NZ
        JP cancelFilePrompt
.failed:
        PUSH AF
        CALL cancelFilePrompt
        POP AF
        JP fileOperationError

editorPickerBitmap: DW 0
    IF EDIT_BANKED
        DEFINE FILEPICK_GFX_HANDLE ebGfxHandle
        DEFINE FILEPICK_GFX_KEYS ebKeyState
    ENDIF
    INCLUDE "../../sdk/asm/lib/filepick.inc"
; MXOS. Сохранить правки по текущему имени, при пустом имени запросить путь.
; Вход: FILE_NAME_HISTORY текущего документа. Выход: v_documentDirty сброшен
; только после успешной записи. AF/BC/DE/HL рабочие.
editorSaveCurrentDocument:
        LD A,(FILE_NAME_HISTORY)
        OR A
        JP Z,editorWriteDocument
        CALL editorRecallDocumentPath
        JP saveFile
editorRecallDocumentPath:
        LD HL,FILE_NAME_HISTORY
        LD DE,FILE_NAME_RECALL_END
        LD BC,inputBuf
        JP mon2_memcpy_bc_hl
finishFilePrompt: LD    HL,inputBuf
        LD    DE,inputBuf+MAX_PATH
        LD    BC,FILE_NAME_HISTORY
        CALL  mon2_memcpy_bc_hl
        LD    HL,0000H
        LD    (mx_vars.inverse),HL
        RET

;----------------------------------------------------------------------
; Загрузка файла с диска

openFile:
        CALL  prepareFileName
        JP    C,filePathError
        LD    HL,fileDescName
        MXOS_CALL_REGS MXOS_DOS_FILE_LOAD_INFO
        JP    C,fileOperationError
        CALL  editorCheckFileSize
        JP    C,editorFileTooLarge
        LD    HL,(v_textBeginLo)
        EX    DE,HL
        LD    HL,fileDescName
        CALL  editorLoadWithProgress
        JP    C,fileOperationError
        XOR A
        LD (v_documentDirty),A
        CALL finishFilePrompt
        JP editorDetectHex

editorFileTooLarge:
        CALL editorShowFileTooLarge
        JP editorCloseModal

;----------------------------------------------------------------------
; Подготовка имени файла для файловых операций

prepareFileName:
        LD    HL,inputBuf
        LD    DE,fileDescName
        MXOS_CALL_REGS MXOS_DOS_FILE_NAME_PREPARE
        RET

;----------------------------------------------------------------------
; Сохранение файла на диск

saveFile:
        LD HL,(v_textBeginLo)
        EX DE,HL
        LD HL,(v_textEnd)
        CALL nativeMath.sub_hl_de
        LD (fileDescSize),HL
        LD HL,editorBusySaving
        CALL editorShowFileProgress
        CALL editorOpenSaveFile
        JP C,editorSavePathError
        CALL editorWriteGapFile
        CALL editorSaveProgressDone
        JP C,editorSaveError
        XOR A
        LD (v_documentDirty),A
        JP finishFilePrompt

editorSaveProgressDone:
        PUSH AF
        CALL editorFinishFileProgress
        POP AF
        RET
editorOpenSaveFile:
        CALL flClear
        LD HL,inputBuf
        LD (flHandle+FH_BUFFER),HL
        LD A,FILE_MODE_WRITE|FILE_MODE_CREATE|FILE_MODE_TRUNCATE
        LD (flHandle+FH_MODE),A
        LD A,FILE_OP_OPEN_PATH
        JP flCall

; Write the two physical spans, excluding the gap and the undo snapshot.
editorWriteGapFile:
        LD HL,(v_textBeginLo)
        LD (flHandle+FH_BUFFER),HL
        EX DE,HL
        LD HL,(v_gapLo)
        CALL nativeMath.sub_hl_de
        LD (flHandle+FH_COUNT),HL
        LD A,FILE_OP_WRITE
        CALL flCall
        JP C,flClose
        LD HL,(v_gapHi)
        LD (flHandle+FH_BUFFER),HL
        LD HL,(v_gapLo)
        EX DE,HL
        LD HL,(v_textEnd)
        CALL nativeMath.sub_hl_de
        LD (flHandle+FH_COUNT),HL
        LD A,FILE_OP_WRITE
        CALL flCall
        JP flClose

editorSavePathError:
        CALL editorSaveProgressDone
        LD DE,editorSaveErrorTitle
        JP filePathErrorText
editorSaveError:
        LD DE,editorSaveErrorTitle
        JP fileOperationErrorText
filePathError:
        LD DE,editorOpenErrorTitle
filePathErrorText:
        CP DOS_ERR_ARGUMENT
        JP NZ,fileOperationErrorText
        LD HL,editorInvalidPath
        JP fileOperationShowError
fileOperationError:
        LD DE,editorOpenErrorTitle
fileOperationErrorText:
        CALL dosErrorText
fileOperationShowError:
        CALL editorErrorWithTitle
        JP editorCloseModal
editorSaveErrorTitle:   DB 'Cannot save file',0
editorOpenErrorTitle:   DB 'Cannot open file',0
editorInvalidPath:      DB 'Invalid file name or path',0
;----------------------------------------------------------------------

; MXOS. Вставить выбранный файл перед байтом под текстовым курсором.
; Вход: inputBuf — полный путь, документ и зазор инициализированы.
; Выход: курсор за вставленным блоком. При отказе документ и снимок F8 целы.
; Пустой файл оставляет курсор и признак изменения на месте. Регистры рабочие.
;----------------------------------------------------------------------
insertFile:
        CALL flClear
        LD HL,inputBuf
        LD (flHandle+FH_BUFFER),HL
        LD A,FILE_MODE_READ
        LD (flHandle+FH_MODE),A
        LD A,FILE_OP_OPEN_PATH
        CALL flCall
        JP C,filePathError
        LD HL,(flHandle+FILE_DESCRIPTOR.size+2)
        LD A,H
        OR L
        JP NZ,.tooLarge
        LD HL,(flHandle+FILE_DESCRIPTOR.size)
        LD (fileDescSize),HL
        LD A,H
        OR L
        JP Z,.empty
        EX DE,HL
        PUSH DE
        CALL gapFree
        POP DE
        CALL compareHLDE
        JP C,.tooLarge
        LD HL,editorBusyLoading
        CALL editorShowFileProgress
        CALL getLineBufferCursor
    IF EDIT_BANKED
        CALL ebInvalidateRows
    ENDIF
        CALL gapMove
        LD HL,(v_gapLo)
        LD (flHandle+FH_BUFFER),HL
        LD HL,(fileDescSize)
        LD (flHandle+FH_COUNT),HL
        LD A,FILE_OP_READ
        CALL flCall
        JP C,.close
        LD HL,(flHandle+FH_COUNT)
        EX DE,HL
        LD HL,(fileDescSize)
        CALL compareHLDE
        JP Z,.close
        LD A,DOS_ERR_IO
        SCF
.close:
        CALL flClose
        JP C,.failed
        CALL commitLineEdit
        CALL editorFreezeMark
        LD HL,(fileDescSize)
        CALL gapAcceptInsert
        CALL editorDiscardFileProgress
        LD HL,(v_gapLo)
        EX DE,HL
        LD HL,(gapOld)
        CALL editorRangeBreaks
        CALL editorAddLines
        LD HL,(v_gapLo)
        CALL editorLocateByteCaret
        LD A,(editorWrap)
        OR A
        JP Z,editorBottomViewport
        ; Номера строк начинаются с 1. Без привязки к прежнему верху Wrap
        ; набирает до EDITOR_ROWS-1 экранных рядов перед срезом с кареткой.
        LD HL,0
        LD (editorWrapTopLine),HL
        JP editorInvalidateWrap
.failed:
        PUSH AF
        CALL gapSentinel
        CALL editorFinishFileProgress
        POP AF
        JP fileOperationError
.tooLarge:
        XOR A
        CALL flClose
        JP C,fileOperationError
        JP editorFileTooLarge
.empty:
        XOR A
        CALL flClose
        RET NC
        JP fileOperationError

;----------------------------------------------------------------------

editorLoadWithProgress:
        PUSH HL
        LD HL,editorBusyLoading
        CALL editorShowFileProgress
        POP HL
        CALL loadTextFile
        JP C,editorLoadProgressError
editorDiscardFileProgress:
        ; The complete redraw replaces the notice after a successful read.
        LD A,(editorProgressVisible)
        OR A
        RET Z
        XOR A
        LD (editorProgressVisible),A
    IF EDIT_BANKED
        JP ebDiscardModal
    ELSE
        RET
    ENDIF
editorLoadProgressError:
        PUSH AF
        PUSH BC
        PUSH DE
        CALL editorFinishFileProgress
        POP DE
        POP BC
        POP AF
        RET

; HL=дескриптор, DE=буфер. Нулевой файл тоже получает маркер конца текста.
; Сохраняет BC/DE, разрушает AF/HL; CF=ошибка чтения.
loadTextFile:
        CALL  fileReadDescriptor
        RET   C
        LD    HL,(fileDescSize)
        ADD   HL,DE
        LD    (HL),00h
        LD    (v_textEnd),HL
        OR    A
        RET

cancelFilePrompt:
        LD A,1
        LD (editorFileCancelled),A
        RET

;----------------------------------------------------------------------

editorFileCancelled:    DB  0

    IF STANDARD_EDITOR

inputBuf:       BLOCK 10, 00h
inputBufEnd:    DB    00H,00H,00H

; Дескриптор файла (запись в каталоге MXOS FAT8)
fileDescName:   BLOCK 10, 20h   ; имя, расширение и атрибуты
fileDescDate:   DW    0         ; дата доступа, не адрес
fileDescSize:   DW    2020H     ; размер
fileDescCRC:    DB    20H       ; контрольная сумма
                DB    20H       ; первый сектор

    ELSE

inputBuf:       BLOCK MAX_PATH-1, 00h
inputBufEnd:    DB    00H

; Дескриптор файла (запись в каталоге FAT16)
fileDescName:   BLOCK 12, 20h   ; имя, расширение и атрибуты
                BLOCK 6, 0
fileDescDate:   DW    0         ; дата доступа, не адрес
                BLOCK 8, 0
fileDescSize:   DW    2020H     ; размер
                BLOCK 2, 0

    ENDIF

txtSpace12:     DB   "            ",00H

