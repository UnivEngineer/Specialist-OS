; Завершение программирования страницы AT29C040A, общий путь AT2MX и AT2MXF.
; Вход: E = выбор страницы и чипа, D = A15:A8, C = последний байт записи.
; Выход: переход на wcDone при совпадении (CF=0), иначе код отказа за циклом.
; AF, B, DE и L разрушены. Адрес и выбор чипа неизменны между чтениями.
    ld      a, PPI_MODE_READ
    ld      (IO_PROG_MODE), a
    call    LatchHiAddr
    ld      a, 0FFh
    ld      (IO_PROG_B), a
    ld      a, e
    or      MASK_READ
    ld      d, a
    or      MASK_STANDBY
    ld      e, a
    ld      b, 0                 ; 256 групп по 256 проб до аварийного выхода
    ld      l, 0

; Чтение порта A само не меняет /OE. Формируем отдельный строб через C.
; Пока чип занят, DQ7 инверсный. При готовности сверяем весь последний байт.
; 2 записи C и 1 чтение A: 63 такта при успехе, 78 при повторе (+15 каждый
; 256-й). 65 536 попыток дают около 2,56 с на ВМ80 при 2 МГц.
wcPoll:
    ld      a, e
    ld      (IO_PROG_C), a
    ld      a, d
    ld      (IO_PROG_C), a
wcSample:
    ld      a, (IO_PROG_A)
    cp      c
    jp z,   wcDone
    dec     l
    jp nz,  wcPoll
    dec     b
    jp nz,  wcPoll
wcTimeout:
