; Раскладка общая с автономным RAMFOS. Доступ к ДОЗУ выдаёт служба MEM.
    MODULE rfWork
RAMFOS_INITIAL_FONT     = FONT_ADDR
RAMFOS_INITIAL_PAGE_END = 0
RAMFOS_INITIAL_MAX_PAGE = 0
RAMFOS_INITIAL_CURSOR   = 8
    INCLUDE "../ramfos/keyboard-state.inc"
    ENDMODULE
ramfos_koi7       = rfWork.v_koi8
ramfos_rusLat     = rfWork.v_rusLat
ramfos_cursorPos  = rfWork.v_cursorPos
ramfos_beepConfig = rfWork.v_beepConfig
ramfos_oldBeep    = rfWork.v_oldBeep
ramfos_inverse    = rfWork.v_inverse
    ASSERT ramfos_cursorPos == mx_cursorY
    ASSERT ramfos_inverse == 0C65Ch
