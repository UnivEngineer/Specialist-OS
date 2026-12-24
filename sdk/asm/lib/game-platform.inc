; Распознавание среды до первого системного вызова игры.
    INCLUDE "../mxos.inc"
    INCLUDE "../hardware/spec_mx.inc"

;----------------------------------------------------------------------------
; вход: MAIN, обычный стек в ОЗУ, параметров нет. Вызывать до настройки
;       клавиатуры и цвета. Поддерживаются Монитор-2 на STD и MXOS2/RAMFOS на MX.
; выход: A = IMAGE_MODE_STD, IMAGE_MODE_MXOS или IMAGE_MODE_RF.
;        ВВ55 в режиме 82h, порты A и C обнулены. Меняются AF, BC, DE, HL.
;        Таймер и системные службы не используются.
;----------------------------------------------------------------------------
gameDetectPlatform:
    ld a,82h
    ld (IO_KEYB_MODE),a
    ; На STD FF00h повторяет порт A. В MX здесь может быть код.
    ld a,55h
    call .alias
    jp nz,.mx
    ld a,0AAh
    call .alias
    jp nz,.mx
    ld a,IMAGE_MODE_STD
    jp .done
.alias:
    ld (IO_KEYB_A),a
    ld b,a
    ld a,(0FF00h)
    cp b
    ret
.mx:
    ; Непрерывная таблица JMP клиента MEM от mx_callPacket до mx_setMemTop.
    ld hl,mx_callPacket
    ld de,3
    ASSERT (mx_setMemTop-mx_callPacket) % 3 == 0
    ld b,(mx_setMemTop-mx_callPacket)/3+1
.vector:
    ld a,(hl)
    cp 0C3h
    ld a,IMAGE_MODE_RF
    jp nz,.done
    add hl,de
    dec b
    jp nz,.vector
    ld a,IMAGE_MODE_MXOS
.done:
    ld b,a
    xor a
    ld (IO_KEYB_A),a
    ld a,b
    ret
