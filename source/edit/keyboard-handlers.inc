editorRequestNew:
        LD HL,editorNewDocument
        JP editorConfirmAction
editorRequestLoad:
        LD HL,editorLoadDocument
        JP editorConfirmAction
editorNewDocument:
        CALL commitLineEdit
        LD HL,FILE_NAME_HISTORY
        LD B,MAX_PATH
editorNewName:
        LD (HL),0
        INC HL
        DEC B
        JP NZ,editorNewName
        LD HL,(v_textBeginLo)
        LD (v_textEnd),HL
        LD (HL),0
        XOR A
        LD (v_documentDirty),A
        JP scanDocument
editorCopyMarked:
        CALL editorRequireSelection
        RET Z
        CALL editorCopySelection
        JP editorToolbar
editorMoveMarked:
        CALL editorRequireSelection
        RET Z
        CALL editorMoveSelection
        JP editorToolbar
editorDeleteMarked:
        LD HL,(v_selectionBegin)
        LD A,H
        OR L
        JP Z,keyHandler_Del
        XOR A
        LD (editorMarkActive),A
        CALL editorDeleteSelection
        JP editorToolbar

;----------------------------------------------------------------------------
; MXOS. Проверить непустое выделение перед F5/F6 и снять режим маркировки.
; вход: параметры отсутствуют; текущие границы в v_selectionBegin/v_selectionEnd.
; выход: Z=1 для пустого выделения, состояние сохранено. При NZ режим
; маркировки снят. AF и HL рабочие, BC и DE сохранены.
;----------------------------------------------------------------------------
editorRequireSelection:
        LD HL,(v_selectionBegin)
        LD A,H
        OR L
        RET Z
        LD HL,editorMarkActive
        LD (HL),0
        RET

editorLoadDocument:
        XOR A
        CALL editorPickDocument
        LD A,(editorFileCancelled)
        OR A
        RET NZ
        CALL gapFlatten
        CALL openFile
        JP scanDocument

editorInsertDocument:
        LD A,FILEPICK_INSERT
        CALL editorPickDocument
        LD A,(editorFileCancelled)
        OR A
        RET NZ
        ; Файловый дескриптор выбирает диск вставки. Вернуть диск документа,
        ; чтобы относительное имя, переданное при старте EDIT, осталось верным.
        LD E,0
        MXOS_CALL_REGS MXOS_DOS_FILE_GET_SET_DRIVE
        PUSH AF
        CALL insertFile
        POP AF
        LD E,1
        MXOS_CALL_REGS MXOS_DOS_FILE_SELECT_DRIVE
        RET
