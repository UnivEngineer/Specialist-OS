; Экранный ряд задаётся номером логической строки и 24-битной колонкой
; начала среза. Адрес строки нужен только на время расчёта или рисования.
editorWrap:           DB 0
editorWrapDirty:      DB 0
editorWrapLine:       DW 0
editorWrapLeft:       DS 3,0
editorWrapNext:       DW 0
editorWrapLastLeft:   DS 3,0
editorWrapMoved:      DB 0
editorWrapGoal:       DB 0
editorWrapX:          DB 0
editorWrapCursorRow:  DB 0
editorWrapFirst:      DB 0
editorWrapPaintAt:    DB 0
editorWrapPaintLimit: DB 0
editorWrapShift:      DB 0
editorWrapForward:    DB 0
editorWrapResume:     DB 0
editorWrapIterator:   DW 0
editorWrapPhase:      DB 0
editorWrapMeasured:   DW 0
editorWrapMeasuredAt: DW 0
EDITOR_WRAP_SLOTS = EDITOR_ROWS+1
EDITOR_WRAP_ROW_BYTES = 7
; Кольцо повторяет порядок рядов битмапа. Последняя запись ведёт к ряду
; сразу за окном. В записи: адрес строки, её номер и 24-битная колонка.
editorWrapRows:       DS EDITOR_WRAP_SLOTS*EDITOR_WRAP_ROW_BYTES,0
editorWrapTop:        DS EDITOR_WRAP_ROW_BYTES,0
editorWrapTopLine = editorWrapTop+2
editorWrapTopLeft = editorWrapTop+4
editorWrapNewTop:     DS EDITOR_WRAP_ROW_BYTES,0

;----------------------------------------------------------------------------
; MXOS
;
; Переключить перенос экранных строк и заново привязать экран к курсору.
;
; вход:
;   Регистровых параметров нет. Открыт текстовый режим.
;
; выход:
;   editorWrap переключён, логическая позиция курсора сохранена. Окно
;   обновляется в editorStatusLoop. AF, BC, DE и HL рабочие.
;----------------------------------------------------------------------------

editorToggleWrap:
    IF EDIT_BANKED
        CALL ebInvalidateRows
    ENDIF
        LD A,(editorWrap)
        XOR 1
        LD (editorWrap),A
        CALL editorResetGoal
        LD HL,(v_currentLine)
        LD (v_topLine),HL
        LD HL,(v_lineNumber)
        LD (editorWrapTopLine),HL
        LD HL,0
        LD (editorWrapTopLeft),HL
        LD (editorWrapTopLeft+2),A
        LD (v_leftColumn),HL
        LD (v_leftColumnHi),A
        LD A,EDITOR_FIRST_Y
        LD (mon2_vars.cursorY),A
        LD A,(editorCopyWidth)
        PUSH AF
        CALL editorSetScrollLayout
        CALL editorInvalidateBars
        POP AF
        CALL editorWrapClearBarStrip
        LD A,(editorWrap)
        OR A
        JP NZ,editorInvalidateWrap
        JP redrawPreservingCursor

; A = прежняя ширина битмапа в байтах. Сменился резерв под вертикальную
; полосу. Очистить только полосу и, при сужении 6×8, четыре пикселя слева.
editorWrapClearBarStrip:
        LD HL,editorCopyWidth
        CP (HL)
        RET Z
        LD A,(HL)
        CP 48
        LD HL,376
        LD BC,8
        JP Z,editorWrapPaintBarStrip
        LD A,(v_charStep)
        CP 3
        JP NZ,editorWrapPaintBarStrip
        LD HL,372
        LD C,12
editorWrapPaintBarStrip:
        COLOR COLOR_TEXT
        LD DE,EDITOR_TEXT_TOP*256+EDITOR_HEIGHT
        XOR A
        JP uiFillRectPixels
; Запросить перерисовку в editorStatusLoop. Параметров нет, A = 1 на
; выходе. BC, DE, HL и флаги сохранены.
editorInvalidateWrap:
        LD A,1
        LD (editorWrapDirty),A
        RET

; A:HL = визуальная колонка. Остаток от деления на ширину в C,
; A:HL = начало среза. B, DE и флаги рабочие.
editorWrapSplit:
        LD B,A
        OR H
        JP NZ,editorWrapSplitWide
        LD A,(v_columns)
        CP L
        JP C,editorWrapSplitWide
        JP Z,editorWrapSplitWide
        LD C,L
        LD HL,0
        XOR A
        RET
editorWrapSplitWide:
        LD A,B
        PUSH AF
        PUSH HL
        LD B,A
        LD A,(v_columns)
        LD D,A
        LD E,24
        LD C,0
editorWrapDivide:
        ADD HL,HL
        LD A,B
        RLA
        LD B,A
        LD A,C
        RLA
        CP D
        JP C,editorWrapRemainder
        SUB D
editorWrapRemainder:
        LD C,A
        DEC E
        JP NZ,editorWrapDivide
        POP HL
        POP AF
        LD B,A
        LD E,C
        LD D,0
        CALL nativeMath.sub_hl_de
        LD A,B
        SBC A,0
        RET

; Установить рабочую позицию на срез под курсором. В конце точно заполненной
; строки каретка остаётся в последнем знакоместе этого ряда.
editorWrapLocate:
        CALL editorWrapMeasure
        CALL editorWrapSplit
        LD (editorWrapLeft),HL
        LD (editorWrapLeft+2),A
        LD A,C
        LD (editorWrapX),A
        LD HL,(v_lineNumber)
        LD (editorWrapLine),HL
        LD A,C
        OR A
        RET NZ
        LD HL,(editorWrapLeft)
        LD A,(editorWrapLeft+2)
        OR H
        OR L
        RET Z
        CALL editorWrapReadCaret
        OR A
        JP Z,editorWrapCaretAtEnd
        CP 13
        RET NZ
editorWrapCaretAtEnd:
        CALL editorWrapSubtractWidth
        LD A,(v_columns)
        DEC A
        LD (editorWrapX),A
        RET

; A = байт под курсором в представлении текста. BC сохранена.
editorWrapReadCaret:
        LD HL,(v_currentLine)
        EX DE,HL
        LD HL,(v_column)
        ADD HL,DE
        JP gapTextRead

; Дойти до следующего логического байта. У границы строки используется
; обычный переход. Параметров нет, AF, BC, DE и HL рабочие.
editorWrapRight:
        CALL editorWrapReadCaret
        OR A
        RET Z
        CP 13
        JP Z,editorMoveNextLine
        LD HL,(v_column)
        JP editorMoveRightChar

; Вернуть A:HL = визуальная колонка. При шаге через один байт обычного
; текста обновить колонку на единицу, сканировать только после Tab или прыжка.
editorWrapMeasure:
        LD A,(editorWrapDirty)
        OR A
        JP NZ,editorWrapMeasureDirty
        LD HL,(editorWrapMeasured)
        EX DE,HL
        LD HL,(v_currentLine)
        CALL compareHLDE
        JP NZ,editorWrapMeasureFull
        LD HL,(editorWrapMeasuredAt)
        EX DE,HL
        LD HL,(v_column)
        CALL nativeMath.sub_hl_de
        LD A,H
        OR L
        JP Z,editorWrapVisual
        DEC HL
        LD A,H
        OR L
        JP Z,editorWrapMeasureRight
        INC HL
        INC HL
        LD A,H
        OR L
        JP NZ,editorWrapMeasureFull
        CALL editorWrapReadCaret
        LD DE,0FFFFh
        JP editorWrapMeasureStep
editorWrapMeasureRight:
        CALL editorWrapReadCaret
        DEC HL
        CALL gapTextRead
        LD DE,1
editorWrapMeasureStep:
        CP 9
        JP Z,editorWrapMeasureFull
        LD HL,(v_visualColumn)
        ADD HL,DE
        LD A,(v_visualColumnHi)
        ADC A,D
        LD (v_visualColumn),HL
        LD (v_visualColumnHi),A
        JP editorWrapRememberMeasure
editorWrapMeasureDirty:
        CALL editorClampToText
editorWrapMeasureFull:
        CALL editorMeasureCursor
editorWrapRememberMeasure:
        LD HL,(v_currentLine)
        LD (editorWrapMeasured),HL
        LD HL,(v_column)
        LD (editorWrapMeasuredAt),HL
editorWrapVisual:
        LD HL,(v_visualColumn)
        LD A,(v_visualColumnHi)
        RET

    MACRO EDIT_WRAP_LAST_SLICE
; HL = начало строки. Вернуть A:HL = начало её последнего среза,
; editorWrapNext = следующая строка и editorWrapEnd = длина разделителя.
editorWrapLastSlice:
        PUSH HL
        CALL nextLine
        LD (editorWrapNext),HL
        LD (editorWrapEnd),A
        LD E,A
        LD D,0
        CALL nativeMath.sub_hl_de
        POP DE
        CALL nativeMath.sub_hl_de
        LD B,H
        LD C,L
        LD A,B
        OR A
        JP NZ,editorWrapMeasureSlice
        LD A,(v_columns)
        RRCA
        RRCA
        RRCA
        AND 1Fh
        CP C
        JP NC,editorWrapShortLine
editorWrapMeasureSlice:
        EX DE,HL
        CALL editorMeasureBytes
        LD B,A
        OR H
        OR L
        RET Z
        LD A,L
        SUB 1
        LD L,A
        LD A,H
        SBC A,0
        LD H,A
        LD A,B
        SBC A,0
        JP editorWrapSplit
editorWrapShortLine:
        XOR A
        LD HL,0
        RET
    ENDM
    IF !EDIT_BANKED
        EDIT_WRAP_LAST_SLICE
    ENDIF
editorWrapEnd: DB 0

; Сдвинуть editorWrapLeft на ширину экрана влево/вправо. Влево допустимо
; для ненулевого начала среза. Вернуть новую колонку в A:HL, DE и флаги рабочие.
editorWrapSubtractWidth:
        LD A,(v_columns)
        LD E,A
        LD D,0
        LD HL,(editorWrapLeft)
        CALL nativeMath.sub_hl_de
        LD A,(editorWrapLeft+2)
        SBC A,0
        JP editorWrapStoreLeft
editorWrapAddWidth:
        LD A,(v_columns)
        LD E,A
        LD D,0
        LD HL,(editorWrapLeft)
        ADD HL,DE
        LD A,(editorWrapLeft+2)
        ADC A,0
editorWrapStoreLeft:
        LD (editorWrapLeft),HL
        LD (editorWrapLeft+2),A
        RET

; HL = начало рабочей строки. Вернуть HL и срез предыдущего экранного ряда,
; CF = 1 на границе текста. Сохраняет BC, DE рабочая пара.
editorWrapPrevious:
        PUSH BC
        PUSH HL
        LD HL,(editorWrapLeft)
        LD A,(editorWrapLeft+2)
        OR H
        OR L
        POP HL
        JP Z,editorWrapPreviousLine
        PUSH HL
        CALL editorWrapSubtractWidth
        POP HL
        JP editorWrapPreviousDone
editorWrapPreviousLine:
        CALL previousLine
        JP Z,editorWrapPreviousLimit
        PUSH HL
        CALL editorWrapLastSlice
        CALL editorWrapStoreLeft
        LD HL,(editorWrapLine)
        DEC HL
        LD (editorWrapLine),HL
        POP HL
editorWrapPreviousDone:
        OR A
        POP BC
        RET
editorWrapPreviousLimit:
        SCF
        POP BC
        RET

; Сравнить A:HL с текущим началом среза. A и HL сохраняются.
editorWrapCompareLeft:
        LD B,A
        LD A,(editorWrapLeft+2)
        LD C,A
        LD A,B
        CP C
        RET NZ
        PUSH HL
        LD HL,(editorWrapLeft)
        EX DE,HL
        POP HL
        CALL compareHLDE
        LD A,B
        RET

;----------------------------------------------------------------------------
; MXOS
;
; Удержать курсор в окне и перерисовать изменившиеся срезы.
;
; вход:
;   Включён Wrap, шрифт и геометрия окна заданы, очередь EXEC доступна.
;
; выход:
;   Экран и координаты курсора соответствуют логической позиции. В EXEC
;   рисование передаётся через очередь. AF, BC, DE и HL рабочие.
;----------------------------------------------------------------------------

editorRefreshWrap:
        CALL editorWrapLocate
        LD A,(editorWrapForward)
        LD B,A
        XOR A
        LD (editorWrapForward),A
        LD A,(editorWrapDirty)
        OR A
        JP NZ,editorWrapFindViewport
        LD A,B
        OR A
        JP NZ,editorWrapKnownTop
        LD A,(editorWrapCursorRow)
        LD B,A
        CALL editorWrapSlot
        CALL editorWrapMatchRow
        LD A,B
        JP Z,editorWrapPlaceAtRow
        CALL editorWrapFindRow
        JP C,editorWrapFindViewport
        CP EDITOR_ROWS
        JP NZ,editorWrapPlaceAtRow
        LD A,1
editorWrapKnownTop:
        CALL editorWrapSlot
        CALL editorWrapReadRow
        LD B,EDITOR_ROWS-1
        JP editorWrapNewViewport

editorWrapFindViewport:
        LD B,0
        LD HL,(v_currentLine)
editorWrapFindTop:
        CALL editorWrapCompareTop
        JP NC,editorWrapNewViewport
        LD A,B
        CP EDITOR_ROWS-1
        JP Z,editorWrapNewViewport
        CALL editorWrapPrevious
        JP C,editorWrapNewViewport
        INC B
        JP editorWrapFindTop
editorWrapNewViewport:
        LD A,B
        LD (editorWrapCursorRow),A
        LD DE,editorWrapNewTop
        CALL editorWrapWriteRow
        LD A,(editorWrapDirty)
        OR A
        JP NZ,editorWrapPaintAll
        CALL editorWrapCompareTop
        JP Z,editorWrapPlaceCursor
        JP C,editorWrapScrollDown
        ; Новый верх выше старого. Считаем только ряды до пересечения окон.
        LD HL,editorWrapTop
        CALL editorWrapReadRow
        LD B,0
editorWrapFindOverlap:
        CALL editorWrapPrevious
        JP C,editorWrapPaintAll
        INC B
        LD A,B
        CP EDITOR_ROWS
        JP Z,editorWrapPaintAll
        PUSH HL
        LD HL,editorWrapNewTop
        CALL editorWrapMatchRow
        POP HL
        JP NZ,editorWrapFindOverlap
        LD A,B
        LD (editorWrapPaintLimit),A
        XOR A
        LD (editorWrapPaintAt),A
    IF EDIT_BANKED
        LD (ebWrapSeedValid),A
    ENDIF
        LD A,(editorWrapFirst)
        SUB B
        JP NC,editorWrapScrollUpIndex
        ADD A,EDITOR_WRAP_SLOTS
editorWrapScrollUpIndex:
        LD (editorWrapFirst),A
        LD A,B
        CALL editorWrapLengthsUp
        LD A,(editorWrapPaintLimit)
        CALL editorWrapPixels
        LD C,A
        LD A,EDITOR_HEIGHT+EDITOR_TEXT_TOP
        SUB C
        LD E,A
        LD B,090h
        LD HL,09000h+EDITOR_TEXT_TOP
        CALL editorWrapCopy
        JP editorWrapPaintTop

editorWrapScrollDown:
        CALL editorWrapFindRow
        JP C,editorWrapPaintAll
        CP EDITOR_ROWS
        JP Z,editorWrapPaintAll
        LD (editorWrapShift),A
        LD B,A
        LD A,EDITOR_ROWS
        SUB B
        LD (editorWrapPaintAt),A
        LD A,EDITOR_ROWS
        LD (editorWrapPaintLimit),A
        LD E,B
        LD D,0
        LD HL,editorRowLengths
        ADD HL,DE
        LD DE,editorRowLengths+EDITOR_ROWS
        LD BC,editorRowLengths
        CALL mon2_memcpy_bc_hl
        LD A,(editorWrapShift)
        CALL editorWrapPixels
        LD L,A
        LD H,090h
        LD A,EDITOR_HEIGHT+EDITOR_TEXT_TOP
        SUB L
        LD E,A
        LD BC,09000h+EDITOR_TEXT_TOP
        CALL editorWrapCopy
        ; Последняя запись старого окна становится первой открывшейся.
        LD A,EDITOR_ROWS
        CALL editorWrapSlot
        PUSH HL
        LD A,(editorWrapShift)
        LD B,A
        LD A,(editorWrapFirst)
        ADD A,B
        CALL editorWrapRingIndex
        LD (editorWrapFirst),A
        CALL editorWrapCommitTop
        POP HL
        CALL editorWrapReadRow
        JP editorWrapStartPaint

editorWrapPaintAll:
        XOR A
        LD (editorWrapFirst),A
        LD (editorWrapPaintAt),A
        LD A,EDITOR_ROWS
        LD (editorWrapPaintLimit),A
editorWrapPaintTop:
        CALL editorWrapCommitTop
        LD HL,editorWrapTop
        CALL editorWrapReadRow
editorWrapStartPaint:
        XOR A
        LD (editorWrapDirty),A
        LD (editorWrapResume),A
        PUSH HL
        COLOR COLOR_TEXT
        LD A,(editorWrapPaintAt)
        CALL editorWrapPixels
        ADD A,8
        LD (mon2_vars.cursorY),A
        POP HL
editorWrapPaintRow:
        ; Рендерер принимает тот же буфер глифов, что и в обычном режиме.
        ; Запись за нижним краем готовит начало ряда для следующей прокрутки.
        LD A,(editorWrapPaintAt)
        LD B,A
        LD A,(editorWrapPaintLimit)
        CP B
        JP NZ,editorWrapPaintGlyphs
        CP EDITOR_ROWS
        JP NZ,editorWrapPaintDone
    IF EDIT_BANKED
        CALL ebWrapRememberBelow
    ENDIF
        CALL editorWrapRecordRow
        JP editorWrapPaintDone
editorWrapPaintGlyphs:
        CALL editorWrapRecordRow
        PUSH HL
        LD HL,(editorWrapLeft)
        LD (v_leftColumn),HL
        LD A,(editorWrapLeft+2)
        LD (v_leftColumnHi),A
        POP HL
        PUSH HL
        CALL drawTextLine
        LD A,(mon2_vars.cursorY)
        ADD A,10
        LD (mon2_vars.cursorY),A
        LD A,(editorWrapPaintAt)
        INC A
        LD (editorWrapPaintAt),A
        POP DE
        CALL editorWrapNextRow
        JP NZ,editorWrapPaintRow
editorWrapClearTail:
    IF EDIT_BANKED
        XOR A
        LD (ebWrapSeedValid),A
    ENDIF
        LD A,(editorWrapPaintAt)
editorWrapForgetTail:
        PUSH AF
        CALL editorWrapSlot
        INC HL
        LD (HL),0
        POP AF
        INC A
        CP EDITOR_WRAP_SLOTS
        JP C,editorWrapForgetTail
        LD A,(editorWrapPaintAt)
        LD B,A
        LD A,(editorWrapPaintLimit)
        SUB B
        JP Z,editorWrapPaintDone
        LD B,A
        ; Повторяем EOF как пустой ряд. Рендерер стирает прежние глифы
        ; пробелами и сбрасывает сохранённую длину каждого ряда.
        XOR A
        LD (editorWrapResume),A
        LD A,(mon2_vars.cursorY)
        LD HL,(v_textEnd)
        CALL editorPaintRows
editorWrapPaintDone:
        LD HL,0
        XOR A
        LD (editorWrapResume),A
        LD (v_leftColumn),HL
        LD (v_leftColumnHi),A
        JP editorWrapPlaceCursor

; HL = логический итератор после подготовки глифов, DE = начало её строки.
; Вернуть HL = начало следующей логической строки или прежней для продолжения.
; Обновить рабочий срез и editorWrapResume. Z = конец документа.
editorWrapNextRow:
        LD A,(editorTabPending)
        OR A
        JP NZ,editorWrapNextSlice
        CALL gapTextRead
        OR A
        RET Z
        CP 13
        JP Z,editorWrapNextLine
editorWrapNextSlice:
        PUSH DE
        CALL editorWrapAddWidth
        POP HL
        LD A,1
        LD (editorWrapResume),A
        OR A
        RET
editorWrapNextLine:
        CALL editorSkipSeparator
        PUSH HL
        LD HL,0
        XOR A
        CALL editorWrapStoreLeft
        LD (editorWrapResume),A
        LD HL,(editorWrapLine)
        INC HL
        LD (editorWrapLine),HL
        POP HL
        OR 1
        RET

; A = экранный индекс от верха окна, включая запись сразу за окном.
editorWrapSlot:
        LD L,A
        LD A,(editorWrapFirst)
        ADD A,L
        CALL editorWrapRingIndex
        LD L,A
        ADD A,A
        ADD A,A
        ADD A,A
        SUB L
        LD L,A
        LD H,0
        LD DE,editorWrapRows
        ADD HL,DE
        RET
editorWrapRingIndex:
        CP EDITOR_WRAP_SLOTS
        RET C
        SUB EDITOR_WRAP_SLOTS
        RET

; Найти рабочий срез в уже нарисованных рядах. CF=1 при промахе.
; При совпадении A = видимый индекс. B, C, DE и HL рабочие.
editorWrapFindRow:
        LD B,0
editorWrapFindRowLoop:
        LD A,B
        CALL editorWrapSlot
        INC HL
        LD A,(HL)
        OR A
        JP Z,editorWrapRowMiss
        DEC HL
        CALL editorWrapMatchRow
        LD A,B
        RET Z
        INC B
        LD A,B
        CP EDITOR_WRAP_SLOTS
        JP C,editorWrapFindRowLoop
editorWrapRowMiss:
        SCF
        RET

; HL = запись. Сравнить пять байтов номера строки и колонки, B сохранён.
editorWrapMatchRow:
        INC HL
        INC HL
        LD DE,editorWrapLine
        LD C,5
editorWrapMatchByte:
        LD A,(DE)
        CP (HL)
        RET NZ
        INC HL
        INC DE
        DEC C
        JP NZ,editorWrapMatchByte
        RET

; Сравнить сохранённый верх с рабочей позицией. HL и B сохранены.
editorWrapCompareTop:
        PUSH BC
        PUSH HL
        LD HL,(editorWrapLine)
        EX DE,HL
        LD HL,(editorWrapTopLine)
        CALL compareHLDE
        JP NZ,editorWrapCompared
        LD HL,(editorWrapTopLeft)
        LD A,(editorWrapTopLeft+2)
        CALL editorWrapCompareLeft
editorWrapCompared:
        POP HL
        POP BC
        RET

; Записать рабочую позицию в слот текущего экранного ряда.
editorWrapRecordRow:
        PUSH HL
        LD A,(editorWrapPaintAt)
        CALL editorWrapSlot
        EX DE,HL
        POP HL
editorWrapWriteRow:
        EX DE,HL
        LD (HL),E
        INC HL
        LD (HL),D
        INC HL
        EX DE,HL
        PUSH HL
        LD HL,editorWrapLine
        EX DE,HL
        LD B,5
        CALL editorWrapCopyBytes
        POP HL
        RET

; HL = слот. Восстановить рабочую позицию, вернуть адрес строки в HL.
editorWrapReadRow:
        LD E,(HL)
        INC HL
        LD D,(HL)
        INC HL
        PUSH DE
        EX DE,HL
        LD HL,editorWrapLine
        LD B,5
        CALL editorWrapCopyBytes
        POP HL
        RET
editorWrapCommitTop:
        LD DE,editorWrapNewTop
        LD HL,editorWrapTop
        LD B,EDITOR_WRAP_ROW_BYTES
editorWrapCopyBytes:
        LD A,(DE)
        LD (HL),A
        INC DE
        INC HL
        DEC B
        JP NZ,editorWrapCopyBytes
        RET

; Перенести сохранённую область через общий путь прокрутки MAIN и EXEC.
editorWrapCopy:
        COLOR COLOR_TEXT
        LD D,48
        JP uiCopyTextRect

; A = сдвиг вниз в рядах. Перенести длины сохранённых рядов так же,
; как битмап. Длины открывшихся рядов описывают старые глифы для стирания.
editorWrapLengthsUp:
        LD C,A
        LD E,A
        LD D,0
        LD HL,editorRowLengths+EDITOR_ROWS-1
        CALL nativeMath.sub_hl_de
        LD DE,editorRowLengths+EDITOR_ROWS-1
        LD A,EDITOR_ROWS
        SUB C
        LD B,A
editorWrapLengthBackward:
        LD A,(HL)
        LD (DE),A
        DEC HL
        DEC DE
        DEC B
        JP NZ,editorWrapLengthBackward
        RET

; A = индекс ряда. Вернуть верхнюю координату в пикселях.
editorWrapPixels:
        LD C,A
        ADD A,A
        ADD A,A
        ADD A,C
        ADD A,A
        ADD A,EDITOR_TEXT_TOP
        RET
editorWrapPlaceAtRow:
        LD (editorWrapCursorRow),A
editorWrapPlaceCursor:
        LD A,(editorWrapCursorRow)
        CALL editorWrapPixels
        ADD A,8
        LD (mon2_vars.cursorY),A
        LD A,(editorWrapX)
        LD L,A
        JP editorCursorX

; Сохранить физический указатель и фазу табуляции до перекодировки KOI.
; HL = указатель, B = фаза. A рабочий, остальные регистры и флаги сохранены.
editorWrapSaveIterator:
        LD (editorWrapIterator),HL
        LD A,B
        LD (editorWrapPhase),A
        RET
; Продолжить подготовку ряда с сохранённой позиции. C = ширина ряда,
; editorTabPending = хвост раскрытия Tab. Выход совпадает с editorPrepareRow.
editorWrapResumeRow:
        LD HL,(editorWrapIterator)
        LD A,(editorWrapPhase)
        LD B,A
        JP editorPrepareVisible

;----------------------------------------------------------------------------
; MXOS
;
; Обработать вертикальные клавиши в текстовом режиме.
;
; вход:
;   Регистровых параметров нет. Раскладка окна актуальна.
;
; выход:
;   Курсор перемещён на один экранный ряд или до 21 ряда в Wrap. Без Wrap
;   действуют обычные обработчики. AF, BC, DE и HL рабочие.
;----------------------------------------------------------------------------

editorArrowUp:
        LD A,(editorWrap)
        OR A
        JP Z,keyHandler_Up
        LD B,1
        JP editorWrapMoveUp
editorArrowDown:
        LD A,(editorWrap)
        OR A
        JP Z,keyHandler_Down
        LD B,1
        JP editorWrapMoveDown
editorWrapPageUp:
        LD A,(editorWrap)
        OR A
        JP Z,editorPageUp
        LD B,EDITOR_PAGE_STEP
editorWrapMoveUp:
        LD A,(editorWrapCursorRow)
        SUB B
        JP C,editorWrapMoveAbove
        CALL editorWrapCachedTarget
        JP NC,editorWrapEndMove
editorWrapMoveUpScan:
        PUSH BC
        CALL editorWrapStartMove
        POP BC
editorWrapUpLoop:
        CALL editorWrapPrevious
        JP C,editorWrapEndMove
        CALL editorWrapDidMove
        DEC B
        JP NZ,editorWrapUpLoop
        JP editorWrapEndMove
editorWrapMoveAbove:
        ; До верхнего края уже известны все экранные ряды.
        CPL
        INC A
        LD C,A
        XOR A
        CALL editorWrapCachedTarget
        JP C,editorWrapMoveUpScan
        LD A,(editorWrapCursorRow)
        LD (editorWrapMoved),A
        LD B,C
        JP editorWrapUpLoop
editorWrapPageDown:
        LD A,(editorWrap)
        OR A
        JP Z,editorPageDown
        LD B,EDITOR_PAGE_STEP
editorWrapMoveDown:
        LD A,(editorWrapCursorRow)
        ADD A,B
        CP EDITOR_WRAP_SLOTS
        JP NC,editorWrapMoveBelow
        CALL editorWrapCachedTarget
        JP NC,editorWrapEndMove
editorWrapMoveDownScan:
        PUSH BC
        CALL editorWrapStartMove
        POP BC
editorWrapDownMeasure:
        PUSH BC
        PUSH HL
        CALL editorWrapLastSlice
        LD (editorWrapLastLeft),HL
        LD (editorWrapLastLeft+2),A
        POP HL
        POP BC
editorWrapDownLoop:
        PUSH BC
        PUSH HL
        LD HL,(editorWrapLastLeft)
        LD A,(editorWrapLastLeft+2)
        CALL editorWrapCompareLeft
        JP Z,editorWrapDownLine
        CALL editorWrapAddWidth
        POP HL
        POP BC
        CALL editorWrapDidMove
        DEC B
        JP NZ,editorWrapDownLoop
        JP editorWrapEndMove
editorWrapDownLine:
        POP HL
        LD A,(editorWrapEnd)
        OR A
        JP Z,editorWrapDownLimit
        LD HL,0
        XOR A
        CALL editorWrapStoreLeft
        LD HL,(editorWrapLine)
        INC HL
        LD (editorWrapLine),HL
        LD HL,(editorWrapNext)
        POP BC
        CALL editorWrapDidMove
        DEC B
        JP NZ,editorWrapDownMeasure
        JP editorWrapEndMove
editorWrapDownLimit:
        POP BC
        XOR A
        LD (editorWrapForward),A
        JP editorWrapEndMove
editorWrapMoveBelow:
        SUB EDITOR_ROWS
        LD C,A
        LD A,EDITOR_ROWS
        CALL editorWrapCachedTarget
        JP C,editorWrapMoveDownScan
        LD B,C
        LD A,C
        INC A
        LD (editorWrapForward),A
        JP editorWrapDownMeasure
editorWrapStartMove:
        CALL editorWrapLocate
        XOR A
        LD (editorWrapMoved),A
        CALL editorWrapSaveGoal
        LD HL,(v_currentLine)
        RET
editorWrapSaveGoal:
        LD A,(v_goalValid)
        OR A
        RET NZ
        LD A,(editorWrapX)
        LD (editorWrapGoal),A
        LD A,1
        LD (v_goalValid),A
        RET
; A = целевой экранный ряд. При попадании загрузить адрес в HL и координаты
; в рабочую запись. C сохранён. CF=1 и B сохранён, если ряд отсутствует.
editorWrapCachedTarget:
        CALL editorWrapSlot
        INC HL
        LD A,(HL)
        OR A
        JP Z,editorWrapCachedMiss
        DEC HL
        PUSH HL
        CALL editorWrapSaveGoal
        CALL editorWrapDidMove
        POP HL
        CALL editorWrapReadRow
        OR A
        RET
editorWrapCachedMiss:
        SCF
        RET
editorWrapDidMove:
        LD A,1
        LD (editorWrapMoved),A
        RET
editorWrapEndMove:
        LD A,(editorWrapMoved)
        OR A
        RET Z
        LD (v_currentLine),HL
        LD HL,(editorWrapLine)
        LD (v_lineNumber),HL
        LD A,(editorWrapGoal)
        LD E,A
        LD D,0
        LD HL,(editorWrapLeft)
        ADD HL,DE
        LD A,(editorWrapLeft+2)
        ADC A,0
        LD (v_goalColumn),HL
        LD (v_goalColumnHi),A
        CALL editorGoalToByte
        ; Граница перед длинной табуляцией может оказаться в предыдущем
        ; ряду. В этом случае ставим курсор сразу после Tab.
        LD A,(editorRemainingHi)
        OR D
        JP NZ,editorIncrementColumn
        LD A,(editorWrapGoal)
        CP E
        RET NC
        JP editorIncrementColumn
