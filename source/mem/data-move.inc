;----------------------------------------------------------------------------
; MXOS
; Перенести диапазон внутри удалённого банка DATA. Прямой и обратный ход
; используют стек адресов и развёртку на 4 байта. Окно CPM32 сохраняется.
; вход: HL — источник, DE — назначение, BC — длина, SP — кадр bankCopyMoveRemote.
; выход: SP восстановлен, AF/BC/DE/HL рабочие.
;----------------------------------------------------------------------------
moveDataForwardOdd:
        ld      a,(hl)
        ld      (de),a
        inc     hl
        inc     de
        jp      moveDataForwardEven
        DS      bankMoveCountEntry-$,0
moveDataCount:
        ASSERT $ == bankMoveCountEntry
        ld      a,e
        sub     l
        ld      a,d
        sbc     a,h
        jp c,   moveDataForward
        add     hl,bc
        ex      de,hl
        add     hl,bc
        ld      a,c
        rrca
        jp nc,  moveDataBackwardEven
        dec     hl
        dec     de
        ld      a,(de)
        ld      (hl),a
moveDataBackwardEven:
        ld      sp,hl
        ex      de,hl
        inc     b
        ld      a,c
        rrca
        and     7Fh
        ld      c,a
        jp z,   moveDataBackwardNext
moveDataBackwardPair:
        DUP 2, pairIndex
            dec     hl
            ld      d,(hl)
            dec     hl
            ld      e,(hl)
            push    de
            dec     c
            IF pairIndex == 0
                jp z,   moveDataBackwardNext
            ENDIF
        EDUP
        jp nz,  moveDataBackwardPair
moveDataBackwardNext:
        dec     b
        jp z,   bankDataMoveReturn
        ld      c,128
        jp      moveDataBackwardPair

moveDataForward:
        ld      a,c
        rrca
        jp c,   moveDataForwardOdd
moveDataForwardEven:
        ld      sp,hl
        ex      de,hl
        inc     b
        ld      a,c
        rrca
        and     7Fh
        ld      c,a
        jp z,   moveDataForwardNext
        rrca
        jp c,   moveDataForwardSingle
moveDataForwardPair:
        DUP 2, pairIndex
            IF pairIndex == 1
moveDataForwardSingle:
            ENDIF
            pop     de
            ld      (hl),e
            inc     hl
            ld      (hl),d
            inc     hl
            dec     c
        EDUP
        jp nz,  moveDataForwardPair
moveDataForwardNext:
        dec     b
        jp z,   bankDataMoveReturn
        ld      c,128
        jp      moveDataForwardPair
        ASSERT $ == 0FE8Ah
