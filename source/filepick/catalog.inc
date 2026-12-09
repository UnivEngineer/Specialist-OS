;----------------------------------------------------------------------------
; MXOS. Вход: текущий каталог, offset, sortMode, direction и граничная запись
; предыдущего экрана в anchor. Выход: CF/A при ошибке, иначе массив pageRows,
; число видимых rows и ограниченное total. pickTruncated=1 при усечении.
;----------------------------------------------------------------------------
    IFDEF PICK_RF_ONLY
BATCH_ROWS = 8
    ELSE
BATCH_ROWS = 16
    ENDIF
loadPage:
    xor a
    ld (hasParent),a
    ld a,(driveListActive)
    or a
    jp nz,loadDriveList
    ld a,(directoryDirty)
    or a
    jp z,.havePath
    ld hl,dirPath
    ld a,DIR_OP_GETCWD
    MXOS_CALL_REGS MXOS_DOS_DIRECTORY
    ret c
    xor a
    ld (directoryDirty),a
    ; У корня FAT нет физической записи "..". Смещаем дисковый индекс
    ; на один, а на первой странице оставляем одну ячейку над файлами.
.havePath:
    ld a,(dirPath+3)
    or a
    jp nz,loadDirectoryPage
    ld hl,(offset)
    push hl
    ld a,(pageSize)
    push af
    ld b,a
    call panelRootWindow
    ld (hasParent),a
    ld (offset),hl
    ld a,b
    ld (pageSize),a
    call loadDirectoryPage
    ld d,a
    pop bc
    ld a,b
    ld (pageSize),a
    pop hl
    ld (offset),hl
    ld a,d
    ret c
    ld a,(hasParent)
    or a
    jp z,.total
    ld hl,rows
    inc (hl)
.total:
    ld hl,(total)
    inc hl
    ld (total),hl
    ret
loadDriveList:
    ld hl,005Ch
    ld (dirPath),hl
    ld hl,pageRows
    ld de,batch
    call panelRootDrives
    ret c
    jp pageCount
    INCLUDE "../common/panel-root.inc"
loadDirectoryPage:
    IFDEF PICK_RESIDENT
    ld a,(cacheRequest)
    cp 0FFh
    jp z,localPage
    ld hl,sortMode
    or (hl)
    ld c,a
    ld a,(pageSize)
    ld b,a
    ld hl,(offset)
    ld a,h
    or a
    jp nz,.stream
    ld e,l
    ld a,(pickBank)
    ld d,a
    ld hl,pageRows
    call @ncPickPage
    jp c,.stream
    xor a
    ld (cacheRequest),a
    ld h,b
    ld l,c
    jp pageCount
    ELSE
    ld hl,(ncHandle)
    ld a,h
    or l
    jp z,localPage
    ld a,NC_PICK_PAGE
    ld (ncRegs+7),a
    ld a,(cacheRequest)
    cp 0FFh
    jp z,localPage
    ld hl,sortMode
    or (hl)
    ld (ncRegs+4),a
    ld a,(pageSize)
    ld (ncRegs+5),a
    ld hl,(offset)
    ld a,h
    or a
    jp nz,.stream
    ld a,(pickBank)
    ld h,a
    ld (ncRegs+2),hl
    ld hl,pageRows
    ld (ncRegs),hl
    ld hl,(ncHandle)
    ld de,ncRegs
    call pickCallNc
    jp c,.stream
    ld a,(ncRegs+6)
    rra
    jp c,.stream
    xor a
    ld (cacheRequest),a
    ld hl,(ncRegs+4)
    jp pageCount
    ENDIF
.stream:
    ld a,0FFh
    ld (cacheRequest),a
localPage:
    call getDirectory
    ret c
    ld a,d
    or e
    ld bc,0
    jp z,.skip
    inc bc
.skip:
    ld a,c
    ld (skipDot),a
    ld a,(sortMode)
    or a
    jp nz,scanSorted
    ld hl,(offset)
    add hl,bc
    ld b,h
    ld c,l
    ld hl,pageRows
    ld a,(pageSize)
    ld e,a
    ld d,0
    ld a,DIR_OP_LIST
    MXOS_CALL_REGS MXOS_DOS_DIRECTORY
    ret c
    call listTotal
    call pageCount
    jp colorPage
listTotal:
    ex de,hl
    ld a,(skipDot)
    or a
    ret z
    dec hl
    ret
; HL=фактическое число записей. Ограничить видимый список, сохранить признак
; усечения. BC/DE сохранены. Для корня виртуальный пункт добавляется отдельно.
capTotal:
    ld a,h
    or a
    ld a,0
    jp z,.save
    ld hl,FILEPICK_LIST_LIMIT
    inc a
.save:
    ld (pickTruncated),a
    ret
pageCount:
    call capTotal
    ld (total),hl
    ex de,hl
    ld hl,(offset)
    call compare16
    ld a,0
    jp nc,.store
    ld a,e
    sub l
    ld e,a
    ld a,d
    sbc a,h
    or a
    ld a,(pageSize)
    jp nz,.store
    cp e
    jp c,.store
    ld a,e
.store:
    ld (rows),a
    or a
    ret

    IFNDEF PICK_RESIDENT
; HL=дескриптор NC, DE=MX_REGS. Если NC остановил интерфейс для
; синхронного редактора, повторить только вызов сервиса каталога.
pickCallNc:
    push hl
    push de
    MXOS_CALL_REGS MXOS_DOS_MODULE_CALL
    pop de
    pop hl
    ret nc
    cp MEM_ERROR_ACTIVE
    scf
    ret nz
    ; Регистрация NC была проверена RESIDENT_FIND. Вектор служит только
    ; каталогу остановленного NC и использует банковый стек транспорта.
    ld a,(ncPage)
    or a
    scf
    ret z
    ld bc,NC_PICK_SERVICE
    ld hl,bankModuleCallback
    call bankCallPacket
    ld (ncRegs+MX_REGS.hl),hl
    ex de,hl
    ld (ncRegs+MX_REGS.de),hl
    ld h,b
    ld l,c
    ld (ncRegs+MX_REGS.bc),hl
    push af
    pop hl
    ld (ncRegs+MX_REGS.af),hl
    ld a,(BANK_FRAME_STATUS)
    or a
    ret z
    ld a,MEM_ERROR_STACK
    scf
    ret
    ENDIF

;----------------------------------------------------------------------------
; MXOS. На MX хранится только одна отсортированная страница. За один проход
; оставляем ближайшие имён по нужную сторону от anchor. При движении
; назад меняем порядок сравнения, а готовую страницу разворачиваем.
; вход и выход: как у loadPage, BC=сколько служебных записей пропустить.
;----------------------------------------------------------------------------
scanSorted:
    xor a
    ld (rows),a
.batch:
    push bc
    ld hl,batch
    ld de,BATCH_ROWS
    ld a,DIR_OP_LIST
    MXOS_CALL_REGS MXOS_DOS_DIRECTORY
    pop bc
    ret c
    call listTotal
    call capTotal
    ld (total),hl
    ld a,(skipDot)
    or a
    jp z,.remaining
    inc hl
.remaining:
    ld a,l
    sub c
    ld l,a
    ld a,h
    sbc a,b
    jp c,.end
    or a
    ld a,BATCH_ROWS
    jp nz,.count
    ld a,l
    or a
    jp z,.end
    ld a,BATCH_ROWS
    cp l
    jp c,.count
    ld a,l
.count:
    ld l,a
    ld h,0
    add hl,bc
    ld (nextBatch),hl
    ld b,a
    ld hl,batch
.loop:
    push bc
    push hl
    call consider
    pop hl
    ld de,FILE_INFO
    add hl,de
    pop bc
    dec b
    jp nz,.loop
    ld hl,(nextBatch)
    ex de,hl
    ld hl,(total)
    ld a,(skipDot)
    or a
    jp z,.limit
    inc hl
.limit:
    call compare16
    jp z,.end
    jp c,.end
    ld b,d
    ld c,e
    jp .batch
.end:
    ld a,(direction)
    cp 2
    jp c,colorPage
    ld a,(rows)
    or a
    ret z
    dec a
    ld l,a
    ld de,pageRows
    xor a                       ; В сортируемом массиве только физические записи.
    call panelRootRow
    ld de,pageRows
    ld a,(rows)
    rrca
    and 07Fh
    ld c,a
.swap:
    ld a,c
    or a
    jp z,colorPage
    push hl
    ld b,FILE_INFO
.byte:
    ld a,(de)
    push bc
    ld b,(hl)
    ld (hl),a
    ld a,b
    pop bc
    ld (de),a
    inc de
    inc hl
    dec b
    jp nz,.byte
    pop hl
    push de
    ld de,-FILE_INFO
    add hl,de
    pop de
    dec c
    jp .swap
consider:
    ld a,(direction)
    or a
    jp z,.eligible
    cp 3
    jp z,.eligible
    ld de,anchor
    call ordered
    ret c
    ret z
.eligible:
    ld de,pageRows
    ld a,(rows)
    ld c,a
.find:
    ld a,c
    or a
    jp z,.insert
    call ordered
    jp c,.insert
    push hl
    ld hl,FILE_INFO
    add hl,de
    ex de,hl
    pop hl
    dec c
    jp .find
.insert:
    ld a,(rows)
    ld b,a
    ld a,(pageSize)
    cp b
    ld a,b
    jp nz,.grow
    ld a,c
    or a
    ret z
    dec c
    jp .shift
.grow:
    inc a
    ld (rows),a
.shift:
    push hl
    push de
    ld a,c
    or a
    jp z,.put
    ld l,c
    ld h,0
    DUP 4
        add hl,hl
    EDUP
    ld b,h
    ld c,l
    add hl,de
    dec hl
    push hl
    ld de,FILE_INFO
    add hl,de
    ex de,hl
    pop hl
.move:
    ld a,(hl)
    ld (de),a
    dec hl
    dec de
    dec bc
    ld a,b
    or c
    jp nz,.move
.put:
    pop de
    pop hl
    jp copyRecord

; HL и DE указывают на FILE_INFO. На выходе флаги как после CP, BC/DE/HL целы.
ordered:
    push bc
    push hl
    push de
    ld a,(direction)
    cp 2
    jp c,.rank
    ex de,hl
.rank:
    call rank
    ld c,a
    ex de,hl
    call rank
    ld b,a
    ex de,hl
    ld a,c
    cp b
    jp nz,.done
    ld a,(sortMode)
    cp 2
    jp nz,.name
    push hl
    push de
    ld bc,8
    add hl,bc
    ex de,hl
    add hl,bc
    ex de,hl
    ld b,3
    call .compare
    pop de
    pop hl
    jp nz,.done
.name:
    ld b,11
    call .compare
.done:
    pop de
    pop hl
    pop bc
    ret
.compare:
    ld a,(de)
    call ncStrings.upperCase
    ld c,a
    ld a,(hl)
    call ncStrings.upperCase
    cp c
    ret nz
    inc hl
    inc de
    dec b
    jp nz,.compare
    ret
rank:
    push hl
    push de
    ld de,FILE_INFO.attrib
    add hl,de
    ld a,(hl)
    and 010h
    pop de
    pop hl
    ld a,3
    ret z
    ld a,(hl)
    cp '.'
    ld a,2
    ret nz
    inc hl
    ld a,(hl)
    dec hl
    cp '.'
    ld a,2
    ret nz
    dec a
    ret
colorPage:
    ld a,(rows)
    or a
    ret z
    ld b,a
    ld hl,pageRows
colorRecords:
.row:
    call ncFileColor
    ld de,FILE_INFO-1
    add hl,de
    ld (hl),a
    inc hl
    dec b
    jp nz,.row
    xor a
    ret
    MODULE ncStrings
    INCLUDE "../common/strcmp.inc"
    ENDMODULE
    INCLUDE "../common/catalog-colors.inc"
vars.fileColorRules = ncDefaultColorRules
ncFileDefaultColor: DB 0B1h
ncFileSystemColor:  DB 071h
nextBatch:          DW 0
skipDot:            DB 0
