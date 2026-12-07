keybMap:           DB 81h, 0ch, 19h, 1ah, 20h, 20h, 20h, 08h, 09h, 18h, 0ah, 0dh    ; Нижний ряд клавиатуры
v_charGenPtr:      DW RAMFOS_INITIAL_FONT
v_keybMap:         DW keybMap
                   DB 51h, 5Eh, 53h, 4Dh, 49h, 54h, 58h, 42h, 40h, 2Ch, 2Fh, 5Fh    ; Q^SMITXB@,/_
v_aramPageEnd:     DW RAMFOS_INITIAL_PAGE_END
v_aramPageStart:   DW 0
                   DB 46h, 59h, 57h, 41h, 50h, 52h, 4Fh, 4Ch, 44h, 56h, 5Ch, 2Eh    ; FYWAPROLDV\.
v_koi8:            DB 0    ; KOI-7=FF / KOI-8=00
v_rusLat:          DB 0    ; RUS=FF / LAT=00
v_capsLock:        DB 0    ; BP=00 / HP=02
v_printerEcho:     DB 0
                   DB 4Ah, 43h, 55h, 4Bh, 45h, 4Eh, 47h, 5Bh, 5Dh, 5Ah, 48h, 3Ah    ; JCUKENG[]ZH:
v_selColor:        DB 0B1h
v_aramMaxPage:     DB 0    ; Номер последней страницы RAM-диска
v_cursorPos:       DW RAMFOS_INITIAL_CURSOR    ; Координаты курсора в пикселях
                   DB 3Bh, 31h, 32h, 33h, 34h, 35h, 36h, 37h, 38h, 39h, 30h, 2Dh    ; ;1234567890-
v_beepConfig:      DW 0A05h
v_oldBeep:         DW 0
                   DB 1Bh, 8Ah, 0, 1, 2, 3, 4, 5, 6, 8Bh, 8Ch, 1Fh    ; Верхний ряд клавиатуры
v_inverse:         DB 0
                   DB 0
v_aramMaxPageI:    DB RAMFOS_INITIAL_MAX_PAGE
v_tapeMode:        DB '0'
v_tapePulseB:      DW 322Ch    ; 1200 бод
v_tapePulseA:      DW 1812h
v_tapePulseB2:     DW 211Bh    ; 1800 бод
v_tapePulseA2:     DW 0F09h
v_tapePulseB3:     DW 1812h    ; 2400 бод
v_tapePulseA3:     DW 0B05h
v_tapePresets:
