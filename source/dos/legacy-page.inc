;----------------------------------------------------------------------------
; MXOS
; Зарезервировать страницу для побайтовых векторов RAMFOS.
; вход: B = логическая аппаратная страница 0..15; текущая программа в MAIN.
; выход: CF=0, A=0, B=физический селектор. Выдаётся вся физическая страница.
; CF=1, A=код отказа. C, DE, HL разрушены.
;----------------------------------------------------------------------------
memoryLegacyPage:
    ld a,(kdPage)
    ld hl,moduleActor
    or (hl)
    jp nz,memoryDenied
    ld a,(appOwner)
    or a
    jp z,memoryDenied
    ld c,a
    ld a,b
    cp 16
    ld a,MEM_ERROR_BANK
    jp nc,.failed
    ld a,(legacyPageOwner)
    or a
    jp z,.reserve
    cp c
    jp nz,.busy
    ld a,(legacyLogicalPage)
    cp b
    jp nz,.busy
    ld hl,(legacyPageRecord)
    ld a,h
    or l
    jp z,.reserve
    jp .selector
.busy:
    ld a,MEM_ERROR_ACTIVE
    jp .failed
.reserve:
    push bc
    ; Публичный FAR-код физической страницы равен её селектору плюс один.
    ; ALLOC фиксированного банка не вытесняет владельцев.
    inc b
    ld hl,MEM_DATA_LIMIT
    call memoryAlloc
    jp nc,.publish
    ld b,MEM_ALLOC_ANY
    ld hl,MEM_DATA_LIMIT
    call pressureAlloc
    jp nc,.publish
    pop bc
.failed:
    ld (dosLegacyRamfosError),a
    push af
    ld a,(legacyPageOwner)
    or a
    jp nz,.storeErrorOwner
    ld hl,0
    ld (legacyPageRecord),hl
    ld a,b
    ld (legacyLogicalPage),a
    ld a,c
    ld (legacyPageOwner),a      ; Очистить и отрицательный кэш в BIOS при выходе.
.storeErrorOwner:
    ld a,c
    ld (dosLegacyRamfosErrorOwner),a
    pop af
    scf
    ret
.publish:
    pop bc
    ld a,b
    ld (legacyLogicalPage),a
    ld a,c
    ld (legacyPageOwner),a
    ld hl,(memorySlotPtr)
    ld (legacyPageRecord),hl
    push hl
    ld de,5
    add hl,de
    ld (hl),LEGACY_RAMFOS_APP
    pop hl
.selector:
    ld b,(hl)
    dec b
    xor a
    ret

;----------------------------------------------------------------------------
; MXOS
; Снять резервацию при завершении её приложения.
; вход: C = владелец завершаемого сеанса MAIN.
; выход: BC и DE сохранены, AF/HL разрушены. Вложенный возврат сохраняет
; страницу родителя. При Reset вызывается для фактического владельца.
;----------------------------------------------------------------------------
legacyReleaseOnReset:
    ld a,(legacyPageOwner)
    ld c,a
legacyReleasePage:
    ld a,(legacyPageOwner)
    or a
    ret z
    cp c
    jp nz,legacyInvalidateWindow ; Повторная проверка при возобновлении родителя.
    ld hl,(legacyPageRecord)
    ld a,h
    or l
    jp z,.clearOwner
    ld a,(hl)
    inc a
    jp z,.clearOwner             ; Reset между освобождением записи и владельца.
    dec a
    push bc
    push de
    call legacyRestoreData
    pop de
    pop bc
    ld hl,(legacyPageRecord)
    ld (hl),0FFh
.clearOwner:
    xor a
    ld (legacyPageOwner),a
    jp legacyInvalidateWindow

;----------------------------------------------------------------------------
; MXOS
; Восстановить DATA, даже если приложение полностью затёрло хвост.
; вход: A = FAR-код выделенной страницы, исполняется банк DOS.
; выход: хвост восстановлен из DOS, окно и AF/BC/DE/HL рабочие.
;----------------------------------------------------------------------------
legacyRestoreData:
    push af
    dec a
    ld b,a
    ld hl,legacyTailCopy
    ld de,BANK_WINDOW
    ld c,legacyTailCopyEnd-legacyTailCopy
.install:
    ld a,(hl)
    ld (de),a
    inc hl
    inc de
    dec c
    jp nz,.install
    ld hl,MEM_DATA_START
    call BANK_WINDOW
    ld a,(mdBankId)
    pop bc
    push af
    ld a,b
    call mdRestoreData
    pop af
    ld (mdBankId),a
    ret

; HL — общий адрес хвоста, B — физический селектор. Код целиком в окне.
legacyTailCopy:
    ld c,(hl)
    ld a,b
    ld (IO_PAGE_RAMD),a
    ld (hl),c
    xor a
    ld (IO_PAGE_RAMD),a
    inc hl
    ld a,h
    cp high BANK_WINDOW
    ; Адрес следующей итерации вычислен для копии в окне.
    jp nz,BANK_WINDOW
    ld a,l
    cp low BANK_WINDOW
    jp nz,BANK_WINDOW
    ret
legacyTailCopyEnd:
    ASSERT legacyTailCopyEnd-legacyTailCopy <= 32

;----------------------------------------------------------------------------
; MXOS
; Вернуть ленивые векторы BIOS при смене контекста MAIN.
; вход: нет. legacyInvalidateCurrent действует при незавершённой резервации.
; выход: MAIN проверит владельца при следующем обращении. BC/DE сохранены,
; HL, AF разрушены. Окно снова доступно MEM как временный буфер.
;----------------------------------------------------------------------------
legacyInvalidateCurrent:
    ld a,(legacyPageOwner)
    or a
    ret z
legacyInvalidateWindow:
    ld hl,legacyVectorRestore
    call bankCopyFar
    push bc
    push de
    ld b,0
    ld e,0
    ld hl,RAMFOS_PAGE_STATE
    ld a,MEM_OP_PUT8
    call mx_memory
    pop de
    pop bc
    ret

legacyVectorRestore:
    DB DOS_IO_PAGE
    DW DOS_RAMFOS_HIGH+RAMFOS_BYTE_READ_VECTOR-0F800h
    DB 0
    DW RAMFOS_BYTE_READ_VECTOR,6
