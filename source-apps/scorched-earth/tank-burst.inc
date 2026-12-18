deploymentBurst:
    ld a,96                    ; Шум отыгрывается в паузе первого кадра полёта.
    ld (deployNoise),a
    ld hl,(pixelY)
    ld a,h
    or a
    ret nz
    ld a,l
    cp HUD_END
    ret c
    ld hl,(pixelX)
    call pixelAddress
    dec h
.start:
    ld (deployPos),hl
    ld hl,burstFrames
    ld (deployNext),hl
    ld a,1
    ld (deployBurst),a
    ret

; Кадр вспышки разделения рисуется под снарядами и снимается после них.
drawDeployment:
    ld a,(deployBurst)
    or a
    ret z
    ld hl,(deployNext)
    ld e,(hl)
    inc hl
    ld d,(hl)
    inc hl
    ld a,d
    or e
    jp z,.done
    ld a,(hl)
    inc hl
    ld (deployNext),hl
    ld (burstInk),a
    ex de,hl
    ld (burstData),hl
    ld a,1
    jp deploymentFrame
.done:
    ld (deployBurst),a
    ret

eraseDeployment:
    ld a,(deployBurst)
    or a
    ret z
    xor a
deploymentFrame:
    ld (burstVisible),a
    ld hl,(deployPos)
    ld b,h
    ld c,l
    jp burstTank.draw

;---------------------------------------------------------------------------
; Для лазера и пустого магазина используем те же кадры, что при разделении.
; Вход — активная запись погибшего танка. Выход — растр восстановлен.
; Все регистры и флаги меняются.
;---------------------------------------------------------------------------
animateTankBursts:
    ld a,(tankPage)
    dec a
    ld h,a
    ld a,(tankY)
    add a,4
    ld l,a
    call deploymentBurst.start
    call impactSound
.frame:
    call frameBegin
    call drawDeployment
    ld a,(deployBurst)
    or a
    ret z
.visible:
    call frameWait
    call eraseDeployment
    jp .frame

burstTank:
.draw:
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
    SKIP8 .burst8
    call sceneAttr
    and 15
    push hl
    ld hl,burstInk
    or (hl)
    pop hl
    jp .burst8End
.burst8:
    ld a,(burstInk)
.burst8End:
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

deployNoise: DB 0
deployBurst: DB 0
deployPos:   DW 0
deployNext:  DW 0
