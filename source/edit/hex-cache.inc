; Менеджер HEX передаёт общему кэшу номер экранного ряда. Индекс по
; младшим битам номера сохраняет смежность слотов для пакетного вывода.
hexCacheSlots   = ebCacheRows
hexCacheMask    = ebCacheMask
hexCacheAddress = ebSlotAddress
hexCacheReset   = ebInvalidateRows

hexCacheLookup:
    ld hl,(hexDisplayRow)
hexLookupRow:
    ld a,(ebCacheRows)
    or a
    jp z,hexCacheDisabled
    push hl
    ld hl,0
    ld (ebCacheLeft),hl
    xor a
    ld (ebCacheLeft+2),a
    pop de
    ld a,e
    jp ebCacheFind
hexCacheDisabled:
    ld hl,0
    ld (ebSlotAddress),hl
    or 1
    ret

hexCachePublish:
    ld a,(ebCacheRows)
    or a
    ret z
    jp ebCachePublish

; HL = номер изменённого ряда. Удалить совпавший тег из общего кэша.
hexCacheDrop:
    push hl
    call hexLookupRow
    jp nz,hexCacheDropDone
    ld hl,(ebCacheTag)
    ld (hl),0
hexCacheDropDone:
    ld hl,0FFFFh
    ld (ebHexPrefetchTop),hl
    pop hl
    ret

; Prepare one glyph row per idle slice, first ahead, then behind. Leave
; all visible rows in the cache window.
hexPrefetchRow:
    ld hl,(hexTop)
    ex de,hl
    ld hl,(ebHexPrefetchTop)
    call compareHLDE
    jp z,hexPrefetchNext
    ex de,hl
    ld (ebHexPrefetchTop),hl
    xor a
    ld (hexPrefetchBack),a
    ld a,(hexBar.visible)
    ld e,a
    ld d,0
    add hl,de
    ld (hexPrefetchAt),hl
    ld a,(hexCacheSlots)
    ld b,a
    sub e
    ld c,a                      ; slots beyond the visible page
    ld a,e
    dec a
    ld d,a
    ld a,b
    and 80h
    ld a,d
    jp z,hexPrefetchLimit
    add a,a                    ; enough space for two pages of lookahead
hexPrefetchLimit:
    cp c
    jp c,hexPrefetchPlan
    ld a,c
hexPrefetchPlan:
    ld (hexPrefetchAhead),a
    ld (hexPrefetchLeft),a
hexPrefetchNext:
    ld a,(hexPrefetchLeft)
    or a
    jp z,hexPrefetchReverse
    dec a
    ld (hexPrefetchLeft),a
    ld hl,(hexPrefetchAt)
    ex de,hl
    ld hl,(hexBar.total)
    call compareHLDE
    jp c,hexPrefetchReverse
    jp z,hexPrefetchReverse
    ex de,hl
    push hl
    ld a,(hexPrefetchBack)
    or a
    jp nz,hexPrefetchPrev
    inc hl
    jp hexPrefetchNextIndex
hexPrefetchPrev:
    dec hl
hexPrefetchNextIndex:
    ld (hexPrefetchAt),hl
    pop hl
    call hexDecodeRow
    call hexCacheLookup
    ret z
    ld a,(hexSummary)
    or a
    jp nz,hexPrefetchBlock
    call hexSetCount
    or a
    jp z,hexPrefetchEOF
    call hexSelectLine
    call hexFormatData
    jp hexPrefetchCopy
hexPrefetchBlock:
    call hexFormatBlock
    jp hexPrefetchCopy
hexPrefetchEOF:
    call hexMakeEOF
hexPrefetchCopy:
    ld hl,hexRow
    ld a,(hexLineLen)
    ld c,a
    ld b,0
    jp ebPrefetchPublish

hexPrefetchReverse:
    ld a,(hexPrefetchBack)
    or a
    ret nz
    inc a
    ld (hexPrefetchBack),a
    ld hl,(hexTop)
    ld a,h
    or l
    ret z
    dec hl
    ld (hexPrefetchAt),hl
    ld hl,hexBar.visible
    ld a,(hexCacheSlots)
    sub (hl)
    ld hl,hexPrefetchAhead
    sub (hl)
    ld (hexPrefetchLeft),a
    jp hexPrefetchNext

ebHexPrefetchTop:   DW 0FFFFh
hexPrefetchAt:      DW 0
hexPrefetchLeft:    DB 0
hexPrefetchBack:    DB 0
hexPrefetchAhead:   DB 0
