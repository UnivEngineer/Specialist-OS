; PICKGFX.DLL в EXEC, компактная FILEPICK.DLL в DOS. B = банк клиента, HL = выход MAX_PATH,
; DE = подложка в MAIN или 0 для перерисовки клиентом, C = палитра
; восстановления битмапы. Буферы принадлежат клиенту до возврата.
; OPEN, INSERT и SAVE — публичные режимы. RF_OPEN передаёт ручной ввод переходнику.
; CF=0: A=1 — абсолютный ASCIIZ в буфере, A=0 — Esc/СТР, A=2 — ручной ввод,
; C = первый символ либо 0. RF_SAVE редактирует путь внутри формы.
; CF=1/A — ошибка. При отмене/ошибке буфер пути цел.
    IFNDEF MXOS_FILEPICK_ABI
    DEFINE MXOS_FILEPICK_ABI
FILEPICK_OPEN       = 0
FILEPICK_RF_OPEN    = 1     ; Список RAMFOS в DOS, DE игнорируется.
FILEPICK_SAVE       = 2      ; Буфер пути содержит исходное имя ASCIIZ или пуст.
FILEPICK_QUERY      = 3      ; Без буферов. HL=адрес VRAM, B=ширина в байтах,
                             ; C=высота в пикселях, DE=ёмкость подложки выбранной формы.
FILEPICK_INSERT     = 4      ; Выбор существующего файла для вставки.
FILEPICK_RF_SAVE    = 5      ; Список RAMFOS. Проверку замены выполняет RFBLOCK.
    INCLUDE "../lib/ui-modal-metrics.inc"
FILEPICK_WIDTH_4      = 29    ; Ширина в байтах видеопамяти для каждого шрифта.
FILEPICK_WIDTH_6      = 34
FILEPICK_WIDTH_8      = 32
FILEPICK_WIDTH        = FILEPICK_WIDTH_6
FILEPICK_ROW_STEP     = 10
FILEPICK_LINES        = 10
FILEPICK_TABLE_Y      = UI_MODAL_BODY_TOP
FILEPICK_TABLE_HEIGHT = FILEPICK_LINES*FILEPICK_ROW_STEP
FILEPICK_PATH_BODY_HEIGHT = 14
FILEPICK_BODY_HEIGHT  = FILEPICK_TABLE_HEIGHT+FILEPICK_PATH_BODY_HEIGHT
; Между линией таблицы и разделителем кнопок. Базовая линия — последняя
; строка глифа 8 px. На полпикселя округляем вниз по экрану.
FILEPICK_PATH_STRIP   = FILEPICK_PATH_BODY_HEIGHT+UI_MODAL_BODY_GAP-UI_MODAL_RULE_GAP
FILEPICK_PATH_BASELINE = (FILEPICK_PATH_STRIP+8)/2
FILEPICK_BASELINE     = UI_MODAL_TITLE_BASELINE
FILEPICK_HEIGHT_ONE_ROW = UI_MODAL_BODY_TOP+FILEPICK_BODY_HEIGHT+UI_MODAL_BODY_GAP+UI_MODAL_BUTTON_HEIGHT+UI_MODAL_BOTTOM_GAP
FILEPICK_HEIGHT       = FILEPICK_HEIGHT_ONE_ROW
FILEPICK_PATH_Y       = FILEPICK_TABLE_Y+FILEPICK_TABLE_HEIGHT+FILEPICK_PATH_BASELINE
FILEPICK_BUTTON_END   = UI_MODAL_BOTTOM_GAP+UI_MODAL_BUTTON_HEIGHT-(UI_MODAL_BUTTON_HEIGHT/2+4)
FILEPICK_PIXELS       = FILEPICK_WIDTH*FILEPICK_HEIGHT
FILEPICK_X_BYTE       = (48-FILEPICK_WIDTH)/2
FILEPICK_VIDEO        = 09000h+FILEPICK_X_BYTE*256+(256-FILEPICK_HEIGHT)/2
FILEPICK_RF_WIDTH     = 36
FILEPICK_RF_LINES     = 6
FILEPICK_RF_COLUMNS   = 3
FILEPICK_RF_ROW_STEP  = 9
FILEPICK_RF_HEIGHT    = (FILEPICK_RF_LINES+5)*FILEPICK_RF_ROW_STEP+7
FILEPICK_LIST_LIMIT = 255    ; Записи каталога: FFh зарезервирован для конца индекса.
FILEPICK_ROWS       = 4*FILEPICK_LINES   ; Максимальная страница при шрифте 4×8.
FILEPICK_GRAY       = 080h  ; Бит режима для серой панели EDIT.
; Внутренний обмен PICKGFX с filePick внутри области UI_GFX.
FILEPICK_GFX_PACKET = 3      ; Ответ: D:HL = банк и адрес пакета, BC = длина.
FILEPICK_GFX_KEY    = 4      ; Ответ: прочитать клавишу в потоке ввода клиента.
FILEPICK_GFX_RESUME = 7Eh    ; Запрос: DE = AF исполнителя предыдущего пакета.
FILEPICK_PACKET_BYTES = 240
NC_PICK_DEFAULT     = 075h   ; A = DefaultSortMode из основной конфигурации NC.
NC_PICK_PAGE        = 074h   ; C=порядок (0 диск, 1 имя, 2 тип).
                             ; бит 7 в C выбирает текущий каталог DOS, иначе используется выбранный список.
                             ; D=банк назначения, E=начальный индекс до 255.
                             ; HL=B записей FILE_INFO. В байте 15 — цвет.
                             ; BC=полное число записей. Скопировано не более FILEPICK_LIST_LIMIT, CF=1 при отказе.
NC_PICK_NEW_DIR     = 080h
NC_PICK_FORM       = 060h  ; Младшие биты — режим FilePick. Бит 3 заменяет FILEPICK_GRAY.
NC_PICK_FORM_RESUME = 06Fh
NC_PICK_SERVICE    = 0103h  ; Вход FilePick при приостановленном интерфейсе NC.
    ENDIF
