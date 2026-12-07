assembleNamed:
    ld hl,v_curFileDescr
    ld de,presetName
    ld bc,8
    call moveBytesForward
    ld hl,v_curFileDescr
    call openEngine
    ret c
    ld a,b
    or a
    jp nz,imageError
    ld a,c
    cp descEnd-descriptor
    jp nz,imageError
    ld de,descriptor
    call imageLoad
    ret c
    jp assembleDescriptor

readCode:
    ld hl,kernelName
    call siblingName
    call imageOpenModule
    ret c
    ld a,d
    or h
    jp nz,imageError
    ld a,e
    cp 128
    jp nz,imageError
    cp l
    jp nz,imageError
    ld hl,(v_imageHeader+4)
    ld de,IMAGE_FLAG_MAIN*256+IMAGE_RELOC_VERSION
    call cmp_hl_de
    jp nz,imageError
    ld hl,(v_imageHeader+IMAGE_RELOC_MODE)
    ld de,0801h
    call cmp_hl_de
    jp nz,imageError
    ld hl,(bodyLimit)
    ld d,b
    ld e,c
    call cmp_hl_de
    jp c,imageError
    ld hl,51
    ex de,hl
    call cmp_hl_de
    jp c,imageError
    push bc
    IFDEF FONT_MODE_WORKER
    ; Сохранить место для CtrlRF, когда 6×8 помещается выше него.
    ld a,(activeGeometry)
    cp 6
    jp nz,.relocate
    ld hl,((CTRL_BASE+RF_CONTROL_CAPACITY+127) & 0FF00h)+128
    push hl
    add hl,bc
    ex de,hl
    ld hl,(prefixBytes)
    call cmp_hl_de
    pop hl
    jp c,.relocate
    ld (codeTarget),hl
.relocate:
    ENDIF
    ld hl,(codeTarget)
    ld l,0
    ld (v_imageHeader+IMAGE_MEMORY_BEGIN),hl
    ld hl,body
    ld (v_tmpFileDescr+6),hl
    ex de,hl
    call imageLoad
    pop bc
    ret

siblingName:
    ld de,v_curFileDescr
    ld bc,11
    call moveBytesForward
    ld hl,v_curFileDescr
    ret
openEngine:
    call imageOpen
    ret c
    call cmp_hl_de
    jp nz,imageError
    ld hl,FONT_ENGINE_BASE
    call cmp_hl_de
    jp nz,imageError
    ld a,(v_imageHeader+5)
    cp IMAGE_FLAG_MAIN
    jp nz,imageError
    ret
