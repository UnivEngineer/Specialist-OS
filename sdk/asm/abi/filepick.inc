; FILEPICK.DLL, MODULE_TARGET_DOS. B = банк клиента, HL = выход MAX_PATH,
; DE = подложка в MAIN или 0 для перерисовки клиентом, C = палитра
; восстановления битмапы. Буферы принадлежат клиенту до возврата.
; OPEN, INSERT и SAVE — публичные режимы, RF_OPEN передаёт ручной ввод переходнику.
; CF=0: A=1 — абсолютный ASCIIZ в буфере, A=0 — Esc/СТР, A=2 — ручной ввод,
; C = первый символ либо 0. CF=1/A — ошибка. При отмене/ошибке буфер пути цел.
    IFNDEF MXOS_FILEPICK_ABI
    DEFINE MXOS_FILEPICK_ABI
FILEPICK_OPEN       = 0
FILEPICK_RF_OPEN    = 1     ; Переходник RAMFOS передаёт подложку в DOS (банк 1).
FILEPICK_SAVE       = 2      ; Буфер пути содержит исходное имя ASCIIZ или пуст.
FILEPICK_QUERY      = 3      ; Без буферов. HL=адрес VRAM, B=ширина в байтах,
                             ; C=высота в пикселях, DE=размер подложки в MAIN.
FILEPICK_INSERT     = 4      ; Выбор существующего файла для вставки.
FILEPICK_WIDTH      = 36    ; 288 пикселей: целое число ячеек при ширине 4, 6 и 8.
FILEPICK_ROW_STEP   = 9
FILEPICK_BASELINE   = 8
FILEPICK_LINES      = 10
FILEPICK_RF_LINES   = 6
FILEPICK_HEIGHT     = (FILEPICK_LINES+5)*FILEPICK_ROW_STEP+5
FILEPICK_PIXELS     = FILEPICK_WIDTH*FILEPICK_HEIGHT
FILEPICK_X_BYTE     = (48-FILEPICK_WIDTH)/2
FILEPICK_VIDEO      = 09000h+FILEPICK_X_BYTE*256+(256-FILEPICK_HEIGHT)/2
FILEPICK_RF_HEIGHT  = (FILEPICK_RF_LINES+5)*FILEPICK_ROW_STEP+5
FILEPICK_RF_PIXELS  = FILEPICK_WIDTH*FILEPICK_RF_HEIGHT
FILEPICK_ROWS       = 2*FILEPICK_LINES
FILEPICK_GRAY       = 080h  ; Бит режима для серой панели EDIT.
; Внутренний обмен PICKGFX с filePick внутри области UI_GFX.
FILEPICK_GFX_PACKET = 3      ; Ответ: HL = пакет в DOS, BC = длина.
FILEPICK_GFX_KEY    = 4      ; Ответ: прочитать клавишу в потоке ввода клиента.
FILEPICK_GFX_RESUME = 7Eh    ; Запрос: DE = AF исполнителя предыдущего пакета.
NC_PICK_DEFAULT     = 075h   ; A = DefaultSortMode из основной конфигурации NC.
NC_PICK_PAGE        = 074h   ; C=порядок (0 диск, 1 имя, 2 тип), DE=индекс,
                             ; HL=B записей FILE_INFO в DOS. В байте 15 — цвет.
                             ; BC=число записей, CF=1 при отказе.
    ENDIF
