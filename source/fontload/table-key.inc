; MXOS. A = том, HL = каталог DLL. Путь PF относителен к нему.
; Выход: ключ источника в tableKey и pfPath, AF/HL рабочие.
makeTableKey:
    ld (tableKey+1),a
    ld (tableKey+2),hl
    ld a,(rfSource)
    ld hl,packing
    or (hl)
    ld (tableKey),a
    ret

; Сверить формат страниц независимо от имени DLL, геометрию и адрес растра.
; AF/BC/DE/HL рабочие. Тег FFh означает отсутствие зарегистрированных таблиц.
compareTableKey:
    ld hl,tableKey
    ld de,activeKey
    ld b,4
.next:
    ld a,(de)
    cp (hl)
    ret nz
    inc hl
    inc de
    dec b
    jp nz,.next
    IFNDEF BANKED_DOS_BUILD
    ld hl,readTablePath
    call mx_memcpyFar
    ret c
    ENDIF
    ld hl,pfPath
    ld de,activePath
    ld b,FONT_PRESET_PATH_SIZE-1
.path:
    ld a,(de)
    cp (hl)
    ret nz
    inc hl
    inc de
    or a
    jp z,.shape
    dec b
    jp nz,.path
.shape:
    ld hl,(activeGeometry)
    ex de,hl
    ld hl,(body+37)
    call cmp_hl_de
    ret nz
    ld hl,(activeRaster)
    ex de,hl
    ld hl,(body+42)
    call cmp_hl_de
    ret nz
    ld a,(activeKoi)
    or a
    jp z,.hit
    ; У K7 перестановки при смене режима нет.
    ld a,(packing)
    sub 6
    cp 4
    ret nc
.hit:
    ld a,1
    ld (reuseUpper),a
    ld a,(body+38)
    cp 10
    ret nz
    ld a,(packing)
    cp 2
    ret nc
    ld a,(rfSource)
    ld (body+FONT_PRESET_RF_FLAG),a
    ret
reuseUpper: DB 0
tableKey:   DB 0FFh,0,0,0
    IFDEF BANKED_DOS_BUILD
activeGeometry: DS 5,0
activeRaster: DW 0
activeKey: DS 4,0
activePath = DOS_FONT_TABLE_PATH
activeKoi: DB 0
    ELSE
activeGeometry = FONT_ENGINE_HEADER+5
activeRaster = FONT_ENGINE_HEADER+10
activeKey = bios_upper.fontTableKey
activePath: DS FONT_PRESET_PATH_SIZE,0
readTablePath: DB DOS_BANK_PAGE
    DW DOS_FONT_TABLE_PATH
    DB 0
    DW activePath,FONT_PRESET_PATH_SIZE-1
saveTablePath: DB 0
    DW pfPath
    DB DOS_BANK_PAGE
    DW DOS_FONT_TABLE_PATH,FONT_PRESET_PATH_SIZE-1
activeKoi = bios_upper.koi7
    ENDIF
