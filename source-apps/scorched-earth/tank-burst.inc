;---------------------------------------------------------------------------
; Показать вспышку и разлёт осколков на месте каждого погибшего корпуса.
; Вход: burstPending — маска новых потерь, танки сняты, растр кратера уже
; восстановлен. Выход: растр и порядок игроков сохранены, маска сброшена.
; Оба танка используют общие кадровые часы. Все регистры меняются.
;---------------------------------------------------------------------------
animateTankBursts:
    ld a,(burstPending)
    or a
    ret z
    ld hl,burstFrames
.frame:
    ld e,(hl)
    inc hl
    ld d,(hl)
    inc hl
    ld a,d
    or e
    jp z,.done
    ld a,(hl)
    ld (burstInk),a
    inc hl
    push hl
    ex de,hl
    ld (burstData),hl
    call frameBegin
    ld a,1
    ld (burstVisible),a
    call burstBoth
.visible:
    call frameWait
    xor a
    ld (burstVisible),a
    call burstBoth
    pop hl
    jp .frame
.done:
    ld (burstPending),a
    ret

burstBoth:
    call burstTank
    call swapTanks
    call burstTank
    jp swapTanks

; Вход: запись активного танка и адрес кадра в burstData. Пары координаты
; и маски описывают только затронутые байты. Повторный XOR снимает рисунок.
; В чистом небе искры имеют цвет кадра, в грунте обращаются только их биты.
burstTank:
    ld a,(playerNumber)
    ld hl,burstPending
    and (hl)
    ret z
    ld a,(tankPage)
    dec a
    ld b,a
    ld a,(tankY)
    add a,4
    ld c,a
    ld hl,(burstData)
    ex de,hl
.byte:
    ld a,(de)
    cp 255
    ret z
    inc de
    ld h,a
    and 31
    ld l,a
    ld a,c
    sub l
    jp c,.next
    cp HUD_END
    jp c,.next
    ld l,a
    ld a,h
    rlca
    rlca
    rlca
    and 7
    add a,b
    cp SCREEN_FIRST_PAGE
    jp c,.next
    cp SCREEN_END_PAGE
    jp nc,.next
    ld h,a
    ld a,(burstVisible)
    or a
    jp z,.field
    ld a,(hl)
    or a
    jp nz,.field
    IF HAS_COLOR_BG
    call sceneAttr
    and 15
    push hl
    ld hl,burstInk
    or (hl)
    pop hl
    ELSE
    ld a,(burstInk)
    ENDIF
    SET_INK
    jp .xor
.field:
    call sceneInk
.xor:
    ld a,(de)
    xor (hl)
    ld (hl),a
.next:
    inc de
    jp .byte

burstData:    DW 0
burstInk:     DB 0
burstVisible: DB 0
burstPending: DB 0
