; Цвет в MAGIE хранится отдельно от растровых байтов в буфере DATA.
    INCLUDE "../../sdk/asm/mxos.inc"
    INCLUDE "../../sdk/asm/hardware/spec_mx.inc"
    ORG 08A0Eh
colorStart:
    ld a,(readPacket)
    or a
    jp nz,colorReady
    ld b,MEM_ALLOC_ANY
    ld hl,03000h
    ld a,MEM_OP_ALLOC
    MXOS_CALL_REGS MXOS_DOS_MEMORY
    jp c,monoFallback
    ld (bufferBase),hl
    ld a,b
    ld (readPacket),a
    ld (writePacket+3),a
    ld c,0
    ld a,MEM_OP_FILL
    MXOS_CALL_REGS MXOS_DOS_MEMORY
    jp nc,colorReady
    ld hl,(bufferBase)
    ld a,(readPacket)
    ld b,a
    ld a,MEM_OP_FREE
    MXOS_CALL_REGS MXOS_DOS_MEMORY
monoFallback:
    xor a
    ld (readPacket),a
    ld hl,noBuffer
    call bios_printStringZ
    jp monoStart
monoStart:
    ld hl,0890Fh
    ld (088F3h),hl
    jp 089FEh
colorReady:
    ld a,0C3h
    ld (088F5h),a
    ld (08912h),a
    ld hl,writeColor
    ld (088F6h),hl
    ld hl,pixelColor
    ld (088F3h),hl
    jp 0145Fh

; HL — адрес видеобайта. Смещение внутри экрана совпадает со смещением атрибута.
attributeAddress:
    ld de,-MX_SCREEN_BASE & 0FFFFh
    add hl,de
    ex de,hl
    ld hl,(bufferBase)
    add hl,de
    ret
readColor:
    push af
    ld a,h
    cp HIGH MX_SCREEN_BASE
    jp c,readOutside
    cp HIGH MX_SCREEN_END
    jp nc,readOutside
    push hl
    push de
    call attributeAddress
    ld (readPacket+1),hl
    ld hl,readPacket
    call mx_memcpyFar
    ld a,(attribute)
    ld c,a
    pop de
    pop hl
    pop af
    ret
readOutside:
    ld c,0
    pop af
    ret
writeColor:
    ld a,h
    cp HIGH MX_SCREEN_BASE
    jp c,writeOutside
    cp HIGH MX_SCREEN_END
    jp nc,writeOutside
    push hl
    push de
    ld a,c
    ld (attribute),a
    call attributeAddress
    ld (writePacket+4),hl
    ld hl,writePacket
    call mx_memcpyFar
    pop de
    pop hl
    call latchColor
    ld a,(hl)
    ld (hl),a
writeOutside:
    pop af                      ; PUSH PSW в исходном входе 88F0h
    ret
pixelColor:
    push bc
    call readColor
    call latchColor
    pop bc
    ld (hl),c
    pop af
    ret
latchColor:
    ld a,c
    rrca
    rrca
    rrca
    rrca
    ld (IO_COLOR),a
    ret
noBuffer: DB 13,10,"NO COLOR BUFFER - MONO",13,10,0
bufferBase: DW 0
attribute: DB 0
readPacket: DB 0
    DW 0
    DB 0
    DW attribute,1
writePacket: DB 0
    DW attribute
    DB 0
    DW 0,1
    ASSERT $ <= 08C00h
