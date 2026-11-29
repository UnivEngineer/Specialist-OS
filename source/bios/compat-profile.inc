;----------------------------------------------------------------------------
; MXOS
;
; Установить таблицу совместимости MAIN или запросить текущий профиль.
;
; вход:
;   A = BIOS_PROFILE_* или BIOS_PROFILE_QUERY. MAIN доступна в текущем профиле.
;
; выход:
;   CF=0, A = прежний профиль. CF=1, A = DOS_ERR_ARGUMENT при неверном коде.
;   BC/DE/HL сохранены. Остальные флаги неопределены.
;----------------------------------------------------------------------------

biosSetProfile:
    cp BIOS_PROFILE_QUERY
    jp z,biosQueryProfile
    dec a
    cp BIOS_PROFILE_MON2
    jp nc,biosBadProfile
    inc a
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
    dec a
    jp z,biosUseRamfos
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
    ld a,(biosProfile)
    ret
biosBadProfile:
    ld a,DOS_ERR_ARGUMENT
    scf
    ret

biosProfile: DB BIOS_PROFILE_DEFAULT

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

