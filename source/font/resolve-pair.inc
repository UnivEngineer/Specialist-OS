; Установка FNP2 в MAIN. Код и PF читаются в собственную рабочую область FONT.
    MODULE fontPair
cmp_hl_de = mon2_cmp_hl_de
sub_hl_de = biosEngineSubtract
imageError = badImage
    DEFINE flat FONT_IMPORT_ADDR
    DEFINE body staging+IMAGE_HEADER_SIZE
resolve:
    ld hl,body
    ld de,descriptor
    ld bc,descEnd-descriptor
    call moveBytesForward
    call assembleDescriptor
    FONT_STAMP 18
    ret c
    ld hl,(totalBytes)
    ld (imageBytes),hl
    ld hl,(codeTarget)
    ld (staging+6),hl
    ld (staging+8),hl
    ld a,1
    ld (splitImage),a
    xor a
    ret
reserveRfControl:
    ld a,(rfSource)
    or a
    jp nz,.candidate
    ld hl,(body+37)
    ld de,0806h
    call cmp_hl_de
    jp nz,.keep
    ld a,(body+39)
    cp 3
    jp nc,.keep
.candidate:
    ld hl,((CTRL_BASE+RF_CONTROL_CAPACITY+127) & 0FF00h)+128
    ex de,hl
    ld hl,(codeTarget)
    call cmp_hl_de
    ret z
    ex de,hl
    push hl
    ex de,hl
    ld hl,(codeBytes)
    add hl,de
    ex de,hl
    ld hl,(prefixBytes)
    call cmp_hl_de
    pop hl
    jp c,.keep
    ld (codeTarget),hl
.keep:
    or a
    ret
readCode:
    call directoryPrefix
    ld hl,kernelName
    ld c,8
.name:
    ld a,(hl)
    cp ' '
    jp z,.extension
    call appendByte
    ret c
    inc hl
    dec c
    jp nz,.name
.extension:
    ld hl,dllSuffix
    call appendName
    ret c
    ld hl,body-IMAGE_RELOC_HEADER
    ld (pairIO+FILE_PATH_IO.buffer),hl
    ld hl,FONT_STAGE_CAPACITY+IMAGE_RELOC_HEADER
    ld (pairIO+FILE_PATH_IO.count),hl
    ld hl,pairIO
    call loadPath
    ret c
    INCLUDE "read-kernel.inc"
readFlat:
    call directoryPrefix
    ld hl,pfPath
    call appendName
    ret c
    INCLUDE "table-reuse.inc"
directoryPrefix:
    ld hl,(request+FILE_PATH_IO.path)
    ld de,pairPath
    ld b,0
    ld c,0
.scan:
    ld a,(hl)
    or a
    jp z,.copy
    inc hl
    inc c
    cp ':'
    jp z,.save
    cp 05Ch
    jp nz,.scan
.save:
    ld b,c
    jp .scan
.copy:
    ld hl,(request+FILE_PATH_IO.path)
    ld a,b
    or a
    jp z,.empty
    ld c,b
    ld b,0
    push af
    call moveBytesForward
    pop af
.empty:
    cpl
    add a,MAX_PATH+1
    ld b,a
    ret
appendName:
    ld a,(hl)
    call appendByte
    ret c
    or a
    ret z
    inc hl
    jp appendName
appendByte:
    dec b
    jp m,imageError
    ld (de),a
    inc de
    or a
    ret
moveBytesForward:
    ; Буферы имеют проверенные длины, DE возвращается сразу за копией.
.loop:
    ld a,(hl)
    ld (de),a
    inc hl
    inc de
    dec bc
    ld a,b
    or c
    jp nz,.loop
    ret
pairPath: DS MAX_PATH,0
pairIO:   DW pairPath,0,0,0
    DS FILE_DESCRIPTOR,0
dllSuffix: DB '.dll',0
bodyLimit: DW FONT_STAGE_CAPACITY
    INCLUDE "../fontload/assemble.inc"
    UNDEFINE flat
    UNDEFINE body
    ENDMODULE
