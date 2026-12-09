; Каталог панели кэшируется целиком до предела 8-разрядной навигации.
; Вход A=диск, активная панель выбирает слот общего кэша. AF/BC/DE/HL разрушены.
; При отказе сохраняет код DOS для панели и публикует пустой список.
; На попадании кэша дисковый список не читается; выбирается окно индексов.
; Рабочие индексы панелей действуют до смены каталога или режима сортировки.
loadFiles:
            ld      c, a
            ld      e, 1
            MXOS_CALL_REGS MXOS_DOS_FILE_SELECT_DRIVE
            push    bc
            call nc,restorePanelDirectory
            ld a,0
            jp nc,lf_SelectReady
            MXOS_CALL_REGS MXOS_DOS_GET_ERROR
lf_SelectReady:
            ld hl,vars.panelA_diskError
            call writeBytePanel
            pop     bc
            push af
            call    ncCatalogAcquire
            jp c,   lf_ReadCatalog
            pop af
            or a
            jp nz,lf_DiscardCatalog
            call    ncCatalogUseIndex
            jp      lf_Cached

lf_DiscardCatalog:
            call invalidateFileCache
            jp lf_EmptyCatalog
lf_ReadCatalog:
            pop af
            or a
            jp nz,lf_EmptyCatalog
            ld a,1
            ld (ncCatalogReadOk),a
    IF !NC_BANKED
            call ncDialogClose          ; Буфер растра и буфер чтения общие.
    ENDIF
            ld hl,ncCatalogStage
            push hl
            ld hl,state.panelA_dirLow
            call readBytePanel
            ld c,a
            ld hl,state.panelA_dirHigh
            call readBytePanel
            or c
            ld bc,0
            jp z,lf_ListFirstReady
            inc bc ; Skip FAT "." in subdirectories; keep "..".
lf_ListFirstReady:
            pop hl
            ld a,(ncCatalogCapacity)
    IF NC_TOOLBAR_SNAPSHOTS == 1
            ; DIR_OP_LIST пишет ещё и FFh за последней записью.
            cp (NC_TOOLBAR_CACHE-ncCatalogStage)/FILE_INFO
            call nc,ncToolbarInvalidate
    ENDIF
            ld e,a
            ld d,0
            ld      a, DIR_OP_LIST
            MXOS_CALL_REGS MXOS_DOS_DIRECTORY
            jp c,lf_ListFailed
            ld a,b
            or c
            jp z,lf_ListReady
            dec de ; DOS total includes the skipped "." record.
            jp lf_ListReady
lf_ListFailed:
            MXOS_CALL_REGS MXOS_DOS_GET_ERROR
            ld hl,vars.panelA_diskError
            call writeBytePanel
lf_EmptyCatalog:
            xor a
            ld (ncCatalogReadOk),a
            ld de,0
lf_ListReady:
            ; Future optional "Go to drive root" entry: request BC=0 above
            ; and re-enable this conversion of FAT "." to the UI-only "\".
            ; push hl
            ; push de
            ; call fileCacheBase
            ; ld a,(hl)
            ; cp '.'
            ; jp nz,lf_RootReady
            ; inc hl
            ; ld a,(hl)
            ; cp ' '
            ; dec hl
            ; jp nz,lf_RootReady
            ; ld (hl),05Ch
            ; lf_RootReady:
            ; pop de
            ; pop hl

lf_ClampCount:
            ; DOS returns total count, even when only capacity records fit.
            ; Clamp to the runtime capacity before building byte indices.
            ld a,(ncCatalogCapacity)
            ld c,a
            ld a,d
            or a
            jp nz,lf_TooLarge
            ld a,e
            cp c
            jp c,lf_Fits
            jp z,lf_Fits
lf_TooLarge:
            call ncCatalogRememberTotal
            call ncCatalogActiveOverflow
            ld a,(hl)
            or a
            jp nz,lf_CapCount
            ld (hl),1
lf_CapCount:
            ld a,c
            jp lf_StoreCount
lf_Fits:
            push af
            call ncCatalogActiveOverflow
            ld a,(ncCatalogReadOk)
            or a
            jp z,lf_FitCount ; Failed reads keep the warning history on retry.
            ld (hl),0
lf_FitCount:
            pop af
lf_StoreCount:
            ld      hl, state.panelA_filesCnt
            call    writeBytePanel
            ld a,(ncCatalogReadOk)
            call ncCatalogCommit

lf_Cached:
            call ncStateSelect
            call ncParentSelect
; Scroll uses the indices of the view already on screen. It changes only
; the window into that view, so no drive or directory selection is needed.
lf_UpdateViewport:
            ; Удаление могло сократить каталог. Пустая панель имеет позиции 0.
            ld      hl, state.panelA_filesCnt
            call    readBytePanel
            ld      c, a
            or      a
            jp z,   lf_StoreCursor
            dec     a
            ld      b, a
            ld      hl, state.panelA_curFile
            call    readBytePanel
            cp      c
            jp c,   lf_CursorReady
            ld      a, b
lf_StoreCursor:
            ld      hl, state.panelA_curFile
            call    writeBytePanel
lf_CursorReady:
            ld      c, a
            ld      hl, state.panelA_firstFile
            call    readBytePanel
            cp      c
            jp c,   lf_View
            jp z,   lf_View
            ld      a, c
            call    writeBytePanel

lf_View:
            ld b,a
            ld a,c
            sub b
            call ncSubVisible
            ld a,b
            jp c,lf_ViewReady
            ld a,c
            call ncSubVisible
            inc a
            call writeBytePanel
lf_ViewReady:
            ; A wider panel must not retain a short tail from the old layout.
            ; Clamp to max(0, count-visible) after keeping the cursor in view;
            ; moving the start backwards here cannot hide a valid cursor.
            ld b,a
            ld hl,state.panelA_filesCnt
            call readBytePanel
            call ncSubVisible
            jp nc,lf_ViewLimit
            xor a
lf_ViewLimit:
            cp b
            jp nc,lf_ViewportReady
            ld hl,state.panelA_firstFile
            call writeBytePanel
            ld b,a
lf_ViewportReady:
            ld a,b
            ; Видимое окно состоит из байтовых индексов, без копирования записей.
            ld e,a
            ld d,0
            call fileIndexBase
            add hl,de
            ld (vars.fileListPtr),hl
            ret

; HL=общий каталог, назначенный активной панели; BC/DE сохранены.
fileCacheBase:
            ld hl,vars.cacheSlotA
            call readBytePanel
            cp NC_CATALOG_SLOTS
            jp nc,lf_EmptyBase
            push af
            push de
            call ncCatalogEntry
            ld a,(hl)
            or a
            pop de
            jp nz,lf_ValidBase
            pop af
lf_EmptyBase:
            ld hl,ncEmptyRecord
            ret
lf_ValidBase:
            pop af
            jp ncCatalogBase

; Явное обновление отменяет и общий каталог, и связанные панельные индексы.
invalidateFileCache:
            push bc
            push de
            ld hl,vars.cacheSlotA
            call readBytePanel
            cp 0FFh
            jp z,lf_NoSlot
            ld c,a
            call ncCatalogDiscard
lf_NoSlot:
            pop de
            pop bc
            ret
