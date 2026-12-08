; Снимок обычного тулбара в хвосте рабочей области модальных окон MAIN.
; Для сравнения сборка допускает
; прямой вывод обоих состояний или хранение обоих снимков.
drawToolbar:
    ld a,(IO_KEYB_B)
    and 2
    ld (ncShiftState),a
    IF NC_TOOLBAR_SNAPSHOTS == 1
    jp z,ncToolbarRender
    ld a,(ncToolbarValid)
    or a
    jp nz,ncToolbarReplay
    ELSEIF NC_TOOLBAR_SNAPSHOTS == 2
    ld hl,ncToolbarValid
    ld de,NC_TOOLBAR_CACHE
    jp nz,ncToolbarSelect
    inc hl
    ld de,NC_TOOLBAR_CACHE+NC_TOOLBAR_CACHE_BYTES
ncToolbarSelect:
    push hl
    ex de,hl
    ld (ncToolbarBuffer),hl
    pop hl
    ld a,(hl)
    or a
    jp nz,ncToolbarReplay
    ld (hl),1
    ENDIF
ncToolbarRender:
    ld a,(ncShiftState)
    call ncToolbarGetText
    ld b,COLOR_HELP_F
    ld c,COLOR_HELP_TEXT
    call uiToolbar
    IF NC_TOOLBAR_SNAPSHOTS == 1
    ld a,(ncShiftState)
    or a
    jp z,ncToolbarFinish
    ld a,(ncDialogActive)
    or a
    jp nz,ncToolbarFinish
    inc a
    ld (ncToolbarValid),a
    ENDIF
    IF NC_TOOLBAR_SNAPSHOTS
ncToolbarCapture:
    IF NC_TOOLBAR_SNAPSHOTS == 2
    ld hl,(ncToolbarBuffer)
    ex de,hl
    ELSE
    ld de,NC_TOOLBAR_CACHE
    ENDIF
    ld hl,090F7h
    ld b,48
    ld c,9
    call uiBitmapSave
    ENDIF
ncToolbarFinish:
    ld hl,0
    ld (mx_vars.inverse),hl
    ret
    IF NC_TOOLBAR_SNAPSHOTS
ncToolbarReplay:
    IF NC_TOOLBAR_SNAPSHOTS == 2
    ld hl,(ncToolbarBuffer)
    ex de,hl
    ELSE
    ld de,NC_TOOLBAR_CACHE
    ENDIF
    ld h,090h
    ld b,48
    ld c,0
ncToolbarReplayColumn:
    ld a,c
    cp 2
    ld a,COLOR_HELP_F
    jp c,ncToolbarReplayColor
    ld a,COLOR_HELP_TEXT
    IF NC_TOOLBAR_SNAPSHOTS == 2
    ; У Shift последние подписи F10 занимают по три байта.
    push af
    ld a,h
    cp 0BCh
    jp nz,ncToolbarReplayPop
    ld a,(ncShiftState)
    or a
    jp nz,ncToolbarReplayPop
    pop af
    ld a,COLOR_HELP_F
    jp ncToolbarReplayColor
ncToolbarReplayPop:
    pop af
    ENDIF
ncToolbarReplayColor:
    ld (IO_COLOR),a
    push bc
    ld l,247
    ld c,9
ncToolbarReplayRow:
    ld a,(de)
    ld (hl),a
    inc de
    inc l
    dec c
    jp nz,ncToolbarReplayRow
    pop bc
    inc h
    inc c
    ld a,c
    cp 6
    jp c,ncToolbarReplayNext
    ld c,0
ncToolbarReplayNext:
    dec b
    jp nz,ncToolbarReplayColumn
    ret
ncToolbarValid:     BLOCK NC_TOOLBAR_SNAPSHOTS,0
    IF NC_TOOLBAR_SNAPSHOTS == 1
; Снимок будет перезаписан подложкой окна или большим списком. Регистры сохранены.
ncToolbarInvalidate:
    push af
    xor a
    ld (ncToolbarValid),a
    pop af
    ret
    ENDIF
    IF NC_TOOLBAR_SNAPSHOTS == 2
ncToolbarBuffer:    DW 0
    ENDIF
    ENDIF
