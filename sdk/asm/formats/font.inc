; MXOS
; Формат и входы сменного шрифтового движка.

    IFNDEF MXOS_FORMAT_FONT_INC
    DEFINE MXOS_FORMAT_FONT_INC

    INCLUDE "image.inc"

; Входы к переменным действующего профиля. Сохраняют флаги и прочие регистры.
profile_cursorWord   = 0C85Dh
profile_storeCursor  = 0C861h
profile_cursorRow    = 0C865h
profile_cursorColumn = 0C869h
profile_storeColumn  = 0C86Dh
profile_inverseByte  = 0C871h
profile_inverseWord  = 0C875h

; База автономного FNT1 для загрузки и потолок арены. DLL получает базу при установке.
    IFDEF FONT_BENCH_MAIN
; Compile the very same public engines into the FontBen MAIN DLL arena.
FONT_ENGINE_BASE = 02000h
FONT_ENGINE_END  = 04880h
    ELSE
FONT_ENGINE_BASE = 0D800h
FONT_ENGINE_END  = 0EC80h
    ENDIF
; Опубликованные BIOS входы доступны во всех режимах. Внутренний
; заголовок модуля имеет те же смещения от его фактической базы.
FONT_BIOS_VECTORS = 0C500h
FONT_BIOS_READ_GLYPH = FONT_BIOS_VECTORS+51
FONT_PRESET_RF_FLAG = 51        ; Байт выбора RF в ядрах 6×10 FNP2.
    IFDEF FONT_SPLIT
FONT_VECTOR_TABLE = ENGINE_LINK_ORIGIN
    ELSE
    IFDEF FONT_MODULE
FONT_VECTOR_TABLE = FONT_ENGINE_BASE
    ELSE
    IFDEF FONT_BENCH_MAIN
FONT_VECTOR_TABLE = FONT_ENGINE_BASE
    ELSE
FONT_VECTOR_TABLE = FONT_BIOS_VECTORS
    ENDIF
    ENDIF
    ENDIF
FONT_ENGINE_INIT     = FONT_VECTOR_TABLE
FONT_ENGINE_CHAR     = FONT_VECTOR_TABLE+3
FONT_ENGINE_RAW      = FONT_VECTOR_TABLE+6
FONT_ENGINE_Z        = FONT_VECTOR_TABLE+9
FONT_ENGINE_RAWZ     = FONT_VECTOR_TABLE+12
FONT_ENGINE_LIM      = FONT_VECTOR_TABLE+15
FONT_ENGINE_ENCODING = FONT_VECTOR_TABLE+18  ; D812h: A=0 KOI8, A!=0 KOI7; AF/BC/DE/HL preserved; idempotent, physical bitmap/index swap
FONT_ENGINE_SCALAR   = FONT_VECTOR_TABLE+21
FONT_ENGINE_SERVICE  = FONT_VECTOR_TABLE+24
FONT_ENGINE_PSEUDO   = FONT_VECTOR_TABLE+27
FONT_ENGINE_TEXT_EXT = FONT_VECTOR_TABLE+30  ; DW FONT_ENGINE_TEXT_LIM для ограниченных строк, 0 у прежних FNT1
; FNT1: +5 cell width, +6 height, +7 renderer kind:
; 0 Rotate, 1 Packed6K, 2 Fast12K, 3 Compact 6×8, 4 Fast8, 5 Packed 4×8.
; Kind identifies the engine, independently of imported glyphs/file names.
FONT_ENGINE_HEADER        = FONT_VECTOR_TABLE+32
FONT_ENGINE_TEXT_LIM      = FONT_VECTOR_TABLE+48  ; HL=текст с управлением, BC=длина, HL=конец
FONT_ENGINE_VERSION       = 3
FONT_FORMAT_4_PACKED      = 5                    ; Дублированные полубайты, постраничная таблица
FONT_FORMAT_GRAPH8        = 6                    ; Fast8 variant with exact two-pixel cursor coordinates
FONT_FORMAT_GRAPH8_PACKED = 7                    ; three pagesets of rotated bytes
FONT_FORMAT_GRAPH8_FULL   = 8                    ; six pagesets of separated bitmap parts
FONT_FORMAT_4_COMPACT     = 9                    ; Два соседних кода в каждой восьмибайтной записи
FONT_FORMAT_4_FAST        = 10                   ; Верхняя таблица старших полубайтов и нижняя таблица младших
FONT_FORMAT_KOI7          = 11                   ; KOI-7R: RotateK7, PackedK7, HybridK7, FastK7
    IFDEF FONT_BENCH_MAIN
    IFDEF FONT_BENCH_INLINE_RASTER
    DEFINE FONT_ADDR fontData
    ELSE
FONT_ADDR = 04000h
    ENDIF
    ELSE
    IFDEF SPLIT_PAGES_BASE
FONT_ADDR = SPLIT_PAGES_BASE
    ELSE
FONT_ADDR = 0E400h  ; Полный построчный шрифт, восемь страниц по 256 байт
    ENDIF
    ENDIF
FONT_BYTES           = 00800h
FONT_PRERENDER_BYTES = 02800h  ; Три сдвинутые фазы 6x8 для 256 кодов
FONT_RENDER_QUERY    = 0
FONT_RENDER_BUILD    = 1
FONT_RENDER_DISABLE  = 2

; Дисковый описатель FNP2. Все смещения отсчитываются от тела контейнера v2.
FONT_PRESET_LIBRARY   = 4       ; 8+3 байта имени соседней DLL
FONT_STAGE_CAPACITY   = 01600h  ; Рабочий комплект FONT (код, выравнивание, страницы).
FONT_PRESET_OFFSET    = 15      ; DW, физическая база верхних таблиц
FONT_PRESET_BYTES     = 17      ; DW, размер готовых верхних таблиц
FONT_PRESET_LAYOUT    = 19      ; DB, старший бит выбирает источник RAMFOS
FONT_PRESET_PATH      = 20      ; ASCIIZ относительно каталога описателя
FONT_PRESET_PATH_SIZE = 32
FONT_PRESET_SIZE      = FONT_PRESET_PATH+FONT_PRESET_PATH_SIZE
FONT_IMAGE_HEADER_SIZE = IMAGE_HEADER_SIZE

    ENDIF
