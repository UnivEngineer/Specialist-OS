; Исторический вход C226h: биты нажатых линий ВВ55 без бита 3.
    call biosKeyRows
    cpl
    and 0F7h
    ret
