;+---------------------------------------------------------------------------
; MXOS
; Получить код нажатой клавиши из активной таблицы Монитора-2.
; вход: нет параметров, порты соответствуют выбранному профилю.
;
; выход:
;  A = сырой код, FFh при отпускании. BC/DE/HL сохранены, флаги рабочие.
;  При нажатии сохранены столбец, ряд и индекс контакта, ВВ55 в режиме 82h.
;
; 2013-12-12 Дизассемблировано vinxru
;----------------------------------------------------------------------------

ioKeyScan2: ; Режим чтения ряда
            call    setKeybMode82

            ; Одним чтением проверяем все клавиши
            call    biosKeyRows

            ; Эти биты не используются в сканировании
            or      3

            ; Ни одна клавиша не нажата
            cp      0FFh
            ret z

            ; Сохраняем регистры
            push    hl
            push    bc
            push    de

            ; Перебираем 12 столбцов кнопок
            ld      hl, 0FFEh
            ld      de, v_keybTbl + 11
            ld      b, 0FFh
loc_C1DD:   ld      a, h
scanPortC:  ld      (IO_KEYB_C),a
            ld      a, l
scanPortA:  ld      (IO_KEYB_A),a
            rrca
            cpl
            and     4
            ld      c, a
scanPortB:  ld      a,(IO_KEYB_B)
            or      c

            ; Перебираем 6 кнопок в столбце
            ld      c, 6
            rrca
            rrca
loc_C1F2:   rrca
            call    nc,    keybScan3
            dec     c
            jp nz,  loc_C1F2

            ; Цикл
            dec     de
            add     hl, hl
            inc     hl
            ld      a, h
            add     0F0h
            ld      h, a
            jp c,   loc_C1DD

            ; Режим ВВ55 по уполчанию
            call    setKeybMode82

            ; Результат
            ld      a, b

            ; Восстаналвиаем регистры
            pop     de
            pop     bc
            pop     hl
            ret
