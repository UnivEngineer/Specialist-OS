;----------------------------------------------------------------------------
; MXOS. Напечатать сведения о запуске из защищённого банка DOS.
; вход: A = страница MAIN (0); B = 0 шрифт, 1 все сведения, иначе ядро
;       и аппаратура; C = профиль BIOS; E = признак КОИ-7.
; выход: AF/BC/DE/HL рабочие, стек DOS восстановлен. Текст печатается MAIN.
; Печать может занять общее окно транспорта. Каждый байт читается перед выводом.
;----------------------------------------------------------------------------
start:
    ld a,b
    or a
    jp z,.font
    ld a,c
    cp BIOS_PROFILE_MON2
    ld hl,.ramfos
    jp nz,.core
    ld hl,.mon2
.core:
    call .text
    ld hl,.hardware
    call .text
    ld a,b
    dec a
    ret nz
.font:
    ld hl,.label
    call .text
    ld hl,io_vars.fontName
    ld b,8
.name:
    push bc
    push de
    ld bc,0100h
    xor a
    call memDosReadChunk
    ld a,(BANK_WINDOW)
    pop de
    pop bc
    cp ' '+1
    jp c,.empty
    call .ascii
    dec b
    jp nz,.name
    jp .encoding
.empty:
    ld a,b
    cp 8
    jp nz,.encoding
    ld c,'?'
    call mx_printChar
.encoding:
    ld hl,.koi
    call .text
    ld a,e
    or a
    ld c,'8'
    jp z,.digit
    dec c
.digit:
    call mx_printChar
    ld c,10
    jp mx_printChar
.text:
    ld a,(hl)
    or a
    ret z
    call .ascii
    inc hl
    jp .text
.ascii:
    ld c,a
    ld a,e
    or a
    jp z,mx_printChar
    ld a,c
    call @upperCase
    ld c,a
    jp mx_printChar
.ramfos:   DB "BIOS: RAMFOS core",10,0
.mon2:     DB "BIOS: Monitor-2 core",10,0
.hardware: DB "Hardware: MX",10,0
.label:    DB "FONT: ",0
.koi:      DB "  KOI-",0
end:
