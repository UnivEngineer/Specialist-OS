; Две авторские редакции STD. Адреса MON, ВВ55 и цвета находятся в их потоках.
    ORG 0
    IFDEF EXOLON_STD8
STREAM_BASE EQU 03900h
UNPACK_FILE EQU 05594h
    ELSE
STREAM_BASE EQU 03B00h
UNPACK_FILE EQU 05425h
    ENDIF
;----------------------------------------------------------------------------
; Вход: карта STD и MAIN. Перенос потока и распаковщика с конца.
; Выход: оригинальная игра с 0000h, SP=9000h, рабочие регистры меняются.
;----------------------------------------------------------------------------
    ld sp,09000h
    ld hl,file_end-1
    ld de,STREAM_BASE+file_end-stream-1
    ld bc,file_end-stream
copy_back:
    ld a,(hl)
    ld (de),a
    dec hl
    dec de
    dec bc
    ld a,b
    or c
    jp nz,copy_back
    ld hl,0
    push hl
    ex de,hl
    ld hl,STREAM_BASE
    jp unpack
stream:
    ASSERT stream == 021h
    IFDEF EXOLON_STD8
        INCBIN "../../assets/games/families/exolon/originals/exolon8c.rks.bin",4+021h,UNPACK_FILE-021h
    ELSE
        INCBIN "../../assets/games/families/exolon/originals/exolonbw.rks.bin",4+021h,UNPACK_FILE-021h
    ENDIF
    DISP STREAM_BASE+$-stream
    INCLUDE "unpack.inc"
    ENT
file_end:
