; Метаданные слотов: valid, drive, dirLo, dirHi, count, sort, age, overflow.
; overflow: 0 = full list, 1 = warning pending, 2 = warning acknowledged.
CATALOG_OVERFLOW = 7
; Панели держат номера слотов и собственные индексы; FILE_INFO не копируются.
; Видимый каталог другой панели не вытесняется.
ncCatalogInit:
    xor a
    ld hl,ncCatalogs
    ld b,NC_CATALOG_SLOTS*8
ncCatalogClear:
    ld (hl),a
    inc hl
    dec b
    jp nz,ncCatalogClear
    ld (ncCatalogWarnPending),a
    dec a
    ld (vars.cacheSlotA),a
    ld (vars.cacheSlotB),a
    call ncArenaReset
    ret

; A=номер слота, HL=метаданные; BC сохранены, DE разрушается.

;----------------------------------------------------------------------------
; MXOS
;
; Найти запись каталога панели в таблице NC.
;
; вход:
;   a = индекс каталога. Индекс должен находиться в границах таблицы.
;
; выход:
;   hl = ncCatalogs + 8 × индекс, de = ncCatalogs. a и bc сохранены, cf определяется
;   сложением адресов.
;----------------------------------------------------------------------------

ncCatalogEntry:
    ld l,a
    ld h,0
    add hl,hl
    add hl,hl
    add hl,hl
    ld de,ncCatalogs
    add hl,de
    ret

; A=слот, HL=физический список; BC/DE сохранены.

;----------------------------------------------------------------------------
; MXOS
;
; Прочитать базовый адрес буфера записей каталога.
;
; вход:
;   a = индекс каталога в ncCatalogBases.
;
; выход:
;   hl = 16-битный адрес буфера, a = его младший байт. bc и de сохранены.
;----------------------------------------------------------------------------

ncCatalogBase:
    push de
    add a,a
    ld e,a
    ld d,0
    ld hl,ncCatalogBases
    add hl,de
    ld a,(hl)
    inc hl
    ld h,(hl)
    ld l,a
    pop de
    ret
    IF NC_BANKED
ncCatalogIndexBase:
    ; Индекс лежит сразу за записями и их байтом FFh.
    push de
    push af
    call ncCatalogEntry
    ld de,4
    add hl,de
    ld l,(hl)
    ld h,0
    ld a,l
    ld (ncCatalogIndexCount),a
    DUP 4
        add hl,hl
    EDUP
    inc hl
    ex de,hl
    pop af
    call ncCatalogBase
    add hl,de
    pop de
    ret
    ENDIF

; C=диск. CF=0: каталог уже есть, CF=1: слот назначен для чтения с диска.
; Активная панель задаёт кластер каталога; AF/BC/DE/HL разрушаются.
ncCatalogAcquire:
    ld a,c
    ld (ncCatalogDrive),a
    ld hl,state.panelA_dirLow
    call readBytePanel
    ld (ncCatalogDirectory),a
    ld hl,state.panelA_dirHigh
    call readBytePanel
    ld (ncCatalogDirectory+1),a
    call ncCatalogFind
    jp nc,ncCatalogMatch
    call ncCatalogNew
    jp ncCatalogStartRead

; Поиск по диску и кластеру, включая историю предупреждения о длинном списке.
; CF=0 и C=слот при совпадении. CF=1 при отсутствии.
ncCatalogFind:
    ld c,0
ncCatalogFindLoop:
    ld a,c
    call ncCatalogEntry
    ld a,(hl)
    or a
    jp nz,ncCatalogMatchKey
    ; A filesystem notification invalidates the records, but a matching
    ; truncated directory can reuse the slot and its warning state.
    push hl
    ld de,CATALOG_OVERFLOW
    add hl,de
    ld a,(hl)
    pop hl
    or a
    jp z,ncCatalogFindNext
ncCatalogMatchKey:
    inc hl
    ld a,(ncCatalogDrive)
    cp (hl)
    jp nz,ncCatalogFindNext
    inc hl
    ld a,(ncCatalogDirectory)
    cp (hl)
    jp nz,ncCatalogFindNext
    inc hl
    ld a,(ncCatalogDirectory+1)
    cp (hl)
    ret z                       ; Равенство после CP сбрасывает CF.
ncCatalogFindNext:
    inc c
    ld a,c
    cp NC_CATALOG_SLOTS
    jp c,ncCatalogFindLoop
    scf
    ret
ncCatalogNew:
    call ncCatalogVictim
    ld (ncCatalogChoice),a
ncCatalogDiscardMatched:
    ld c,a
    call ncCatalogDiscard
    ld a,(ncCatalogChoice)
    call ncCatalogEntry
    ld de,CATALOG_OVERFLOW
    add hl,de
    ld (hl),0
    ret
ncCatalogMatch:
    ld a,c
    ld (ncCatalogChoice),a
    call ncCatalogEntry
    ld a,(hl)
    or a
    jp nz,ncCatalogFound
ncCatalogStartRead:
    ; Новый список в том же физическом слоте тоже отменяет индекс панели.
    xor a
    ld hl,vars.cacheValidA
    call writeBytePanel
    call ncCatalogPrepare
    call ncCatalogAssign
    IF !NC_BANKED
    call ncCatalogRoom
    ld (ncCatalogCapacity),a
    ENDIF
    scf
    ret

; Заполнить ключ слота под новый список. Панель назначается отдельно.
ncCatalogPrepare:
    ld a,(ncCatalogChoice)
    call ncCatalogEntry
    ld (hl),0
    inc hl
    ld a,(ncCatalogDrive)
    ld (hl),a
    inc hl
    ld a,(ncCatalogDirectory)
    ld (hl),a
    inc hl
    ld a,(ncCatalogDirectory+1)
    ld (hl),a
    inc hl
    ld (hl),0
    inc hl
    ld (hl),0FFh
    inc hl
    ld (hl),NC_CATALOG_SLOTS
    ret
ncCatalogFound:
    IF !NC_BANKED
    ; A previously clipped list can grow on the next load of this panel.
    push hl
    ld de,CATALOG_OVERFLOW
    add hl,de
    ld a,(hl)
    pop hl
    or a
    jp z,ncCatalogFoundReady
    call ncCatalogOtherSlot
    ld b,a
    ld a,(ncCatalogChoice)
    cp b
    jp z,ncCatalogFoundReady
    call ncCatalogRoom
    push af
    ld a,(ncCatalogChoice)
    call ncCatalogEntry
    ld de,4
    add hl,de
    pop af
    cp (hl)
    jp c,ncCatalogFoundReady
    jp z,ncCatalogFoundReady
    ld a,(ncCatalogChoice)
    ld c,a
    call ncCatalogDiscard
    jp ncCatalogStartRead
ncCatalogFoundReady:
    ENDIF
    call ncCatalogAssign
    call ncCatalogTouch
    ld a,(ncCatalogChoice)
    call ncCatalogEntry
    ld de,4
    add hl,de
    ld a,(hl)
    ld hl,state.panelA_filesCnt
    call writeBytePanel
    or a
    ret

ncCatalogAssign:
    ld hl,vars.cacheSlotA
    call readBytePanel
    ld b,a
    ld a,(ncCatalogChoice)
    cp b
    call writeBytePanel
    ret z
    xor a
    ld hl,vars.cacheValidA
    jp writeBytePanel

; Slot associated with the other visible panel (FFh before its first read).
ncCatalogOtherSlot:
    ld hl,vars.cacheSlotB
    ld a,(state.activePanel)
    or a
    jp z,ncCatalogOtherReady
    dec hl
ncCatalogOtherReady:
    ld a,(hl)
    ret

ncCatalogVictim:
    ld c,0
ncCatalogFreeSlot:
    ld a,c
    call ncCatalogEntry
    ld a,(hl)
    or a
    ld a,c
    ret z
    inc c
    ld a,c
    cp NC_CATALOG_SLOTS
    jp c,ncCatalogFreeSlot
    jp ncCatalogOldest

; A = самый давний действительный слот, кроме каталога соседней панели.
ncCatalogOldest:
    call ncCatalogOtherSlot
    ld (ncCatalogOther),a
    ld a,0FFh
    ld (ncCatalogBest),a
    xor a
    ld (ncCatalogBestAge),a
    ld c,0
ncCatalogVictimLoop:
    ld a,(ncCatalogOther)
    cp c
    jp z,ncCatalogVictimNext
    ld a,c
    call ncCatalogEntry
    ld a,(hl)
    or a
    jp z,ncCatalogVictimNext
    ld de,6
    add hl,de
    ld a,(hl)
    ld b,a
    ld a,(ncCatalogBest)
    cp 0FFh
    jp z,ncCatalogChoose
    ld a,(ncCatalogBestAge)
    cp b
    jp nc,ncCatalogVictimNext
ncCatalogChoose:
    ld a,c
    ld (ncCatalogBest),a
    ld a,b
    ld (ncCatalogBestAge),a
ncCatalogVictimNext:
    inc c
    ld a,c
    cp NC_CATALOG_SLOTS
    jp c,ncCatalogVictimLoop
    ld a,(ncCatalogBest)
    ret
ncCatalogTouch:
    ld a,(ncCatalogChoice)
    call ncCatalogEntry
    ld de,6
    add hl,de
    ld a,(hl)
    ld (ncCatalogTouchAge),a
    ld c,0
ncCatalogAgeLoop:
    ld a,c
    call ncCatalogEntry
    ld a,(hl)
    or a
    jp z,ncCatalogAgeNext
    ld de,6
    add hl,de
    ld a,(ncCatalogChoice)
    cp c
    jp nz,ncCatalogAgeOther
    ld (hl),0
    jp ncCatalogAgeNext
ncCatalogAgeOther:
    ld a,(ncCatalogTouchAge)
    cp (hl)
    jp c,ncCatalogAgeNext
    jp z,ncCatalogAgeNext
    inc (hl)
ncCatalogAgeNext:
    inc c
    ld a,c
    cp NC_CATALOG_SLOTS
    jp c,ncCatalogAgeLoop
    ret

    IF !NC_BANKED
; Сколько записей поместится при вытеснении всех каталогов, кроме соседнего.
; Для пустой панели оставляем место под одну колонку. A=ёмкость (до 255).
ncCatalogRoom:
    call ncCatalogOtherSlot
    cp NC_CATALOG_SLOTS
    jp nc,.reserve
    call ncCatalogEntry
    ld a,(hl)
    or a
    jp z,.reserve
    ld de,4
    add hl,de
    ld a,(hl)
    cp NC_MIN_CATALOG_CAPACITY
    jp nc,.count
.reserve:
    ld a,NC_MIN_CATALOG_CAPACITY
.count:
    ld l,a
    ld h,0
    DUP 4
        add hl,hl
    EDUP
    ld de,8                     ; Два заголовка блока по 3 байта и два FFh.
    add hl,de
    ex de,hl
    ld hl,(ncCatalogPoolSize)
    call nativeMath.sub_hl_de
    ld a,h
    cp 16
    ld a,255
    ret nc
    ld a,l
    DUP 4
        rrca
    EDUP
    and 0Fh
    ld c,a
    ld a,h
    DUP 4
        rlca
    EDUP
    or c
    ret
    ENDIF

;----------------------------------------------------------------------------
; MXOS
;
; Назначить буфер записей выбранному каталогу.
;
; вход:
;   a = индекс каталога, hl = базовый адрес буфера.
;
; выход:
;   Адрес сохранён в ncCatalogBases. DE = исходный адрес, HL указывает на
;   старший байт ячейки. BC сохранён, AF рабочий.
;----------------------------------------------------------------------------

ncCatalogStoreBase:
    push bc
    add a,a
    ld e,a
    ld d,0
    ex de,hl
    ld bc,ncCatalogBases
    add hl,bc
    ld (hl),e
    inc hl
    ld (hl),d
    pop bc
    ret

; Завершение чтения: A=1 при успехе, 0 при ошибке (ошибка не кэшируется).
ncCatalogCommit:
    or a
    jp z,ncCatalogEmptyIndex
    ld hl,vars.cacheSlotA
    call readBytePanel
    ld (ncCatalogChoice),a
    ld hl,state.panelA_filesCnt
    call readBytePanel
    call ncArenaPublish
    jp ncCatalogBuildIndex
ncCatalogEmptyIndex:
    call buildFileIndex
    xor a
    ld hl,vars.cacheValidA
    jp writeBytePanel

; Использовать рабочий индекс панели нужного режима. EXEC может восстановить
; сохранённый индекс слота, MAIN строит индекс из уже прочитанного списка.
ncCatalogUseIndex:
    ld hl,vars.cacheValidA
    call readBytePanel
    or a
    IF NC_BANKED
    jp z,ncCatalogRestoreIndex
    ELSE
    jp z,ncCatalogBuildIndex
    ENDIF
    ld hl,vars.cacheSortA
    call readBytePanel
    ld b,a
    ld hl,state.panelA_sort
    call readBytePanel
    cp b
    ret z
    IF NC_BANKED
ncCatalogRestoreIndex:
    ld hl,vars.cacheSlotA
    call readBytePanel
    ld (ncCatalogChoice),a
    call ncCatalogEntry
    ld de,5
    add hl,de
    ld b,(hl)
    ld hl,state.panelA_sort
    call readBytePanel
    cp b
    jp nz,ncCatalogBuildIndex
    call fileIndexBase
    ld b,h
    ld c,l
    ld a,(ncCatalogChoice)
    call ncCatalogIndexBase
    call ncCatalogIndexEnd
    call mon2_memcpy_bc_hl
    jp ncCatalogIndexReady
ncCatalogBuildIndex:
    call buildFileIndex
ncCatalogSaveIndex:
    ld hl,vars.cacheSlotA
    call readBytePanel
    ld (ncCatalogChoice),a
    call ncCatalogIndexBase
    ld b,h
    ld c,l
    call fileIndexBase
    call ncCatalogIndexEnd
    call mon2_memcpy_bc_hl
    ld a,(ncCatalogChoice)
    call ncCatalogEntry
    ld de,5
    add hl,de
    push hl
    ld hl,state.panelA_sort
    call readBytePanel
    pop hl
    ld (hl),a
    ELSE
ncCatalogBuildIndex:
    call buildFileIndex
    ld hl,vars.cacheSlotA
    call readBytePanel
    ld (ncCatalogChoice),a
    ENDIF
ncCatalogIndexReady:
    ld hl,state.panelA_sort
    call readBytePanel
    ld hl,vars.cacheSortA
    call writeBytePanel
    ld a,(ncCatalogChoice)
    call ncCatalogEntry
    ld a,(hl)
    ld hl,vars.cacheValidA
    jp writeBytePanel

; Отмена слота C и обоих панельных индексов, если они ссылаются на него.
ncCatalogDiscard:
    ; Удаление любого ранга сжимает оставшиеся: 0 — самый свежий.
    ; Это сохраняет точный LRU и после уведомлений, и при замене слота.
    ld a,c
    call ncCatalogEntry
    ld a,(hl)
    or a
    jp z,ncCatalogDiscardData
    call ncArenaRelease
    ld de,6
    add hl,de
    ld b,(hl)
    push bc
    ld c,0
ncCatalogCloseAgeGap:
    ld a,c
    call ncCatalogEntry
    ld a,(hl)
    or a
    jp z,ncCatalogCloseAgeNext
    ld de,6
    add hl,de
    ld a,b
    cp (hl)
    jp nc,ncCatalogCloseAgeNext
    dec (hl)
ncCatalogCloseAgeNext:
    inc c
    ld a,c
    cp NC_CATALOG_SLOTS
    jp c,ncCatalogCloseAgeGap
    pop bc
ncCatalogDiscardData:
    ld a,c
    call ncCatalogEntry
    ld (hl),0
    ld de,5
    add hl,de
    ld (hl),0FFh
    ld a,(vars.cacheSlotA)
    cp c
    jp nz,ncCatalogDiscardRight
    ld a,0FFh
    ld (vars.cacheSlotA),a
    xor a
    ld (vars.cacheValidA),a
ncCatalogDiscardRight:
    ld a,(vars.cacheSlotB)
    cp c
    ret nz
    ld a,0FFh
    ld (vars.cacheSlotB),a
    xor a
    ld (vars.cacheValidB),a
    ret

; Наблюдатель DOS: A=диск, DE=каталог, C=0/1 точный/весь том.
; Сохраняет все регистры. DOS/BIOS из обработчика не вызываются.
ncCatalogChanged:
    push af
    push bc
    push de
    push hl
    ld (ncCatalogNotifyDrive),a
    ld a,c
    ld (ncCatalogNotifyAll),a
    ex de,hl
    ld (ncCatalogNotifyDirectory),hl
    ld c,0
ncCatalogNotifyLoop:
    ld a,c
    call ncCatalogEntry
    ld a,(hl)
    or a
    jp z,ncCatalogNotifyNext
    inc hl
    ld a,(ncCatalogNotifyDrive)
    cp (hl)
    jp nz,ncCatalogNotifyNext
    ld a,(ncCatalogNotifyAll)
    or a
    jp nz,ncCatalogNotifyMatch
    inc hl
    ld a,(ncCatalogNotifyDirectory)
    cp (hl)
    jp nz,ncCatalogNotifyNext
    inc hl
    ld a,(ncCatalogNotifyDirectory+1)
    cp (hl)
    jp nz,ncCatalogNotifyNext
ncCatalogNotifyMatch:
    call ncCatalogDiscard
ncCatalogNotifyNext:
    inc c
    ld a,c
    cp NC_CATALOG_SLOTS
    jp c,ncCatalogNotifyLoop
    pop hl
    pop de
    pop bc
    pop af
    ret

; After a disk read, HL points to the assigned slot's overflow byte.
; The slot is assigned even if the read failed. BC preserved.
ncCatalogActiveOverflow:
    ld hl,vars.cacheSlotA
    call readBytePanel
    call ncCatalogEntry
    ld de,CATALOG_OVERFLOW
    add hl,de
    ret

; DE=total size of the just-read listing. BC preserved.
ncCatalogRememberTotal:
    push de
    ld hl,vars.cacheSlotA
    call readBytePanel
    call ncCatalogTotalAddress
    pop de
    ld (hl),e
    inc hl
    ld (hl),d
    ret

; A=slot, HL=address of its 16-bit total. DE destroyed.

;----------------------------------------------------------------------------
; MXOS
;
; Найти счётчик общего числа записей каталога.
;
; вход:
;   a = индекс каталога в ncCatalogTotals.
;
; выход:
;   hl = адрес 16-битного счётчика, de = смещение записи. a и флаги изменяются, bc
;   сохранён.
;----------------------------------------------------------------------------

ncCatalogTotalAddress:
    add a,a
    ld e,a
    ld d,0
    ld hl,ncCatalogTotals
    add hl,de
    ret

; A=panel. Return overflow state (zero for no valid slot), HL=flag and C=slot
; if nonzero. BC is otherwise unspecified.
ncCatalogPanelOverflow:
    ld e,a
    ld d,0
    ld hl,vars.cacheSlotA
    add hl,de
    ld a,(hl)
    cp NC_CATALOG_SLOTS
    jp nc,ncCatalogNoOverflow
    ld c,a
    call ncCatalogEntry
    ld a,(hl)
    or a
    ret z
    ld de,CATALOG_OVERFLOW
    add hl,de
    ld a,(hl)
    ret
ncCatalogNoOverflow:
    xor a
    ret
ncCatalogDrive:         DB     0
ncCatalogDirectory:     DW     0
ncCatalogChoice:        DB     0
ncCatalogOther:     DB 0
ncCatalogBest:      DB 0
ncCatalogBestAge:   DB 0
ncCatalogTouchAge:  DB 0
ncCatalogReadOk:            DB 0
ncCatalogNotifyDrive:       DB 0
ncCatalogNotifyDirectory:   DW 0
ncCatalogNotifyAll:         DB 0
