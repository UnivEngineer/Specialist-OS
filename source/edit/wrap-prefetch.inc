;----------------------------------------------------------------------------
; MXOS
;
; Подготовить следующий экранный ряд WRAP во время ожидания клавиши.
;
; вход:
;   Открыт текстовый оверлей, очередь перед ожиданием отправлена.
;
; выход:
;   За вызов обработан максимум один экранный ряд. Глифы публикуются общим
;   кэшем. Экран, курсор и документ сохранены. AF, BC, DE и HL рабочие.
;----------------------------------------------------------------------------

ebWrapPrefetch:
    ld a,(ebCacheEpoch)
    ld hl,ebWrapPrefetchEpoch
    cp (hl)
    jp nz,ebWrapPrefetchStart
    ld hl,editorWrapTop
    ld de,ebWrapPrefetchTop
    ld b,EDITOR_WRAP_ROW_BYTES
ebWrapCompareTop:
    ld a,(de)
    cp (hl)
    jp nz,ebWrapPrefetchStart
    inc hl
    inc de
    dec b
    jp nz,ebWrapCompareTop
    ld a,(ebWrapPrefetchLeft)
    or a
    ret z
    jp ebWrapPrefetchNext
ebWrapPrefetchStart:
    ld a,(ebCacheEpoch)
    ld (ebWrapPrefetchEpoch),a
    ld de,editorWrapTop
    ld hl,ebWrapPrefetchTop
    ld b,EDITOR_WRAP_ROW_BYTES
    call editorWrapCopyBytes
    call ebPrefetchLimit
    ld a,(ebPrefetchLeft)
    ld (ebWrapPrefetchLeft),a
    xor a
    ld (ebWrapPrefetchResume),a
    ld a,EDITOR_ROWS
    call editorWrapSlot
    inc hl
    ld a,(hl)
    or a
    jp z,ebWrapPrefetchDone
    dec hl
    ex de,hl
    ld hl,ebWrapPrefetchAt
    ld b,EDITOR_WRAP_ROW_BYTES
    call editorWrapCopyBytes
    ld a,(ebWrapSeedValid)
    or a
    jp z,ebWrapPrefetchBound
    ld (ebWrapPrefetchResume),a
    ld hl,(ebWrapSeedByte)
    ld (ebWrapPrefetchByte),hl
    ld hl,(ebWrapSeedTab)
    ld (ebWrapPrefetchTab),hl
    jp ebWrapPrefetchNext
ebWrapPrefetchBound:
    ; Без сохранённого итератора ограничить начальный поиск по длинной строке.
    ld hl,(ebWrapPrefetchAt+4)
    ld a,(ebWrapPrefetchAt+6)
    or h
    jp nz,ebWrapPrefetchDone
    ld a,l
    cp EDIT_PREFETCH_LEFT_LIMIT
    jp nc,ebWrapPrefetchDone
ebWrapPrefetchNext:
    ld hl,ebWrapPrefetchLeft
    dec (hl)
    ld hl,ebWrapPrefetchAt
    call editorWrapReadRow
    push hl
    ld hl,(editorWrapLeft)
    ld (v_leftColumn),hl
    ld a,(editorWrapLeft+2)
    ld (v_leftColumnHi),a
    ld a,(ebWrapPrefetchResume)
    ld (editorWrapResume),a
    or a
    jp z,ebWrapPrefetchFind
    ld hl,(ebWrapPrefetchByte)
    call gapPhysical
    ld (editorWrapIterator),hl
    ld a,(ebWrapPrefetchTab)
    ld (editorTabPending),a
    ld a,(ebWrapPrefetchPhase)
    ld (editorWrapPhase),a
ebWrapPrefetchFind:
    pop hl
    push hl
    call ebTextLookup
    jp z,ebWrapPrefetchHit
    pop hl
    push hl
    call ebPrepareCacheGlyphs
    push hl
    call ebPadCacheGlyphs
    ld hl,editorRowBuffer
    ld a,(ebCacheStride)
    ld c,a
    ld b,0
    call ebPrefetchPublish
    pop hl
    jp ebWrapPrefetchAdvance
ebWrapPrefetchHit:
    call ebRestoreCacheGlyphs
ebWrapPrefetchAdvance:
    ld (ebWrapPrefetchByte),hl
    ld a,(editorWrapPhase)
    ld (ebWrapPrefetchPhase),a
    ld a,(editorTabPending)
    ld (ebWrapPrefetchTab),a
    pop de
    call editorWrapNextRow
    jp z,ebWrapPrefetchDone
    ld a,(editorWrapResume)
    ld (ebWrapPrefetchResume),a
    ld de,ebWrapPrefetchAt
    call editorWrapWriteRow
    jp ebWrapPrefetchRestore
ebWrapPrefetchDone:
    xor a
    ld (ebWrapPrefetchLeft),a
ebWrapPrefetchRestore:
    xor a
    ld (editorWrapResume),a
    ld (v_leftColumnHi),a
    ld hl,0
    ld (v_leftColumn),hl
    ret

; HL = начало строки ниже окна. Сохранить итератор, если это продолжение
; длинной строки. HL сохранён, AF рабочая пара.
ebWrapRememberBelow:
    ld a,(editorWrapResume)
    ld (ebWrapSeedValid),a
    or a
    ret z
    push hl
    ld hl,(editorWrapIterator)
    call gapLogical
    ld (ebWrapSeedByte),hl
    ld a,(editorTabPending)
    ld (ebWrapSeedTab),a
    ld a,(editorWrapPhase)
    ld (ebWrapSeedPhase),a
    pop hl
    ret

ebWrapSeedByte:       DW 0
ebWrapSeedTab:        DB 0
ebWrapSeedPhase:      DB 0
ebWrapPrefetchTop:    DS EDITOR_WRAP_ROW_BYTES,0
ebWrapPrefetchAt:     DS EDITOR_WRAP_ROW_BYTES,0
ebWrapPrefetchResume: DB 0
ebWrapPrefetchByte:   DW 0
ebWrapPrefetchTab:    DB 0
ebWrapPrefetchPhase:  DB 0
