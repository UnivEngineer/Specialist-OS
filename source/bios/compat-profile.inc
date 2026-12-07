;----------------------------------------------------------------------------
; MXOS
;
; Установить таблицу совместимости MAIN или запросить текущий профиль.
;
; вход:
;   A = BIOS_PROFILE_* или BIOS_PROFILE_QUERY. MAIN доступна в текущем профиле.
;
; выход:
;   CF=0, A = прежний профиль. CF=1, A = ошибка установки шрифта или DOS_ERR_ARGUMENT.
;   BC/DE/HL сохранены. Остальные флаги неопределены.
;----------------------------------------------------------------------------

biosSetProfile:
    cp BIOS_PROFILE_QUERY
    jp z,biosQueryProfile
    dec a
    cp 3
    jp nc,sysBadPacket
    push bc
    push hl
    push de
    ld b,a
    or a
    jp nz,.select
    call biosCanKeepRf
    ld a,FONT_CONFIG_KEEP_RF
    jp nc,.install
    xor a
.select:
    add a,FONT_CONFIG_RAMFOS
.install:
    MXOS_CALL_REGS MXOS_DOS_FONT_CONFIG
    jp c,biosSetProfileFailed
    call biosProfileCharset
    ld hl,fontNoGlyph
    ld de,ctrlArenaBase+RF_CTRL_GLYPH
    ld a,b
    or a
    jp nz,.reader
    ex de,hl
.reader:
    push hl
    ld hl,(ramfosGetGlyph+1)
    call cmp_hl_de
    pop hl
    jp nz,.ready
    ld (ramfosGetGlyph+1),hl
.ready:
    ld a,b
    inc a
    pop de
    pop hl
    pop bc
; Ранняя загрузка и восстановление векторов до готовности DOS.
biosApplyProfile:
    push bc
    push de
    push hl
    ld hl,biosProfile
    ld c,(hl)
    ld (hl),a
    ld b,a
    ld a,c
    push af
    ld a,(RAMFOS_PAGE_STATE)
    or a
    jp z,.pageReset
    ld hl,ramfosReadAny
    ld (RAMFOS_BYTE_READ_VECTOR+1),hl
    ld hl,ramfosWriteAny
    ld (RAMFOS_BYTE_WRITE_VECTOR+1),hl
.pageReset:
    xor a
    ld (RAMFOS_PAGE_STATE),a
    ld a,b
    cp BIOS_PROFILE_MON2
    jp nz,biosUseRamfos
    cp c
    jp z,.monitorReady
    ld hl,mx_vars
    ld de,mon2_vars
    ld bc,MON2_VARIABLES
    call moveBytesForward
    ld hl,(mx_cursorY)
    ld (mon2_vars.cursorY),hl
.monitorReady:
    ld hl,mon2OldBeep
    ld a,003h
    jp biosBindPpi
biosUseRamfos:
    ld hl,biosRamfosCopy
    call bankCopyFar
    ld hl,biosRamfosEntryCopy
    call bankCopyFar
    ld hl,ramfosKeySound
    ld a,low IO_KEYB_MODE
biosBindPpi:
    ld (biosBeep+1),hl
    ld (setKeybMode82+3),a
    ld (setKeybMode91+3),a
    ld (ppiSoundOn+1),a
    ld (ppiSoundOff+1),a
    ld (ctrlModePort+1),a
    dec a
    ld (scanPortC+1),a
    dec a
    ld (biosKeyRows+1),a
    ld (scanPortB+1),a
    dec a
    ld (scanPortA+1),a
    ld (ctrlColumnPort+1),a
biosProfileDone:
    pop af
    pop hl
    pop de
    pop bc
    or a
    ret
biosQueryProfile:
    ld a,BIOS_PROFILE_DEFAULT
biosProfile = biosQueryProfile+1
    ret
biosSetProfileFailed:
    pop de
    pop hl
    pop bc
    ret


 ; Эталоны JMP лежат в защищённом банке DOS. Переносит их сама BIOS.
biosRamfosCopy:
    DB 1
    DW DOS_RAMFOS_LOW
    DB 0
    DW biosCompatVectors,biosCompatVectorsEnd-biosCompatVectors
biosRamfosEntryCopy:
    DB DOS_BANK_PAGE
    DW MAIN_RAMFOS_ENTRY_DOS
    DB 0
    DW ramfosCompatEntry,MAIN_RAMFOS_ENTRY_BYTES

biosPpiVectors:
biosBeep:       jp ramfosKeySound
keyScan2:       jp ioKeyScan2
biosKeyCtrl:    jp ioKeyReadCtrl
biosPpiVectorsEnd:

biosKeyRows:
    ld a,(IO_KEYB_B)
    ret


;----------------------------------------------------------------------------
; MXOS. Проверить, можно ли оставить действующий шрифт при входе в RAMFOS.
; вход: MAIN, заголовок и ключ активного движка уже опубликованы.
; выход: CF=0 для растра RAMFOS с чтением глифа и местом под CtrlRF.
; CF=1 требует загрузки шрифта профиля. AF/DE/HL рабочие, BC сохранён.
;----------------------------------------------------------------------------
biosCanKeepRf:
    ld a,(bios_upper.fontTableKey)
    inc a                      ; FFh — незарегистрированный растр, после INC даёт 0.
    cp 081h                    ; Старший бит исходного ключа означает PF RAMFOS.
    ret c
    ld hl,(fontImageOrigin)
    ld de,ctrlArenaBase+RF_CONTROL_CAPACITY
    call cmp_hl_de
    ret c
    ld hl,(ramfosGetGlyph+1)
    ld de,fontNoGlyph
    call cmp_hl_de
    scf
    ret z
    ccf
    ret
