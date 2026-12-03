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
    ld de,packedEnd
    ld bc,PACK_STREAM_SUM
    call packedChecksum
    ld hl,packedData
    ld bc,PACK_RAW
    call packInflate
    ld a,b
    cp PACK_RAW_END >> 8
    jp nz,packedReset
    ld a,c
    cp PACK_RAW_END & 0FFh
    jp nz,packedReset
    ld hl,PACK_RAW
    ld de,PACK_RAW_END
    ld bc,PACK_RAW_SUM
    call packedChecksum
    pop de
    pop hl
    pop af
    jp PACK_RAW_END-3

; HL–DE: непрерывный диапазон без конечного адреса, BC: сумма по модулю 65536.
packedChecksum:
    push bc
    ld bc,0
.checksum:
    ld a,(hl)
    add a,c
    ld c,a
    ld a,b
    adc a,0
    ld b,a
    inc hl
    ld a,e
    cp l
    jp nz,.checksum
    ld a,d
    cp h
    jp nz,.checksum
    pop hl
    ld a,b
    cp h
    jp nz,packedReset
    ld a,c
    cp l
    jp nz,packedReset
    ret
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
