    IFDEF PROFILE_MON2
    DEFINE PROFILE_CURSOR mon2_vars.cursorY
    DEFINE PROFILE_VARS mon2_vars
    ELSE
    DEFINE PROFILE_CURSOR mx_cursorY
    DEFINE PROFILE_VARS mx_vars
    ENDIF
; BIOS подставляет адреса операндов при выборе профиля.
    ld hl,(PROFILE_CURSOR)
    ret
    ld (PROFILE_CURSOR),hl
    ret
    ld a,(PROFILE_CURSOR)
    ret
    ld a,(PROFILE_CURSOR+1)
    ret
    ld (PROFILE_CURSOR+1),a
    ret
    ld a,(PROFILE_VARS+MON2_VARIABLES.inverse)
    ret
    ld hl,(PROFILE_VARS+MON2_VARIABLES.inverse)
    ret
    ld a,(PROFILE_VARS+MON2_VARIABLES.keyLocks)
    ret
    ld (PROFILE_VARS+MON2_VARIABLES.keyLocks),a
    ret
    ld (PROFILE_VARS+MON2_VARIABLES.lastKey),a
    ret
    ld hl,(PROFILE_VARS+MON2_VARIABLES.lastLastKey)
    ret
    ld (PROFILE_VARS+MON2_VARIABLES.lastLastKey),hl
    ret
    ld a,(PROFILE_VARS+MON2_VARIABLES.beepFreq)
    ret
    ld (PROFILE_VARS+MON2_VARIABLES.beepFreq),a
    ret
    ld (PROFILE_VARS+MON2_VARIABLES.oldSP),hl
    ret
    UNDEFINE PROFILE_CURSOR
    UNDEFINE PROFILE_VARS
