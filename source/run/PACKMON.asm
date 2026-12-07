    INCLUDE "../../sdk/asm/hardware/spec_mx.inc"

PACK_STAGE   = 0E200h
PACK_LIMIT   = 0F800h
PACK_RAW     = 0C000h
PACK_RAW_END = PACK_RAW+PACK_RAW_SIZE

    ORG PACK_RAW
packedImage:
    DISP PACK_STAGE
packedRestore:
    ld hl,packedData
    push hl
    ld de,packedEnd-packedData
    ld bc,(-PACK_STREAM_SUM) & 0FFFFh
    call packedChecksum
    pop hl
    ld bc,PACK_RAW
    call packInflate
    ld hl,(-PACK_RAW_END) & 0FFFFh
    add hl,bc
    ld a,h
    or l
    jp nz,packedReset
    ld hl,PACK_RAW
    ld de,PACK_RAW_SIZE
    ld bc,(-PACK_RAW_SUM) & 0FFFFh
    call packedChecksum
    pop de
    pop hl
    pop af
    jp PACK_RAW_END-3

; HL — начало диапазона, DE — ненулевая длина, BC — отрицание ожидаемой
; суммы по модулю 65536. Нулевая сумма после обхода означает совпадение.
packedChecksum:
.checksum:
    ld a,(hl)
    add a,c
    ld c,a
    ld a,b
    adc a,0
    ld b,a
    inc hl
    dec de
    ld a,d
    or e
    jp nz,.checksum
    ld a,b
    or c
    ret z
packedReset:
    xor a
    ld (IO_PAGE_ROM),a
    jp 0

    INCLUDE "zx0-8080.inc"
packedData:
    INCBIN "body.zx0"
packedEnd:
    ASSERT $ <= PACK_LIMIT
    ENT

;----------------------------------------------------------------------------
; MXOS
; Вход MXM. Развернуть полный сырой монитор по C000h. Совмещённый блок
; декодера и источника переносится выше исходного стека E200h.
; вход:
;   A — режим, HL — вход приложения, DE — аргументы, SP — стек MonLoad.
; выход:
;   A, HL, DE и SP сохранены. Переход на замыкающий JP сырого монитора.
;----------------------------------------------------------------------------
packedEnter:
    push af
    push hl
    push de
    ld hl,packedImage
    ld bc,PACK_STAGE
    ld de,packedEnd-PACK_STAGE
.stage:
    ld a,(hl)
    ld (bc),a
    inc hl
    inc bc
    dec de
    ld a,d
    or e
    jp nz,.stage
    jp PACK_STAGE

    DB "MXM",1,PACK_PROFILE
    jp packedEnter
