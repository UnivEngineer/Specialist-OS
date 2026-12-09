; Загрузчик профилей BIOS. Собирает FNP2 во временной свободной арене DOS.
    INCLUDE "../common/system.inc"
    DEFINE BANKED_DOS_BUILD 1
    ORG 0
    RELOCATE_START
overlayBody:
    jp readPair
    INCLUDE "../dos/fontload-host.inc"

layoutChange: DB 0
readPair:
    ; BIOS при возврате меняет логический профиль до восстановления Ctrl.
    ; Сравниваем запрос с ещё действующей границей раскладки DOS.
    ASSERT low APP_MEMORY_END == 0 && low MON2_MEMORY_END == 0
    ld a,e
    ld b,high APP_MEMORY_END
    cp FONT_CONFIG_CTRL_MON2
    jp nz,.layout
    ld b,high MON2_MEMORY_END
.layout:
    ld a,(mrProfileEnd+1)
    xor b
    ld (layoutChange),a
    ld hl,CTRL_NORMAL_END
    ld (parserEnd),hl
    ld a,e
    cp FONT_CONFIG_KEEP_RF
    jp z,.profile
    cp FONT_CONFIG_CTRL_RF
    jp z,.profile
    cp FONT_CONFIG_CTRL_MON2
    jp nc,loadControl
    jp imageError
.profile:
    ld (rfOperation),a
    ld hl,CTRL_BASE+RF_CONTROL_CAPACITY
    ld (parserEnd),hl
    ld hl,FONT_PROFILE_RF_LIMIT
    ld (bodyLimit),hl
    call readDefault
    ret c
    ld a,(rfOperation)
    cp FONT_CONFIG_KEEP_RF
    jp nz,.install
    ld a,(keepRF)
    or a
    jp z,.install
    push hl
    xor a
    ld hl,biosCheckRfLayout
    call bankCall
    pop hl
    jp c,.install
    ld a,FONT_CONFIG_CTRL_RF
    jp loadProfileControl
.install:
    ld de,v_curFileDescr
    call fileNameRelative
    ret c
    call assembleNamed
    ret c
    ld a,(packing)
    cp 10
    jp nz,imageError
    ld hl,body+51
    ld de,profileMagic
    ld b,4
    call match
    ret c
    ld a,FONT_CONFIG_CTRL_RF
    call prepareControl
    ret c
    call installPreset
    ret c
    jp commitControl
installPreset:
    ld hl,(body+44)
    ld a,h
    or l
    jp nz,noArena
    ld de,presetName
    INCLUDE "install.inc"

    INCLUDE "read-code.inc"
readFlat:
;----------------------------------------------------------------------------
; MXOS
; Прочитать плоский PF из каталога описателя и подготовить верхние страницы.
; Путь PF может указывать на общий шрифт соседнего семейства. Все записи
; выполняются во временную арену; active FNT подключается после полной сборки.
;----------------------------------------------------------------------------
    ld a,(v_drive)
    ld hl,(v_directory)
    call makeTableKey
    ld a,(kdPage)
    push af
    xor a
    ld (kdPage),a
    ld hl,bios_upper.fontTableKey
    ld de,activeKey
    ld bc,4
    call kdFetch
    jp c,.page
    ld hl,bios_upper.koi7
    ld de,activeKoi
    ld bc,1
    call kdFetch
    jp c,.page
    ld hl,FONT_ENGINE_HEADER+5
    ld de,activeGeometry
    ld bc,7
    call kdFetch
    jp c,.page
    call compareTableKey
    or a
.page:
    pop bc
    push af
    ld a,b
    ld (kdPage),a
    pop af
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
    ld de,2048
    ld a,(rfSource)
    or a
    jp z,.size
    ld de,1536
.size:
    ld hl,(v_tmpFileDescr+28)
    call cmp_hl_de
    jp nz,imageError
    ld b,h
    ld c,l
    ld hl,0
    ld (v_streamOffset),hl
    ld hl,(v_tmpFileDescr+26)
    ex de,hl
    ld hl,flat
    ld a,2
    call fatStream
    ret c
    call fatStreamFinish
    ret c
    xor a
    ret
    INCLUDE "table-key.inc"
presetName: DS 8,0
rfOperation: DB 0
profileMagic: DB "RFP1"
    INCLUDE "defaults.inc"
    INCLUDE "control.inc"
    INCLUDE "assemble.inc"
bodyLimit: DW 0
flat:
staging = flat+2048
body = staging+IMAGE_HEADER_SIZE
    RELOCATE_END
IMAGE_BODY_SIZE  = flat-overlayBody
IMAGE_MEM_BEGIN  = 0
IMAGE_MEM_END    = IMAGE_BODY_SIZE
IMAGE_BSS_SIZE   = 0
IMAGE_RELOC_KIND = 0
IMAGE_ALIGN_LOG2 = 0
    RELOCATE_TABLE overlayBody
    END
