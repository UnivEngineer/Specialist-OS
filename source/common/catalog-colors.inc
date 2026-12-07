; NC-style palette. Yellow is reserved for future marked-file selections.
COLOR_DIRECTORY   = 0F1h
COLOR_EXECUTABLE  = 0A1h
COLOR_ARCHIVE     = 0D1h
COLOR_SYSTEM_FILE = 071h

; HL=FILE_INFO -> A=normal palette. BC/DE/HL preserved. No DOS queries.
ncFileColor:
    push hl
    push bc
    push de
    ld de,FILE_INFO.attrib
    add hl,de
    ld a,(hl)
    ld (ncFileColorAttrib),a
    and 10h
    jp nz,ncFileDirectory
    ld de,FILE_INFO.ext-FILE_INFO.attrib
    add hl,de
    ld a,(hl)
    call ncStrings.upperCase
    ld b,a
    inc hl
    ld a,(hl)
    call ncStrings.upperCase
    ld c,a
    inc hl
    ld a,(hl)
    call ncStrings.upperCase
    ld d,a
    ld hl,vars.fileColorRules
ncFileColorRule:
    ld a,(hl)
    or a
    jp z,ncFileDefault
    inc hl
    cp b
    jp nz,ncFileSkip3
    ld a,(hl)
    inc hl
    cp c
    jp nz,ncFileSkip2
    ld a,(hl)
    inc hl
    cp d
    jp nz,ncFileSkip1
    ld a,(hl)
    jp ncFileColorPop ; Explicit extension rules override System/Hidden.
ncFileSkip3:
    inc hl
ncFileSkip2:
    inc hl
ncFileSkip1:
    inc hl
    jp ncFileColorRule
ncFileDirectory:
    ld a,COLOR_DIRECTORY
    jp ncFileColorPop
ncFileDefault:
    ld a,(ncFileColorAttrib)
    and 6
    ld a,(ncFileDefaultColor)
    jp z,ncFileColorPop
    ld a,(ncFileSystemColor)
ncFileColorPop:
    pop de
    pop bc
    pop hl
    ret
ncFileColorAttrib: DB 0
ncDefaultColorRules:
    DB 'COM',COLOR_EXECUTABLE,'EXE',COLOR_EXECUTABLE,'BAT',COLOR_EXECUTABLE
    DB 'RKS',COLOR_EXECUTABLE,'MON',COLOR_EXECUTABLE,'FNT',COLOR_EXECUTABLE
    DB 'ZIP',COLOR_ARCHIVE,'ARJ',COLOR_ARCHIVE,'RAR',COLOR_ARCHIVE
    DB 'LZH',COLOR_ARCHIVE,'ARC',COLOR_ARCHIVE,'TAR',COLOR_ARCHIVE
    DB 'GZ ',COLOR_ARCHIVE,'7Z ',COLOR_ARCHIVE
    DB 0
ncDefaultColorRulesEnd:

