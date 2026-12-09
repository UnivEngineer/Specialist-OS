;----------------------------------------------------------------------------
; MXOS
;
; Показать логический размер дерева по Shift+F5. Цель — выбранный каталог,
; при выборе файла или служебной записи — текущий каталог панели.
;
; вход:
;   Активная панель готова, файловой операции и модального окна нет.
;
; выход:
;   Показаны путь и сумма длин файлов. Esc при обходе закрывает курсор ENUM
;   и окно. Ошибка DOS выводится обычным диалогом. При выходе восстанавливается
;   экран панели и продолжается цикл NC. AF, BC, DE, HL и флаги разрушены.
;----------------------------------------------------------------------------
ncDirSize:
    xor a
    ld (vars.pathArg),a
    ld (vars.pathArg+MAX_PATH-1),a
    call updateCommandPath
    jp c,ncDirSizeError
    call ncRealSelection
    jp c,ncDirSizeCurrent
    push hl
    ld de,FILE_INFO.attrib
    add hl,de
    ld a,(hl)
    and 10h
    pop hl
    jp z,ncDirSizeCurrent
    call buildCachedSelectedPath
    ld a,DOS_ERR_ARGUMENT
    jp c,ncDirSizeError
    jp ncDirSizeOpen
ncDirSizeCurrent:
    ld hl,vars.path
    ld de,vars.pathArg
    call copyPanelPath
ncDirSizeOpen:
    ld hl,ncDirSizeRequestInit
    ld de,ncDirSizeRequestInitEnd
    ld bc,ncDirSizeRequest
    call mon2_memcpy_bc_hl
    ld hl,0
    ld (ncDirSizeTotal),hl
    ld (ncDirSizeTotal+2),hl
    ld a,1
    ld (ncDirSizeUpdate),a
    ld hl,ncInputCancelText
    ld (ncDirSizeButton+UI_BUTTON.text),hl
    ld hl,ncDirSizeModal
    call ncModalOpen
    ld hl,ncDirSizeTitle
    call ncDirSizeFrame
    ld a,ENUM_OPEN
    call ncDirSizeCall
    jp c,ncDirSizeError
ncDirSizeNext:
    ld a,ENUM_NEXT
    call ncDirSizeCall
    jp c,ncDirSizeAbort
    ld a,(ncDirSizeRequest+ENUM_REQUEST.count)
    or a
    jp z,ncDirSizeState
    ld a,(ncDirSizeEntry+ENUM_ENTRY.descriptor+FILE_DESCRIPTOR.attrib)
    and 10h
    jp nz,ncDirSizeState

    ; Суммируем длины файлов, включая скрытые и системные файлы.
    ld hl,ncDirSizeTotal
    ld de,ncDirSizeEntry+ENUM_ENTRY.descriptor+FILE_DESCRIPTOR.size
    ld b,4
    or a
ncDirSizeAdd:
    ld a,(de)
    adc a,(hl)
    ld (hl),a
    inc hl
    inc de
    dec b
    jp nz,ncDirSizeAdd
    ld a,DOS_ERR_CORRUPT
    jp c,ncDirSizeAbort
    ld hl,ncDirSizeUpdate
    dec (hl)
    jp nz,ncDirSizeState
    ld (hl),4
    call ncDirSizePaint
ncDirSizeState:
    ld a,(ncDirSizeRequest+ENUM_REQUEST.state)
    or a
    jp z,ncDirSizeNext
    ld a,ENUM_CLOSE
    call ncDirSizeCall
    jp c,ncDirSizeError
    ld hl,ncInputOkText
    ld (ncDirSizeButton+UI_BUTTON.text),hl
    COLOR COLOR_DIALOG
    ld hl,ncDirSizeModal
    call uiModalClear
    ld hl,ncDirSizeResult
    call ncDirSizeFrame
    IF NC_BANKED
    call ncBankFlush
    ENDIF
ncDirSizeRelease:
    call ncKeyScan
    inc a
    jp nz,ncDirSizeRelease
ncDirSizeWait:
    call uiModalGetch
    cp 13
    jp z,ncDirSizeExit
    cp 01Bh
    jp nz,ncDirSizeWait
ncDirSizeExit:
    call ncDialogClose
    ld a,(ncDamageMask)
    or a
    jp nz,ncRefreshDirty
    jp mainLoop
ncDirSizeAbort:
    push af
    ld a,ENUM_CLOSE
    call ncDirSizeCall
    pop af
    cp DOS_ERR_CANCELLED
    jp z,ncDirSizeExit
ncDirSizeError:
    push af
    ld hl,vars.pathArg
    ld de,vars.input
    call copyPanelPath
    pop af
    jp copyFileErrorCode

; A = операция ENUM, пакет остаётся в рабочей памяти NC. AF/BC/DE/HL получают
; результат DOS, перед вызовом EXEC выводит накопленные команды графики.
ncDirSizeCall:
    IF NC_BANKED
    call ncBankFlush
    ENDIF
    ld hl,ncDirSizeRequest
    MXOS_CALL_REGS MXOS_DOS_ENUMERATE
    ret

; HL = заголовок ASCIIZ. В модальном окне отображаются путь и текущая сумма.
; AF, BC, DE, HL и флаги разрушены, vars.displayPath используется как буфер.
ncDirSizeFrame:
    call uiModalTitle
    ld hl,240
    call ncProgressFieldWidth
    ld hl,vars.pathArg
    call compactPath
    ld a,11
    call uiModalBodyY
    call ncPrintCentered
; Обновить центрированную сумму в открытом окне. AF/BC/DE/HL разрушены.
ncDirSizePaint:
    ld a,24
    call uiModalBodyY
    ld d,e
    ld a,(ncGlyphHeight)
    ld e,a
    ld a,d
    sub e
    inc a
    ld d,a
    ld hl,144
    ld bc,96
    xor a
    call uiFillRectPixels
    call ncProgressTextBegin
    ld hl,ncDirSizeTotal
    call ncProgressBytes
    ld a,24
    call uiModalBodyY
    ld hl,vars.displayPath
    jp ncPrintCentered

ncDirSizeTitle:  DB 'Calculating directory size...',0
ncDirSizeResult: DB 'Directory size',0
ncDirSizeUpdate: DB 0
ncDirSizeModal:
    UI_MODAL_BEGIN 28,1,1
ncDirSizeButton:
    UI_MODAL_BUTTON ncInputCancelText,0,0,1
    UI_MODAL_END

ncDirSizeRequestInit:
    DW 0,vars.pathArg,ncDirSizeEntry,1,0
    DB ENUM_RECURSIVE | ENUM_CHECK_CANCEL,0
ncDirSizeRequestInitEnd:
    ASSERT ncDirSizeRequestInitEnd-ncDirSizeRequestInit == ENUM_REQUEST
