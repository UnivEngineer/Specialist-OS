; MXOS
; Карта системной памяти и параметры сборки.

    IFNDEF MXOS_SYSTEM_LAYOUT_INC
    DEFINE MXOS_SYSTEM_LAYOUT_INC

; Термины: банк ДОЗУ — физические 64 КиБ; FAR-код 0 — MAIN, 1..127 — банки 0..126.
; Общая область — аппаратные 32 байта; хвосты банков содержат отдельные копии кода.
; Карта 1: основная память / BIOS, FAR-код 0, режим MX.
;   0000-8FFF - [36864 B] Программы MXOS2/RAMFOS; максимум memTop=8FFFh
;   8F00-8FDE - [  223 B] Стек только Monitor-2, SP=8FDFh
;   8FDF-8FFF - [   33 B] Переменные только Monitor-2; максимум memTop=8EFFh
;   9000-BFFF - [12288 B] Экран; временный образ сменного ядра и переходник
;   C000h             — BIOS.SYS; адреса следующих блоков см. в bin/System.layout.json
;   systemDriverBase  — физический драйвер системного диска, 301 байт
;   runWorkspace      — продолжение RUN после закрытия FILE_HANDLE, 53 байта
;   ctrlArenaBase     — загрузочный Ctrl
;   ctrlBootEnd–D7FFh — остаток до штатной базы шрифта
;   D800-E3FF - [ 3072 B] Сменный шрифтовый движок и его внутренний резерв
;   E400-EBFF - [ 2048 B] Полный FONT.PF по строкам глифов, без заголовка
;   EC00-EC7F - [  128 B] Непрерывный резерв верхней арены / кэш глифов
;   EC80-ECAF - Рабочий блок MXOS2/RAMFOS и выравнивание до стека
;   ECB0-EDAF - [  256 B] Служебный стек BIOS; начальный SP=EDB0h
;   EDB0-EEBF - [  272 B] Общий временный буфер A: / текста и UI; курсор RUN либо стек автономного STD
;   EEC0-EF9F - [  224 B] BIOS_UPPER_VARIABLES; RUN временно исполняется в буфере командной строки EEC0-EF41
;   EFA0-EFD3 - [   52 B] IO_VARIABLES — рабочие переменные IO.SYS и имя шрифта
;   EFD4-EFD5 - [    2 B] Обычная цель RAW_Z установленного FNT
;   EFD6      - [    1 B] Кэш привязки ДОЗУ приложения RAMFOS
;   EFD7-EFFF - [   41 B] Переход RUN в STD или обработчик C800h в MXOS/RAMFOS
;   F000-F1BF - [  448 B] IO.SYS до базы MEM.SYS
;   F1C0-F33F - [  384 B] MEM.SYS: подготовка CPM32, серия I/O, мост A:, копировщик
;   F340-F376 - [   55 B] MEM.SYS: локальные процедуры и копировщик четвёрок
;   F377-F379 - [    3 B] Состояние CPM32
;   F37A-F3F7 - [  126 B] MEM.SYS: маршрутизация текста и резерв
;   F3F8-F5BF - [  456 B] MEM.SYS: операции памяти и резерв
;   F5C0-F67B - [  188 B] MEM.SYS: локальный блоковый ввод-вывод, контекст, входы BIOS
;   F67C-F6BF - [   68 B] Быстрый регистровый вход MEM и резерв
;   F6C0-F7FF - [  320 B] MAIN: стек MXOS2/RAMFOS и файловой фазы RUN в MX; DOS/EXEC: службы C:, проверки и суммы
;   F800-F85F - [   96 B] Резерв таблицы RAMFOS в MAIN
;   F860-F8BD - [   94 B] MEM.SYS: публичные входы и общий клиент
;   F8BE-F9BF - [  258 B] MEM.SYS: передача TEXT, прямой MOVE и вызов DLL
;   F9C0-FBFF - [  576 B] Один слот ROM2MX/AT2MX/AT2MXF, одинаковый во всех EXEC
;   FC00-FEFF - [  768 B] MEM.SYS: транспорт и контексты
;   FF00-FFBF - [  192 B] Защищённый хвост копировщика и резерв
;   FFC0-FFDF - [   32 B] Общее аппаратное окно команд/переноса данных
;   FFE0-FFFF - [   32 B] Регистры оборудования
;
; Раскладка D800-EC7F показана для штатного Rotate: движок вместе со шрифтом
; занимает D800-EBFF (5120 Б); свободны EC00-EC7F (128 Б). Другие движки
; могут иначе использовать свой слот D800-EC7F и резервировать память MAIN.
; Например, Packed6K занимает ещё 7F00-8EFF (4096 Б), снижая memtop до 7EFFh.
; Текущую границу с учётом резидентных таблиц публикует DOS.
;
; Для верхней программы RF мост RUN временно находится в AB00h экрана,
; поскольку загружаемое тело может перекрывать область шрифта.
; В STD верхние 4 КБ (F000-FFFF) закрыты портами. BIOS, стек и шрифт доступны;
; файловые/банковые службы IO.SYS недоступны; шрифт и весь кэш доступны.
;
; Карта 2: физический банк ДОЗУ 0 / DOS, FAR-код 1.
; Bootstrap загружает DOS.SYS в этот банк до запуска BIOS.
;   0000-00FF - [  256 B] Эталон таблиц BIOS MAIN и резерв
;   0100-863C - Код DOS и резерв перед форматированием запуска
;   863D-86FF - [  195 B] Форматирование сведений о запуске
;   8700-8AFF - [ 1024 B] Буфер файлового обмена и списка каталога, первые 512 байт также использует CLI
;   8B00-8B81 - [  130 B] Локальная командная строка DOS, в том числе аргументы игры во время чтения через RUN
;   8B82-8BD4 - [   83 B] Сохранённый контекст загрузчика образов
;   8BD5-8BFC - [   40 B] Заголовок загружаемого образа v2/v3
;   8BFD-8BFF - [    3 B] Резерв
;   8C00-8CBF - [  192 B] Реестр выделенных FAR-блоков
;   8CC0-8D3F - [  128 B] Восемь записей DLL по 16 байт и их интервалы
;   8D40-8DE8 - [  169 B] Выбранный профиль FONT и контекст восстановления
;   8DE9-8DF1 - [    9 B] Проверка активных потомков перед выгрузкой DLL
;   8DF2-8DF2 - [    1 B] Длина команды FONT
;   8DF3-8DFF - [   13 B] Резерв
;   8E00-8E7F - [  128 B] Пакет файловой операции / FILEOPS_JOB
;   8E80-8EFF - [  128 B] Путь клиента или снимок callback
;   8F00-917F - [  640 B] Реестр физических драйверов
;   9180-93BF - [  576 B] Образ локальной службы H: без инициализатора
;   93C0-93DE - [   31 B] Путь PF действующего шрифта без завершающего нуля
;   93DF-93FF - [   33 B] Локальные переменные BIOS
;   9400-95FF - [  512 B] Отдельный неполный файловый сектор
;   9600-96FF - [  256 B] Буфер проверяющего чтения сектора
;   9700-97AF - [  176 B] Пакет физических LBA и временный курсор
;   97B0-97FF - [   80 B] Кадры MAIN-приложений (8 по 9 байт) и резерв
;   9800-99FF - [  512 B] BPB при монтировании, контрольное чтение при RAW_IO 5
;   9A00-9A3F - [   64 B] Открытый неполный FILEHANDLE
;   9A40-9ABF - [  128 B] Первый рабочий путь CLI
;   9AC0-9AE9 - [   42 B] Контекст запроса DOS и регистры наблюдателя
;   9AEA-9AFF - [   22 B] Резерв перед ареной
;   9B00-9CFF - [  512 B] Переменные менеджеров резидентов и памяти
;   9D00-9DE6 - [  231 B] Эталон трёх участков BIOS в верхней MAIN
;   9DE7-9F36 - [  336 B] Основные переменные DOS и окружение PATH
;   9F37-C759 - Арена DLL и установщиков; BAT занимает свободный интервал
;   C768-C9D7 - [  624 B] Переменные загрузки, CLI и файлового ядра
;   C9D8-CB7F - [  424 B] Восемь курсоров BAT, общий FILE_HANDLE и 128 байт чтения
;   CB80-CBFF - [  128 B] Второй рабочий путь CLI
;   CC00-CDFF - [  512 B] 64 описателя гранул общего кэша
;   CE00-EDFF - [ 8192 B] Единый пул кэша FAT/каталогов всех дисков
;   EE00-EF9F - [  416 B] Служебный стек DOS; начальный SP=EFA0h
;   EFA0-F03F - [  160 B] Банковый сегмент IO.SYS: обратный MOVE на 32 байта
;   F040-F1BF - [  384 B] Банковый сегмент IO.SYS: клавиатура MX
;   F1C0-F33F - [  384 B] MEM.SYS: подготовка CPM32, серия I/O, мост A:, копировщик
;   F340-F376 - [   55 B] MEM.SYS: локальные процедуры и копировщик четвёрок
;   F377-F379 - [    3 B] Состояние CPM32
;   F37A-F3F7 - [  126 B] MEM.SYS: маршрутизация текста и резерв
;   F3F8-F5BF - [  456 B] MEM.SYS: операции памяти и резерв
;   F5C0-F67B - [  188 B] MEM.SYS: локальный блоковый ввод-вывод, контекст, входы BIOS
;   F67C-F6BF - [   68 B] Быстрый регистровый вход MEM и резерв
;   F6C0-F7FF - [  320 B] MAIN: стек MXOS2/RAMFOS; DOS/EXEC: службы C:, проверки и суммы
;   F800-F85F - [   96 B] MEM.SYS: частный клиент DOS/EXEC
;   F860-F8BD - [   94 B] MEM.SYS: публичные входы и общий клиент
;   F8BE-F9BF - [  258 B] MEM.SYS: передача TEXT, прямой MOVE и вызов DLL
;   F9C0-FBFF - [  576 B] Один слот ROM2MX/AT2MX/AT2MXF, одинаковый во всех EXEC
;   FC00-FEFF - [  768 B] MEM.SYS: транспорт, контексты и общий копировщик
;   FF00-FFBF - [  192 B] Копия хвоста копировщика и резерв
;   FFC0-FFDF - [   32 B] То же физическое 32-байтное окно, что в основной памяти
;   FFE0-FFFF - [   32 B] Регистры оборудования, доступны из банка DOS
;
; Единая арена DOS-DLL: [DOS_ARENA_START, DOS_BANK_MODULE_END).
; Точные адреса драйверов и модулей вычисляются при загрузке.
; Неактивные модули можно вытеснять при пересечении, активные закреплены.
; Верхняя граница DOS-DLL — начало постоянных курсоров BAT.
; FILEOPS_JOB занимает 112 Б: заголовок состояния 26 Б и FILE_COPY_REQUEST 86 Б.
; Буфер пути клиента (128 Б) находится отдельно, в памяти вызывающей программы.
;
; Исполняемый банк приложения (EXEC) получает обратный MOVE с EFA0h, клавиатуру с F040h и полный хвост MEM с F1C0h.
; Ниже EE00h находятся его собственные код, данные и куча; выше — служебный стек
; из карты 2; размещением и границами управляют загрузчик и менеджер памяти.
;
; Карта 3: банк DATA / RAM-диск, без полного исполняемого профиля MEM.
;   0000-FDFF - [65024 B] FAR-данные; на RAM-диске здесь данные и метаданные тома
;   FE00-FE89 - [  138 B] Удалённый локальный MOVE, прямой и обратный ход
;   FE8A-FECF - [   70 B] Установка параметров CPM32, остаток и резерв
;   FED0-FEF6 - [   39 B] MEM.SYS: регистровый обработчик COMMAND GET/PUT8/16
;   FEF7-FEFE - [    8 B] Приватный стек удалённого MOVE
;   FEFF-FEFF - [    1 B] Резерв
;   FF00-FF03 - [    4 B] Сигнатура установленного хвоста MEM
;   FF04-FFB9 - [  182 B] MEM.SYS: локальный движок CPM32 с селекторами в операндах
;   FFBA-FFBD - [    4 B] Восстановление SP и выход из MOVE для DATA
;   FFBE-FFBE - [    1 B] Тестовый байт ДОЗУ
;   FFBF-FFBF - [    1 B] Метка готовности EXEC; в DATA равна нулю
;   FFC0-FFDF - [   32 B] То же физическое общее окно COMMAND/COPY
;   FFE0-FFFF - [   32 B] Регистры оборудования, доступны из банка DATA
;
; DATA получает 448 байт MEM с FE00h; для удалённого MOVE используется стек хвоста.
; Для FAR доступно 65024 байта. В FAT целиком исключаются два физических сектора
; FE00-FFFF (512 байт), помечаемые BAD.
; Старую разметку RAM-диска нельзя обновлять записью поверх FE00 с данными.
; Банки RAM-диска начинаются с физического банка 1, исключая банк DOS.
; Константы карт находятся ниже в разделе буферов.
;-----------------------------------------------------------------------

;-----------------------------------------------------------------------
; Конфигурация сборки
;-----------------------------------------------------------------------


; Назначение банка: DATA получает COMMAND/CPM32 с MEM_DATA_START, DOS/EXEC — полный хвост.
MEM_BANK_DATA        = 0
MEM_BANK_EXEC        = 1
MEM_BANK_DOS         = 2
MEM_EXEC_READY_VALUE = 0A7h

MEM_RUNTIME_REVISION = 96  ; Тёплый старт проверяет версию транспорта и контракт BIOS
MEM_WINDOW_VERSION   = 2   ; Внутренний протокол физического окна
    IFNDEF DOS_IO_BATCH_SECTORS
DOS_IO_BATCH_SECTORS = 32  ; 16/32/64 полных физических секторов за серию
    ENDIF
    ASSERT DOS_IO_BATCH_SECTORS == 16 || DOS_IO_BATCH_SECTORS == 32 || DOS_IO_BATCH_SECTORS == 64

RAMDISK_DATA_BLOCK_LIMIT = 254  ; FE00h–FFFFh: COMMAND и CPM32, два сектора

APP_MAX_DEPTH  = 8
APP_OWNER_BASE = 020h
LEGACY_RAMFOS_APP = 030h       ; Владелец записи целой DATA-страницы исторического приложения.
    ASSERT LEGACY_RAMFOS_APP >= APP_OWNER_BASE+APP_MAX_DEPTH

MEM_ALLOC_RECORDS = 32

MODULE_MAX         = 8
MODULE_RECORD_SIZE = 16
MODULE_STACK_SIZE  = 1024
MODULE_OWNER_BASE  = 080h
    ASSERT LEGACY_RAMFOS_APP < MODULE_OWNER_BASE

KEY_CLICK_TICKS   = 128   ; 16.384 ms, CH1 divisor 256
KEY_CLICK_DIVISOR = 1000  ; 2 kHz from CLK0

    IFNDEF DISK_DRIVER_CHECKED
DISK_DRIVER_CHECKED = 1  ; Встроенный ROM/RAM-драйвер: CF и проверка аргументов
    ENDIF
    ASSERT DISK_DRIVER_CHECKED == 0 || DISK_DRIVER_CHECKED == 1

RAMD_MAX_PAGE = 256     ; Восьмибитный селектор FFFDh, счётчик 0 означает 256
RAMD_PAGE_END = 0FFBEh  ; Тестовый байт вне кода копировщика
ROM_64K       = 1       ; Включить поддержку ПЗУ 64 Кб Специалиста МХ2

    IFNDEF ENABLE_COLOR
ENABLE_COLOR = 1  ; Включить поддержку цвета
    ENDIF

COLOR_BIOS = 0F0h  ; Цвет командной строки

DRIVER_RECORD_SIZE = 8+64

; Физический диск C: — системное ПЗУ. Файлы MXOS могут загружаться с дискеты A:.
SYSTEM_DRIVE       = 2
SD_DRIVE           = 3
RAM_DRIVE          = 5
FLOPPY_DRIVE       = 0
FLOPPY_SECOND      = 1
EXTERNAL_DRIVE     = 7

DOS_IO_VERIFY_FILES = 1  ; Проверять запись данных FILEHANDLE при DISK_CAP_VERIFY.

; Верхние системные переменные BIOS основной памяти, EEC0h-EF9Fh.
; Адреса открытых полей проверяются по смещениям структуры.
    STRUCT BIOS_UPPER_VARIABLES
commandLine   BLOCK  130        ; Буфер редактора NC/CLI и совместимого ABI командной строки
rawInfo       BLOCK  64         ; Буфер ответа совместимого запроса BIOS из MAIN.
rawLease      BLOCK  6          ; Разрешение прямого RAW и последнее состояние ошибки
cacheLimit    DW     0          ; Исключающая верхняя граница кэша глифов
cacheEntries  DW     0          ; Число действующих записей кэша
cacheEpoch    DB     0          ; Счётчик инвалидирования
cacheStart    DW     0          ; Первый байт после загруженного файла шрифта
cacheInvalid  DB     1          ; 1 — индекс/битмапы не действуют
charGen       DW     FONT_ADDR  ; Физический адрес RAM-шрифта
cursorCfg     DB     021h
koi7          DB     0          ; Только чтение; менять через FONT_ENGINE_ENCODING / MXOS_BIOS_SET_FONT_ENCODING
escMode       DB     0FFh
cursorDelay   DB     020h
antiBsDelay   DB     0E0h
ramPageCount  DB     0
diskWriteErr  DB     0
fontTableKey  BLOCK  7          ; Формат PF, том, родитель FNT (слово), признак зарегистрированного движка, 2 байта резерва.
    ENDS

bios_upper              EQU CMD_LINE
bios_upper.commandLine  EQU bios_upper + BIOS_UPPER_VARIABLES.commandLine
bios_upper.rawInfo      EQU bios_upper + BIOS_UPPER_VARIABLES.rawInfo
bios_upper.rawLease     EQU bios_upper + BIOS_UPPER_VARIABLES.rawLease
bios_upper.cacheLimit   EQU bios_upper + BIOS_UPPER_VARIABLES.cacheLimit
bios_upper.cacheEntries EQU bios_upper + BIOS_UPPER_VARIABLES.cacheEntries
bios_upper.cacheEpoch   EQU bios_upper + BIOS_UPPER_VARIABLES.cacheEpoch
bios_upper.cacheStart   EQU bios_upper + BIOS_UPPER_VARIABLES.cacheStart
bios_upper.cacheInvalid EQU bios_upper + BIOS_UPPER_VARIABLES.cacheInvalid
bios_upper.escMode      EQU bios_upper + BIOS_UPPER_VARIABLES.escMode
bios_upper.cursorDelay  EQU bios_upper + BIOS_UPPER_VARIABLES.cursorDelay
bios_upper.antiBsDelay  EQU bios_upper + BIOS_UPPER_VARIABLES.antiBsDelay
bios_upper.ramPageCount EQU bios_upper + BIOS_UPPER_VARIABLES.ramPageCount
bios_upper.diskWriteErr EQU bios_upper + BIOS_UPPER_VARIABLES.diskWriteErr
bios_upper.fontTableKey EQU bios_upper + BIOS_UPPER_VARIABLES.fontTableKey
    ASSERT BIOS_UPPER_VARIABLES == 224
    ASSERT bios_upper.charGen   == bios_upper + BIOS_UPPER_VARIABLES.charGen
    ASSERT bios_upper.cursorCfg == bios_upper + BIOS_UPPER_VARIABLES.cursorCfg
    ASSERT bios_upper.koi7      == bios_upper + BIOS_UPPER_VARIABLES.koi7
    ASSERT CMD_LINE             == bios_upper.commandLine
    ASSERT BIOS_UPPER_VARIABLES.rawInfo - BIOS_UPPER_VARIABLES.commandLine == CMD_LINE_SIZE
    ASSERT BIOS_UPPER_VARIABLES.rawLease - BIOS_UPPER_VARIABLES.rawInfo >= DISK_INFO

; Плотные рабочие переменные IO.SYS, отдельно от кода и общего буфера текста.
; Банк DOS не должен хранить NEAR-указатели на эти поля как свои локальные.
    STRUCT IO_VARIABLES
bbPage          DB     0
bbFunction      DB     0
bbRegs          BLOCK  8
bbCopy          BLOCK  8
mainIoRequest   BLOCK  5
mainIoCopy      BLOCK  8
romPage         DB     0
romBufferPage   DB     0    ; FAR-банк буфера физического A:
romBlocksHi     DB     0    ; Старший байт ёмкости A: для размера страницы AT29C
romSource       DW     0
romTarget       DW     0
romChunk        DW     0
romCheck        DB     0
romSavedSP      DW     0
romLoops        DB     0
fontName        BLOCK  8    ; MAIN, installed FNT basename padded with zero/space

    ENDS
io_vars IO_VARIABLES = 0EFA0h
biosRawZTarget = io_vars+IO_VARIABLES
RAMFOS_PAGE_STATE = biosRawZTarget+2  ; MAIN: 0 — первый вызов, 1 — окно установлено, FFh — отказ
RAMFOS_BYTE_READ_VECTOR  = 0F836h
RAMFOS_BYTE_WRITE_VECTOR = 0F839h
    ASSERT RAMFOS_PAGE_STATE < 0F000h

; Страница ДОЗУ 0 / DOS
DOS_BANK_PAGE        = 1                          ; Логический FAR ID физической страницы 0
FONT_CONFIG_CTRL_MXOS = 5
FONT_CONFIG_CTRL_MON2 = 4
FONT_CONFIG_KEEP_RF   = 7                          ; CtrlRF с сохранением действующего шрифта.
    INCLUDE "../ctrl/rf-abi.inc"
FONT_CONFIG_CTRL_RF   = 6
FONT_CONFIG_RAMFOS   = 3                          ; Временный системный FNT для профиля RAMFOS.
DOS_BANK_DATA_ADDR   = 08700h
DOS_BANK_DATA_SIZE   = 08B00h-DOS_BANK_DATA_ADDR
PRESSURE_PATH_BYTES  = 32
    ASSERT DOS_BANK_DATA_SIZE >= 2*512
DOS_BANK_OBJECT_ADDR = 08E00h
DOS_BANK_PATH_ADDR   = 08E80h
DOS_BANK_CODE_ADDR   = 00100h
DOS_BIOS_VECTORS_ADDR  = 00000h                    ; Эталон таблиц BIOS MAIN, до кода банка DOS
DOS_BIOS_VECTORS_SIZE  = DOS_BANK_CODE_ADDR-DOS_BIOS_VECTORS_ADDR
DOS_RAMFOS_HIGH = DOS_BIOS_VECTORS_ADDR
DOS_RAMFOS_LOW  = DOS_RAMFOS_HIGH+060h
profile_keyLocks     = 0C879h
profile_storeLocks   = 0C87Dh
profile_storeKey     = 0C881h
profile_keyPair      = 0C885h
profile_storeKeyPair = 0C889h
profile_beepFreq     = 0C88Dh
profile_storeFreq    = 0C891h
profile_storeOldSP   = 0C895h
PROFILE_VECTOR_BYTES = profile_storeOldSP+4-0C800h
    ASSERT DOS_RAMFOS_LOW+PROFILE_VECTOR_BYTES <= DOS_BANK_CODE_ADDR

DOS_FONT_TABLE_PATH   = 093C0h
DOS_BANK_COMPAT_ADDR  = 093DFh
DOS_DRIVER_REGISTRY   = 08F00h                                       ; 8 записей по DRIVER_RECORD_SIZE
DOS_DRIVER_IMAGE      = 09180h                                       ; сохранённая служба H:, без инициализатора
DOS_RESIDENT_WORK     = 09B00h                                       ; Переменные резидентов и менеджеров памяти DOS.
DOS_MAIN_PROFILE_ADDR = 09D00h                                       ; Защищённый эталон участков верхней MAIN.
DOS_MAIN_PROFILE_SIZE = 231
DOS_LAUNCH_FONT_SIZE  = 195
DOS_LAUNCH_FONT_ADDR  = DOS_BANK_DATA_ADDR-DOS_LAUNCH_FONT_SIZE
; Внутренние операции загрузчика перед передачей управления программе.
MEM_OP_RUN_CLAIM    = 21  ; Внутренняя заявка RUN до загрузки образа.
FONT_CONFIG_FAST    = 9   ; Запросить быстрый движок текущего семейства.
FONT_CONFIG_FREE    = 10  ; Освободить нижние таблицы шрифта.
FONT_CONFIG_FIT     = 11  ; HL = требуемая исключающая граница MAIN.
FONT_CONFIG_RESTORE = 12  ; D = сохранённый выбор семейства или исходный описатель.
DOS_VARIABLES_ADDR    = DOS_MAIN_PROFILE_ADDR+DOS_MAIN_PROFILE_SIZE
DOS_CLI_ENV_PATH      = DOS_VARIABLES_ADDR+208
DOS_ARENA_START       = DOS_CLI_ENV_PATH+MAX_PATH        ; Нижняя граница DLL, установщиков и буфера BAT
DOS_FLOPPY_ADDR       = DOS_ARENA_START                  ; База службы дисковода при загрузке с дискеты MX
DOS_BANK_DRIVER_ADDR  = (DOS_ARENA_START+255) & 0FF00h   ; Стандартная база прикладной DOS DLL
DOS_REQUEST_SCRATCH  = 09AC0h
DOS_CLI_PATH1        = 09A40h
DOS_CLI_PATH2        = 0CB80h
DOS_PARTIAL_RECORD   = 09A00h

; Зарезервированный слот физического драйвера в основной памяти
MEM_IO_SYSTEM     = 0F6C0h           ; EXEC/DOS: локальные службы C:
MEM_IO_CHECKED    = MEM_IO_SYSTEM+3
MEM_IO_CHECKSUM   = MEM_IO_SYSTEM+6
LOCAL_DRIVER_ADDR = 0F9C0h
LOCAL_DRIVER_END  = 0FC00h
LOCAL_BLOCK_ENTRY = 0F5C0h
MEM_RAM_SPAN      = 0F5F3h

MEM_IMAGE_LOCAL_START     = 0F1C0h                  ; Подготовка CPM32 и пакетного обмена
MEM_COPY_PREPARE_ENTRY    = 0F1C0h                  ; CPM32: подготовка общего окна и локальных параметров
MEM_BATCH_ENTRY           = 0F1C3h                  ; Пакет физических секторов в странице клиента
MEM_MAIN_IO_BRIDGE        = 0F240h                  ; JMP в аппаратную часть BIOS; цель задаёт сборщик
MEM_QUEUE_WORK_ENTRY      = 0F310h                  ; Локальная работа callback очереди
MEM_COPY_BYTES_ENTRY      = 0F335h
MEM_COPY_QUADS_ENTRY      = 0F360h
MEM_COPY_STATE            = 0F377h                  ; SP и остаток CPM32, 3 байта
MEM_EXTENSION_ENTRY       = 0F3F8h
MEM_COPY_SELECT_ADDR      = MEM_EXTENSION_ENTRY+3
MEM_BIOS_ROUTE            = MEM_EXTENSION_ENTRY+6
MEM_BIOS_RESULT           = MEM_EXTENSION_ENTRY+9
MEM_MOVE_SELECT_ADDR      = MEM_EXTENSION_ENTRY+12
MEM_SCALAR_RETURN_ENTRY   = MEM_EXTENSION_ENTRY+15  ; Возврат COMMAND GET/PUT без чужого стека
MEM_LOCAL_CHECKED         = 0F62Eh                  ; MAIN: локальный проверяющий цикл BIOS
MEM_CALL_PACKET_ENTRY     = 0F630h
MEM_NATIVE_CALL           = 0F640h
MEM_BANK_KIND             = 0F642h
MEM_LOCAL_SYSTEM          = 0F643h
MEM_LOCAL_INFO_ADDR       = 0F645h                  ; Внутренний обработчик общего образа MEM
MEM_RUNTIME_REVISION_ADDR = 0F658h                  ; Word: версия установленного транспорта
MEM_NEAR_COPY             = 0F67Ah                  ; Слово прежней регистрации в шаблоне. F86Fh вызывает moveCore напрямую.
MAIN_COMMAND_ADDR         = bios_upper.commandLine
MAIN_RAW_INFO             = bios_upper.rawInfo
MAIN_RAW_LEASE            = bios_upper.rawLease     ; диск+1, ёмкость word, последнее A/CF, признак результата
MEM_BANK_CLIENT_START     = 0F800h                  ; В DOS/EXEC перед публичной таблицей находится частный код клиента
MEM_TEXT_ENTRY            = 0F8BEh                  ; TEXT расположен после публичного клиента
MEM_SCOPE_ENTRY           = 0F993h                  ; Internal DOS callback in the controller bank
MEM_ROUTE_STATE           = 0F4E6h                  ; scoped DLL handle, entry, bank and owner
MEM_QUEUE_HOOK            = MEM_ROUTE_STATE+6       ; local callback, followed by its gate

MEM_DATA_START = MEM_DATA_LIMIT  ; DATA: постоянная команда и хвост CPM32

MEM_EXEC_READY      = 0FFBFh                                                        ; Признак установленной локальной службы memcpy
BAT_FRAME_SIZE      = 29
BAT_MAX_DEPTH       = 8
BAT_READ_SIZE       = 128
BAT_BUFFER_SIZE     = BAT_FRAME_SIZE * BAT_MAX_DEPTH + FILE_HANDLE + BAT_READ_SIZE
DOS_BAT_BASE        = DOS_CLI_PATH2 - BAT_BUFFER_SIZE
DOS_ARENA_WORK_SIZE = 0270h                        ; Рабочие переменные файлового ядра, вне арены.
DOS_ARENA_WORK      = DOS_BAT_BASE - DOS_ARENA_WORK_SIZE
DOS_FONT_ORIGINAL     = DOS_ARENA_WORK-14 ; Том, родитель и исходное имя 8.3.
DOS_BANK_MODULE_END = DOS_FONT_ORIGINAL
DOS_BANK_DRIVER_END = DOS_BANK_MODULE_END
    IFDEF DOS_REFERENCE_BUILD
DOS_BANK_CACHE_TABLE = 0B000h
    ELSE
DOS_BANK_CACHE_TABLE = 0CC00h
    ENDIF
DOS_BANK_CACHE_ADDR    = 0CE00h
DOS_BANK_PARTIAL_ADDR  = 09400h
DOS_VERIFY_BUFFER      = 09600h        ; Локальная проверка 256-байтного блока в банке DOS
DOS_IO_BATCH_ADDR      = 09700h        ; Пакет LBA и временный курсор потока, до 160 байт
DOS_APP_FRAMES         = 097B0h        ; APP_MAX_DEPTH records of 9 bytes
DOS_CACHE_BOOT_ADDR    = 09800h
DOS_PARTIAL_SIZE       = 512
DOS_IMAGE_CONTEXT_ADDR = 08B82h        ; Saved descriptor/header/directory, 83 bytes
DOS_IMAGE_HEADER_ADDR  = 08BD5h        ; Текущий заголовок v2/v3, до 40 байт
DOS_FONT_STATE_ADDR    = 08D40h        ; Профиль FONT и контекст восстановления, 170 байт.
DOS_MODULE_GUARD_ADDR  = 08DE9h        ; Owner-subtree preflight set, 9 bytes
DOS_BANK_CMD_ADDR      = 08B00h
DOS_RUN_ARGS           = DOS_BANK_CMD_ADDR ; Строка текущего RUN в банке DOS сохраняется при FILEHANDLE READ/CLOSE.
MEM_ALLOC_TABLE        = 08C00h        ; 32 записи по 6 байт, только банк DOS
MODULE_TABLE           = 08CC0h        ; MODULE_MAX записей по MODULE_RECORD_SIZE, только DOS
DOS_BANK_STACK_BOTTOM  = 0EE00h
BANK_MOVE_BACKWARD     = 0EFA0h                        ; Развёртка MOVE непосредственно перед клавиатурой
DOS_BANK_STACK_TOP     = BANK_MOVE_BACKWARD

; Основная память / BIOS и временная основная сборка DOS.
; Границы STD по мапперу MMX: вся верхняя страница 4 КБ — устройства.
STD_IO_ADDR   = 0F000h
STD_KEYB_ADDR = 0F800h

; Дисковый кэш принадлежит DOS. Файловые вызовы допустимы только в MX.
    IFNDEF FAT_CACHE_ADDR
FAT_CACHE_ADDR = 09000h  ; Вспомогательная линковочная сборка DOS в main
    ENDIF
    IFNDEF FAT_CACHE_SIZE
FAT_CACHE_SIZE = 8192  ; единый пул метаданных всех дисков, без неполного сектора
    ENDIF
CACHE_GRANULES     = FAT_CACHE_SIZE / 128
FAT_CACHE_CAPACITY = FAT_CACHE_SIZE / SECTOR_SIZE  ; сколько секторов вмещается в кэш
    ASSERT FAT_CACHE_CAPACITY > 0 && FAT_CACHE_CAPACITY <= 255
    ASSERT FAT_CACHE_SIZE % SECTOR_SIZE == 0
    ASSERT FAT_CACHE_ADDR % SECTOR_SIZE == 0
    ASSERT FAT_CACHE_ADDR + FAT_CACHE_SIZE <= 10000h

    IFDEF BANKED_DOS_BUILD
BAT_BUFFER = DOS_BAT_BASE
    ELSE
BAT_BUFFER = 0000h  ; Только линковочная основная сборка.
    ENDIF
BAT_HANDLE  = BAT_BUFFER + BAT_FRAME_SIZE * BAT_MAX_DEPTH
BAT_INPUT   = BAT_HANDLE + FILE_HANDLE
BAT_COMMAND = DOS_BANK_DATA_ADDR + DOS_BANK_DATA_SIZE - MAX_PATH

; Резидент RAMDISK.COM делит окно расширений с FLASHSYS.COM.
RAMD_RESIDENT_ADDR = 0F740h  ; Только исторический RAMD; штатная сборка его не устанавливает

SYSTEM_DRIVER_CAPACITY = 012Dh          ; 301 Б: максимальный FlashSys (READ_MODE=3, с пакетом CPM16).
DISK_DRIVER_ADDR    = 0E800h            ; E800h-E9FFh, вне системного хвоста
NC_LOAD_ADDR        = 00000h            ; NC — обычная программа с собственными буферами
SYSTEM_PROGRAM_ADDR = 0E500h            ; Временные верхние утилиты; RUN здесь не резидентен
SYSTEM_PROGRAM_END  = 0EB00h
DOS_END_MAX         = DISK_DRIVER_ADDR  ; Далее отдельный резерв физического драйвера

; Резидентный принимающий адаптер банковых вызовов BIOS и его отдельный стек.
; Используются после установки общего транспорта; публичный вход — F860h.
BIOS_TEMP_BUFFER       = bios_upper-272                         ; Общая scratch-область MAIN, один синхронный вызов
BIOS_TEMP_BUFFER_END   = bios_upper
BIOS_TEMP_BUFFER_SIZE  = BIOS_TEMP_BUFFER_END-BIOS_TEMP_BUFFER
BIOS_DISK_BUFFER       = BIOS_TEMP_BUFFER                       ; Первые 256 байт: сектор A:
BIOS_DISK_BUFFER_END   = BIOS_DISK_BUFFER+256
BIOS_IO_ADDR           = 0F000h
; Нижнюю границу общей области Ctrl и FNT задаёт biosLowEnd при линковке.
FONT_ARENA_END         = mx_vars
RUN_WORKSPACE_SIZE     = 53                          ; Продолжение между драйвером C: и Ctrl.
    ASSERT RUN_WORKSPACE_SIZE >= MX_REGS+32+1         ; Пакет, окно и цвет при файловом вызове CtrlRF.
RUN_STD_HANDOFF        = RAMFOS_PAGE_STATE+1
ramfosCompatEntry      = RUN_STD_HANDOFF
FONT_SWITCH_CAPACITY        = 01500h                    ; 13 страниц кода, 8 страниц PF.
FONT_PROFILE_RF_LIMIT  = 0A00h                     ; Буфер для кода и верхних таблиц SmallRF.
CTRL_RF_MAP            = (FONT_ARENA_END-7*256) & 0FF00h

GLYPH_CACHE_START      = bios_upper.cacheStart
GLYPH_CACHE_INVALID    = bios_upper.cacheInvalid
GLYPH_CACHE_END        = FONT_ARENA_END
GLYPH_CACHE_LIMIT      = bios_upper.cacheLimit
GLYPH_CACHE_ENTRIES    = bios_upper.cacheEntries
GLYPH_CACHE_EPOCH      = bios_upper.cacheEpoch
BIOS_BANK_GATE_ADDR    = 0F000h
BIOS_BANK_KEY_CLOCK_INIT = BIOS_BANK_GATE_ADDR+6
BIOS_BANK_PRINT_HEX_BYTE = BIOS_BANK_GATE_ADDR+17h
BIOS_BANK_PRINT_HEX_WORD = BIOS_BANK_GATE_ADDR+1Ah
BIOS_BANK_GATE_END     = MEM_IMAGE_LOCAL_START
BIOS_BANK_IO_ADDR      = 0F240h
BIOS_BANK_IO_BUFFER    = BIOS_TEMP_BUFFER                       ; Пачки текста/UI: 256 байт + 5 защиты
BIOS_BANK_STACK_BOTTOM = BIOS_TEMP_BUFFER-256
    ASSERT mx_vars+MON2_VARIABLES <= BIOS_BANK_STACK_BOTTOM
BIOS_BANK_STACK_TOP    = BIOS_TEMP_BUFFER

    IFDEF BANKED_DOS_BUILD
DOS_CODE_START = DOS_BANK_CODE_ADDR
; Первая область после образа занята переменными DOS.
DOS_CODE_END_MAX = DOS_BANK_DATA_ADDR
    ELSE
DOS_CODE_START   = DOS_ENTRY_BASE  ; Линковочный образ, не исполняется в main.
DOS_CODE_END_MAX = 09000h
    ENDIF

STACK_BOTTOM  = MEM_IO_SYSTEM
STACK_ADDR    = 0F800h
MON2_STACK    = mon2_vars
NC_STATE_ADDR = 0FFB0h  ; 12 байт; FFBEh — детектор, FFBFh — метка FORMAT

;-----------------------------------------------------------------------
; Статические проверки
;-----------------------------------------------------------------------

    ASSERT DOS_BANK_DATA_ADDR >= DOS_CODE_START
    ASSERT DOS_BANK_DATA_ADDR+DOS_BANK_DATA_SIZE <= DOS_BANK_COMPAT_ADDR
    ASSERT DOS_BANK_OBJECT_ADDR+FILE_HANDLE <= DOS_BANK_PATH_ADDR
    ASSERT DOS_BANK_CODE_ADDR == 00100h
    ASSERT DOS_BANK_PATH_ADDR+MAX_PATH <= DOS_DRIVER_REGISTRY
    ASSERT MEM_ALLOC_TABLE+MEM_ALLOC_RECORDS*6 <= MODULE_TABLE
    ASSERT MODULE_TABLE+MODULE_MAX*MODULE_RECORD_SIZE <= DOS_BANK_OBJECT_ADDR
    ASSERT DOS_BANK_COMPAT_ADDR+MON2_VARIABLES <= DOS_BANK_DRIVER_ADDR
    ASSERT DOS_BANK_CMD_ADDR+CMD_LINE_SIZE <= DOS_BANK_COMPAT_ADDR
    ASSERT CACHE_GRANULES <= 64
    ASSERT (CACHE_GRANULES & (CACHE_GRANULES-1)) == 0
    IFNDEF DOS_REFERENCE_BUILD
    ASSERT DOS_BANK_CACHE_TABLE+CACHE_GRANULES*8 <= DOS_BANK_CACHE_ADDR
    ENDIF
    IFDEF BANKED_DOS_BUILD
    ASSERT BAT_INPUT+BAT_READ_SIZE == DOS_CLI_PATH2
    ASSERT DOS_CLI_PATH2+MAX_PATH <= DOS_BANK_CACHE_TABLE
    ENDIF
    ASSERT DOS_BANK_CACHE_ADDR+FAT_CACHE_SIZE <= DOS_BANK_STACK_BOTTOM
    ASSERT DOS_PARTIAL_RECORD+8 <= DOS_ARENA_START
    ASSERT DOS_BANK_PARTIAL_ADDR+DOS_PARTIAL_SIZE <= DOS_VERIFY_BUFFER
    ASSERT DOS_VERIFY_BUFFER+256 <= DOS_CACHE_BOOT_ADDR
    ASSERT DOS_CACHE_BOOT_ADDR+512 <= DOS_MAIN_PROFILE_ADDR
    ASSERT DOS_BANK_DRIVER_END <= 0D800h
    ASSERT DOS_DRIVER_REGISTRY+8*DRIVER_RECORD_SIZE <= DOS_DRIVER_IMAGE
    ASSERT DOS_BANK_CMD_ADDR+CMD_LINE_SIZE <= MEM_ALLOC_TABLE
    ASSERT DOS_BANK_CMD_ADDR+CMD_LINE_SIZE <= DOS_BANK_STACK_BOTTOM
    ASSERT DOS_BANK_STACK_BOTTOM < DOS_BANK_STACK_TOP
    ASSERT DOS_BANK_STACK_TOP-DOS_BANK_STACK_BOTTOM == 416
    ASSERT BIOS_DISK_BUFFER_END <= BIOS_TEMP_BUFFER_END
    ASSERT BIOS_TEMP_BUFFER_SIZE == 272
    ASSERT BIOS_BANK_STACK_TOP == BIOS_TEMP_BUFFER
    ASSERT BIOS_BANK_IO_BUFFER+261 <= BIOS_TEMP_BUFFER_END
    IFNDEF FONT_BENCH_MAIN
    ASSERT FONT_ARENA_END == FONT_ENGINE_END
    ENDIF
    ASSERT FONT_ARENA_END <= BIOS_BANK_STACK_BOTTOM
    ASSERT SYSTEM_PROGRAM_END <= MEM_IO_SYSTEM
    ASSERT CMD_LINE + CMD_LINE_SIZE <= MAIN_RAW_INFO
    ASSERT MEM_BANK_CLIENT_START + 060h == mx_callPacket
    ASSERT mx_setMemTop+3 <= MEM_TEXT_ENTRY
    ASSERT LOCAL_DRIVER_END <= 0FC00h
    ASSERT RAMD_RESIDENT_ADDR + 00C0h <= MEM_BANK_CLIENT_START
    ASSERT BIOS_BANK_IO_BUFFER+261 <= MAIN_COMMAND_ADDR
    ASSERT MAIN_RAW_INFO + 64 <= MAIN_RAW_LEASE
    ASSERT bios_upper + BIOS_UPPER_VARIABLES <= io_vars
    ASSERT DOS_CACHE_BOOT_ADDR+512 <= DOS_PARTIAL_RECORD
    ASSERT DOS_DRIVER_REGISTRY + 8*DRIVER_RECORD_SIZE <= DOS_BANK_DRIVER_ADDR
    ASSERT DOS_DRIVER_IMAGE + LOCAL_DRIVER_END-LOCAL_DRIVER_ADDR <= DOS_FONT_TABLE_PATH
    ASSERT DOS_FONT_TABLE_PATH+FONT_PRESET_PATH_SIZE-1 <= DOS_BANK_COMPAT_ADDR
    ASSERT FAT_CACHE_ADDR + FAT_CACHE_SIZE <= 0FF00h
    ASSERT CMD_LINE_SIZE == 130
    ASSERT LEGACY_APP_MEMORY_END <= APP_MEMORY_END && APP_MEMORY_END <= STACK_BOTTOM
    ASSERT STACK_BOTTOM < STACK_ADDR && STACK_ADDR == 0F800h
    ASSERT MON2_MEMORY_END < MON2_STACK && MON2_STACK+MON2_VARIABLES == APP_MEMORY_END
    ASSERT DOS_END_MAX <= STD_IO_ADDR
    IFNDEF FONT_SPLIT
    ASSERT FONT_ADDR + FONT_BYTES <= BIOS_BANK_STACK_BOTTOM
    ENDIF

    ENDIF
