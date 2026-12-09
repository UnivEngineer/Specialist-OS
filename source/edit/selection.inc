; Exact byte selection, rendered as a pixel mask over aligned raw text.
; Tabs inherit their byte's selection; a selected CR highlights the row tail.
editorRowSelection:
        PUSH HL
        PUSH BC
        PUSH DE
        LD (editorSelectionRow),HL
        XOR A
        LD (editorSelectionLeft),A
        LD (editorSelectionRight),A
        LD HL,(v_selectionBegin)
        LD A,H
        OR L
        JP Z,editorSelectionDone
        EX DE,HL
        LD HL,(editorSelectionRow)
        CALL nextLine
        LD (editorSelectionTerm),A
        LD (editorSelectionLimit),HL
        CALL compareHLDE
        JP C,editorSelectionDone
        JP Z,editorSelectionDone
        LD HL,(v_selectionEnd)
        EX DE,HL
        LD HL,(editorSelectionRow)
        CALL compareHLDE
        JP NC,editorSelectionDone
        LD HL,(editorSelectionRow)
        EX DE,HL
        LD HL,(v_selectionBegin)
        CALL compareHLDE
        JP C,editorSelectionEndColumn
        CALL editorSelectionColumn
        LD (editorSelectionLeft),A
editorSelectionEndColumn:
        LD HL,(editorSelectionLimit)
        EX DE,HL
        LD HL,(v_selectionEnd)
        CALL compareHLDE
        JP C,editorSelectionEndInside
        LD A,(editorSelectionTerm)
        OR A
        LD A,(v_columns)
        JP NZ,editorSelectionEndReady
        EX DE,HL
editorSelectionEndInside:
        CALL editorSelectionColumn
editorSelectionEndReady:
        LD B,A
        LD A,(editorSelectionLeft)
        CP B
        JP NC,editorSelectionDone
        LD A,B
        LD (editorSelectionRight),A
editorSelectionDone:
        POP DE
        POP BC
        POP HL
        RET
; HL=logical boundary in this row -> clipped visual column in the viewport.
editorSelectionColumn:
        PUSH HL
        LD HL,(editorSelectionRow)
        EX DE,HL
        POP HL
        CALL nativeMath.sub_hl_de
        LD B,H
        LD C,L
        LD HL,(editorSelectionRow)
        CALL editorMeasureBytes
        LD B,A
        EX DE,HL
        LD HL,(v_leftColumn)
        EX DE,HL
        CALL nativeMath.sub_hl_de
        LD A,(v_leftColumnHi)
        LD C,A
        LD A,B
        SBC A,C
        JP M,editorSelectionBeforeWindow
        OR A
        JP NZ,editorSelectionAfterWindow
        LD A,H
        OR A
        JP NZ,editorSelectionAfterWindow
        LD A,(v_columns)
        CP L
        RET C
        LD A,L
        RET
editorSelectionBeforeWindow:
        XOR A
        RET
editorSelectionAfterWindow:
        LD A,(v_columns)
        RET
editorPaintSelection:
        PUSH AF
        PUSH BC
        PUSH DE
        PUSH HL
        LD A,(editorSelectionRight)
        OR A
        JP Z,editorSelectionPaintDone
        LD A,(editorSelectionLeft)
        LD B,A
        LD A,(editorSliceStart)
        LD C,A
        LD A,(editorPartialRow)
        OR A
        JP Z,editorSelectionPaintStart
        LD A,(editorEditStart)
        LD C,A
editorSelectionPaintStart:
        LD A,B
        CP C
        JP NC,editorSelectionPaintEnd
        LD B,C
editorSelectionPaintEnd:
        LD A,(editorSliceStart)
        LD C,A
        LD A,(editorPaintLength)
        ADD A,C
        LD C,A
        LD A,(editorSelectionRight)
        CP C
        JP C,editorSelectionPaintWidth
        LD A,C
editorSelectionPaintWidth:
        SUB B
        JP C,editorSelectionPaintDone
        JP Z,editorSelectionPaintDone
        CALL editorInvertColumns
editorSelectionPaintDone:
        POP HL
        POP DE
        POP BC
        POP AF
        RET

; MXOS. Инвертировать A знакомест от столбца B в текущем экранном ряду.
; Выход: изменён только растр восьми строк глифа. Регистры рабочие.
editorInvertColumns:
        LD L,A
        LD H,0
        LD A,B
        PUSH AF
        CALL editorSelectionPixels
        LD B,H
        LD C,L
        POP AF
        PUSH BC
        LD L,A
        LD H,0
        CALL editorSelectionPixels
        POP BC
        LD A,(mx_cursorY)
        SUB 7
        LD D,A
        LD E,8
        JP uiInverseRectPixels
editorSelectionPixels:
        EX DE,HL
        LD HL,0
        LD A,(v_charStep)
        ADD A,A
        LD B,A
editorSelectionPixelLoop:
        ADD HL,DE
        DEC B
        JP NZ,editorSelectionPixelLoop
        RET
editorSelectionRow:     DW 0
editorSelectionLimit:   DW 0
editorSelectionTerm:    DB 0
editorSelectionLeft:    DB 0
editorSelectionRight:   DB 0

; MXOS. Инвертировать видимую часть изменившегося диапазона байтов.
; вход: v_selectionBegin/End описывают разность масок. Выход: битмап обновлён,
; курсор и горизонтальное окно сохранены. AF/BC/DE/HL рабочие.
editorInvertMarkDelta:
        LD A,(editorWrap)
        OR A
        JP Z,.plain
        LD A,(editorWrapDirty)
        OR A
        RET NZ                      ; Отложенная отрисовка выведет новую маску.
.plain:
        LD HL,(mx_cursorY)
        PUSH HL
        LD HL,(v_leftColumn)
        PUSH HL
        LD A,(v_leftColumnHi)
        PUSH AF
        LD HL,(v_topLine)
        LD BC,0
        LD A,(editorWrap)
        OR A
        JP NZ,.first
        LD HL,(v_currentLine)
        EX DE,HL
        LD HL,(v_selectionBegin)
        CALL compareHLDE
        EX DE,HL
        JP NC,.row
        LD HL,(v_topLine)
.first:
        LD A,EDITOR_FIRST_Y
        LD (mx_cursorY),A
.row:
        LD A,(editorWrap)
        OR A
        JP Z,.bounds
        LD A,C
        CALL editorWrapSlot
        LD E,(HL)
        INC HL
        LD D,(HL)
        LD A,D
        OR A
        JP Z,.done
        INC HL
        INC HL
        INC HL
        PUSH DE
        LD E,(HL)
        INC HL
        LD D,(HL)
        INC HL
        LD A,(HL)
        LD (v_leftColumnHi),A
        EX DE,HL
        LD (v_leftColumn),HL
        POP HL
.bounds:
        PUSH HL
        EX DE,HL
        LD HL,(v_selectionEnd)
        CALL compareHLDE
        POP HL
        JP C,.done
        JP Z,.done
        PUSH BC
        CALL editorRowSelection
        LD A,(editorSelectionLeft)
        LD B,A
        LD A,(editorSelectionRight)
        SUB B
        JP C,.next
        JP Z,.next
        PUSH HL
        PUSH AF
        PUSH BC
        CALL editorRowLengthAddress
        LD A,(editorSelectionRight)
        CP (HL)
        JP C,.length
        LD (HL),A
.length:
        POP BC
        POP AF
        PUSH AF
        COLOR COLOR_TEXT
        POP AF
        CALL editorInvertColumns
        POP HL
.next:
        POP BC
        INC C
        LD A,C
        CP EDITOR_ROWS
        JP Z,.done
        LD A,(mx_cursorY)
        CP EDITOR_LAST_Y
        JP Z,.done
        ADD A,10
        LD (mx_cursorY),A
        LD A,(editorWrap)
        OR A
        JP NZ,.row
        LD HL,(editorSelectionLimit)
        LD A,(editorSelectionTerm)
        OR A
        JP NZ,.row
.done:
        POP AF
        LD (v_leftColumnHi),A
        POP HL
        LD (v_leftColumn),HL
        POP HL
        LD (mx_cursorY),HL
        RET
