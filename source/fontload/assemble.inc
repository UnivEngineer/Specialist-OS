; Сборка FNT1 в памяти вызывающего. readCode и readFlat задаёт среда MAIN или DOS.
assembleDescriptor:
    ld hl,descriptor
    ld de,descMagic
    ld b,4
    call match
    ret c
    ld a,(packing)
    and 080h
    ld (rfSource),a
    ld a,(packing)
    and 07Fh
    cp 2
    jp z,imageError
    cp 12
    jp nc,imageError
    ld (packing),a
    ld hl,kernelName+8
    ld de,dllExtension
    ld b,3
    call match
    ret c
    ld a,(pfPath+FONT_PRESET_PATH_SIZE-1)
    or a
    jp nz,imageError
    ld hl,(rasterBytes)
    ld a,h
    or l
    jp z,imageError
    ; Выбрать первую подходящую базу XX80h после резидентного Ctrl.
    ld hl,(parserEnd)
    ld de,007Fh
    add hl,de
    ld l,080h
    ld (codeTarget),hl
    call readCode
    ret c
    ld h,b
    ld l,c
    ld (codeBytes),hl
    ld hl,body+32
    ld de,engineMagic
    ld b,5
    call match
    ret c
    ld hl,(body+40)
    ex de,hl
    ld hl,(codeBytes)
    call cmp_hl_de
    jp nz,imageError
    call checkPresetRaster
    ret c
    ld hl,(prefixBytes)
    ld a,l
    or a
    jp nz,imageError
    ex de,hl
    ld hl,(rasterBytes)
    add hl,de
    jp c,imageError
    ld de,FONT_ENGINE_END
    call cmp_hl_de
    jp c,.topFits
    jp nz,imageError
.topFits:
    ; 4x8/Compact строит ниже основной таблицы ещё четыре обратные страницы.
    ld hl,(prefixBytes)
    ld a,(packing)
    cp 5
    jp nz,.floor
    ld de,-1024
    add hl,de
.floor:
    ld (cacheCeiling),hl
    ex de,hl
    push de
    ld hl,(codeBytes)
    ex de,hl
    ld hl,(codeTarget)
    add hl,de
    pop de
    jp c,imageError
    call cmp_hl_de
    jp c,.fits
    jp nz,noArena
.fits:
    ; В MAIN body выровнено. FIN1 читает подготовленные страницы прямо здесь.
    ld hl,(codeBytes)
    ld de,255
    add hl,de
    ld l,0
    push hl
    ex de,hl
    ld hl,(rasterBytes)
    add hl,de
    ld (totalBytes),hl
    ex de,hl
    ld hl,(bodyLimit)
    call cmp_hl_de
    pop hl
    jp c,imageError
    ld de,body
    add hl,de
    ld (rasterTarget),hl
    call readFlat
    ret c
    ld a,(reuseUpper)
    or a
    ret nz
    IFDEF FONT_MODE_WORKER
    jp finishImage
    ELSE
    INCLUDE "pf.inc"
    ENDIF
; Сверить раскладку PF с абсолютными ссылками DLL до записи в MAIN.
checkPresetRaster:
    ld a,(body+39)
    cp 15
    jp nc,imageError
    ld e,a
    ld d,0
    ld hl,.layouts
    add hl,de
    ld a,(packing)
    ld b,a
    cp (hl)
    jp z,.rule
    ; Compact использует один номер формата с RAMFOS, различаются высоты.
    cp 10
    jp nz,imageError
    ld a,(body+39)
    cp 3
    jp nz,imageError
.rule:
    ld a,(body+38)
    cp 8
    jp z,.short
    cp 10
    jp nz,imageError
    ld a,(body+37)
    cp 6
    jp nz,imageError
    ld a,b
    cp 2
    jp c,.middle
    cp 10
    jp nz,imageError
    ld a,(rfSource)
    or a
    jp z,imageError
    jp .middle
.short:
    ld a,(rfSource)
    or a
    jp nz,imageError
    ld a,b
    cp 10
    jp z,imageError
    cp 11
    jp z,.middle
    cp 6
    jp z,.partials
    cp 7
    jp z,.partials
    xor a
    jp .position
.middle:
    ld a,1
    jp .position
.partials:
    ld a,8
.position:
    ld b,a
    ld hl,FONT_ENGINE_END
    ex de,hl
    ld hl,(rasterBytes)
    ex de,hl
    call sub_hl_de
    ld l,0
    ex de,hl
    ld hl,(prefixBytes)
    call cmp_hl_de
    jp nz,imageError
    ld a,h
    add a,b
    ld h,a
    ex de,hl
    ld hl,(body+42)
    call cmp_hl_de
    jp nz,imageError
    ret
.layouts:
    DB 0,1,0,11,255,3,0,0,0,5,4,9,6,7,8
packSix:
    ld a,(hl)
    ld e,a
    rrca
    rrca
    and 0C0h
    or e
    ld (hl),a
    inc hl
    dec bc
    ld a,b
    or c
    jp nz,packSix
    jp finishImage
finishImage:
    xor a
    ret
match:
    ld a,(de)
    cp (hl)
    jp nz,imageError
    inc hl
    inc de
    dec b
    jp nz,match
    ret
    IFNDEF BANKED_DOS_BUILD
    INCLUDE "koi7.inc"
    ENDIF
dllExtension: DB "DLL"
descMagic:   DB "FNP2"
engineMagic: DB "FNT1",FONT_ENGINE_VERSION
descriptor:  DS 4,0
kernelName:  DS 11,0
prefixBytes: DW 0
rasterBytes: DW 0
packing:     DB 0
pfPath:      DS FONT_PRESET_PATH_SIZE,0
descEnd:
    ASSERT descEnd-descriptor == FONT_PRESET_SIZE
    ASSERT prefixBytes-descriptor == FONT_PRESET_OFFSET
    ASSERT pfPath-descriptor == FONT_PRESET_PATH
rfSource:    DB 0
rasterTarget: DW 0
codeTarget: DW FONT_ENGINE_BASE
codeBytes: DW 0
cacheCeiling: DW FONT_ENGINE_END
parserEnd: DW CTRL_NORMAL_END
noArena:
    ld a,MEM_ERROR_NOMEM
    scf
    ret
totalBytes:  DW 0
