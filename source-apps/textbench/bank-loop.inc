; Банковый участник TextBen и совместимый BANK COM для старого FontLab.
    INCLUDE "../../sdk/asm/mxos.inc"
    INCLUDE "../../sdk/asm/formats/relocations.inc"
    IF FONT_TEST
    ORG 04000h
entry:
    jp nativeEntry
moduleEntry:
    cp 080h
    jp nc,gridBank
    ld (action),a
    ld a,c
    ld (kind),a
    ld a,b
    ld (flags),a
    ld (bulkRequest+4),hl
    ld (lineRequest+4),hl
    call moduleTimerStart
    ld a,(flags)
    and 32
    jp z,bankSelectCall
    ld hl,bulkRequest
    call mx_memcpyFar
    ret c
    ld hl,(bulkRequest+4)
    MXOS_CALL_REGS MXOS_BIOS_PRINT_STRING_MAIN
    jp bankFinish
bankSelectCall:
    ld a,(kind)
    or a
    jp z,bankCharacters
    cp 3
    jp z,bankCharacters
    cp 5
    jp c,bankString
    and 1
    jp nz,bankCharacters
bankString:
    ld a,(flags)
    and 64
    jp nz,bankLines
    ; Один штатный вызов на весь поток, включая CRLF.
    ld hl,02000h
    MXOS_CALL_REGS MXOS_BIOS_PRINT_STRING_BANK
    jp bankFinish
bankCharacters:
    ld hl,02000h
bankCharacter:
    ld c,(hl)
    ld a,c
    or a
    jp z,bankFinish
    push hl
    cp 020h
    jp c,bankCharacterNormal
    ld a,(action)
    cp 4
    jp nz,bankCharacterNormal
    ld a,c
    call mx_printCharRaw
    jp bankCharacterDone
bankCharacterNormal:
    call mx_printChar
bankCharacterDone:
    pop hl
    inc hl
    jp bankCharacter
bankLines:
    ld hl,02000h
    ld (lineRequest+1),hl
    ld a,24
    ld (rowsLeft),a
bankLine:
    ld hl,lineRequest
    call mx_memcpyFar
    ret c
    ; 48 печатных + CRLF, локальный нуль не входит в memcpy_far.
    ld hl,(lineRequest+4)
    ld de,50
    add hl,de
    ld (hl),0
    ld hl,(lineRequest+4)
    MXOS_CALL_REGS MXOS_BIOS_PRINT_STRING_MAIN
    ld hl,(lineRequest+1)
    ld de,50
    add hl,de
    ld (lineRequest+1),hl
    ld hl,rowsLeft
    dec (hl)
    jp nz,bankLine
bankFinish:
    call moduleTimerSample
    jp moduleTimerResult
kind:           DB 0
flags:          DB 0
action:         DB 0
rowsLeft:       DB 0
bulkRequest:    DB 0
    DW 02000h
    DB 0
    DW 0,1201
lineRequest: DB 0
    DW 02000h
    DB 0
    DW 0,50
    ELSE
    ORG 0
    RELOCATE_START
;----------------------------------------------------------------------------
; MXOS. Измерить один проход TextBen в банке EXEC.
; вход: C = 0 для посимвольного вывода, 1 для строки, DE = число строк >= 1.
; Таймер настроен и захвачен TextBen перед MODULE_CALL.
; выход: CF=0, DE:HL = число тиков. AF и BC рабочие.
;----------------------------------------------------------------------------
entry:
    ld a,c
    ld (mode),a
    ex de,hl
    ld (rowsLeft),hl
    call moduleTimerStart
    ret c
row:
    ld hl,text
    ld a,(mode)
    or a
    jp nz,string
glyph:
    ld a,(hl)
    or a
    jp z,endRow
    ld c,a
    call mx_printChar
    inc hl
    jp glyph
string:
    MXOS_CALL_REGS MXOS_BIOS_PRINT_STRING_BANK
endRow:
    call moduleTimerSample
    ret c
    ld hl,(rowsLeft)
    dec hl
    ld (rowsLeft),hl
    ld a,h
    or l
    jp nz,row
    jp moduleTimerResult
mode:           DB 0
rowsLeft:       DW 0
text:           DB '0123456789 ABCDEFGHIJKLMNOPQRSTUVWXYZ abcdefghij',13,10,0
    ENDIF
    IF FONT_TEST
    DEFINE GRID_BANK_CORPUS 02000h
    DEFINE GRID_BANK_SCRATCH nativeControl+8
    INCLUDE "../fontbench/grid-bank.inc"
    INCLUDE "native-entry.inc"
    ENDIF
    INCLUDE "module-timing.inc"
    IF FONT_TEST
    ASSERT $ < 05000h
    ELSE
    RELOCATE_END
IMAGE_BODY_SIZE   = $-entry
IMAGE_RELOC_KIND  = IMAGE_RELOC_WORD16
IMAGE_ALIGN_LOG2  = 0
    RELOCATE_TABLE entry
    ENDIF
