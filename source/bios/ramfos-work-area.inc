; Заголовки, состояние консоли, кассеты и файловые курсоры RAMFOS.
    MODULE rfWork
RAMFOS_INITIAL_MEM_TOP = APP_MEMORY_END-1
    INCLUDE "../ramfos/work-area.inc"
    ENDMODULE
ramfos_memTop = rfWork.v_memTop
