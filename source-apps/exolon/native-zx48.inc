;----------------------------------------------------------------------------
; Эффекты Spectrum 48K. Вход общего шума: B — параметр sound48.
; Воспроизводится последовательность EAR, снятая с оригинального TAP.
; PC5 остаётся в исходном нулевом состоянии. AF изменяется, BC, DE и HL сохраняются.
;----------------------------------------------------------------------------
zx_noise:
    push hl
    ld a,b
    cp 40
    ld hl,ear_b40
    jp z,zx_score
    cp 200
    ld hl,ear_b200
    jp z,zx_menu
    ld a,b
    dec a
    cp 32
    ld hl,ear_b60
    jp nc,zx_shot
    add a,a
    ld l,a
    ld h,0
    push bc
    ld bc,zx_short
    add hl,bc
    pop bc
    ld a,(hl)
    inc hl
    ld h,(hl)
    ld l,a
    push bc
    push de
    ld de,08B00h
    jp zx_build_play
zx_hit:
    push hl
    ld hl,ear_hit
    ld a,(HERO_ENABLED)
    or a
    jp z,zx_play
    ld hl,ZX_HIT_CODE
    jp zx_fixed
zx_gun:
    push hl
    ld hl,ear_gun
    ld a,(HERO_ENABLED)
    or a
    jp z,zx_play
    ld hl,ZX_GUN_CODE
    jp zx_fixed
zx_menu:
    ld a,(HERO_ENABLED)
    or a
    jp z,zx_play
    ld hl,ear_b40
    jp zx_fixed
zx_score:
    ld a,(HERO_ENABLED)
    or a
    jp z,zx_play
    ld hl,ZX_SCORE_CODE
    jp zx_fixed
zx_shot:
    ld a,(HERO_ENABLED)
    or a
    jp z,zx_play
    ld hl,ZX_SHOT_CODE
zx_fixed:
    push bc
    push de
    jp zx_run
zx_play:
    push bc
    push de
    ld de,01820h
zx_build_play:
    push de
    call zx_compile
    pop hl
zx_run:
    ld de,.done
    push de
    push hl
    ld hl,0FFE3h
    ld bc,00A0Bh
    ret
.done:
    pop de
    pop bc
    pop hl
    ret
ZX_HIT_CODE   EQU 00C29h
ZX_SHOT_CODE  EQU 01330h
ZX_SCORE_CODE EQU 01420h
ZX_GUN_CODE   EQU 01820h
zx_compile:
    ld c,070h                 ; MOV M,B устанавливает исходное состояние PC5.
.edge:
    ld a,(hl)
    cp 0FFh
    jp z,.end
    ld a,c
    ld (de),a
    inc de
    xor 1
    ld c,a
.token:
    ld a,(hl)
    inc hl
    cp 7
    jp nc,.long
    or a
    jp z,.next
    ld b,a
    xor a
.nops:
    ld (de),a
    inc de
    dec b
    jp nz,.nops
    jp .next
.long:
    cp 248
    jp nz,.single
    ld a,247
    call .emit_call
    jp .token
.single:
    call .emit_call
.next:
    ; Оставить место для перехода до конца 45 исходных рисунков.
    ld a,d
    cp 01Dh
    jp nz,.edge
    ld a,(HERO_ENABLED)
    or a
    jp nz,.edge
    ld a,e
    cp 070h
    jp c,.edge
    ld a,0C3h
    ld (de),a
    inc de
    xor a
    ld (de),a
    inc de
    ld a,08Bh
    ld (de),a
    ld de,08B00h
    jp .edge
.emit_call:
    sub 7
    push hl
    ld l,a
    ld a,LOW zx_delay_end
    sub l
    ld l,a
    ld a,HIGH zx_delay_end
    sbc a,0
    ld h,a
    ld a,0CDh
    ld (de),a
    inc de
    ld a,l
    ld (de),a
    inc de
    ld a,h
    ld (de),a
    inc de
    pop hl
    ret
.end:
    ld a,070h
    ld (de),a
    inc de
    ld a,0C9h
    ld (de),a
    ret

; 800 смен уровня, включая все пять авторских проходов. Вход без параметров.
zx_box:
    push bc
    push de
    push hl
    ld hl,ear_box
    ld de,800
    ld c,00Ah
.edge:
    ld a,c
    xor 1
    ld c,a
    ld (0FFE3h),a
    ld b,(hl)
    inc hl
.delay:
    dec b
    jp nz,.delay
    dec de
    ld a,d
    or e
    jp nz,.edge
    pop hl
    pop de
    pop bc
    ret
zx_delay_end EQU 08AFFh
zx_install:
    ; Процедуры эффекта вызывают суффикс линейки из 240 NOP перед RET.
    ld hl,zx_delay_end-240
    ld b,240
    xor a
.fill:
    ld (hl),a
    inc hl
    dec b
    jp nz,.fill
    ld (hl),0C9h
    ld hl,zx_noise
    ld (01E30h),hl
    ld hl,zx_hit
    ld (0497Ch),hl
    ld hl,zx_gun
    ld (043A7h),hl
    ld hl,zx_box
    ld (055CDh),hl
    ld (05620h),hl
    ld a,1
    ld (04977h),a
    ld (043A2h),a
    ld (055CBh),a
    ld (0561Eh),a
    ret
zx_short:
    dw ear_b1,ear_b2,ear_b3,ear_b4,ear_b5,ear_b6,ear_b7,ear_b8
    dw ear_b9,ear_b10,ear_b11,ear_b12,ear_b13,ear_b14,ear_b15,ear_b16
    dw ear_b17,ear_b18,ear_b19,ear_b20,ear_b21,ear_b22,ear_b23,ear_b24
    dw ear_b25,ear_b26,ear_b27,ear_b28,ear_b29,ear_b30,ear_b31,ear_b32
    INCLUDE "zx48-ear.inc"
