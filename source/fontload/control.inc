;----------------------------------------------------------------------------
; MXOS
; Загрузить и привязать символьный обработчик к нижней границе верхней арены.
; вход: A = FONT_CONFIG_CTRL_*. staging свободна на весь размер верхней арены.
; выход: CF/A как у файлового ABI. Ошибка проверки оставляет активный код целым.
;----------------------------------------------------------------------------
loadControl:
    push af
    ld de,keyMX
    cp FONT_CONFIG_CTRL_MXOS
    jp z,.read
    ld de,keyStd
.read:
    call readProfile
    pop bc
    ret c
    ld a,b
    cp FONT_CONFIG_CTRL_MON2
    jp nz,loadProfileControl
    ld a,(hl)
    or a
    jp nz,imageError
    ld a,b
loadProfileControl:
    call prepareControl
    ret c
    jp commitControl
prepareControl:
    ld (ctrlKind),a
    ld hl,CTRL_BASE
    ld (ctrlTarget),hl
    ld hl,ctrlMxPath
    cp FONT_CONFIG_CTRL_MXOS
    jp z,.open
    ld hl,ctrlMonPath
    cp FONT_CONFIG_CTRL_MON2
    jp z,.open
    ld hl,ctrlRfPath
.open:
    ld de,v_curFileDescr
    call fileNamePrepare
    ret c
    ld hl,v_curFileDescr
    call imageOpenModule
    ret c
    ld a,h
    or l
    or d
    or e
    jp nz,ctrlInvalid
    ld hl,(v_imageHeader+4)
    ld de,IMAGE_FLAG_MAIN*256+IMAGE_RELOC_VERSION
    call cmp_hl_de
    jp nz,ctrlInvalid
    ld hl,(v_imageHeader+IMAGE_RELOC_MODE)
    ld a,h
    or l
    jp nz,ctrlInvalid
    ld hl,(v_imageHeader+IMAGE_MEMORY_END)
    ld d,b
    ld e,c
    call cmp_hl_de
    jp nz,ctrlInvalid
    ld a,(ctrlKind)
    cp FONT_CONFIG_CTRL_RF
    ld hl,CTRL_NORMAL_END-CTRL_BASE
    jp nz,.capacity
    ld hl,1024
.capacity:
    call cmp_hl_de
    jp c,ctrlNoSpace
    push bc
    ld hl,(ctrlTarget)
    ld (v_imageHeader+IMAGE_MEMORY_BEGIN),hl
    ld hl,flat
    ld (v_tmpFileDescr+6),hl
    ex de,hl
    call imageLoad
    pop bc
    ret c
    ld h,b
    ld l,c
    ld (ctrlSize),hl
    ret
commitControl:
    ld a,(kdPage)
    push af
    xor a
    ld (kdPage),a
    ld hl,(ctrlSize)
    ld b,h
    ld c,l
    ld hl,(ctrlTarget)
    ex de,hl
    ld hl,flat
    call kdStore
    jp c,.done
    ld hl,profileEncoding
    ld de,biosProfileEncoding
    ld bc,1
    call kdStore
    jp c,.done
    ld hl,ctrlKind
    ld de,biosFontCtrlKind
    ld bc,1
    call kdStore
    jp c,.done
    ld hl,ctrlTarget
    ld de,CTRL_VECTOR+1
    ld bc,2
    call kdStore
    jp c,.done
    ld a,(ctrlKind)
    cp FONT_CONFIG_CTRL_MXOS
    ld a,0
    jp nz,.esc
    dec a
.esc:
    ld (ctrlEsc),a
    ld hl,ctrlEsc
    ld de,bios_upper.escMode
    ld bc,1
    call kdStore
.done:
    pop bc
    push af
    ld a,b
    ld (kdPage),a
    pop af
    ret
ctrlInvalid:
    jp imageError
ctrlNoSpace:
    ld a,MEM_ERROR_NOMEM
    scf
    ret
ctrlEsc:       DB 0
ctrlKind:      DB 0
ctrlTarget:    DW 0
ctrlSize:      DW 0
ctrlMxPath:  DB BOOT_VOLUME_LETTER,':',05Ch,'FONTS',05Ch,'CtrlMXOS.dll',0
ctrlMonPath: DB BOOT_VOLUME_LETTER,':',05Ch,'FONTS',05Ch,'CtrlMon2.dll',0
ctrlRfPath:  DB BOOT_VOLUME_LETTER,':',05Ch,'FONTS',05Ch,'CtrlRF.dll',0

keyStd: DB 'PROFILESTD',0
keyMX: DB 'PROFILEMXOS',0
profileEncoding: DB 0
    INCLUDE "encoding-option.inc"
