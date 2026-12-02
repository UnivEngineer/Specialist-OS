; Сменить опкод перед каждой записью видеобайта во всех шести столбцах.
; A = NOP или CPL, MAIN (или локальный модуль FontBen). BC сохранён,
; AF/DE/HL рабочие. Вызывается перед пакетом только при смене полярности.
    MACRO PATCH_COLUMN first,second
    IFDEF FONT_TALL
    ld hl,first
    ld de,second-first
    ld b,FONT_ROWS
    call patchColumn
    ELSE
    DUP FONT_ROWS,n
    ld (first+n*(second-first)),a
    EDUP
    ENDIF
    ENDM
    MACRO PATCH_SIX_COLUMNS
    PATCH_COLUMN pre0Normal,pre1Normal
    PATCH_COLUMN pre2NormalUp,pre3NormalUp
    PATCH_COLUMN pre4Normal,pre5Normal
    PATCH_COLUMN pre0NormalUp,pre1NormalUp
    PATCH_COLUMN pre2Normal,pre3Normal
    PATCH_COLUMN pre4NormalUp,pre5NormalUp
    ENDM
patchPolarity:
    ld (previousPolarity+1),a
    IFDEF FONT_TALL
    push bc
    ENDIF
    PATCH_SIX_COLUMNS
    IFDEF FONT_TALL
    pop bc
    ENDIF
    ret
    IFDEF FONT_TALL
patchColumn:
    ld (hl),a
    add hl,de
    dec b
    jp nz,patchColumn
    ret
    ENDIF
