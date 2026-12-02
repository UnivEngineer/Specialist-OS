; FIN1 работает в MAIN. В DOS остаются только входной файл, образ DLL и сохранённое рабочее окно.
readFlat:
    ld hl,(body+37)
    ex de,hl
    ld hl,(activeGeometry)
    call cmp_hl_de
    jp nz,imageError
    ld a,(packing)
    cp 6
    jp nc,imageError
    ld de,2048
    cp 5
    jp nz,.size
    ld de,1024                  ; Compact 4×8 хранит по два глифа на байт.
.size:
    ld hl,(rasterBytes)
    call cmp_hl_de
    jp nz,imageError
    ld a,(operation)
    cp FONT_CONFIG_FIT
    jp nz,.key
    ld hl,(body+44)
    ld a,h
    or l
    jp z,.key
    ex de,hl
    ld hl,(fontModeFloor)
    add hl,de
    jp c,noArena
    ex de,hl
    ld hl,LEGACY_APP_MEMORY_END
    call cmp_hl_de
    jp c,noArena
.key:
    ld a,(v_drive)
    ld hl,(v_directory)
    call makeTableKey
    call compareTableKey
    ld a,(reuseUpper)
    or a
    jp z,.init
    ld hl,(body+44)
    ld a,h
    or l
    ret z
    ld a,(activeGeometry+2)
    ld hl,body+39
    cp (hl)
    jp nz,.init
    ld hl,(mrSlots+2)
    ex de,hl
    ld hl,(body+44)
    call cmp_hl_de
    jp nz,.init
    ld hl,(mrSlots)
    ex de,hl
    ld hl,(fontModeFloor)
    ld a,(operation)
    cp FONT_CONFIG_FIT
    jp nz,.keepLower
    call cmp_hl_de
    jp c,.keepLower
    jp nz,.init
.keepLower:
    ld a,1
    ld (reuseLower),a
    or a
    ret
.init:
    ; Проверить ссылку на имя до открытия файла и до изменения карт памяти.
    ld hl,(codeTarget)
    ex de,hl
    ld hl,(body+46)
    call cmp_hl_de
    jp c,imageError
    call sub_hl_de
    push hl
    ld de,13
    add hl,de
    ex de,hl
    ld hl,(codeBytes)
    call cmp_hl_de
    pop hl
    jp c,imageError
    ld de,body
    add hl,de
    push hl
    ld b,13
.name:
    ld a,(hl)
    or a
    jp z,.nameReady
    cp '/'
    jp z,.badName
    cp 05Ch
    jp z,.badName
    cp ':'
    jp z,.badName
    inc hl
    dec b
    jp nz,.name
.badName:
    pop hl
    jp imageError
.nameReady:
    pop hl
    ld de,v_curFileDescr
    call fileNameRelative
    ret c
    ld hl,v_curFileDescr
    call imageOpen
    ret c
    call cmp_hl_de
    jp nz,imageError
    ld hl,FONT_INIT_ADDR
    call cmp_hl_de
    jp nz,imageError
    ld a,(v_imageHeader+5)
    cp IMAGE_FLAG_MAIN
    jp nz,imageError
    ld hl,512
    ld d,b
    ld e,c
    call cmp_hl_de
    jp c,imageError
    ld h,b
    ld l,c
    ld de,8
    call cmp_hl_de
    jp c,imageError
    ld (initSize),hl
    ld de,initBody
    call imageLoad
    ret c
    ld hl,initBody+3
    ld de,initMagic
    ld b,5
    call match
    ret c
    ld a,(reuseUpper)
    or a
    ret nz
    ld hl,pfPath
    ld de,v_curFileDescr
    call fileNameRelative
    ret c
    ld hl,v_curFileDescr
    call fileLoadInfo
    ret c
    ld hl,(v_tmpFileDescr+30)
    ld a,h
    or l
    jp nz,imageError
    ld hl,(v_tmpFileDescr+28)
    ld de,2048
    call cmp_hl_de
    jp nz,imageError
    ld hl,0
    ld (v_streamOffset),hl
    ld hl,(v_tmpFileDescr+26)
    ex de,hl
    ld hl,(rasterTarget)
    ld bc,2048
    ld a,2
    call fatStream
    ret c
    jp fatStreamFinish

generateTables:
    ld hl,(initSize)
    ld a,h
    or l
    ret z
    ld a,(reuseUpper)
    or a
    jp nz,.save
    ld hl,(codeTarget)
    ex de,hl
    ld hl,(rasterTarget)
    ld bc,2048
    call kdStore
    ret c
.save:
    ld hl,mainStub
    ld de,savedWindow
    ld bc,640
    call kdFetch
    ret c
    ld hl,FONT_INIT_END-512
    ld de,savedLookup
    ld bc,512
    call kdFetch
    ret c
    ld hl,(initSize)
    ld b,h
    ld c,l
    ld hl,initBody
    ld de,FONT_INIT_ADDR
    call kdStore
    ld hl,(codeTarget)
    ld (context+2),hl
    ld hl,(lowerBase)
    ld (context+4),hl
    ld hl,trampoline
    ld de,mainStub
    ld bc,stubEnd-trampoline
    call kdStore
    ; FIN1 читает заголовок из временного окна. PF занимает место будущего кода.
    ld hl,body+32
    ld de,mainHeader+32
    ld bc,16
    call kdStore
    ld a,(reuseUpper)
    or a
    jp nz,.generate
    ld hl,mainStub
    xor a
    call bankCall
    jp c,.done
.generate:
    ld hl,(lowerBase)
    ld a,h
    or l
    jp z,.done
    ld hl,mainStub+8
    xor a
    call bankCall
.done:
    push af
    ld hl,savedLookup
    ld de,FONT_INIT_END-512
    ld bc,512
    call kdStore
    ld hl,savedWindow
    ld de,mainStub
    ld bc,640
    call kdStore
    pop af
    ret
mainStub = FONT_INIT_ADDR-128
mainHeader = mainStub+32
trampoline:
    ld hl,mainStub+16
    ld a,FONT_INIT_RESIDENT_IMPORT
    jp FONT_INIT_ADDR
    ld hl,mainStub+16
    ld a,FONT_INIT_RESIDENT
    jp FONT_INIT_ADDR
context: DW mainHeader,0,0
stubEnd:
initMagic: DB 'FIN1',1
initSize: DW 0
