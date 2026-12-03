ebCheckCacheView:
    ld hl,(v_leftColumn)
    ex de,hl
    ld hl,(ebLeft)
    call compareHLDE
    ex de,hl
    ld (ebLeft),hl
    call nz,ebInvalidateRows
    ld a,(v_leftColumnHi)
    ld hl,ebLeftHigh
    cp (hl)
    ld (hl),a
    jp nz,ebInvalidateRows
    ret

ebPrepareCachedRow:
    ld a,(editorWholeRow)
    or a
    jp z,ebOrdinaryRow
    ld a,(editorPartialRow)
    or a
    jp nz,ebOrdinaryRow
    ld a,(ebCacheRows)
    or a
    jp z,ebOrdinaryRow
    push hl
    ld a,(editorWrap)
    or a
    call z,ebCheckCacheView
    pop hl
    push hl
    call ebTextLookup
    jp z,ebRowHit
    pop hl
    call ebPrepareCacheGlyphs
    ld a,GFX_TEXT_STORE
    jp ebPrepared
ebRowHit:
    pop de
    call ebRestoreCacheGlyphs
    ld a,GFX_TEXT_BUFFER
ebPrepared:
    ld (ebRowOp),a
    pop af
    ret
ebOrdinaryRow:
    pop af
    jp editorPrepareRow

; Входы и выходы совпадают с подготовкой обычного ряда. Попадание
; дополнительно восстанавливает хвост Tab и фазу для следующего среза.
ebRestoreCacheGlyphs:
    ld e,(hl)
    inc hl
    ld d,(hl)
    inc hl
    ld c,(hl)
    inc hl
    ld a,(hl)
    ld (editorTabPending),a
    inc hl
    ld a,(hl)
    ld (editorWrapPhase),a
    ex de,hl
    ld a,(editorWrap)
    or a
    jp z,ebRowBufferEnd
    push hl
    call gapPhysical
    ld (editorWrapIterator),hl
    pop hl
ebRowBufferEnd:
    push hl
    ld a,(v_columns)
    sub c
    ld e,a
    ld d,0
    ld hl,editorRowBuffer
    add hl,de
    ex de,hl
    pop hl
    ret

ebPrepareCacheGlyphs:
    ld a,(v_columns)
    ld c,a
    xor a
    call editorPrepareRow
    push hl
    push de
    push bc
    push hl
    call ebCachePublish
    pop de
    pop bc
    ld (hl),e
    inc hl
    ld (hl),d
    inc hl
    ld (hl),c
    inc hl
    ld a,(editorTabPending)
    ld (hl),a
    inc hl
    ld a,(editorWrapPhase)
    ld (hl),a
    pop de
    pop hl
    ret

ebPaintRow:
    ld a,(ebRowOp)
    or a
    jp z,ebPrintLim
    ld (ebQOperation),a
    cp GFX_TEXT_BUFFER
    jp nz,ebPaintNew
    ld a,(editorTextLength)
    or a
    jp z,ebPrintLim            ; The local buffer contains the blank tail.
    jp ebSendRow
ebPaintNew:
    ld a,(editorTextLength)
    or a
    jp z,ebPaintStore
    push bc
    ld c,a
    ld b,0
    ld hl,editorRowBuffer
    add hl,bc
ebTrimTail:
    dec hl
    ld a,(hl)
    cp 32
    jp nz,ebTrimDone
    dec c
    jp nz,ebTrimTail
ebTrimDone:
    ld a,c
    pop bc
ebPaintStore:
    push af
    ld a,(ebCacheStride)
    ld b,a
    pop af
    ld de,editorRowBuffer
ebSendRow:
    ld hl,(ebSlotAddress)
    jp ebQueueCommand

    INCLUDE "hex-text-return.inc"
    INCLUDE "keyboard.inc"
    INCLUDE "text-settings.inc"
    INCLUDE "text-find-entry.inc"

; Run one slice after an empty keyboard poll. Scan at most 32 logical bytes
; and prepare at most one visible row. The write goes directly to MAIN.
ebPrefetch:
    ld hl,(v_leftColumn)
    ld a,(v_leftColumnHi)
    or h
    ret nz
    ld a,l
    cp EDIT_PREFETCH_LEFT_LIMIT
    ret nc
    call ebCheckCacheView
    ld hl,(v_topLine)
    ex de,hl
    ld hl,(ebPrefetchTop)
    call compareHLDE
    jp nz,ebPrefetchStart
    ld a,(ebPrefetchPhase)
    or a
    jp z,ebPrefetchStart
    inc a
    ret z
    ld hl,(ebScanPointer)
    ld b,EDIT_SCAN_BYTES
    dec a
    dec a
    jp nz,ebScanBack
ebScanForward:
    call gapTextRead
    or a
    jp z,ebPrefetchBack
    cp 13
    inc hl
    jp nz,ebScanMore
    dec hl
    call editorSkipSeparator
    ld a,(ebPrefetchSkip)
    or a
    jp z,ebPrefetchForwardRow
    dec a
    ld (ebPrefetchSkip),a
    jp z,ebPrefetchForwardRow
ebScanMore:
    dec b
    jp nz,ebScanForward
ebSaveScan:
    ld (ebScanPointer),hl
    ret
ebPrefetchForwardRow:
    ld (ebScanPointer),hl
    call gapTextRead
    or a
    jp z,ebPrefetchBack
    call ebPrefetchRow
    ld hl,ebPrefetchLeft
    dec (hl)
    ret nz
ebPrefetchBack:
    ld a,2
    ld (ebPrefetchPhase),a
    call ebPrefetchLimit
    ld hl,(ebPrefetchTop)
    jp ebStartBackLine
ebPrefetchStart:
    ex de,hl
    ld (ebPrefetchTop),hl
    ld (ebScanPointer),hl
    ld a,EDITOR_ROWS
    ld (ebPrefetchSkip),a
    ld a,1
    ld (ebPrefetchPhase),a
    call ebPrefetchLimit
    ld a,(ebBelowValid)
    or a
    ret z
    ld hl,(ebBelowTop)
    ex de,hl
    ld hl,(ebPrefetchTop)
    call compareHLDE
    ret nz
    xor a
    ld (ebPrefetchSkip),a
    ld hl,(ebBelow)
    jp ebPrefetchForwardRow

; Foreground drawing already knows the first logical row after the viewport.
; Keep that anchor so the idle job can skip traversing the visible page.
ebObserveBottom:
    push af
    ld a,(mon2_vars.cursorY)
    cp EDITOR_LAST_Y
    jp nz,ebObserveDone
    ld a,(editorWholeRow)
    or a
    jp z,ebObserveDone
    ld (ebBelow),hl
    push hl
    ld hl,(v_topLine)
    ld (ebBelowTop),hl
    pop hl
    ld (ebBelowValid),a
ebObserveDone:
    pop af
    ret

ebPrefetchLimit:
    ld a,(ebCacheRows)
    ; Leave room for a recently visited screen as well as the visible one.
    cp 3*EDITOR_ROWS
    jp c,ebPrefetchNoReserve
    sub EDITOR_ROWS
ebPrefetchNoReserve:
    sub EDITOR_ROWS
    or a
    rra
    cp 2*EDITOR_ROWS
    jp c,ebPrefetchSetLimit
    ld a,2*EDITOR_ROWS
ebPrefetchSetLimit:
    ld (ebPrefetchLeft),a
    ret

ebStartBackLine:
    push hl
    ld hl,(v_textBeginLo)
    ex de,hl
    pop hl
    call compareHLDE
    jp z,ebPrefetchDone
    call editorBackSeparator
    call compareHLDE
    jp z,ebSaveScan
    dec hl
    jp ebSaveScan
ebScanBack:
    push hl
    ld hl,(v_textBeginLo)
    ex de,hl
    pop hl
ebScanBackByte:
    call compareHLDE
    jp z,ebPrefetchBackRow
    call gapTextRead
    cp 13
    jp z,ebScanAfterCR
    dec hl
    dec b
    jp nz,ebScanBackByte
    jp ebSaveScan
ebScanAfterCR:
    inc hl
ebPrefetchBackRow:
    push hl
    call ebPrefetchRow
    pop hl
    ld a,(ebPrefetchLeft)
    dec a
    ld (ebPrefetchLeft),a
    jp nz,ebStartBackLine
ebPrefetchDone:
    ld a,0FFh
    ld (ebPrefetchPhase),a
    ret

ebPrefetchRow:
    push hl
    call ebTextLookup
    pop hl
    ret z
    call ebPrepareCacheGlyphs
    call ebPadCacheGlyphs
    ld hl,editorRowBuffer
    ld a,(ebCacheStride)
    ld c,a
    ld b,0
    jp ebPrefetchPublish

ebPadCacheGlyphs:
    ld a,(v_columns)
    sub c
    ld b,a
    ld a,(ebCacheStride)
    sub b
    ret z
    ld b,a
    ld a,32
ebPrefetchPad:
    ld (de),a
    inc de
    dec b
    jp nz,ebPrefetchPad
    ret

    EDIT_WRAP_LAST_SLICE
    INCLUDE "wrap-prefetch.inc"
    INCLUDE "keyboard-handlers.inc"
    INCLUDE "text-find-match.inc"
