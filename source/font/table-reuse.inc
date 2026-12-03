; MXOS. Сверить описание PF до первого открытия файла. flHandle содержит
; том и каталог только что прочитанной DLL. При совпадении CF=0, reuseUpper=1.
    ld a,(importPath)
    ld hl,useFile
    or (hl)
    ld hl,outputPath
    or (hl)
    jp nz,openTableFile
    ld a,(flHandle+FH_DRIVE)
    ld hl,(flHandle+FH_SEEK)
    call makeTableKey
    ld a,(forceReload)
    or a
    jp nz,openTableFile
    call compareTableKey
    ld a,(reuseUpper)
    or a
    ret nz
openTableFile:
    call flClear
    ld hl,pairPath
    ld (flHandle+FH_BUFFER),hl
    ld a,FILE_MODE_READ
    ld (flHandle+FH_MODE),a
    ld a,FILE_OP_OPEN_PATH
    call flCall
    ret c
    call prepareTableRead
    call flClose
    jp restoreDrive
prepareTableRead:
    ld hl,(flHandle+FILE_DESCRIPTOR.size+2)
    ld a,h
    or l
    jp nz,imageError
    ld de,2048
    ld a,(rfSource)
    or a
    jp z,.size
    ld de,1536
.size:
    ld hl,(flHandle+FILE_DESCRIPTOR.size)
    call cmp_hl_de
    jp nz,imageError
    ld (flHandle+FH_COUNT),hl
readPixels:
    ld hl,flat
    ld (flHandle+FH_BUFFER),hl
    ld a,FILE_OP_READ
    call flCall
    ret c
    ld hl,(flHandle+FH_COUNT)
    ex de,hl
    ld hl,(flHandle+FILE_DESCRIPTOR.size)
    call cmp_hl_de
    jp nz,imageError
    FONT_STAMP 16
    ret
    INCLUDE "../fontload/table-key.inc"
