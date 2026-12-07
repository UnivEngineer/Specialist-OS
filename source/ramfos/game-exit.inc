;----------------------------------------------------------------------------
; MXOS
; Установить точки выхода из игры после загрузки RAMFOS.
; Вход: HL — адрес игры, DE — аргументы, включена MAIN в режиме MX.
; Выход: HL и DE сохранены, A изменён, обновлены переходы C000h и C800h.
;----------------------------------------------------------------------------
ramfosInstallGameExit:
    push hl
    ld a,0C3h
    ld (charGen),a
    ld hl,compatReturn
    ld (charGen+1),hl
    ld hl,ramfosGameInit
    ld (j_biosInit+1),hl
    pop hl
    ret

