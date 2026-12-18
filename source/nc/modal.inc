    IF NC_BANKED
; MXOS. Перенаправить общие виджеты в текущий графический поток.
; Все регистры и флаги передаются выбранному исполнителю без изменений.
; Форма выставляет флаг только на своём стеке и снимает его при каждом yield.
    MACRO NC_WIDGET_OP name,ncTarget,pickTarget
name:
    push af
    ld a,(ncWidgetPicker)
    or a
    jp z,.nc
    pop af
    jp pickTarget
.nc:
    pop af
    jp ncTarget
    ENDM
    NC_WIDGET_OP ncWidgetSnapshot,ncModalSnapshot,uiModalNoSnapshot
    NC_WIDGET_OP ncWidgetDraw,uiDraw,NcFilePick.uiDraw
    NC_WIDGET_OP ncWidgetButton,ncDrawButton,uiDrawButton
    IF ENABLE_COLOR
    NC_WIDGET_OP ncWidgetColor,ncSetColor,NcFilePick.pickSetColor
    ELSE
    NC_WIDGET_OP ncWidgetColor,uiButtonSetColor,NcFilePick.pickSetColor
    ENDIF
    NC_WIDGET_OP ncWidgetCursor,ncBankSetCursor,NcFilePick.pickModalCursor
    NC_WIDGET_OP ncWidgetPrint,ncBankPrintRaw,NcFilePick.pickModalPrint
    NC_WIDGET_OP ncWidgetFill,uiFillRectPixels,NcFilePick.uiFillRectPixels
    NC_WIDGET_OP ncWidgetFrame,uiFrameRectPixels,NcFilePick.uiFrameRectPixels
    NC_WIDGET_OP ncWidgetRecolor,ncBankRecolor,NcFilePick.pickRecolorButton

; При первом выводе обычной кнопки FilePick фон и текст уже имеют её цвет.
; Входов нет; uiButtonObject указывает на кнопку, AF/DE/HL рабочие.
ncWidgetAfterDraw:
    ld a,(ncWidgetPicker)
    or a
    jp z,uiButtonPaint
    ld hl,(uiButtonObject)
    ld de,UI_BUTTON.selected
    add hl,de
    ld a,(hl)
    or a
    ret z
    jp uiButtonPaint
ncWidgetPicker: DB 0
    ENDIF

; NC owns snapshot/palette and keyboard policy; shared UI owns geometry.
ncModalSnapshot:
    push hl
    ld de,ncEditorLoadingModal+7
    call mon2_cmp_hl_de
    pop hl
    jp z,ncModalColor
    ; Путь и прогресс F5/F6 используют один снимок. Сразу сохраняем
    ; больший прямоугольник, чтобы не восстанавливать панели между фазами.
    ld de,ncInputModal+7
    call mon2_cmp_hl_de
    jp nz,ncModalSave
    ld hl,ncProgressRunModal+7
ncModalSave:
    call ncDialogOpen
ncModalColor:
    COLOR COLOR_DIALOG
    ret
ncModalOpen:
    ld a,(ncFontWidth)
    jp uiModalOpen
; The editor replaces the whole screen, so this notice needs no snapshot.
ncEditorLoading:
    ld hl,ncEditorLoadingModal
    call ncModalOpen
    ld hl,ncEditorLoadingText
    jp uiModalTitle
ncEditorLoadingText: DB 'Loading...',0
ncEditorLoadingModal:
    UI_MODAL_NOTICE

ncModalInputCursor:
    ; The editor's DE points to the initial text terminator. Positioning the
    ; modal must not replace its low byte with a screen baseline.
    push de
    ld a,7
    call uiModalBodyY
    ld h,36
    ld l,e
    pop de
    ret

; Catalog reads and sorting use the snapshot workspace as scratch. Open the
; warning only after both lists and the selected-file cursor have been drawn.
ncCatalogShowWarnings:
    xor a
    ld (ncCatalogWarnPending),a
    call ncCatalogWarnPanel
    ld a,(ncDamageMask)
    or a
    jp nz,ncCatalogWarningDamage
    ld a,1
    call ncCatalogWarnPanel
    ld a,(ncDamageMask)
    or a
    ret z
ncCatalogWarningDamage:
    scf
    ret
ncCatalogWarnPanel:
    ld e,a
    ld d,0
    ld hl,state.panelA_info
    add hl,de
    ld a,(hl)
    or a
    ret nz
    ld a,e
    call ncCatalogPanelOverflow
    cp 1
    ret nz
    ld (hl),2
    ld a,c
    call ncCatalogFormatWarning
    ; The selected-file highlight is visible in the saved pixels.
    ld a,(ncCommandCursorKept)
    push af
    ld a,1
    ld (ncCommandCursorKept),a
    ld hl,ncCatalogWarningModal
    call ncModalOpen
    ld hl,ncCatalogWarningTitle
    call uiModalTitle
    ld a,10
    call uiModalBodyY
    ld hl,ncCatalogWarningLimit
    call ncPrintCentered
    ld a,22
    call uiModalBodyY
    ld hl,vars.displayPath
    call ncPrintCentered
    IF NC_BANKED
    call ncBankFlush
    ENDIF
ncCatalogWarningRelease:
    call ncKeyScan
    inc a
    jp nz,ncCatalogWarningRelease
ncCatalogWarningKey:
    call uiModalGetch
    cp 13
    jp z,ncCatalogWarningClose
    cp 01Bh
    jp nz,ncCatalogWarningKey
ncCatalogWarningClose:
    call ncDialogClose
    pop af
    ld (ncCommandCursorKept),a
    ret

; A=slot. Format up to 30 characters so the line fits even at 8x8.
ncCatalogFormatWarning:
    call ncCatalogTotalAddress
    ld e,(hl)
    inc hl
    ld d,(hl)
    push de
    ld hl,ncCatalogDisplayedText
    ld de,vars.displayPath
    call copyPanelPath
    dec de
    push de
    ld a,(ncCatalogCapacity)
    ld e,a
    ld d,0
    ld b,0
    call ncFormatDecimal
    pop de
    call copyPanelPath
    dec de
    ld hl,ncCatalogRecordsText
    call copyPanelPath
    dec de
    pop hl
    push de
    ex de,hl
    ld b,0
    call ncFormatDecimal
    pop de
    jp copyPanelPath
ncCatalogWarnPending:       DB 0
ncCatalogWarningTitle:      DB 'Directory is too large',0
ncCatalogWarningLimit:     DB 'Use subdirectories.',0
ncCatalogDisplayedText:     DB 'Displayed ',0
ncCatalogRecordsText:       DB ' records of ',0
ncCatalogWarningModal:
    UI_MODAL_BEGIN 26,1,1
    UI_MODAL_BUTTON ncErrorHint,0,0,1
    UI_MODAL_END
