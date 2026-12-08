;----------------------------------------------------------------------------
; MXOS. Перечитать изменившийся каталог, восстановить выбор при подъёме.
; Вход: DOS уже сменил каталог, dirPath и offset ещё относятся к прежнему.
; Выход: как loadPage, choice и offset готовы к выводу. Регистры рабочие.
;----------------------------------------------------------------------------
pickChangedPage:
    ld a,(driveListActive)
    or a
    jp z,.folder
    xor a
    ld (pickViewHistory),a
    call resetPage
    jp loadPage
.folder:
    ld hl,fullPath
    ld a,DIR_OP_GETCWD
    MXOS_CALL_REGS MXOS_DOS_DIRECTORY
    ret c
    ld hl,fullPath
    ld de,dirPath
    ld bc,pickViewHistory
    ld a,(offset)
    call panelDirectoryChange
    push af
    jp nc,.newPath
    ld (pickParentTop),a
    ld hl,leaf
.copyLeaf:
    ld a,(de)
    ld (hl),a
    inc de
    inc hl
    or a
    jp nz,.copyLeaf
.newPath:
    ld hl,fullPath
    ld de,dirPath
.copyPath:
    ld a,(hl)
    ld (de),a
    inc hl
    inc de
    or a
    jp nz,.copyPath
    call resetPage
    xor a
    ld (directoryDirty),a
    pop af
    jp nc,loadPage
    call loadPage
    ret c
    ; Сначала проверить прежнюю страницу родителя.
    ld a,(pickParentTop)
    call pickClampTop
    ld (pickParentTop),a
    or a
    jp z,.search
    call pickSeekPage
    ret c
    call pickFindLeaf
    ret z
    call pickFirstPage
    ret c
.search:
    call pickFindLeaf
    jp z,.found
    ld a,(rows)
    ld hl,offset
    add a,(hl)
    jp c,pickFirstPage
    ld b,a
    ld hl,(total)
    ld a,h
    or a
    ld a,b
    jp nz,.more
    cp l
    jp nc,pickFirstPage
.more:
    call pickSeekPage
    ret c
    jp .search
.found:
    ld hl,(offset)
    ld a,(choice)
    add a,l
    push af
    ld l,a
    ld h,0
    ld a,(pickParentTop)
    ld e,a
    ld d,0
    ld a,(pageSize)
    ld b,a
    call panelViewReveal
    ld a,l
    call pickClampTop
    ld b,a
    pop af
    sub b
    push af
    ld a,b
    call pickSeekPage
    pop bc
    ret c
    ld a,b
    ld (choice),a
    ret

; A=желаемое начало, результат ограничен последней полной страницей.
pickClampTop:
    ld b,a
    ld hl,(total)
    ld a,(pageSize)
    ld e,a
    ld a,l
    sub e
    ld e,a
    ld a,h
    sbc a,0
    ld a,0
    ret c
    ld a,e
    cp b
    ret c
    ld a,b
    ret

; Z=1 если видимая страница содержит каталог leaf; choice задаётся при успехе.
pickFindLeaf:
    ld c,0
.loop:
    ld a,(rows)
    cp c
    jp z,.miss
    ld a,c
    push bc
    call rowAt
    ld de,leaf
    ld bc,fullPath
    ld a,10h
    call panelEntryMatches
    jp nz,.next
    pop bc
    ld a,c
    ld (choice),a
    xor a
    ret
.next:
    pop bc
    inc c
    jp .loop
.miss:
    ld a,1
    or a
    ret

pickFirstPage:
    call resetSelection
    jp loadPage

; A=абсолютное начало страницы. При потоковой сортировке следующий кусок
; выбирается по граничной записи. Промежуточные страницы не рисуются.
pickSeekPage:
    ld hl,offset
    cp (hl)
    ret z
    ld b,a
    ld a,(sortMode)
    or a
    ld a,b
    jp z,.direct
    ld a,(cacheRequest)
    or a
    ld a,b
    jp nz,.stream
    push af
    call .direct
    pop bc
    ret c
    ld a,(cacheRequest)
    or a
    ret z
    ; Сервис кэша перешёл на локальное перечисление: заново задать anchor.
    ld a,b
    push af
    jp .restart
.direct:
    ld (offset),a
    jp loadPage
.stream:
    cp (hl)
    push af
    jp nc,.forward
.restart:
    call pickFirstPage
    jp c,.done
.forward:
    pop af
    ld hl,offset
    sub (hl)
    ret z
    add a,(hl)
    push af
    sub (hl)
    ld hl,rows
    cp (hl)
    jp c,.step
    ld a,(hl)
.step:
    or a
    jp z,.done
    push af
    dec a
    call rowAt
    ld de,anchor
    call copyRecord
    pop af
    ld hl,offset
    add a,(hl)
    ld (hl),a
    ld a,1
    ld (direction),a
    call loadPage
    jp nc,.forward
.done:
    pop bc
    ret
