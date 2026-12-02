editorCycleTab:
        CALL editorAdvanceTabWidth
        CALL editorPositionCursor
        JP redrawPreservingCursor

;----------------------------------------------------------------------------
; MXOS
;
; Переключить отображение документа между KOI8-R и KOI7-R.
;
; вход:
;   Параметров в регистрах нет. Строка состояния нарисована, курсор стоит в тексте.
;
; выход:
;   editorEncodingDigit содержит новую цифру. Обновлены её знакоместо и видимый
;   текст. Байты документа и координаты курсора сохранены. В EXEC кэш строк
;   сбрасывается перед перерисовкой. AF, BC, DE и HL рабочие.
;----------------------------------------------------------------------------

editorToggleEncoding:
        LD A,(editorEncodingDigit)
        XOR '8'^'7'
        LD (editorEncodingDigit),A
    IF EDIT_BANKED
        CALL ebInvalidateRows
    ENDIF
        CALL editorStatusEncodingDigit
        JP redrawPreservingCursor
editorAdvanceTabWidth:
    IF EDIT_BANKED
        CALL ebInvalidateRows
    ENDIF
        LD A,(v_tabWidth)
        ADD A,2
        CP 10
        JP C,editorTabWidthReady
        LD A,2
editorTabWidthReady:
        LD (v_tabWidth),A
        JP editorResetGoal
