; Матрица клавиатуры: индексирование младшего байта требует одной страницы.
v_keybTbl:
                DB 81h, 0Ch, 19h, 1Ah, 09h, 1Bh, 20h, 08h, 80h, 18h, 0Ah, 0Dh, 0, 0, 0, 0
    INCLUDE "key-jcuken.inc"
                DB 00h, 01h, 02h, 03h, 04h, 05h, 06h, 07h, 8Ah, 8Bh, 8Ch, 1Fh, 0, 0, 0, 0

    ASSERT v_keybTbl == mon2_keybTable
    ASSERT $-v_keybTbl == 96
