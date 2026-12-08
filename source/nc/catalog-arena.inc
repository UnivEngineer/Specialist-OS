;----------------------------------------------------------------------------
; MXOS. Пул каталогов. Блоки подряд: слот DB, размер блока DW,
; записи FILE_INFO с байтом FFh. В EXEC за ними индекс с байтом FFh.
; Освобождение отмечает дырку. При переполнении хвоста уплотняем живые
; блоки в порядке адресов. Номер слота и относительные индексы сохраняются.
;----------------------------------------------------------------------------

; Входов нет. Сбрасывает границы пула при очистке таблицы. HL рабочий.
ncArenaReset:
    ld hl,FILE_CACHE_A
    ld (ncArenaTail),hl
    ld (ncArenaUsedEnd),hl
    ret

; Вход: A=число записей, ncCatalogChoice=подготовленный слот,
; ncCatalogStage=прочитанный список. Выход: слот действителен и самый свежий.
; При необходимости вытесняет LRU, сохраняя каталог соседней панели. AF/BC/DE/HL рабочие.
ncArenaPublish:
    ld (ncArenaCount),a
    ld l,a
    ld h,0
    DUP 4
        add hl,hl
    EDUP
    inc hl                      ; Терминатор списка.
    ld (ncArenaRecordsBytes),hl
    IF NC_BANKED
    ld e,a
    ELSE
    ld e,0
    ENDIF
    ld d,0
    IF NC_BANKED
    inc de                      ; Терминатор индекса.
    ENDIF
    inc de                      ; Трёхбайтный заголовок.
    inc de
    inc de
    add hl,de
    ld (ncArenaRequest),hl
    call ncArenaAllocate
    ld a,(ncCatalogChoice)
    ld (hl),a
    inc hl
    ex de,hl
    ld hl,(ncArenaRequest)
    ex de,hl
    ld (hl),e
    inc hl
    ld (hl),d
    inc hl
    ld b,h
    ld c,l
    call ncCatalogStoreBase
    ld hl,(ncArenaRecordsBytes)
    ld de,ncCatalogStage
    add hl,de
    ex de,hl
    call mon2_memcpy_bc_hl
    ld a,(ncCatalogChoice)
    call ncCatalogEntry
    ld (hl),1
    ld de,4
    add hl,de
    ld a,(ncArenaCount)
    ld (hl),a
    jp ncCatalogTouch

; Вход: ncArenaRequest=полный размер блока. Выход: HL=адрес нового заголовка.
; Пул вмещает максимальный блок запроса и один защищённый каталог.
ncArenaAllocate:
    ld hl,(ncArenaTail)
    call ncArenaFits
    jp nc,.append
.space:
    ld hl,(ncArenaUsedEnd)
    call ncArenaFits
    jp nc,.compact
    call ncCatalogOldest
    ld c,a
    call ncCatalogDiscard
    jp .space
.compact:
    call ncArenaCompact
    ld hl,(ncArenaTail)
    call ncArenaFits
.append:
    push hl
    ld (ncArenaTail),hl
    ld hl,(ncArenaRequest)
    ex de,hl
    ld hl,(ncArenaUsedEnd)
    add hl,de
    ld (ncArenaUsedEnd),hl
    pop de
    ld hl,(ncArenaRequest)
    ex de,hl
    call nativeMath.sub_hl_de
    ret

; HL=начало, выход HL=конец блока, CF=1 если он выйдет за пул.
ncArenaFits:
    ex de,hl
    ld hl,(ncArenaRequest)
    ex de,hl
    add hl,de
    IF NC_BANKED
    ld de,NC_END+1
    ELSE
    ex de,hl
    ld hl,(ncMemoryEnd)
    inc hl
    ex de,hl
    ENDIF
    call mon2_cmp_hl_de
    ccf
    ret

; C=действительный слот. Освобождает блок; BC и HL сохранены, AF/DE рабочие.
ncArenaRelease:
    push hl
    ld a,c
    call ncCatalogBase
    dec hl
    ld d,(hl)
    dec hl
    ld e,(hl)
    dec hl
    ld (hl),0FFh
    push hl
    push de
    add hl,de
    ex de,hl
    ld hl,(ncArenaTail)
    call mon2_cmp_hl_de
    pop de
    pop hl
    jp nz,.release
    ; Последний блок освобождает хвост сразу, без уплотнения пула.
    ld (ncArenaTail),hl
.release:
    ld hl,(ncArenaUsedEnd)
    call nativeMath.sub_hl_de
    ld (ncArenaUsedEnd),hl
    pop hl
    ret

; Сдвигает только живые блоки к началу пула. AF/BC/DE/HL рабочие.
ncArenaCompact:
    ld hl,FILE_CACHE_A
    ld (ncArenaWrite),hl
.block:
    ex de,hl
    ld hl,(ncArenaTail)
    ex de,hl
    call mon2_cmp_hl_de
    jp z,.done
    push hl
    ld a,(hl)
    inc hl
    ld e,(hl)
    inc hl
    ld d,(hl)
    inc hl
    dec de
    dec de
    dec de
    add hl,de
    ex de,hl
    pop hl
    cp 0FFh
    jp z,.next
    push de
    push af
    ex de,hl
    ld hl,(ncArenaWrite)
    call mon2_cmp_hl_de
    jp z,.inPlace
    pop af
    push de
    ld b,h
    ld c,l
    inc hl
    inc hl
    inc hl
    call ncCatalogStoreBase
    pop hl
    pop de
    call mon2_memcpy_bc_hl
    ld h,b
    ld l,c
    ld (ncArenaWrite),hl
.next:
    ex de,hl
    jp .block
.inPlace:
    pop af
    pop hl
    ld (ncArenaWrite),hl
    jp .block
.done:
    ld hl,(ncArenaWrite)
    ld (ncArenaTail),hl
    ret

    IF NC_BANKED
; HL=начало копируемого индекса, DE=конец на выходе. BC/HL сохранены.
ncCatalogIndexEnd:
    push hl
    ld a,(ncCatalogIndexCount)
    ld e,a
    ld d,0
    inc de
    add hl,de
    ex de,hl
    pop hl
    ret
    ENDIF

ncArenaTail:         DW FILE_CACHE_A
ncArenaUsedEnd:      DW FILE_CACHE_A
ncArenaWrite:        DW 0
ncArenaRequest:      DW 0
ncArenaRecordsBytes: DW 0
ncArenaCount:        DB 0
    IF NC_BANKED
ncCatalogIndexCount: DB 0
    ENDIF
ncEmptyRecord:       DB 0FFh
