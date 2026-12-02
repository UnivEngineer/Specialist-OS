; EDITCORE owns the row metadata and registers the glyph storage in MAIN.
; Tags contain line DW, continuation DW, unused width, older/newer indices.
; The last byte links entries with the same hash.
EDIT_SCAN_BYTES          = 32
EDIT_PREFETCH_LEFT_LIMIT = 96

;----------------------------------------------------------------------------
; MXOS
;
; Зарегистрировать графическую область и кэш строк EDITCORE в MAIN.
;
; вход:
;   Ширина шрифта доступна по EDIT_MAIN_FONT_WIDTH.
;
; выход:
;   cf = 0 при успехе, ebCacheStride и ebCacheRows заданы. При нехватке места кэш может
;   иметь нулевую ёмкость. При отказе обязательной регистрации cf = 1, a = код.
;----------------------------------------------------------------------------

ebRegisterWorkspace:
    ld hl,EDIT_MAIN_FONT_WIDTH
    ld b,0
    ld a,MEM_OP_GET8
    call mx_memory
    ret c
    ld a,e
    ld c,96
    cp 4
    jp z,ebSetStride
    ld c,64
    cp 6
    jp z,ebSetStride
    ld c,48
ebSetStride:
    ld a,c
    ld (ebCacheStride),a
    ld bc,MEM_RESIDENT_FONT
    ld a,MEM_OP_RESIDENT
    MXOS_CALL_REGS MXOS_DOS_MEMORY
    jp c,ebWorkspaceOnly
    ld a,h
    or l
    jp nz,ebCacheCeilingReady
    ld hl,APP_MEMORY_END
ebCacheCeilingReady:
    ld de,EDIT_MAIN_CACHE
    call nativeMath.sub_hl_de
    jp c,ebWorkspaceOnly
    ld a,(ebCacheStride)
    ld e,a
    ld d,0
    ld b,0
ebCountSlots:
    call nativeMath.sub_hl_de
    jp c,ebRegisterSlots
    inc b
    ld a,b
    cp EDIT_CACHE_MAX_ROWS
    jp nz,ebCountSlots
ebRegisterSlots:
    ld a,b
    ld b,128
    cp b
    jp nc,ebRegisterCapacity
    ld b,64
    cp b
    jp nc,ebRegisterCapacity
    ld b,32
    cp b
    jp nc,ebRegisterCapacity
    ld b,0
ebRegisterCapacity:
    ld a,b
    ld (ebCacheRows),a
    dec a
    ld (ebCacheMask),a
    ld a,b
    call ebGlyphOffset
    ld de,EDIT_MAIN_END-EDIT_MAIN_PACKET
    add hl,de
    ex de,hl
    ld hl,EDIT_MAIN_PACKET
    ld b,0
    ld a,MEM_OP_MAINREGISTER
    MXOS_CALL_REGS MXOS_DOS_MEMORY
    jp nc,ebAllocateCacheTags
    push af
    ld a,(ebCacheRows)
    or a
    jp z,ebWorkspaceFailed
    pop de
    sub 16                     ; A foreign allocation may cap this range.
    jp nc,ebTrySmaller
ebWorkspaceOnly:
    xor a
ebTrySmaller:
    ld b,a
    jp ebRegisterSlots
ebWorkspaceFailed:
    pop af
    ret

; Верх документа зависит от числа реально зарегистрированных слотов.
ebAllocateCacheTags:
    ld a,(ebCacheRows)
    call ebCacheTagOffset
    ld b,h
    ld c,l
    ex de,hl
    ld hl,EDIT_BANK_QUEUE
    call nativeMath.sub_hl_de
    ld (ebCacheTagBase),hl
    ld a,b
    or c
    ret z
    jp ebClearTagBytes

;----------------------------------------------------------------------------
; MXOS
;
; Сбросить общий кэш рядов и фоновую предвыборку.
;
; вход:
;   Регистровых параметров нет.
;
; выход:
;   Записи предыдущего поколения недействительны. Все регистры и флаги сохранены.
;----------------------------------------------------------------------------

ebInvalidateRows:
    push af
    xor a
    ld (ebPrefetchPhase),a
    ld (ebBelowValid),a
    ld (ebWrapPrefetchEpoch),a
    ld (ebWrapSeedValid),a
    push hl
    ld hl,0FFFFh
    ld (ebHexPrefetchTop),hl
    ld hl,ebCacheEpoch
    inc (hl)
    call z,ebClearCache
    pop hl
    pop af
    ret

ebClearCache:
    push hl
    push bc
    push de
    ld a,(ebCacheRows)
    or a
    jp z,ebClearCacheDone
    call ebCacheTagOffset
    ld b,h
    ld c,l
    ld hl,(ebCacheTagBase)
    call ebClearTagBytes
ebClearCacheDone:
    pop de
    pop bc
    pop hl
    ret
ebClearTagBytes:
    ld (hl),0
    inc hl
    dec bc
    ld a,b
    or c
    jp nz,ebClearTagBytes
    inc a
    ld (ebCacheEpoch),a
    or a
    ret

;----------------------------------------------------------------------------
; MXOS
;
; Найти экранный ряд в общем кэше MAIN.
;
; вход:
;   de = номер или адрес ряда, a = младшие биты индекса, ebCacheLeft = срез
;   в визуальных колонках (0 у HEX). Ёмкость кэша положительна.
;
; выход:
;   z = попадание. ebSlotAddress указывает на место глифов, ebCacheTag — на
;   запись EXEC. af, bc, de и hl рабочие.
;----------------------------------------------------------------------------

ebCacheFind:
    ex de,hl
    ld (ebCacheKey),hl
    ld hl,ebCacheMask
    and (hl)
    push af
    call ebCacheTagOffset
    ex de,hl
    ld hl,(ebCacheTagBase)
    add hl,de
    ld (ebCacheTag),hl
    pop af
    call ebGlyphOffset
    ld de,EDIT_MAIN_CACHE
    add hl,de
    ld (ebSlotAddress),hl
    ld hl,(ebCacheTag)
    ld a,(ebCacheEpoch)
    cp (hl)
    ret nz
    inc hl
    ld de,ebCacheKey
    ld b,5
ebCacheCompare:
    ld a,(de)
    cp (hl)
    ret nz
    inc hl
    inc de
    dec b
    jp nz,ebCacheCompare
    ret

; A = индекс или число слотов. HL = A × размер тега.
ebCacheTagOffset:
    ld l,a
    ld h,0
    ld d,h
    ld e,l
    add hl,hl
    ld b,h
    ld c,l
    add hl,hl
    add hl,hl
    add hl,bc
    add hl,de
    ret

; HL = начало логической строки. Для текста ключ включает колонку среза.
ebTextLookup:
    push hl
    ld hl,(v_leftColumn)
    ld (ebCacheLeft),hl
    ld a,(v_leftColumnHi)
    ld (ebCacheLeft+2),a
    xor h
    ld b,a
    pop de
    ld a,l
    xor d
    xor e
    rrca
    rrca
    rrca
    xor b
    jp ebCacheFind

; Опубликовать рассчитанный ключ. Для попадания достаточно сохранить длину и
; состояние продолжения только у текстовых рядов.
ebCachePublish:
    ld hl,(ebCacheTag)
    ld a,(ebCacheEpoch)
    ld (hl),a
    inc hl
    ld de,ebCacheKey
    ld b,5
ebCacheWrite:
    ld a,(de)
    ld (hl),a
    inc hl
    inc de
    dec b
    jp nz,ebCacheWrite
    ret

; HL = буфер EXEC, BC = длина. После фоновой записи опубликовать общий тег.
ebPrefetchPublish:
    ex de,hl
    ld hl,(ebSlotAddress)
    ex de,hl
    call ebToMain
    jp c,ebInvalidateRows
    call ebCachePublish
    ld hl,(ebPrefetched)
    inc hl
    ld (ebPrefetched),hl
    ret

; A=index or capacity; HL=A * stride for the active font.
ebGlyphOffset:
    ld l,a
    ld h,0
    DUP 4
        add hl,hl
    EDUP
    ld a,(ebCacheStride)
    cp 48
    jp z,ebTimesThree
    add hl,hl
    cp 96
    jp z,ebTimesThree
    add hl,hl
    ret
ebTimesThree:
    ld b,h
    ld c,l
    add hl,hl
    add hl,bc
    ret

ebCacheRows:        DB 0
ebCacheStride:      DB 0
ebCacheEpoch:       DB 0
ebCacheMask:        DB 0
ebCacheTag:         DW 0
ebCacheTagBase:     DW EDIT_BANK_QUEUE
ebCacheKey:         DW 0
ebCacheLeft:        DS 3,0
ebLeft:             DW 0
ebLeftHigh:         DB 0
ebRowOp:            DB 0
ebSlotAddress:      DW 0
ebPrefetchPhase:    DB 0    ; 0=rebase, 1=forward, 2=backward, FF=done
ebPrefetchSkip:     DB 0
ebPrefetchLeft:     DB 0
ebPrefetchTop:      DW 0
ebScanPointer:      DW 0
ebBelow:            DW 0
ebBelowTop:         DW 0
ebBelowValid:       DB 0
ebPrefetched:       DW 0
ebWrapPrefetchLeft:  DB 0
ebWrapPrefetchEpoch: DB 0
ebWrapSeedValid:     DB 0
