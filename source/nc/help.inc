    IF NC_BANKED
    DEFINE uiCompactPosition NcFilePick.uiCompactPosition
    INCLUDE "../../sdk/asm/lib/ui-compact-scroll.inc"
    UNDEFINE uiCompactPosition
    ENDIF
ncHelp:
    IF NC_BANKED
    ; Подложка и её цвета принадлежат NC. Для F3 остаётся перерисовка:
    ; палитра информационной панели описана только в зоне обычных диалогов.
    ld hl,(state.panelA_info)
    ld a,h
    or l
    jp nz,ncHelpDamage
    ld hl,ncHelpWindow
    call ncDialogOpen
    jp ncHelpShow
ncHelpDamage:
    call ncDamageBoth
ncHelpShow:
    ENDIF
    ld de,NC_SORT_KEYS
    IF NC_TOOLBAR_SNAPSHOTS == 1
    ld bc,NC_TOOLBAR_CACHE-NC_SORT_KEYS
    ELSE
    ld bc,FILE_CACHE_A-NC_SORT_KEYS
    ENDIF
    ld hl,ncHelpPath
    call uiHelpLoad
    jp c,ncHelpReadFile
    ld c,0
    call uiShowHelpMemory
    jp nc,ncHelpWaitRelease
    jp ncHelpFailed
ncHelpReadFile:
    ld hl,ncHelpPath
    call uiShowHelp
    jp nc,ncHelpWaitRelease
ncHelpFailed:
    call ncDialogClose
    ld hl,ncErrorModal
    call ncModalOpen
    ld hl,ncHelpError
    call uiModalBodyText
    call uiModalGetch
ncHelpWaitRelease:
    ; Keep an autorepeat of the closing key inside the modal.
    call ncKeyScan
    inc a
    jp nz,ncHelpWaitRelease
    jp ncRefreshDirty
    IF !NC_BANKED
ncHelpColor:
    COLOR COLOR_DIALOG
    ret
    ENDIF
    DB 0 ; This client redraws its background.
ncHelpPath:     DB BOOT_VOLUME_LETTER,':',05Ch,'DOS',05Ch,'NC.HLP',0
    IF NC_BANKED
ncHelpWindow:   G_MODAL_WINDOW 80h,UI_HELP_LEFT,UI_HELP_TOP,UI_HELP_WIDTH,UI_HELP_HEIGHT
    ENDIF
ncHelpError:    DB 'Cannot read NC.HLP',0
