; FONT.CFG лежит рядом с FONT.COM на загрузочном томе. На выходе HL указывает
; на относительный путь FNT, DE — на дескриптор, выбран каталог FONTS.
    IFNDEF FONT_MODE_WORKER
readDefault:
    ld de,keyRF
    call readProfile
    ret c
    INCLUDE "keep-rf.inc"
readProfile:
    push de
    call readConfig
    pop de
    ret c
    ld hl,flat
    call findDefault
    ret c
    call parseEncoding
    jp c,imageError
    ld (profileEncoding),a
    ret
    ENDIF
readConfig:
    ld hl,configPath
    ld de,v_curFileDescr
    call fileNamePrepare
    ret c
    ld hl,v_curFileDescr
    call fileLoadInfo
    ret c
    ld hl,(v_tmpFileDescr+30)
    ld a,h
    or l
    jp nz,imageError
    ld hl,(v_tmpFileDescr+28)
    ld a,h
    cp 4
    jp nc,imageError
    or l
    jp z,imageError
    ld b,h
    ld c,l
    ld de,flat
    add hl,de
    ld (hl),0
    ld hl,0
    ld (v_streamOffset),hl
    ld hl,(v_tmpFileDescr+26)
    ex de,hl
    ld hl,flat
    ld a,2
    call fatStream
    ret c
    jp fatStreamFinish
    INCLUDE "config-key.inc"
keyRF:      DB 'PROFILERAMFOS',0
configPath: DB BOOT_VOLUME_LETTER,':',05Ch,'FONTS',05Ch,'FONT.CFG',0
