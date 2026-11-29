;----------------------------------------------------------------------------
; MXOS
; Щелчок клавиатуры и BEL через ВИ53.
; вход: C64Ch — длительность и младший байт делителя, C64Dh — старший
; байт делителя, C62Dh — РУС/LAT (как в историческом keySound).
; выход: сигнал запущен, все регистры и флаги сохранены.
;----------------------------------------------------------------------------
ramfosKeySound:
    push af
    push bc
    push de
    push hl
    ld hl,(ramfos_beepConfig)
    ex de,hl
    ld a,(ramfos_rusLat)
    and 1
    ld a,d
    jp nz,.pitch
    rrca
.pitch:
    ld d,a
    ld b,e
    ld c,e
    or a
    call beepTimer
    pop hl
    pop de
    pop bc
    pop af
    ret
