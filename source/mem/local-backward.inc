;----------------------------------------------------------------------------
; MXOS
; Перенести перекрывающиеся диапазоны с конца, записывая приёмник через SP.
; вход: HL — источник, DE — назначение, BC — длина. IRQ выключены.
; выход: HL/BC — исключающие концы, SP восстановлен, AF/DE разрушены.
;----------------------------------------------------------------------------
moveBytesBackward:
        jp      moveBackSetup
moveBackPage:
        ld      c,8
moveBackBlock:
        DUP 16
            dec     hl
            ld      d,(hl)
            dec     hl
            ld      e,(hl)
            push    de
        EDUP
moveBackBlockEnd:
        dec     c
        jp nz,  moveBackBlock
        dec     b
        jp nz,  moveBackPage
moveBackRestore:
        ld      sp,0
        pop     hl
        pop     bc
        ret
        ASSERT high moveBackBlock == high moveBackBlockEnd

moveBackSetup:
        add     hl,bc
        ex      de,hl
        add     hl,bc
        push    hl
        ex      de,hl
        push    hl
        ld      hl,0
        add     hl,sp
        ld      (moveBackRestore+1),hl
        pop     hl
        push    hl

        ld      a,c
        rrca
        jp nc,  moveBackEven
        dec     hl
        dec     de
        ld      a,(hl)
        ld      (de),a
moveBackEven:
        ex      de,hl
        ld      sp,hl
        ex      de,hl
        ld      a,c
        and     30
        rrca
        ; Остаток входит за 5 байт кода на каждую оставшуюся пару.
        cpl
        ld      d,a
        add     a,a
        add     a,a
        add     a,d
        add     a,low(moveBackBlockEnd+5)
        ld      (moveBackPartial+1),a
        ld      a,c
        rlca
        rlca
        rlca
        and     7
        ld      c,a
        inc     c
        inc     b
moveBackPartial:
        jp      moveBackBlockEnd
