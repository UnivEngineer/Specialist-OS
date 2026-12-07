; Выбор резидента по классу скорости и свободной памяти. Рабочая область находится в DOS.
    INCLUDE "../common/system.inc"
    DEFINE BANKED_DOS_BUILD 1
    DEFINE FONT_MODE_WORKER 1
    INCLUDE "../../sdk/asm/formats/font-init.inc"
    ORG 0
    RELOCATE_START
overlayBody:
    jp request
    INCLUDE "../dos/fontload-host.inc"
request:
    xor a
    ld (fontModePrevious),a
    ld a,(kdPage)
    push af
    xor a
    ld (kdPage),a
    call choose
    pop bc
    push af
    ld a,b
    ld (kdPage),a
    pop af
    ret
choose:
    ld a,e
    ld (operation),a
    cp FONT_CONFIG_RESTORE
    ld a,d
    jp z,.selected
    ld a,e
    cp FONT_CONFIG_FAST
    ld a,1
    jp z,.selected
    ld a,e
    cp FONT_CONFIG_FIT
    ld a,2
    jp z,.selected
    ld a,3
.selected:
    or a
    ret z
    cp 5
    jp nc,imageError
    ld (tier),a
    ld hl,FONT_ENGINE_HEADER+5
    ld de,activeGeometry
    ld bc,7
    call kdFetch
    ret c
    ld hl,bios_upper.fontTableKey
    ld de,activeKey
    ld bc,4
    call kdFetch
    ret c
    ld hl,bios_upper.koi7
    ld de,activeKoi
    ld bc,1
    call kdFetch
    ret c
    ld hl,io_vars.fontName
    ld de,oldName
    ld bc,8
    call kdFetch
    ret c
    ; Временный выбор должен допускать штатный возврат по исходному FNP.
    ld a,(activeKey)
    cp 6
    jp nc,noArena
    ld a,(activeGeometry+1)
    cp 8
    jp nz,noArena
    ld a,(tier)
    cp 4
    jp nz,configured
    ld hl,DOS_FONT_ORIGINAL
    ld a,(hl)
    call fileSelectDrive
    ret c
    ld hl,(DOS_FONT_ORIGINAL+1)
    ld (v_directory),hl
    ld hl,DOS_FONT_ORIGINAL+3
    call siblingName
    jp named
configured:
    ld hl,fontModeTier
    cp (hl)
    jp nz,.lookup
    ld a,(operation)
    cp FONT_CONFIG_FIT
    jp nz,unchanged
    jp smaller
.lookup:
    call readConfig
    ret c
    ld hl,fastKey
    ld a,(tier)
    dec a
    jp z,.key
    ld hl,balancedKey
    dec a
    jp z,.key
    ld hl,smallKey
.key:
    push hl
    ld de,7
    add hl,de
    ld a,(tier)
    cp 1
    jp z,.width
    inc hl
.width:
    ld a,(activeGeometry)
    add a,'0'
    ld (hl),a
    pop de
    ld hl,flat
    call findDefault
    ret c
    ld de,v_curFileDescr
    call fileNameRelative
    ret c
named:
    ld a,(v_drive)
    ld hl,activeKey+1
    cp (hl)
    jp nz,loadNamed
    ld hl,(v_directory)
    ex de,hl
    ld hl,(activeKey+2)
    call cmp_hl_de
    jp nz,loadNamed
    ld hl,oldName
    ld de,v_curFileDescr
    ld b,8
.compare:
    ld a,(de)
    cp (hl)
    jp nz,loadNamed
    inc hl
    inc de
    dec b
    jp nz,.compare
    ld a,(operation)
    cp FONT_CONFIG_FIT
    jp z,smaller
    cp FONT_CONFIG_FREE
    jp nz,unchanged
    ld hl,(mrSlots+2)
    ld a,h
    or l
    jp nz,noArena
unchanged:
    xor a
    ret
loadNamed:
    ld hl,0
    ld (initSize),hl
    xor a
    ld (reuseUpper),a
    ld (reuseLower),a
    ld hl,CTRL_NORMAL_END
    ld (parserEnd),hl
    ld a,(ctrlSelected)
    cp FONT_CONFIG_CTRL_RF
    jp c,.assemble
    ld hl,CTRL_BASE+RF_CONTROL_CAPACITY
    ld (parserEnd),hl
.assemble:
    call assembleNamed
    jp nc,.assembled
    cp MEM_ERROR_NOMEM
    scf
    ret nz
    ld a,(operation)
    cp FONT_CONFIG_FIT
    jp z,smaller
    jp noArena
.assembled:
    ld hl,(body+37)
    ex de,hl
    ld hl,(activeGeometry)
    call cmp_hl_de
    jp nz,imageError
    ld hl,(body+44)
    ld a,(operation)
    cp FONT_CONFIG_FREE
    jp nz,.reserve
    ld a,h
    or l
    jp nz,noArena
.reserve:
    ld de,0
    ld a,(operation)
    cp FONT_CONFIG_RESTORE
    jp z,.set
    push hl
    ld hl,(fontModeFloor)
    ex de,hl
    pop hl
.set:
    ld a,(reuseLower)
    or a
    jp z,.replace
    ld hl,(mrSlots)
    jp commit
.replace:
    ld bc,0100h+MEM_RESIDENT_FONT
    call memoryResident
    jp nc,commit
    ld a,(operation)
    cp FONT_CONFIG_FIT
    jp nz,noArena
smaller:
    ld a,(tier)
    cp 2
    jp nz,noArena
    inc a
    ld (tier),a
    jp configured
commit:
    ld (lowerBase),hl
    ld a,(fontModeTier)
    or a
    jp nz,.previous
    ld a,(activeKey+1)
    ld (DOS_FONT_ORIGINAL),a
    ld hl,(activeKey+2)
    ld (DOS_FONT_ORIGINAL+1),hl
    ld hl,oldName
    ld de,DOS_FONT_ORIGINAL+3
    ld bc,11
    call moveBytesForward
    ld a,4
.previous:
    ld (fontModePrevious),a
    call generateTables
    ret c
    ld hl,(codeBytes)
    ld b,h
    ld c,l
    ld hl,(codeTarget)
    ex de,hl
    ld hl,body
    call kdStore
    ld hl,cacheCeiling
    ld de,biosFontCacheCeiling
    ld bc,2
    call kdStore
    ld hl,(lowerBase)
    ex de,hl
    ld hl,(codeTarget)
    xor a
    call bankCall
    ld hl,presetName
    ld de,io_vars.fontName
    ld bc,8
    call kdStore
    ld hl,tableKey
    ld de,bios_upper.fontTableKey
    ld bc,4
    call kdStore
    ld hl,pfPath
    ld de,DOS_FONT_TABLE_PATH
    ld bc,FONT_PRESET_PATH_SIZE-1
    call moveBytesForward
    ld a,3
    MXOS_CALL_REGS MXOS_BIOS_GLYPH_CACHE
    ld a,(tier)
    cp 4
    jp z,.original
    ld (fontModeTier),a
    ld a,(fontConfigValid)
    ld (fontConfigPending),a
    xor a
    ret
.original:
    xor a
    ld (fontModeTier),a
    ld (fontConfigPending),a
    ld hl,fontConfigValid
    ld de,bios_upper.fontTableKey+4
    ld bc,1
    jp kdStore
fastKey: DB "FASTEST6X8",0
balancedKey: DB "BALANCED6X8",0
smallKey: DB "SMALLEST6X8",0
tier: DB 0
operation: DB 0
oldName: DS 8,0
    DB "FNT"
reuseLower: DB 0
lowerBase: DW 0
presetName: DS 8,0
    INCLUDE "../fontload/read-code.inc"
    INCLUDE "raster.inc"
    INCLUDE "../fontload/table-key.inc"
    INCLUDE "../fontload/defaults.inc"
    INCLUDE "../fontload/assemble.inc"
bodyLimit: DW FONT_SWITCH_CAPACITY
body:
flat = body
initBody = body+FONT_SWITCH_CAPACITY
savedWindow = body+FONT_SWITCH_CAPACITY-2048
savedLookup = savedWindow+640
    RELOCATE_END
IMAGE_BODY_SIZE = body-overlayBody
IMAGE_MEM_BEGIN = 0
IMAGE_MEM_END = IMAGE_BODY_SIZE
IMAGE_BSS_SIZE = 0
IMAGE_RELOC_KIND = 0
IMAGE_ALIGN_LOG2 = 0
    RELOCATE_TABLE overlayBody
    END
