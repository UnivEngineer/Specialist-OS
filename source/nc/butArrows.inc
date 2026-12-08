;----------------------------------------------------------------------------
; MXOS NC.COM
; Клавиши перемещения курсора
;
; 2013-12-18 Дизассемблировано vinxru
; 2022-02-16 Доработано SpaceEngineer
;----------------------------------------------------------------------------

; ---------------------------------------------------------------------------
; Перемещение внутри активного прямоугольника панели.
ncPanelKey:
            ld      e,a
            ld      hl,state.panelA_filesCnt
            call    readBytePanel
            or      a
            jp z,   ncArrowSelectionChanged
            dec     a
            ld      d,a
            ld      hl,state.panelA_curFile
            call    readBytePanel
            ld      c,a
            ld      b,P_FILE_LIST_H
            ld      a,e
            call    panelViewKey
            jp nc,  mainLoop_editDone

; ---------------------------------------------------------------------------
; Расчет нового положения указателей и скроллинг панели, если надо

scrollPanel:
            push af
            ld      hl,state.panelA_filesCnt
            call    readBytePanel
            or      a
            pop     bc
            jp z,   ncArrowSelectionChanged
            ld      a,b
            ld      hl,state.panelA_curFile
            call    writeBytePanel

            ld      hl,state.panelA_firstFile
            call    readBytePanel
            ld      e,a
            ld      d,0
            ld      h,d
            ld      l,b
            ld      a,(ncVisibleCount)
            ld      b,a
            call    panelViewReveal
            ld      a,l
            sub     e
            jp z,   ncArrowSelectionChanged
            ld      b,1
            jp nc,  scrollDeltaReady
            cpl
            inc     a
            inc     b
scrollDeltaReady:
    IF NC_BITMAP_SCROLL
            ld      (vars.scrollRows),a
    ENDIF
            ld      a,l
            ld      hl,state.panelA_firstFile
            call    writeBytePanel
            push bc
            call ncPanelIndicator
            pop bc

    IF NC_BITMAP_SCROLL
            call    scrollBitmapPanel
            jp c,   scrollFinished
    ENDIF
            ; перерисовываем только список файлов
            ; b = направление
            call    printFilePanel

ncArrowSelectionChanged:
            call printInfoLine
            jp mainLoop

scrollFinished:
            ; Курсор уже нарисован после первой строки списка.
            call    printInfoLine
            jp      mainLoop_cursorReady

; ---------------------------------------------------------------------------
