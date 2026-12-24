;----------------------------------------------------------------------------
; вход: MAIN, после заставки до prepare. Таймер свободен.
; выход: десять записей в board, пустые при первом старте. При недоступном
;        диске или чужом файле запись отключена. Регистры и флаги меняются.
;----------------------------------------------------------------------------
loadScores:
    xor a
    ld (remember),a
    ld hl,board
    ld b,SCORE_BYTES
    xor a
.zero:
    ld (hl),a
    inc hl
    dec b
    jp nz,.zero
    ld hl,signature
    ld de,board
    ld bc,4
    call copyBytes
    ld a,(machineMode)
    cp IMAGE_MODE_MXOS
    ret nz
    ld c,MEM_RAMDISK_STATUS
    ld a,MEM_OP_RAMDISK
    MXOS_CALL_REGS MXOS_DOS_MEMORY
    ret c
    ld a,c
    cp 1
    ret nz
    ld a,e
    add a,'A'
    ld (scorePath),a
    ld hl,scorePath
    ld (scoreIO),hl
    ld hl,fileBuffer
    ld (scoreIO+2),hl
    ld hl,SCORE_BYTES
    ld (scoreIO+4),hl
    ld hl,scoreIO
    call fileReadAll
    jp nc,.read
    cp DOS_ERR_NOT_FOUND
    ret nz
    jp .enable
.read:
    ld hl,(scoreIO+6)
    ld a,h
    or a
    ret nz
    ld a,l
    cp SCORE_BYTES
    ret nz
    ld hl,fileBuffer
    ld de,board
    ld b,4
.check:
    ld a,(de)
    cp (hl)
    ret nz
    inc hl
    inc de
    dec b
    jp nz,.check
    IF 4*BH_N+TIME_MAX+PERFECT < 254
        ld bc,ROW_LEN
        ld d,10
.validate:
        ld a,(hl)
        cp 4*BH_N+TIME_MAX+PERFECT+2
        ret nc
        add hl,bc
        dec d
        jp nz,.validate
    ENDIF
    call importScores
.enable:
    ld a,1
    ld (writable),a
    ret
signature: db "BH",1,BH_N
