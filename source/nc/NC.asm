;----------------------------------------------------------------------------

; MXOS - Файловый менеджер NC.COM

;

; 2013-12-18 Дизассемблировано и доработано vinxru

; 2022-01-31 Доработано SpaceEngineer

;----------------------------------------------------------------------------



    INCLUDE "../common/system.inc"
    INCLUDE "../common/versions/nc.inc"
    INCLUDE "../common/panel-view-abi.inc"

    IFNDEF NC_BANKED
NC_BANKED = 0
    ENDIF
    IF NC_BANKED
NC_CATALOG_SLOTS = 24
NC_TOOLBAR_SNAPSHOTS = 2
IMAGE_FLAGS      = IMAGE_FLAG_BANK
    INCLUDE "bank-api.inc"
    INCLUDE "bank-bindings.inc"
    ELSE
NC_CATALOG_SLOTS = 12
IMAGE_FLAGS      = IMAGE_FLAG_MAIN
    IFNDEF NC_TOOLBAR_SNAPSHOTS
NC_TOOLBAR_SNAPSHOTS = 1
    ENDIF
    ASSERT NC_TOOLBAR_SNAPSHOTS >= 0 && NC_TOOLBAR_SNAPSHOTS <= 2
    ENDIF

    INCLUDE "../../sdk/asm/lib/ui.inc"



    IF NC_BANKED
    ORG 00100h
    jp ncBankEntry
    ASSERT $ == NC_PICK_SERVICE
    jp ncPickService
    ELSE
    ORG NC_LOAD_ADDR
    ENDIF



; Список файлов на всю высоту панелей

    IFNDEF FULL_PANELS

FULL_PANELS = 0

    ENDIF



; 1: цветная битмап-прокрутка, 0: печать всех имён.

    IFNDEF NC_BITMAP_SCROLL

NC_BITMAP_SCROLL = 1

    ENDIF

    ASSERT NC_BITMAP_SCROLL == 0 || NC_BITMAP_SCROLL == 1

    IFNDEF NC_FILE_COLORS

NC_FILE_COLORS = ENABLE_COLOR

    ENDIF

    ASSERT NC_FILE_COLORS == 0 || NC_FILE_COLORS == 1

    ASSERT NC_FILE_COLORS == 0 || ENABLE_COLOR



    INCLUDE "style.inc"

    INCLUDE "start.inc"     ; Продолжается в main

    INCLUDE "main.inc"

    INCLUDE "selFileToCmdLine.inc"

    INCLUDE "butF4.inc"

    INCLUDE "directories.inc"

    INCLUDE "dirty.inc"

    INCLUDE "butEnter.inc"

    INCLUDE "saveLoadState.inc"

    INCLUDE "config.inc"

    INCLUDE "drawWindow.inc"

    INCLUDE "dialogBitmap.inc"

    INCLUDE "printStringInv.inc"

    INCLUDE "inputForCopyMove.inc"

    INCLUDE "printSelDrive.inc"

    INCLUDE "butF7.inc"

    INCLUDE "butF6.inc"

    INCLUDE "butF5.inc"

    INCLUDE "copyFileInt.inc"

    INCLUDE "fileops.inc"

    INCLUDE "directorySize.inc"

    INCLUDE "overwrite.inc"


    INCLUDE "../../sdk/asm/lib/errors.inc"




    INCLUDE "butF8.inc"

    INCLUDE "butF2.inc"

    INCLUDE "butTab.inc"

    INCLUDE "butF3.inc"

    INCLUDE "butArrows.inc"

    INCLUDE "clearCmdLine.inc"    ; Продолжается в printSpaces

    INCLUDE "printSpaces.inc"

    INCLUDE "drawCursor.inc"

    INCLUDE "keepCursorForKey.inc"

    INCLUDE "printInfoLine.inc"


    IF NC_BANKED
    INCLUDE "bank-graphics.inc"
    ELSE
    DEFINE UI_PIXEL_RECT

    DEFINE UI_BYTE_RECT

    DEFINE UI_BITMAP

    DEFINE UI_TEXT_RECT
    IF NC_BITMAP_SCROLL



    IF NC_FILE_COLORS

    DEFINE UI_TEXT_RECT_COLORS

    ENDIF

    ENDIF

    DEFINE UI_MODAL_BORDER

    INCLUDE "bios-imports.inc"
    DEFINE UI_BIOS_COPY_RECT
    DEFINE UI_IMPLEMENTATION

    INCLUDE "../../sdk/asm/lib/ui.inc"


    UNDEFINE UI_PIXEL_RECT

    UNDEFINE UI_BYTE_RECT

    UNDEFINE UI_BITMAP

    IF NC_BITMAP_SCROLL

    UNDEFINE UI_TEXT_RECT

    IF NC_FILE_COLORS

    UNDEFINE UI_TEXT_RECT_COLORS

    ENDIF

    ENDIF

    ENDIF

inverseRect = uiInverseRect

    INCLUDE "getSelectedFile.inc"

    INCLUDE "loadAndPrint.inc"

    INCLUDE "fullRedraw.inc"

    INCLUDE "loadFiles.inc"

    INCLUDE "catalogCache.inc"
    INCLUDE "catalog-arena.inc"

    INCLUDE "sort.inc"

    INCLUDE "sortDialog.inc"

    INCLUDE "printInfoPanel.inc"

    INCLUDE "printFilePanel.inc"

    IF NC_BITMAP_SCROLL

    INCLUDE "scrollBitmap.inc"

    ENDIF

    INCLUDE "printCurDrive.inc"

    INCLUDE "rwBytePanel.inc"

    INCLUDE "printFileName.inc"

    INCLUDE "printString2.inc"

    INCLUDE "setCursorPosPanel.inc"

    INCLUDE "draw.inc"



    INCLUDE "../common/compactName.inc"

    INCLUDE "input.inc"

    INCLUDE "shift.inc"

    INCLUDE "colors.inc"

    IF NC_FILE_COLORS

    INCLUDE "fileColors.inc"

    ENDIF



    MODULE ncMath

    DEFINE MATH_DIV2

    DEFINE MATH_DIV

    DEFINE MATH_MUL

    INCLUDE "../../sdk/asm/lib/math.inc"

    ENDMODULE



    IF NC_BANKED
    INCLUDE "bank-runtime.inc"
    ELSE
    INCLUDE "memory.inc"
ncKeyScan:
    MXOS_CALL_REGS MXOS_BIOS_KEY_SCAN
    ret
ncDiskDriver:
    MXOS_CALL_REGS MXOS_BIOS_DISK_DRIVER
    ret
    ENDIF

    MODULE nativeMath
    DEFINE MATH_SUB
    INCLUDE "../../sdk/asm/lib/math.inc"
    ENDMODULE
    MODULE ncStrings
    INCLUDE "../common/strcmp.inc"
    ENDMODULE

    INCLUDE "../../sdk/asm/lib/ui-text-align.inc"
    INCLUDE "align.inc"
    IF NC_BANKED
    DEFINE UI_BUTTON_COLOR ncWidgetColor
    DEFINE UI_BUTTON_CURSOR ncWidgetCursor
    DEFINE UI_BUTTON_PRINT ncWidgetPrint
    DEFINE UI_BUTTON_FILL ncWidgetFill
    DEFINE UI_BUTTON_FRAME ncWidgetFrame
    DEFINE UI_BUTTON_AFTER_DRAW ncWidgetAfterDraw
    DEFINE UI_MODAL_SNAPSHOT ncWidgetSnapshot
    DEFINE UI_MODAL_BUTTON_DRAW ncWidgetButton
    DEFINE UI_MODAL_DRAW ncWidgetDraw
    DEFINE UI_MODAL_CURSOR ncWidgetCursor
    DEFINE UI_MODAL_PRINT ncWidgetPrint
    ELSE
    IF ENABLE_COLOR
    DEFINE UI_BUTTON_COLOR ncSetColor
    ENDIF
    DEFINE UI_MODAL_SNAPSHOT ncModalSnapshot
    DEFINE UI_MODAL_BUTTON_DRAW ncDrawButton
    ENDIF
    INCLUDE "../../sdk/asm/lib/ui-button.inc"
    DEFINE UI_MODAL_KEYS
    INCLUDE "../../sdk/asm/lib/ui-modal.inc"
    INCLUDE "modal.inc"
    DEFINE FILE_IO_EXTERNAL_HANDLE
    INCLUDE "../../sdk/asm/lib/file-io.inc"
    UNDEFINE FILE_IO_EXTERNAL_HANDLE
    IF !NC_BANKED
    INCLUDE "../../sdk/asm/lib/ui-scrollbar.inc"
    ENDIF
    IF NC_BANKED
    DEFINE UI_HELP_HANDLE ncGfxHandle
    DEFINE UI_HELP_REGS ncGfxRegisters
    DEFINE UI_HELP_BANK ncBankNumber
    DEFINE UI_HELP_PIXELS 0
    DEFINE UI_HELP_KEY uiModalGetch
    INCLUDE "../../sdk/asm/lib/ui-bank-help.inc"
    ELSE
    DEFINE UI_HELP_OPEN ncModalOpen
    DEFINE UI_HELP_KEY uiModalGetch
    DEFINE UI_HELP_CLOSE ncDialogClose
    DEFINE UI_HELP_COLOR ncHelpColor
    DEFINE UI_HELP_BUFFER vars.pathArg
    DEFINE UI_HELP_EXTERNAL_BUFFERS
    INCLUDE "../../sdk/asm/lib/ui-help.inc"
    UNDEFINE UI_HELP_EXTERNAL_BUFFERS
    ASSERT MAX_PATH >= UI_HELP_BLOCK
    ENDIF
    INCLUDE "../../sdk/asm/lib/ui-help-load.inc"
    INCLUDE "help.inc"
    INCLUDE "layout.inc"
    IF NC_BITMAP_SCROLL || NC_BANKED
    DEFINE PANEL_VIEW_SCROLL
    ENDIF
    INCLUDE "../common/panel-view.inc"
    IF NC_BITMAP_SCROLL || NC_BANKED
    UNDEFINE PANEL_VIEW_SCROLL
    ENDIF
    INCLUDE "toolbar-text.inc"

    IF NC_BANKED
    INCLUDE "bank-toolbar.inc"
    ELSE
    INCLUDE "toolbar.inc"
    ENDIF



;---------------------------------------------------------------------------

; Константы и переменные

;---------------------------------------------------------------------------



aCommanderVer:      DB "Commander ",NC_VERSION
    IF NC_BANKED
                    DB " BANK"
    ENDIF
                    DB 0
aCommanderBuild:    DB "Commander ",NC_VERSION,'.',VERSION_REVISION,'.',VERSION_BUILD
    IF NC_BANKED
                    DB " BANK"
    ENDIF
                    DB 0

aCopyright:         DB "(C) Omsk/SPb 1992-2026",0

aFileProtected:     DB "System or read-only file",0

aChooseDrive:       DB "Choose drive",0

aDeleteFrom:        DB "Delete from A:",0

asc_DC17:           DB 8, ' ',8, 0



; Маркер пропущенных каталогов в заголовках и статусе, только для отображения.

; Например, '...' можно заменить на ' '. Длины вычисляются при сборке.

compactPathPrefix: DB ':',05Ch

pathOmissionMark:   DB '...'

PATH_OMISSION_LENGTH EQU $ - pathOmissionMark

                   DB 05Ch

PATH_PREFIX_LENGTH EQU $ - compactPathPrefix

PATH_RESERVED_LENGTH EQU 1 + PATH_PREFIX_LENGTH ; Ещё один знак — буква диска.

    ASSERT PATH_RESERVED_LENGTH + 12 <= 23     ; Полное имя FAT 8.3 в статусе.



aCopyFromTo:        DB "Copy from A: to",0

aCopyFailed:        DB "Copy failed",0

aFileAlreadyExists: DB "File already exists",0

aDeleteFailed:      DB "Delete failed",0

aCantRenameFile:    DB "Can",39,"t rename file!",0

aRenameOn:          DB "Rename on ",0

aMainRAM:           DB "bytes MAIN RAM",0

aMainFree:          DB "bytes MAIN max",0

aBankRAM:           DB "KiB BANK RAM",0

aBankPages:         DB "pages BANK RAM",0

aReservedPages:     DB "pages reserved",0

aFreePages:         DB "pages free",0

aDiskTotal:         DB "KiB total on ",0

aDiskFree:          DB "KiB free in ",0

aVolumeLabel:       DB "Label",0

aDiskDriver:        DB "Driver",0

aDiskTechnology:    DB "Type",0

aTypeROM:           DB "ROM",0

aTypeRAM:           DB "RAM",0

aTypeFlash:         DB "Flash",0
aTypeSystemFlash:       DB "MX System Flash",0
aTypeSystemRom:         DB "MX System ROM",0
aTypeVv55Flash:         DB "MX VV55 Flash",0
aTypeVv55Rom:           DB "MX VV55 ROM",0

aTypeSD:            DB "SD card",0
aTypeFloppy:        DB "Floppy",0

aDriverUnknown:     DB "n/a",0,0

aDrive:             DB "Drive ",0

aNotFormatted:      DB " ","is not formatted",0
aNoMedia:           DB "No media",0





aEditor:            DB BOOT_VOLUME_LETTER,':',05Ch,"DOS",05Ch,"EDIT_MN.COM -NC",0Dh      ; терминатором тут должно быть 0Dh



;-----------------------------------------------------------------------

; Описания окон





g_filePanel:

            G_WINDOW 0, 0, 4, 192, 226        ; 2, 0, 90h, 0E0h, 16h

            DB 0

g_fileDividers:

            G_LINE   0, 4, 208, 184           ; 1, 0D0h, 90h, 16h, 0Fh, 0F0h

            G_VLINE  0, 96, 7, 201            ; 3, ?, 9Ch, 0CDh, 80h

            DB 0



g_infoPanel:

            G_WINDOW 0, 0, 4, 192, 226        ; 2, 0, 90h, 0E0h, 16h

g_infoDividers:

            G_LINE   0, 4, 31, 184            ; 1, 1Fh, 90h, 16h, 0Fh, 0F0h

            G_LINE   0, 4, 104, 184

            G_LINE   0, 4, 140, 184

            G_LINE   0, 4, 204, 184

            DB 0



;-----------------------------------------------------------------------

; Размер буфера для листинга директории (штук дескрипторов файлов)



    IF FULL_PANELS

FILE_LIST_SIZE    = 40

    ELSE

FILE_LIST_SIZE    = 38

    ENDIF



;-----------------------------------------------------------------------

; Коодинаты элементов панелей от левого верхнего угла экрана

; x - пиксели / 2, y - пиксели; X кратен 4 для пакетной печати.



P_FILE_LIST_X1    = 4   ; Файловая таблица (2 колонки)

P_FILE_LIST_X2    = 52

    ASSERT (P_FILE_LIST_X1 & 3) == 0 && (P_FILE_LIST_X2 & 3) == 0

    ASSERT P_FILE_LIST_X1 * 2 + 12 * 6 <= 88

    ASSERT P_FILE_LIST_X2 * 2 + 12 * 6 <= 184



    IF FULL_PANELS

P_FILE_LIST_Y     = 12

    ELSE

P_FILE_LIST_Y     = 22

    ENDIF



P_FILE_LIST_H     = FILE_LIST_SIZE / 2  ; Высота файловой таблицы в строках

P_FILE_LIST_Y_MAX = P_FILE_LIST_H * 10 + P_FILE_LIST_Y



; Геометрия общей очистки хвостов и необязательной битмап-прокрутки.

SCROLL_TOP EQU P_FILE_LIST_Y - 8

SCROLL_BOTTOM EQU P_FILE_LIST_Y_MAX - 8

SCROLL_HEIGHT EQU P_FILE_LIST_H * 10

SCROLL_LEFT EQU 90h + P_FILE_LIST_X1 * 2 / 8

SCROLL_RIGHT EQU 90h + P_FILE_LIST_X2 * 2 / 8



P_DRIVE_LETTER_X  = 9   ; Буква имени диска внизу панели

P_DRIVE_LETTER_Y  = 222

P_FILE_NAME_X     = 4  ; Имя файла внизу панели

P_FILE_NAME_Y     = 222

P_FILE_DATA_X     = 68  ; Данные о файле (адрес загрузки, размер)

P_FILE_DATA_Y     = 222



P_INPUT_WIDTH     = 24  ; Длина поля ввода имени файла в символах



;-----------------------------------------------------------------------

; Переменные

;-----------------------------------------------------------------------



; Блок переменных состояния

; Internal panel fields; persistence uses the common textual configuration.



    STRUCT NC_STATE

initState           DB    5Bh   ; признак, что NC.COM уже запускался

activePanel         DB    0     ; номер активной панели

panelA_dirLow       DB    0

panelB_dirLow       DB    0

panelA_drive        DB    SYSTEM_DRIVE     ; номер диска панели A

panelB_drive        DB    7     ; номер диска панели B

panelA_dirHigh      DB    0

panelB_dirHigh      DB    0

panelA_firstFile    DB    0     ; c какого файла начинается панель A

panelB_firstFile    DB    0     ; c какого файла начинается панель B

panelA_curFile      DB    0     ; на каком файле курсор на панели A

panelB_curFile      DB    0     ; на каком файле курсор на панели B

panelA_sort         DB    2     ; 0=порядок диска, 1=имя/расширение, 2=расширение/имя

panelB_sort         DB    2

panelA_info         DB    0     ; 0=files, 1=F3 information panel.

panelB_info         DB    0

    ENDS



state   NC_STATE

stateEnd:           ; адрес конца блока переменных состояния



; Другие переменные - не включены в бинарник (машинный код не

; генерируется, при первом запуске переменные могут содержать мусор)



    STRUCT NC_VARIABLES

panelA_filesCnt     DB                 0

panelB_filesCnt     DB                 0
panelA_diskError    DB                 0
panelB_diskError    DB                 0

path                BLOCK              MAX_PATH,0

pathA               BLOCK              MAX_PATH,0           ; Полный путь левой панели.

pathB               BLOCK              MAX_PATH,0           ; Полный путь правой панели.

pathValidA          DB                 0

pathValidB          DB                 0

pathDriveA          DB                 0

pathDriveB          DB                 0

pathLowA            DB                 0

pathLowB            DB                 0

pathHighA           DB                 0

pathHighB           DB                 0

drawnLeftA          DB                 0                    ; Занятые строки в первой колонке.

drawnLeftB          DB                 0

drawnRightA         DB                 0                    ; Занятые строки во второй колонке.

drawnRightB         DB                 0

newRows             DB                 0                    ; Временный размер видимого списка.

rowColors           BLOCK              6*P_FILE_LIST_H,0    ; Displayed cells, including spare columns.

pathArg             BLOCK              MAX_PATH,0

displayPath         BLOCK              MAX_PATH,0

fileListPtr         DW                 0                    ; Видимое окно индексной таблицы активной панели.

cacheValidA         DB                 0

cacheValidB         DB                 0

cacheSlotA          DB                 0FFh                 ; Номер общего каталога; FF — ещё не назначен.

cacheSlotB          DB                 0FFh

panelFrameA         DB                 0                    ; 1 while the painted file panel is truncated.

panelFrameB         DB                 0

cacheSortA          DB                 0

cacheSortB          DB                 0

fileColorRules      BLOCK              4*32+1,0             ; Runtime NC.CFG extension rules, terminated by 0.
stateFile           BLOCK              MAX_PATH,0           ; Путь снимка из главной конфигурации.

savedSelectedA      BLOCK              13,0

savedSelectedB      BLOCK              13,0

restoreSelectedA    DB                 0

restoreSelectedB    DB                 0

cmdLinePos          DW                 0

cmdLineEnd          DW                 0

cmdTextPos          DW                 0                    ; Начало видимой части команды после приглашения.

cmdCapacity         DB                 0                    ; Число видимых символов команды.

cmdOffset           DB                 0                    ; Смещение видимого окна в буфере команды.

chooseDrive         DB                 0

copyRequest         FILE_COPY_REQUEST

fileJob             FILEOPS_JOB

scrollCursorKept    DB                 0                    ; Старый курсор остаётся на краю при шаге 1.

scrollRows          DB                 0                    ; Модуль изменения начала списка (1..255).

scrollPixels        DB                 0                    ; Высота новых строк, не более одной колонки.

scrollRemain        DB                 0                    ; Высота сохраняемой части колонки.

driveCount          DB                 0                    ; число установленных дисковых драйверов

driveList           BLOCK              8, 0                 ; номера дисков с установленным драйвером



input               BLOCK              MAX_PATH, 0

    ENDS



    IF NC_BANKED
vars    NC_VARIABLES = ncBodyEnd
    ELSE
vars    NC_VARIABLES = $
    ENDIF

    INCLUDE "bss.inc"

state.panelA_filesCnt = vars.panelA_filesCnt

state.panelB_filesCnt = vars.panelB_filesCnt

vars.tempFileDescr = vars.copyRequest.destination

; Подсчёт и FILEOPS используют общую рабочую память по очереди.
ncDirSizeRequest = vars.copyRequest
ncDirSizeEntry   = ncDirSizeRequest + ENUM_REQUEST
ncDirSizeTotal   = ncDirSizeEntry + ENUM_ENTRY
    ASSERT ncDirSizeTotal+4 <= vars.fileJob+FILEOPS_JOB


; Все рабочие буферы принадлежат NC и находятся после его кода.

FILE_CACHE_CAPACITY   = 255     ; Нынешние индексы NC — 8-разрядные.

FILE_CACHE_BYTES      = (FILE_CACHE_CAPACITY + 1) * FILE_INFO_SIZE

    ASSERT FILE_INFO_SIZE == 16

; Keep fixed, page-aligned sorting/index workspaces below the resizable tail.

vars.cmdLine = CMD_LINE

vars.cmdLineCtrl = CMD_LINE + 127

NC_TOOLBAR_CACHE_BYTES = 48*9

    IF NC_BANKED || NC_TOOLBAR_SNAPSHOTS == 1
FILE_INDEX_A = (varsEnd + 255) & 0FF00h ; Выделенного снимка перед индексами нет.
    ELSE
FILE_INDEX_A = (varsEnd + NC_TOOLBAR_SNAPSHOTS*NC_TOOLBAR_CACHE_BYTES + 255) & 0FF00h
    ENDIF

FILE_INDEX_B = FILE_INDEX_A + 256

    IF NC_BANKED
ncPickIndex = FILE_INDEX_B + 256
NC_SORT_KEYS = ncPickIndex + 256
ncQSnapshot = NC_SORT_KEYS ; Снимок палитры использует свободный буфер сортировки.
    ASSERT (ncQSnapshot & 0FFh) == 0
    ASSERT ncQSnapshot+NC_DIALOG_RUN_BYTES <= FILE_CACHE_A
ncCatalogStage = NC_SORT_KEYS
ncPickRows = ncCatalogStage
ncPickColors = ncBankQueue       ; Очередь NC пуста, пока работает FilePick.
    ASSERT (ncPickColors & 0FFh) == 0
    ASSERT NC_GFX_QUEUE_BYTES >= 255
    ELSE
NC_SORT_KEYS = FILE_INDEX_B + 256
ncCatalogStage = NC_SORT_KEYS
    ENDIF

NC_SORT_RANKS = NC_SORT_KEYS + 11 * 256

NC_SORT_COUNTS = NC_SORT_KEYS + 12 * 256

NC_SORT_SCRATCH = NC_SORT_COUNTS + 256

FILE_CACHE_A = NC_SORT_SCRATCH + 768

NC_DIALOG_PIXELS = NC_SORT_KEYS

NC_DIALOG_COLORS = NC_SORT_KEYS+3072

NC_DIALOG_COLOR_BYTES = FILE_CACHE_A-NC_DIALOG_COLORS

    ASSERT NC_DIALOG_COLOR_BYTES >= 1024
    IF NC_TOOLBAR_SNAPSHOTS == 1
NC_TOOLBAR_CACHE = FILE_CACHE_A-NC_TOOLBAR_CACHE_BYTES
    ASSERT NC_TOOLBAR_CACHE >= NC_SORT_SCRATCH+256
    ASSERT NC_TOOLBAR_CACHE >= NC_DIALOG_COLORS
    ELSE
NC_TOOLBAR_CACHE = varsEnd
    ENDIF

FILE_CACHE_B = FILE_CACHE_A + FILE_CACHE_BYTES

    IF NC_BANKED
NC_END = FILE_CACHE_A + 12*1024
    ELSE
NC_END = FILE_CACHE_A + 2 * FILE_CACHE_BYTES
    ENDIF

NC_MIN_CATALOG_CAPACITY = P_FILE_LIST_H ; One full column per catalog at minimum.

NC_MIN_END = FILE_CACHE_A + 2 * (NC_MIN_CATALOG_CAPACITY + 1) * FILE_INFO_SIZE

    IF !NC_BANKED
; Fixed state, toolbar, indices and shared sort/dialog scratch are ordinary
; image BSS. Only the two variable-capacity catalogs use the MAIN heap.
IMAGE_BSS_SIZE      = FILE_CACHE_A-vars
IMAGE_MIN_HEAP_SIZE = NC_MIN_END-FILE_CACHE_A
    ENDIF

    ASSERT (FILE_INDEX_A & 0FFh) == 0 && (FILE_INDEX_B & 0FFh) == 0



;-----------------------------------------------------------------------

; Проверяем, что программа помещается в память вместе со своими буферами

;-----------------------------------------------------------------------



    IF NC_BANKED
NC_END_MAX = ncBankQueue
    ELSE
NC_END_MAX = APP_MEMORY_END
    ENDIF

    ; Catalog capacity is selected at startup for the actual memTop.

    ASSERT NC_MIN_END <= NC_END_MAX
    ASSERT NC_CATALOG_SLOTS*8 <= 255
    ASSERT ncCatalogStage+255*FILE_INFO+1 <= FILE_CACHE_A

    IF NC_BANKED
    ASSERT NC_END <= ncBankQueue
    ASSERT NC_END-FILE_CACHE_A >= 2*(255*(FILE_INFO+1)+5)
    ASSERT ncPickRows+FILEPICK_ROWS*FILE_INFO <= FILE_CACHE_A
    ELSE
    ASSERT NC_END_MAX <= 09000h
    ENDIF



    IF !NC_BANKED
IMAGE_FONT_OPTION = IMAGE_OPTION_FONT_FREE
    ENDIF
    IF NC_BANKED
; Код формы продолжает код NC_CORE. За телом образа начинаются BSS NC,
; пул каталогов и рабочие буферы формы.
    UNDEFINE mx_cursorY
    UNDEFINE mx_cursorX
    UNDEFINE mx_vars.inverse
    UNDEFINE bios_upper.cursorCfg
    UNDEFINE bios_upper.ramPageCount
    UNDEFINE FONT_ENGINE_HEADER
    UNDEFINE FONT_ENGINE_RAWZ
    UNDEFINE FONT_ENGINE_LIM
    UNDEFINE mon2_printStringOld
    UNDEFINE mon2_printCharOld
    UNDEFINE mx_printHexWord
    UNDEFINE mx_setCursorPos
    UNDEFINE mon2_getchOld
    UNDEFINE mon2_cmp_hl_de
    UNDEFINE mon2_memcpy_bc_hl
    UNDEFINE FONT_ENGINE_ENCODING
    UNDEFINE ncKeyScan
    UNDEFINE ncDiskDriver
    UNDEFINE mon2_init
    UNDEFINE UI_BUTTON_RECOLOR
    UNDEFINE UI_BUTTON_COLOR
    UNDEFINE UI_BUTTON_CURSOR
    UNDEFINE UI_BUTTON_PRINT
    UNDEFINE UI_MODAL_SNAPSHOT
    UNDEFINE UI_MODAL_BUTTON_DRAW
    UNDEFINE UI_MODAL_KEYS
    UNDEFINE UI_MODAL_FOCUS
    DEFINE PICK_RESIDENT
    DEFINE PICK_GFX
    MODULE NcFilePick
    INCLUDE "../filepick/FilePick.asm"
    ENDMODULE
ncBodyEnd:
    ASSERT NcFilePick.bodyEnd == vars
    ASSERT NcFilePick.pageRows == NC_END
    ASSERT NcFilePick.workEnd <= ncBankQueue
IMAGE_BSS_SIZE = NC_BANK_BSS_END-ncBodyEnd
    ENDIF
    END
