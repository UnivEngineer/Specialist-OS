;----------------------------------------------------------------------------
; Формат загружаемого ядра RAMFOS. Это не таблица вызовов MXOS.
; В файле подряд идут C000h-D2FFh и F800h-FFDFh, без промежутка D300h-F7FFh.
;----------------------------------------------------------------------------
RAMFOS_CORE_ADDR    = 0C000h
RAMFOS_CORE_SIZE    = 01300h
RAMFOS_HIGH_ADDR    = 0F800h
RAMFOS_HIGH_SIZE    = 007E0h
RAMFOS_IMAGE_SIZE   = RAMFOS_CORE_SIZE + RAMFOS_HIGH_SIZE
RAMFOS_START        = 0F85Ah  ; HL = адрес запуска, DE = строка аргументов
RAMFOS_MONITOR      = 0F85Dh  ; MX: isolated shell, no access to DOS/FAT banks
RAMFOS_TEMP         = 09000h  ; скрытый экран: драйверы F600h–F9FFh ещё нужны для чтения
RAMFOS_BRIDGE       = 08C00h  ; продолжение исторической подмены ядра
RAMFOS_ARGS         = 08C40h  ; аргументы после короткого продолжения MON/RF
RAMFOS_CONTEXT_END  = 08E00h  ; конец рабочего участка старых переходников
RAMFOS_VIDEO_BRIDGE = 0AB00h  ; код подмены ядра, после 6880 байт образа
RAMFOS_VIDEO_SP     = 0BF00h  ; временный стек до передачи новому ядру
RAMFOS_BRIDGE_SP    = 08F00h  ; временный стек исторического переходника

    ASSERT RAMFOS_TEMP + ((RAMFOS_IMAGE_SIZE+255)/256)*256 <= RAMFOS_CORE_ADDR
