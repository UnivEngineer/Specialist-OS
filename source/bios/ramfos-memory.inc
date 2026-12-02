;----------------------------------------------------------------------------
; MXOS
;
; Верхняя граница приложения RAMFOS. Изменение ограничено нижней MAIN.
;
; вход:
;   ramfosSetTop принимает HL, ramfosGetTop вызывается без параметров.
;
; выход:
;   ramfosGetTop возвращает HL. Остальные регистры и флаги сохранены.
;   ramfosSetTop сохраняет все регистры и флаги.
;----------------------------------------------------------------------------

ramfosGetTop:
    push af
    push de
    ld hl,(ramfos_memTop)
    ex de,hl
    ld hl,(v_memTop)
    call cmp_hl_de
    jp c,.safe
    ex de,hl
.safe:
    pop de
    pop af
    ret
ramfosSetTop:
    push af
    push hl
    ld a,h
    cp high APP_MEMORY_END
    jp c,.store
    ld hl,APP_MEMORY_END-1
.store:
    ld (ramfos_memTop),hl
    pop hl
    pop af
    ret

ramfos_memTop: DW APP_MEMORY_END-1

;----------------------------------------------------------------------------
; MXOS
; Ленивые входы F836h/F839h. После выдачи страницы оба вектора ведут в окно.
; вход: A = запрашиваемая страница 0..15, HL = адрес байта в банке,
; C = записываемый байт, MAIN в профиле RAMFOS.
; выход: CF=0, C = прочитанный или записанный байт; A и остальные флаги
; разрушены. При отказе CF=1, A=1, для чтения C=FFh. B/DE/HL сохранены.
;----------------------------------------------------------------------------
RAMFOS_WINDOW_READ  = 0FFC0h
RAMFOS_WINDOW_WRITE = RAMFOS_WINDOW_READ+11
    ASSERT RAMFOS_WINDOW_READ == BANK_WINDOW

ramfosReadAny:
    push de
    ld de,RAMFOS_WINDOW_READ
    jp ramfosPageBind
ramfosWriteAny:
    push de
    ld de,RAMFOS_WINDOW_WRITE
ramfosPageBind:
    push bc
    cp 16
    jp nc,.rejected
    ld b,a
    ld a,(biosProfile)
    cp BIOS_PROFILE_MON2
    jp z,.rejected
    ld a,(RAMFOS_PAGE_STATE)
    or a
    jp nz,.rejected
    push de
    push hl
    ld a,MEM_OP_LEGACY_RAMFOS_PAGE
    MXOS_CALL_REGS MXOS_DOS_MEMORY
    pop hl
    pop de
    jp c,.unavailable
    push hl
    push de
    push bc
    ld hl,ramfosPageDriver
    ld de,ramfosPageDriverEnd
    ld bc,BANK_WINDOW
    call moveCore
    pop bc
    ld a,b
    ld (RAMFOS_WINDOW_READ+ramfosReadSelector-ramfosPageDriver),a
    ld (RAMFOS_WINDOW_WRITE+ramfosWriteSelector-ramfosPageWriteDriver),a
    ld a,1
    ld (RAMFOS_PAGE_STATE),a
    ld hl,RAMFOS_WINDOW_READ
    ld (RAMFOS_BYTE_READ_VECTOR+1),hl
    ld hl,RAMFOS_WINDOW_WRITE
    ld (RAMFOS_BYTE_WRITE_VECTOR+1),hl
    pop de
    pop hl
    pop bc
    ld a,e
    pop de
    cp low RAMFOS_WINDOW_READ
    jp z,RAMFOS_WINDOW_READ
    jp RAMFOS_WINDOW_WRITE
.unavailable:
    cp MEM_ERROR_OWNER
    jp z,.rejected
    ld a,0C9h
    ld (RAMFOS_WINDOW_READ),a
    ld (RAMFOS_WINDOW_WRITE),a
    ld a,0FFh
    ld (RAMFOS_PAGE_STATE),a
.rejected:
    pop bc
    ld a,e
    pop de
    cp low RAMFOS_WINDOW_READ
    jp z,ramfosReadFailure
    jp ramfosNoFile

; После переключения страницы команды читаются из общего окна, SP не меняется.
ramfosPageDriver:
    DB 03Eh                     ; MVI A, физический селектор
ramfosReadSelector: DB 0
    or a
    ld (IO_PAGE_RAMD),a
    ld c,(hl)
    ld (IO_PAGE_RAM),a
    ret
ramfosPageWriteDriver:
    DB 03Eh                     ; MVI A, физический селектор
ramfosWriteSelector: DB 0
    or a
    ld (IO_PAGE_RAMD),a
    ld (hl),c
    ld (IO_PAGE_RAM),a
    ret
ramfosPageDriverEnd:
    ASSERT ramfosPageWriteDriver-ramfosPageDriver == RAMFOS_WINDOW_WRITE-RAMFOS_WINDOW_READ
    ASSERT ramfosPageDriverEnd-ramfosPageDriver <= 32
