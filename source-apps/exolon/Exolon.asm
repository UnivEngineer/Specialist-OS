; Иван Городецкий, Exolon-MX, 06.06.2020. Адрес загрузки и входа 0000h.
    IFNDEF EXOLON_PIT
        DEFINE EXOLON_PIT 0
    ENDIF
    ORG 0
exolon_entry:
;----------------------------------------------------------------------------
; Вход: MAIN, MX/MX2. Выход: распакованная игра с 0000h, SP=9000h.
; Перенос с конца допускает перекрытие источника и назначения.
;----------------------------------------------------------------------------
    IFDEF EXOLON_NATIVE
        INCLUDE "../../sdk/asm/mxos.inc"
        ld a,MEM_OP_BOOT_TAKEOVER
        MXOS_CALL_REGS MXOS_DOS_MEMORY
        jp c,native_unavailable
native_grant:
        ld a,h
        xor 0C0h
        or l
        jp nz,native_unavailable
        ld a,d
        cp 030h
        jp c,native_unavailable
        push de
        ld a,TIMER_RAW
        MXOS_CALL_REGS MXOS_DOS_TIMER
        pop de
        ret c
        di
    ENDIF
    xor a
    ld (0F01Ch),a
    IFDEF EXOLON_NATIVE
        ld sp,09000h
        push de
        MACRO LOAD_NATIVE src, dst, size
            ld hl,src
            ld de,dst
            ld bc,size
            call native_copy
        ENDM
        LOAD_NATIVE core_blob,zx_noise,core_end-zx_noise
        ld hl,planes_blob
        ld de,MED_PLANES
        ld b,12
        call native_pages
        ld de,MED_ROWS
        call native_rle
        ld de,HERO_ROWS
        call native_rle
        ld de,HERO_FIRST
        call native_rle
        pop de
        ld a,e
        sub 0C0h
        ld a,d
        sbc a,03Fh
        ld a,0
        jp c,.hero_ready
        ld de,HERO_REST
        ld b,14
        call native_pages
        xor a
        inc a
.hero_ready:
        ld (HERO_ENABLED),a
    ELSE
        ld sp,09000h
    ENDIF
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
    IFDEF EXOLON_NATIVE
        ld hl,native_install
        push hl
        ld hl,0
    ELSEIF EXOLON_PIT
        ld hl,after_unpack
        push hl
        ld hl,0
    ELSE
        ld hl,0
        push hl
    ENDIF
    ex de,hl
    ld hl,STREAM_BASE
    jp unpack
    IFDEF EXOLON_NATIVE
native_unavailable:
        ld hl,.message
        call bios_printStringZ
        scf
        ret
.message:
        db "Exolon needs MXOS2 BOOT_TAKEOVER",10,0
STREAM_BASE EQU 02B00h
MED_PLANES   EQU 0C000h
MED_ROWS     EQU 0CC00h
SPRITE_COUNT EQU 45
HERO_FIRST   EQU 0E000h
REVERSE_BITS EQU 08900h
TILE_FLAGS   EQU 0E200h
TILE_TYPES   EQU TILE_FLAGS+0300h
HERO_ROWS    EQU 0EAE0h
HERO_REST    EQU 0F100h
native_pages:
        push bc
        call native_rle
        inc d
        ld e,0
        pop bc
        dec b
        jp nz,native_pages
        ret
native_rle:
        ld a,(hl)
        inc hl
        or a
        ret z
        jp m,.repeat
        ld b,a
.literals:
        ld a,(hl)
        inc hl
        ld (de),a
        inc de
        dec b
        jp nz,.literals
        jp native_rle
.repeat:
        and 07Fh
        ld b,a
        ld a,(hl)
        inc hl
.run:
        ld (de),a
        inc de
        dec b
        jp nz,.run
        jp native_rle
native_copy:
        ld a,(hl)
        ld (de),a
        inc hl
        inc de
        dec bc
        ld a,b
        or c
        jp nz,native_copy
        ret
    ELSEIF EXOLON_PIT
STREAM_BASE EQU 03400h
    ELSE
STREAM_BASE EQU 03800h
    ENDIF
stream:
    INCBIN "../../assets/games/families/exolon/originals/exolonmx.i80.bin",025h,05661h-025h
    DISP STREAM_BASE+$-stream
;----------------------------------------------------------------------------
; Вход: HL=поток, DE=0000h, в стеке адрес продолжения. Сначала литералы,
; затем копия по отрицательному смещению. Нулевая длинная копия завершает поток.
; Выход: DE=8030h, HL на конце потока, BC=0, AF изменён.
;----------------------------------------------------------------------------
    INCLUDE "unpack.inc"
    ASSERT unpack == STREAM_BASE+0563Ch
    ASSERT $ == STREAM_BASE+056FAh
    IFDEF EXOLON_NATIVE
        INCLUDE "native-install.inc"
    ENDIF
    IFDEF EXOLON_NATIVE
        ENT
    ELSEIF EXOLON_PIT
        INCLUDE "audio.inc"
    ELSE
        ENT
    ENDIF
    IFDEF EXOLON_NATIVE
        IF EXOLON_PIT
            INCLUDE "native-music.inc"
        ENDIF
sprite_runtime_source EQU STREAM_BASE+$-stream
        DISP TILE_TYPES+0300h
        INCLUDE "native-sprites.inc"
        ENT
particle_source EQU STREAM_BASE+$-stream
        DISP 08D00h
        INCLUDE "native-particles.inc"
        ENT
    ENDIF
file_end:
    IFDEF EXOLON_NATIVE
        ASSERT STREAM_BASE+file_end-stream <= 08B80h
    ENDIF
    ASSERT STREAM_BASE+file_end-stream <= 08FE0h
    IFDEF EXOLON_NATIVE
; Переносится в MAIN до перемещения сжатого потока поверх файла.
planes_blob:
        INCBIN "../../bin/exolon-planes.rle"
core_blob:
        DISP MED_ROWS+720
        INCLUDE "native-zx48.inc"
        INCLUDE "native-hero.inc"
        INCLUDE "native-explosion.inc"
core_end:
        ASSERT core_end <= HERO_FIRST
        ENT
        ASSERT $ <= 08C00h
    ENDIF
