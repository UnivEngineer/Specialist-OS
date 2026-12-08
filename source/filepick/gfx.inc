; PICKGFX исполняется в DOS. Клиент исполняет команды через свою
; действующую привязку UI_GFX в MAIN. В пакете только команды и глифы.
GFX_PICK_PACKET_SIZE = 240

; Снимок хранится в MAIN. Вход: A=0 сохранить, A=1 восстановить.
; Выход: CF/A от UI_GFX. Рабочие AF/BC/DE/HL.
copyScreen:
    ld b,a
    ld hl,(underlay)
    ld a,h
    or l
    ret z
    ld (gfxDE),hl
    ld hl,(pickVideo)
    ld (gfxHL),hl
    ld a,(pickWidth)
    ld h,a
    ld a,(frameHeight)
    ld l,a
    ld (gfxBC),hl
    ld a,(oldColor)
    ld (gfxColor),a
    ld a,b
    or a
    ld a,GFX_BITMAP_SAVE
    jp z,.queue
    ld a,GFX_BITMAP_RESTORE
.queue:
    ld c,0
    call gfxQueue
    jp gfxFlush

; Вход: A = цвет, HL = строка ASCIIZ. Координаты уже заданы в gfxCursor.
gfxText:
    ld (gfxColor),a
    push hl
    ld c,0
.count:
    ld a,(hl)
    or a
    jp z,.ready
    inc hl
    inc c
    jp .count
.ready:
    pop hl
    ld a,c
    or a
    ret z
    ld b,0
    push hl
    ld h,b
    ld l,c
    ld (gfxBC),hl
    pop hl
    ld a,GFX_TEXT
    jp gfxQueue

; A = операция GFX, HL = полезные данные, C = их длина. Записи идут
; целиком: при нехватке места предыдущая пачка уходит в MAIN.
gfxQueue:
    ld (gfxHeader),a
    ld a,c
    ld (gfxLength),a
    add a,GFX_RECORD_HEADER
    ld b,a
    ld a,(gfxUsed)
    add a,b
    jp c,.send
    cp GFX_PICK_PACKET_SIZE+1
    jp c,.append
.send:
    call gfxFlush
.append:
    ld a,(gfxUsed)
    ld e,a
    ld d,0
    add a,b
    ld (gfxUsed),a
    push hl
    ld hl,gfxPacket
    add hl,de
    ex de,hl
    ld hl,gfxHeader
    ld b,GFX_RECORD_HEADER
    call .copy
    pop hl
    ld b,c
    ld a,b
    or a
    ret z
.copy:
    ld a,(hl)
    ld (de),a
    inc hl
    inc de
    dec b
    jp nz,.copy
    ret

; Синхронно выполнить записи через уже привязанную UI_GFX. Сохраняет
; BC/DE/HL. Первая ошибка остаётся доступной до выхода из диалога.
gfxFlush:
    ld a,(gfxError)
    or a
    scf
    ret nz
    ld a,(gfxUsed)
    or a
    ret z
    push bc
    push de
    push hl
    call gfxYield
    jp nc,.end
    ld (gfxError),a
.end:
    pop hl
    pop de
    pop bc
    ret

gfxHeader: DB 0
gfxColor:  DB 0
gfxCursor: DW 0
gfxInverse: DW 0                ; Инверсия текста и экрана.
gfxHL:     DW 0
gfxDE:     DW 0
gfxBC:     DW 0
gfxAF:     DW 0
gfxLength: DW 0
    ASSERT $-gfxHeader == GFX_RECORD_HEADER
gfxUsed:   DB 0
gfxError:  DB 0

; Модальная форма приостанавливается для исполнения пакета или чтения клавиши.
; Частный стек лежит в рабочей области формы, стек диспетчера принадлежит одному
; MODULE_CALL. RESUME возвращает AF графического движка в точку gfxYield.
gfxStart:
    push hl
    push af
    ld hl,(gfxSavedSP)
    ld a,h
    or l
    jp nz,.busy
    pop af
    ld hl,2
    add hl,sp
    ld (gfxRestoreSP+1),hl
    pop hl
    ld sp,gfxStackTop
    IFDEF PICK_RESIDENT
    push af
    push bc
    push de
    push hl
    ld hl,@lineEditOrigin
    ld de,@lineEditStateEnd
    ld bc,pickSavedLineEdit
    call @ncBankCopy.memcpy_bc_hl
    ld hl,@uiModalFocusIndex
    ld de,@uiModalStateEnd
    ld bc,pickSavedModal
    call @ncBankCopy.memcpy_bc_hl
    ld a,1
    ld (@ncWidgetPicker),a
    pop hl
    pop de
    pop bc
    pop af
    ENDIF
    call pickEntry
    IFDEF PICK_RESIDENT
    push af
    push bc
    push de
    push hl
    ld hl,pickSavedLineEdit
    ld de,pickSavedLineEdit+@lineEditStateEnd-@lineEditOrigin
    ld bc,@lineEditOrigin
    call @ncBankCopy.memcpy_bc_hl
    ld hl,pickSavedModal
    ld de,pickSavedModal+@uiModalStateEnd-@uiModalFocusIndex
    ld bc,@uiModalFocusIndex
    call @ncBankCopy.memcpy_bc_hl
    pop hl
    pop de
    pop bc
    pop af
    ENDIF
    jp gfxReturn
.busy:
    pop af
    pop hl
    jp gfxBadRequest
gfxReturn:
    IFDEF PICK_RESIDENT
    push af
    xor a
    ld (@ncWidgetPicker),a
    pop af
    ENDIF
gfxRestoreSP:
    ld sp,0
    ret
gfxYield:
    ld hl,gfxPacket
    ld a,(gfxUsed)
    ld c,a
    ld b,0
    xor a
    ld (gfxUsed),a
    ld a,FILEPICK_GFX_PACKET
gfxSuspend:
    ex de,hl
    ld hl,0
    add hl,sp
    ld (gfxSavedSP),hl
    ex de,hl
    push af
    ld a,(pickBank)
    ld d,a
    pop af
    or a
    jp gfxReturn
gfxResume:
    ld hl,0
    add hl,sp
    ld (gfxRestoreSP+1),hl
    ld hl,(gfxSavedSP)
    ld a,h
    or l
    jp z,gfxBadRequest
    ld sp,hl
    ld hl,0
    ld (gfxSavedSP),hl
    IFDEF PICK_RESIDENT
    ld a,1
    ld (@ncWidgetPicker),a
    ENDIF
    push de
    pop af
    ret
gfxBadRequest:
    ld a,DOS_ERR_ARGUMENT
    scf
    ret
gfxSavedSP:    DW 0
