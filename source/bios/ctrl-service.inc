; Вход обработчика текста. Загрузчик заменяет цель перехода после проверки DLL.
; C = исходный символ. AF/BC/DE/HL могут измениться. RAW обходит этот вход.
printChar2:
printCharBody:
    jp ctrlArenaBase
; Сохранить вертикальную координату при обычном переносе и прокрутке BIOS.
saveVCursorLA:
    ld l,a
    ld (mon2_vars.cursorY),hl
    ret
ctrlScrollDown:
