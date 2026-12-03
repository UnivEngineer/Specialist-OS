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
    jp nc,biosBadProfile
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
biosProfileCharset:
    ld a,0                   ; FONTLOAD устанавливает кодировку профиля при смене Ctrl.
biosProfileEncodingByte = biosProfileCharset+1
    ld (ramfos_koi7),a
    call FONT_ENGINE_ENCODING
    ld hl,fontNoGlyph
    ld de,ctrlArenaBase+15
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
    jp biosApplyProfile
biosSetProfileFailed:
    pop de
    pop hl
    pop bc
    ret
; Ранняя загрузка и восстановление векторов до готовности DOS.
biosApplyProfile:
    push bc
    push de
    push hl
    ld b,a
    ld a,(biosProfile)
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
    ld (biosProfile),a
    cp BIOS_PROFILE_MON2
    jp nz,biosUseRamfos
    ld hl,biosMon2Copy
    call bankCopyFar
    ld de,biosCompatVectors+036h
; DE указывает на свободный хвост профиля C800h.
biosCompatFillTail:
    ld a,0C9h
    ld (de),a
    inc de
    ld a,e
    cp low biosCompatVectorsEnd
    jp nz,biosCompatFillTail
    ld hl,biosStdPpiTargets
    ld a,low ioStd.PPI_KEY_MODE
    jp biosBindPpi
biosUseRamfos:
    ld hl,biosRamfosCopy
    call bankCopyFar
    call ramfosCursorOut
    ld hl,biosMxPpiTargets
    ld a,low IO_KEYB_MODE
biosBindPpi:
    ld (setKeybMode82+3),a
    ld (setKeybMode91+3),a
    dec a
    dec a
    ld (biosKeyRows+1),a
    ld de,biosPpiVectors
    ld bc,biosPpiVectorsEnd-biosPpiVectors
    call moveBytesForward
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
biosBadProfile:
    ld a,DOS_ERR_ARGUMENT
    scf
    ret


 ; Эталоны JMP лежат в защищённом банке DOS. Переносит их сама BIOS.
biosMon2Copy:
    DB 1
    DW DOS_MON2_LOW
    DB 0
    DW biosCompatVectors,036h
biosRamfosCopy:
    DB 1
    DW DOS_RAMFOS_LOW
    DB 0
    DW biosCompatVectors,biosCompatVectorsEnd-biosCompatVectors

biosPpiVectors:
biosBeep:       jp ramfosKeySound
keyScan2:       jp ioKeyScan2
biosKeyCtrl:    jp ioKeyReadCtrl
biosPpiVectorsEnd:

biosKeyRows:
    ld a,(IO_KEYB_B)
    ret
biosMxPpiTargets:
    jp ramfosKeySound
    jp ioKeyScan2
    jp ioKeyReadCtrl
biosStdPpiTargets:
    jp ioStd.beep
    jp ioStd.ioKeyScan2
    jp ioStd.ioKeyReadCtrl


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
    ld de,ctrlArenaBase+1024
    call cmp_hl_de
    ret c
    ld hl,(ramfosGetGlyph+1)
    ld de,fontNoGlyph
    call cmp_hl_de
    scf
    ret z
    ccf
    ret
