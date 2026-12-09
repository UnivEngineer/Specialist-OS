v_tape:            DW 0

; Второй заголовок файла

v_header2:         DB 0D3h, 0D3h, 0D3h    ; Сигнатура 0D3h, 0D3h, 0D3h обязательна; переменные отдельно не инициализируются
v_header2_name:    DB ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' '
v_header2_ext:     DB ' ', ' ', ' '
v_header2_saved:   DB 8Bh    ; Признак сохранения файла (8Bh, 8Ch)
v_header2_date:    DB 01h, 11h, 13h    ; Дата
                   DB 0, 0, 0, 0, 0    ; Резерв MXDOS
v_header2_start:   DW 0
v_header2_end:     DW 0
v_header2_crc:     DW 0

; Конец заголовка файла

v_dblClear:        DB 0
                   DB 0, 0, 0, 0, 0, 0, 0, 0, 0
unk_D21A:          DB 0, 0, 0, 0, 0, 0
v_pushCursorLn:    DW 0
v_pushCursor:      DW 0
v_escMode:         DB 0
v_key2:            DB 0
v_printerCrLf:     DB 0
v_memTop:          DW RAMFOS_INITIAL_MEM_TOP
v_key0:            DW 0
v_key1:            DW 0
v_oldSP:           DW 0
                   DB 0
v_topLineHeight:   DW 0
v_screenHeight:    DB 0    ; Высота экрана
v_screenHeight1:   DB 0    ; Высота экрана минус 10
v_bottomLineId:    DB 0
v_color:           DB 0    ; Текущий цвет фона и символов
v_pushColor:       DW 0
                   DB 0, 0, 0, 0
v_aramPageEnd2:    DW 0
v_escRow:          DB 0
                   DB 0
v_lastKey:         DB 0
                   DB 0
                   DB 0
v_pageStart:       DW 0    ; Начало текущей страницы
v_page:            DB 0    ; Текущая страница

                   DB 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0

; Заголовок файла
; Первые 15 байтов читает fileFromTapeCom
; Первые 30 байтов читает fileLoadHeader


v_header:          DB 0D3h, 0D3h, 0D3h    ; Сигнатура файла 0D3h, 0D3h, 0D3h
v_header_name:     DB ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' '
v_header_spc:      DB ' '
v_header_ext:      DB ' ', ' ', ' '
v_header_saved:    DB 0
v_header_date:     DB 0, 0, 0
v_header_unused:   DB 0, 0, 0, 0, 0
v_header_start:    DW 0
v_header_stop:     DW 0
v_header_crc:      DW 0

; Конец заголовка файла

v_curFile:         DW 0
v_printedFile:     DW 0
f_nextFile:        DW 0
f_fileBodySize:    DW 0
f_fileSize:        DW 0
v_pageFreeTotal:   DW 0
v_pageFreePtr:     DW 0
