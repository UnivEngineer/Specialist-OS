; File-backed help viewer. Include after ui-modal.inc and file-io.inc or
; elsewhere in the same image. Client supplies:
; UI_HELP_OPEN (HL=modal descriptor), UI_HELP_KEY (A=key, CF=Ctrl),
; UI_HELP_CLOSE, UI_HELP_COLOR (sets/help palette, preserves BC/DE/HL),
; UI_HELP_BUFFER (128 writable bytes, disjoint from flHandle).
; UI_HELP_EXTERNAL_BUFFERS places uiHelpIndex and uiHelpRow in caller BSS.
; Sizes: UI_HELP_INDEX_BYTES and UI_HELP_COLUMNS, respectively.
; uiShowHelp: HL=absolute ASCIIZ path. Returns CF/A on failure.
; Format: KOI8-R, LF or CRLF, Tab stops at columns 13 and 26 (zero based).
; Строки прокручиваются до 255 знакомест. Буфер содержит только видимую часть.
    INCLUDE "ui-help-metrics.inc"
    INCLUDE "ui-compact-scroll.inc"
UI_HELP_BLOCK       = 128
UI_HELP_INDEX_LAST  = 56
UI_HELP_INDEX_BYTES = (UI_HELP_INDEX_LAST/8+1)*4
UI_HELP_BITMAP      = 09000h+(UI_HELP_TEXT_X/8)*256+UI_HELP_Y-1
UI_HELP_BAR_Y       = UI_HELP_TOP+UI_HELP_HEIGHT-6
UI_HELP_BAR_HEIGHT  = 5
    ASSERT UI_HELP_Y+UI_HELP_BODY <= UI_HELP_BAR_Y

    INCLUDE "ui-help-file.inc"
    IFNDEF UI_HELP_MEMORY_COPY
    DEFINE UI_HELP_MEMORY_COPY uiHelpCopyLocal
    ENDIF

uiShowHelp:
    call uiHelpOpenFile
    ret c
    ld hl,0
    ld (uiHelpMemory),hl
    jp uiHelpStart

; HL = буфер с двухбайтным размером и текстом. Для FAR банк задан
; исполнителем UI_HELP_MEMORY_COPY. CF/A и жизненный цикл окна как у uiShowHelp.
uiShowHelpMemory:
    ld de,uiHelpMemoryEnd
    ld bc,2
    push hl
    call UI_HELP_MEMORY_COPY
    pop hl
    ret c
    inc hl
    inc hl
    ld (uiHelpMemory),hl
    call flClear
uiHelpStart:
    xor a
    ld (uiHelpError),a
    ld (uiHelpRemaining),a
    ld (uiHelpColumn),a
    ld (uiHelpWide),a
    ld a,(FONT_ENGINE_HEADER+5)
    ld b,a
    ld a,UI_HELP_TEXT_PIXELS
    ld c,0
uiHelpFit:
    sub b
    jp c,uiHelpFitDone
    inc c
    jp uiHelpFit
uiHelpFitDone:
    ld a,c
    ld (uiHelpVisible),a
    ld hl,0
uiHelpCount:
    push hl
    call uiHelpCheckpoint
    call uiHelpLine
    pop hl
    jp c,uiHelpCountDone
    ld a,(uiHelpWide)
    cp c
    jp nc,uiHelpCountNext
    ld a,c
    ld (uiHelpWide),a
uiHelpCountNext:
    inc hl
    ld a,h
    and 80h
    jp z,uiHelpCount
    ld a,DOS_ERR_ARGUMENT
    scf
    jp uiHelpRelease
uiHelpCountDone:
    ld a,(uiHelpError)
    or a
    jp nz,uiHelpCloseError
    ld (uiHelpScroll.total),hl
    ld a,(uiHelpWide)
    ld (uiHelpHorizontalScroll.total),a
    ld b,a
    ld a,(uiHelpVisible)
    ld c,a
    ld a,b
    sub c
    jp nc,uiHelpWideReady
    xor a
uiHelpWideReady:
    ld (uiHelpWide),a
    ld de,UI_HELP_ROWS
    call uiHelpMath.sub_hl_de
    jp nc,uiHelpLastReady
    ld hl,0
uiHelpLastReady:
    ld (uiHelpLast),hl
    ld hl,uiHelpDescriptor
    call UI_HELP_OPEN
    call UI_HELP_COLOR
    ld hl,uiHelpTitle
    call uiModalTitle
    ld hl,0FFFFh
    ld (uiHelpStreamLine),hl
    ld hl,0
    jp uiHelpFullPage
uiHelpPage:
    ex de,hl
    ld hl,(uiHelpScroll.position)
    call uiHelpMath.sub_hl_de         ; old - new
    ld a,h
    or l
    jp z,uiHelpRead
    ex de,hl
    ld (uiHelpScroll.position),hl
    inc de
    ld a,d
    or e
    jp z,uiHelpStepDown
    dec de
    dec de
    ld a,d
    or e
    jp z,uiHelpStepUp
uiHelpFullPage:
    ld (uiHelpScroll.position),hl
    call uiHelpGoto
    jp c,uiHelpCloseModal
    ld bc,UI_HELP_ROWS*256+UI_HELP_Y+7
uiHelpPaintLine:
    push bc
    call uiHelpNextRow          ; EOF leaves a blank row
    pop bc
    push bc
    ld a,c
    call uiHelpPrintRow
    pop bc
    ld a,c
    add a,10
    ld c,a
    dec b
    jp nz,uiHelpPaintLine
    ld hl,uiHelpHorizontalScroll
    call uiDrawCompactScroll
    jp uiHelpPaintTrack
uiHelpStepDown:
    ld de,UI_HELP_ROWS-1
    add hl,de
    call uiHelpReadEdge
    jp c,uiHelpCloseModal
    ld hl,UI_HELP_BITMAP+10
    ld bc,UI_HELP_BITMAP
    ld a,UI_HELP_Y+7+(UI_HELP_ROWS-1)*10
    jp uiHelpCopy
uiHelpStepUp:
    call uiHelpReadEdge
    jp c,uiHelpCloseModal
    ld hl,UI_HELP_BITMAP
    ld bc,UI_HELP_BITMAP+10
    ld a,UI_HELP_Y+7
uiHelpCopy:
    push af
    call UI_HELP_COLOR
    ld de,(UI_HELP_TEXT_PIXELS/8)*256+10*(UI_HELP_ROWS-1)
    call uiCopyTextRect
    pop af
    call uiHelpPrintRow
uiHelpPaintTrack:
    ld a,(uiHelpError)
    or a
    jp nz,uiHelpDrawError
    ld hl,uiHelpScroll
    call uiDrawCompactScroll
uiHelpRead:
    IFDEF UI_HELP_STEPPED
    xor a
    ret
    ELSE
    call UI_HELP_KEY
    ENDIF
uiHelpKey:
    jp c,uiHelpControl
    cp 08h
    jp z,uiHelpLeft
    cp 18h
    jp z,uiHelpRight
    ld de,0FFFFh
    cp 19h
    jp z,uiHelpMove
    ld de,1
    cp 1Ah
    jp z,uiHelpMove
    jp uiHelpCloseOk
uiHelpControl:
    cp 08h
    jp z,uiHelpLeft
    cp 18h
    jp z,uiHelpRight
    ld de,-UI_HELP_ROWS & 0FFFFh
    cp 19h
    jp z,uiHelpMove
    ld de,UI_HELP_ROWS
    cp 1Ah
    jp z,uiHelpMove
    jp uiHelpCloseOk
uiHelpLeft:
    ld a,(uiHelpColumn)
    or a
    jp z,uiHelpRead
    dec a
    jp uiHelpHorizontal
uiHelpRight:
    ld a,(uiHelpWide)
    ld b,a
    ld a,(uiHelpColumn)
    cp b
    jp z,uiHelpRead
    inc a
uiHelpHorizontal:
    ld (uiHelpColumn),a
    ld hl,(uiHelpScroll.position)
    jp uiHelpFullPage
uiHelpMove:
    ld hl,(uiHelpScroll.position)
    add hl,de
    ld a,h
    or a
    jp p,uiHelpCheckLast
    ld hl,0
uiHelpCheckLast:
    ex de,hl
    ld hl,(uiHelpLast)
    ex de,hl
    call mon2_cmp_hl_de
    jp c,uiHelpPage
    ex de,hl
    jp uiHelpPage
uiHelpDrawError:
    scf
    jp uiHelpCloseModal
uiHelpCloseOk:
    xor a
uiHelpCloseModal:
    call uiHelpRelease
    push af
    call UI_HELP_CLOSE
    pop af
    IFDEF UI_HELP_STEPPED
    ret c
    ld a,1
    or a
    ENDIF
    ret
uiHelpCloseError:
    scf
uiHelpRelease:
    push af
    ld hl,(uiHelpMemory)
    ld a,h
    or l
    jp z,uiHelpCloseFile
    pop af
    ret
uiHelpCloseFile:
    pop af
    jp flClose

uiHelpPrintRow:
    ld (mx_cursorY),a
    ld a,UI_HELP_TEXT_X/2
    ld (mx_cursorX),a
    call UI_HELP_COLOR
    ld hl,uiHelpRow
    ld a,(uiHelpVisible)
    ld c,a
    ld b,0
    jp FONT_ENGINE_LIM

uiHelpReadEdge:
    call uiHelpGoto
    ret c
    call uiHelpNextRow
    ld a,(uiHelpError)
    or a
    ret z
    scf
    ret
uiHelpNextRow:
    call uiHelpLine
    ret c
    ld hl,(uiHelpStreamLine)
    inc hl
    ld (uiHelpStreamLine),hl
    or a
    ret

; Save a 32-bit file position every eight rows during the initial count.
; The last checkpoint also serves arbitrarily long files.
uiHelpCheckpoint:
    ld a,h
    or a
    ret nz
    ld a,l
    cp UI_HELP_INDEX_LAST+1
    ret nc
    and 7
    ret nz
    ld a,l
    call uiHelpIndexAddress
    push hl
    ld hl,(flHandle+FH_POSITION)
    ld a,(uiHelpRemaining)
    ld e,a
    ld d,0
    call uiHelpMath.sub_hl_de
    ex de,hl
    pop hl
    ld (hl),e
    inc hl
    ld (hl),d
    inc hl
    ex de,hl
    ld hl,(flHandle+FH_POSITION+2)
    jp nc,uiHelpCheckpointHigh
    dec hl
uiHelpCheckpointHigh:
    ex de,hl
    ld (hl),e
    inc hl
    ld (hl),d
    ret
uiHelpIndexAddress:
    rrca
    ld e,a
    ld d,0
    ld hl,uiHelpIndex
    add hl,de
    ret

; Advance the current buffered stream when close enough. Otherwise seek to
; the latest checkpoint at or before the requested row, then skip its tail.
uiHelpGoto:
    ld (uiHelpTarget),hl
    ex de,hl
    ld hl,(uiHelpStreamLine)
    ex de,hl
    call uiHelpMath.sub_hl_de
    jp c,uiHelpGotoIndexed
    ld a,h
    or a
    jp nz,uiHelpGotoIndexed
    ld a,l
    cp 8
    jp c,uiHelpSkip
uiHelpGotoIndexed:
    ld hl,(uiHelpTarget)
    ld de,UI_HELP_INDEX_LAST
    call mon2_cmp_hl_de
    jp c,uiHelpGotoCheckpoint
    ex de,hl
uiHelpGotoCheckpoint:
    ld a,l
    and 0F8h
    ld l,a
    ld h,0
    ld (uiHelpStreamLine),hl
    call uiHelpIndexAddress
    ld d,h
    ld e,l
    inc de
    inc de
    inc de
    inc de
    ld bc,flHandle+FH_SEEK
    call mon2_memcpy_bc_hl
    xor a
    ld (uiHelpRemaining),a
    ld hl,(uiHelpMemory)
    ld a,h
    or l
    jp nz,uiHelpSeekMemory
    ld a,FILE_OP_SEEK
    call flCall
    ret c
    jp uiHelpSkipIndexed
uiHelpSeekMemory:
    ld hl,(flHandle+FH_SEEK)
    ld (flHandle+FH_POSITION),hl
uiHelpSkipIndexed:
    ld hl,(uiHelpStreamLine)
    ex de,hl
    ld hl,(uiHelpTarget)
    call uiHelpMath.sub_hl_de
uiHelpSkip:
    ld a,h
    or l
    ret z
    push hl
    call uiHelpNextRow
    pop hl
    jp c,uiHelpSkipEnd
    dec hl
    jp uiHelpSkip
uiHelpSkipEnd:
    ld a,(uiHelpError)
    or a
    ret z
    scf
    ret

; Return one padded row, CF only if no more rows. Read chunks on demand.
uiHelpLine:
    ld hl,uiHelpRow
    ld b,UI_HELP_COLUMNS
uiHelpPad:
    ld (hl),' '
    inc hl
    dec b
    jp nz,uiHelpPad
    ld hl,uiHelpRow
    ld c,0
uiHelpCharacter:
    call uiHelpByte
    jp c,uiHelpLineEnd
    cp 10
    ret z
    cp 13
    jp z,uiHelpCharacter
    ld b,a
    ld a,c
    cp 0FFh
    jp z,uiHelpCharacter
    ld a,b
    cp 9
    jp z,uiHelpTab
    cp 32
    jp nc,uiHelpStore
    ld a,' '
uiHelpStore:
    call uiHelpCell
    jp uiHelpCharacter
uiHelpTab:
    ld a,c
    cp 13
    ld d,13
    jp c,uiHelpTabFill
    cp 26
    ld d,26
    jp c,uiHelpTabFill
    ld a,' '
    jp uiHelpStore
uiHelpTabFill:
    ld a,' '
    call uiHelpCell
    ld a,c
    cp d
    jp c,uiHelpTabFill
    jp uiHelpCharacter
; C — абсолютная колонка, HL — следующий доступный байт видимой строки.
uiHelpCell:
    ld b,a
    ld a,(uiHelpColumn)
    ld e,a
    ld a,c
    sub e
    jp c,uiHelpCellNext
    ld e,a
    ld a,(uiHelpVisible)
    cp e
    jp c,uiHelpCellNext
    jp z,uiHelpCellNext
    ld (hl),b
    inc hl
uiHelpCellNext:
    inc c
    ret
uiHelpLineEnd:
    ld a,c
    or a
    ret nz
    scf
    ret

; Carry on EOF or on a recorded I/O error. Preserve BC/DE/HL.
uiHelpByte:
    push hl
    ld a,(uiHelpRemaining)
    or a
    jp nz,uiHelpTake
    ld a,(uiHelpError)
    or a
    jp nz,uiHelpEof
    ld a,(flHandle+FH_EOF)
    or a
    jp nz,uiHelpEof
    push bc
    push de
    ld hl,UI_HELP_BUFFER
    ld (flHandle+FH_BUFFER),hl
    ld hl,UI_HELP_BLOCK
    ld (flHandle+FH_COUNT),hl
    ld hl,(uiHelpMemory)
    ld a,h
    or l
    jp nz,uiHelpRefillMemory
    ld a,FILE_OP_READ
    call flCall
    jp uiHelpRefillDone
uiHelpRefillMemory:
    call uiHelpMemoryBlock
uiHelpRefillDone:
    pop de
    pop bc
    jp nc,uiHelpFilled
    ld (uiHelpError),a
    jp uiHelpEof
uiHelpFilled:
    ld hl,UI_HELP_BUFFER
    ld (uiHelpNext),hl
    ld a,(flHandle+FH_COUNT)
    or a
    jp z,uiHelpEof
uiHelpTake:
    dec a
    ld (uiHelpRemaining),a
    ld hl,(uiHelpNext)
    ld a,(hl)
    inc hl
    ld (uiHelpNext),hl
    pop hl
    or a
    ret
uiHelpEof:
    pop hl
    scf
    ret

; Следующие не более UI_HELP_BLOCK байт из временного кеша. Синхронизируем
; поле позиции с файловым путём для общей обработки контрольных точек.
uiHelpMemoryBlock:
    ld hl,(flHandle+FH_POSITION)
    ex de,hl
    ld hl,(uiHelpMemoryEnd)
    call uiHelpMath.sub_hl_de
    ld a,h
    or l
    jp nz,uiHelpMemoryRemaining
    ld (flHandle+FH_COUNT),hl
    ret
uiHelpMemoryRemaining:
    ld a,h
    or a
    jp nz,uiHelpMemoryFull
    ld a,l
    cp UI_HELP_BLOCK
    jp c,uiHelpMemorySize
uiHelpMemoryFull:
    ld hl,UI_HELP_BLOCK
uiHelpMemorySize:
    ld (flHandle+FH_COUNT),hl
    ld b,h
    ld c,l
    add hl,de
    ld (flHandle+FH_POSITION),hl
    ld hl,(uiHelpMemory)
    add hl,de
    ld de,UI_HELP_BUFFER
    jp UI_HELP_MEMORY_COPY

    IFNDEF UI_HELP_STEPPED
; HL = источник, DE = приёмник, BC = длина. CF=0 после локального копирования.
uiHelpCopyLocal:
    push de
    push hl
    add hl,bc
    ex de,hl
    pop hl
    pop bc
    call mon2_memcpy_bc_hl
    xor a
    ret
    ENDIF

uiHelpTitle:    DB 'Help',0
uiHelpDescriptor:
    DB UI_HELP_TOP+UI_MODAL_TITLE_BASELINE,UI_HELP_Y,UI_HELP_BODY,0,0
    DW 0
    G_MODAL_WINDOW 80h,UI_HELP_LEFT,UI_HELP_TOP,UI_HELP_WIDTH,UI_HELP_HEIGHT
    G_LINE 80h,UI_HELP_LEFT+4,UI_HELP_TOP+UI_MODAL_TITLE_RULE,UI_HELP_WIDTH-8
    DB 0
uiHelpScroll:           UI_SCROLLBAR UI_HELP_SCROLL_X,UI_HELP_Y,UI_HELP_BODY,8,0,0,UI_HELP_ROWS,0
uiHelpHorizontalScroll: UI_SCROLLBAR UI_HELP_TEXT_X,UI_HELP_BAR_Y,UI_HELP_TEXT_PIXELS,UI_HELP_BAR_HEIGHT,1,0,0,0
uiHelpLast:         DW            0
uiHelpTarget:       DW            0
uiHelpStreamLine:   DW            0
    IFNDEF UI_HELP_EXTERNAL_BUFFERS
uiHelpIndex:        DS            UI_HELP_INDEX_BYTES,0
    ENDIF
uiHelpColumn        = uiHelpHorizontalScroll.position
uiHelpVisible       = uiHelpHorizontalScroll.visible
uiHelpWide:         DB            0
uiHelpMemory:       DW            0
uiHelpMemoryEnd:    DW            0
uiHelpNext:         DW            0
uiHelpRemaining:    DB            0
uiHelpError:        DB            0
    IFNDEF UI_HELP_EXTERNAL_BUFFERS
uiHelpRow:          DS            UI_HELP_COLUMNS,0
    ENDIF

    MODULE uiHelpMath
    DEFINE MATH_SUB
    INCLUDE "math.inc"
    ENDMODULE
