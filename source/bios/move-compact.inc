; Локальный перенос MAIN, доступный в MX и STD. Код, стек и диапазоны раздельны.
; HL = источник, DE = исключающий конец, BC = назначение. При выходе HL/BC —
; исключающие концы, AF/DE разрушены. moveBytesForward принимает HL/DE/BC
; (источник/назначение/длина) и допускает перекрытие в сторону младших адресов.
    MODULE biosMove
    DEFINE BIOS_LOCAL_MOVE
    INCLUDE "../mem/local-move.inc"
    INCLUDE "../mem/local-forward.inc"
    UNDEFINE BIOS_LOCAL_MOVE
    ASSERT high compact223Block == high compact223BlockEnd
MEM_LOCAL_FORWARD      = moveBytesForward
MEM_FORWARD_BLOCK      = compact223Block
MEM_FORWARD_BLOCK_END  = compact223BlockEnd
MEM_FORWARD_RESTORE    = compact223RestoreSP
bankNearForward        = compact223Forward
    ENDMODULE
moveCore         = biosMove.moveCore
moveBytesForward = biosMove.moveBytesForward
