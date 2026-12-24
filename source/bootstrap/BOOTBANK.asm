; Холодная загрузка: BIOS в main, DOS в физическую страницу ДОЗУ 0.
; Адреса файлов фиксированы сборщиком. FAT не нужен bootstrap.
    INCLUDE "boot-layout.inc"
    INCLUDE "bootstrap/config.inc"
    IFDEF ORIGINAL_MX
    INCLUDE "mx/imports.inc"
    ASSERT BOOT_FONT_ROM+MX_ROM_FONT_BYTES <= BOOT_IO_ROM
    ENDIF
    ORG 02000h
stageImage:
    DISP BOOT_STAGE_BASE

;----------------------------------------------------------------------------
; MXOS
;
; Установить банковую среду MXOS и передать управление BIOS.
;
; вход:
;   Загрузочный сектор разместил эту ступень по BOOT_STAGE_BASE. Адреса системных
;   сегментов в ROM уже заданы конфигурацией сборки.
;
; выход:
;   Управление передаётся локальной ступени bootBiosStart с установленным транспортом. На холодном пути
;   загружается DOS; тёплый путь определяется состоянием памяти и ревизией. Возврат в
;   сектор загрузки не предусмотрен.
;----------------------------------------------------------------------------

entry:
stage:
    di
    ld sp,STACK_ADDR
    IFDEF ORIGINAL_MX
    ld (mxBootDisplayFlags),a   ; Бит 0 выставляет сектор MX без заставки.
    ld a,0
    rla
    ld (mxBootMedium),a
    call mxPickBundle
    jp c,mxRetry
    ENDIF
    IFNDEF ORIGINAL_MX
    call drawBootLogo
logoShown:
    ENDIF
    ld hl,BOOT_BIOS_BASE
    ld de,BOOT_BIOS_BASE+DOS_BYTES
    ld bc,0C000h
    call moveCore
biosLoaded:
    IFNDEF ORIGINAL_MX
    ld hl,bootRomDriver
    ld de,bootRomDriverEnd
    ld bc,BOOT_DRIVER_BASE
    call moveCore
    ENDIF
    ld hl,bootCtrl
    ld de,bootCtrlEnd
    ld bc,BOOT_CTRL_BASE
    call moveCore
    ld hl,BOOT_IO_ROM
    ld de,BOOT_IO_ROM+BOOT_IO_BYTES
    ld bc,BOOT_IO_RAM
    call moveCore
ioLoaded:
    ; В слоте шрифта пропускаем заголовок DLL.
    ld hl,BOOT_FONT_ROM
    IFDEF ORIGINAL_MX
    ld de,BOOT_FONT_ROM+MX_DEFAULT_FONT_BYTES
    ld a,(mxRomBundle)
    or a
    jp z,mxFontSelected
    ld de,BOOT_FONT_ROM+MX_ROM_FONT_BYTES
mxFontSelected:
    ELSE
    ld de,BOOT_FONT_ROM+BOOT_FONT_BYTES
    ENDIF
    ld bc,BOOT_FONT_RAM
    call moveCore
fontLoaded:
    ld hl,bootFontName
    ld de,bootFontName+8
    IFDEF ORIGINAL_MX
    ld a,(mxRomBundle)
    or a
    jp z,mxFontNamed
    ld hl,mxRomFontName
    ld de,mxRomFontName+8
mxFontNamed:
    ENDIF
    ld bc,BOOT_FONT_NAME_RAM
    call moveCore
    call checkBootRam
    jp c,bootFailed
    ld (dosContext+1),a
    ld (BIOS_BOOT_PAGES),a
    ; Детектор оставил в общем окне байтовые входы bootstrap. До решения о
    ; тёплом старте можно читать банки без установленного транспорта MEM.
    IFDEF ORIGINAL_MX
    INCLUDE "mx-load.inc"
    INCLUDE "mx-bundle.inc"
    ELSE
    ; Проверяем неизменяемые пары развёртки CPM32. Код COMMAND меняется с ABI.
    ld hl,BOOT_RAM_SIGNATURE
    ld de,memImage+MEM_DATA_OFFSET+(BOOT_RAM_SIGNATURE-MEM_DATA_START)
    ld b,8
checkRamTail:
    ; При единственном банке проверяем общую часть CPM32 самой DOS.
    ld a,(pageCount)
    dec a
    jp z,.probe
    ld a,1
.probe:
    call BOOT_BYTE_READ
    xor a
    ld (0FFFEh),a
    ld a,(de)
    ld (0FFFCh),a
    cp c
    jp nz,ramTailChecked
    inc hl
    inc de
    dec b
    jp nz,checkRamTail
    xor a
    ld (ramFresh),a
ramTailChecked:
    ld a,(ramFresh)
    or a
    jp nz,loadDos
    ; BIOS загружается всегда. DOS сохраняем только по её собственному
    ; флагу готовности и совместимой ревизии MEM; это не проверка целостности.
    ld hl,DOS_READY
    xor a
    call BOOT_BYTE_READ
    ld a,c
    cp 1
    jp nz,loadDos
    ; При смене внутреннего ABI старое ядро нельзя соединять с новым MEM.
    ; Это проверка версии связки, не контроль целостности DOS.
    ld hl,BOOT_MEM_REVISION_ADDR
    xor a
    call BOOT_BYTE_READ
    ld a,c
    cp BOOT_MEM_REVISION
    jp nz,loadDos
    inc hl
    xor a
    call BOOT_BYTE_READ
    ld a,c
    or a
    jp nz,loadDos
    jp checkWarmPages
loadDos:
    ; Сбрасываем готовность до первой записи, в том числе при смене ревизии.
    xor a
    ld hl,DOS_READY
    ld c,a
    call BOOT_BYTE_WRITE
    ld a,1                      ; DOS.SYS начинается в следующем окне ROM.
    ld (installRomPage+1),a
    ld de,0
    ld hl,MODULE_LOAD
    ASSERT MODULE_LOAD+BOOT_KERNEL_BYTES <= BOOT_KERNEL_END_LIMIT
    IF BOOT_KERNEL_BYTES > 08000h
    ; Окно ПЗУ занимает 32 КиБ. Хвост DOS начинается с нулевого
    ; смещения следующей страницы ПЗУ, сразу за первым окном образа.
    ld bc,08000h
    xor a
    call install
    ld a,2
    ld (installRomPage+1),a
    ld de,0
    ld hl,MODULE_LOAD+08000h
    ld bc,BOOT_KERNEL_BYTES-08000h
    ELSE
    ld bc,BOOT_KERNEL_BYTES
    ENDIF
    xor a
    call install
    xor a
    ld (installRomPage+1),a
    ENDIF
dosLoaded:
    ld a,(BIOS_BOOT_WARM)
    or a
    jp nz,installDosProfile
    ld de,bootDosDefaults
    ld hl,BOOT_DOS_DEFAULTS_ADDR
    ld bc,BOOT_DOS_DEFAULTS_SIZE
    call install
    ld de,ramFresh
    ld hl,BOOT_RAM_FRESH
    ld bc,1
    xor a                       ; После пакетной записи заново выбираем банк DOS.
    call install
    ; Банк DOS уже загружен, остальные получают хвосты в обратном порядке.
    ; На MX с одним банком и на тёплом пути экран остаётся нетронутым.
    ld a,(pageCount)
    dec a
    jp z,installDosProfile
    IFDEF ORIGINAL_MX
    ; Счётчик нужно стереть и при старте с минимального ПЗУ без логотипа.
    xor a
    ld (mxBootDisplayFlags),a
    ENDIF
    call bootInitVars
    ld de,0
    call FONT_ENGINE_BASE
    ld hl,75*256+176
    ld (mx_cursorY),hl
    ld hl,bootRamText
    call printString
    ld hl,(mx_cursorY)
    ld (bootCounterPosition+1),hl
    ld hl,bootCounterSuffix
    call printString
    call bootBankCount
    call bootPrintNumber
    ld a,e
installPages:
    dec a
    push af
bootCounterPosition:
    ld hl,0
    ld (mx_cursorY),hl
    ld c,a
    ld a,(pageCount)
    sub c
    call bootExpandCount
    call bootPrintNumber
    pop af
    jp z,installDosProfile
    push af
    ld de,memImage+MEM_DATA_OFFSET
    ld hl,MEM_DATA_START
    ld bc,MEM_DATA_SIZE
    call install
    pop af
    push af
    ld de,dataMoveImage
    ld hl,BOOT_DATA_MOVE
    ld bc,BOOT_DATA_MOVE_BYTES
    call install
    pop af
    jp installPages
installDosProfile:
    IFNDEF ORIGINAL_MX
    xor a
    ld (0FFFEh),a             ; MEM.SYS читается из собственного ROM-слота.
    ENDIF
    ld hl,transportImage
    ld de,transportEnd
    ld bc,0FC00h
    call moveCore
    ld a,(pageCount)
    ld (BANK_PAGE_COUNT),a
    ; В шаблоне MAIN уже фактическое число страниц. Повторный Reset
    ; посреди установки DOS увидит прежнюю геометрию и сохранит её ядро.
    ld de,0FC00h
    ld hl,0FC00h
    ld bc,transportEnd-transportImage
    xor a
    call install
    ld de,clientImage
    ld hl,BOOT_BANK_CLIENT
    ld bc,clientEnd-clientImage
    xor a
    call install
    ld de,BOOT_IO_ROM+BOOT_IO_BYTES
    ld hl,BOOT_IO_BANK
    ld bc,BOOT_IO_BANK_BYTES
    xor a
    call install
    ld de,localBlockImage
    ld hl,BOOT_LOCAL_BLOCK
    ld bc,localBlockEnd-localBlockImage
    xor a
    call install
    IFDEF ORIGINAL_MX
    ld de,mxLinearRomMask
    ld hl,MX_ROM_MASK
    ld bc,1
    xor a
    call install
    ENDIF
    ASSERT BOOT_MEM_LOCAL_SYSTEM == BOOT_MEM_KIND+1
    ld de,dosKind
    ld hl,BOOT_MEM_KIND
    ld bc,3
    xor a
    call install
    ld de,dosNearCopy
    ld hl,BOOT_MEM_NEAR_COPY
    ld bc,2
    xor a
    call install
    ld de,dosContext
    ld hl,BANK_PAGE
    ld bc,dosContextEnd-dosContext
    xor a
    call install
    IFNDEF ORIGINAL_MX
    xor a
    ld (0FFFEh),a
    ENDIF
    ld hl,BOOT_BIOS_STACK_TOP
    ld (BANK_SERVICE_SP),hl
    ld hl,BOOT_BIOS_STACK_FLOOR
    ld (BANK_STACK_FLOOR),hl
    ; MAIN пропускает слоты драйвера C: и банковых обработчиков CLIENT.
    ld hl,localBlockImage
    ld de,localBlockImage+BANK_MAIN_LOCAL_BYTES
    ld bc,BOOT_LOCAL_BLOCK
    call moveCore
    ld hl,mainClientImage
    ld de,mainClientImage+BANK_MAIN_CLIENT_BYTES
    ld bc,BOOT_MAIN_CLIENT
    call moveCore
    ld de,bootMainProfile
    ld hl,MAIN_PATCH_DOS
    ld bc,DOS_MAIN_PROFILE_SIZE
    xor a
    call install
    ld hl,bootMainProfile
    ld de,bootMainProfile+MAIN_CLIENT_PATCH_BYTES
    ld bc,bankLocalForward
    call moveCore
    ld hl,bootMainProfile+MAIN_CLIENT_PATCH_BYTES
    ld de,bootMainProfile+MAIN_CLIENT_PATCH_BYTES+MAIN_MOVE_PATCH_BYTES
    ld bc,bankMoveFullEntry
    call moveCore
    call installBiosVectors
    ld hl,windowImage
    ld de,windowEnd
    ld bc,0FFC0h
    call moveCore
    ld a,1
    ld (BIOS_BANKED),a
    ld (BIOS_DOS_READY),a
bootDone:
    xor a
    ld (0FFFCh),a
    jp bootBiosStart
bootFailed:
    halt
    jp bootFailed

    IFDEF ORIGINAL_MX
    ; Дискета доставляет эталон MAIN и холодные переменные за MEM.
bootMainProfile = BOOT_STAGE_BASE-DOS_MAIN_PROFILE_SIZE-BOOT_DOS_DEFAULTS_SIZE
bootMainProfileEnd = bootMainProfile+DOS_MAIN_PROFILE_SIZE
bootDosDefaults = bootMainProfileEnd
    ASSERT BOOT_MEM_ROM+MEM_WINDOW_OFFSET+MEM_WINDOW_SIZE <= bootMainProfile
    ASSERT bootDosDefaults+BOOT_DOS_DEFAULTS_SIZE == BOOT_STAGE_BASE
    ELSE
bootMainProfile:
    INCBIN "BIOS.main-profile.bin"
bootMainProfileEnd:
bootDosDefaults:
    INCBIN "DOS.defaults.bin"
    ASSERT $-bootDosDefaults == BOOT_DOS_DEFAULTS_SIZE
    ENDIF
    ASSERT bootMainProfileEnd-bootMainProfile == DOS_MAIN_PROFILE_SIZE
    INCLUDE "bios-vectors.inc"
    IFDEF ORIGINAL_MX
    ; Таблица с дискеты лежит в свободном промежутке между MEM и векторами.
    ; При загрузке комплекта из ПЗУ mxPickBundle заполняет только сам MEM.
mxChecks = bootBiosVectors-2*MX_DISK_SECTORS
    ASSERT BOOT_MEM_ROM+MX_ROM_MEM_BYTES <= mxChecks
    ENDIF
    INCLUDE "bios-start.inc"

;----------------------------------------------------------------------------
; MXOS
; Завершить проверку тёплого Reset перед использованием сохранённых банков.
; вход: DOS готова и совместима, в окне байтовые входы bootstrap, pageCount от детектора.
; выход: при прежней геометрии BIOS_BOOT_WARM=1 и переход к dosLoaded.
; При изменении числа банков начинается холодная загрузка. AF/C/HL изменены.
;----------------------------------------------------------------------------
checkWarmPages:
    xor a
    ld hl,BANK_PAGE_COUNT
    call BOOT_BYTE_READ
    ld a,(pageCount)
    cp c
    IFDEF ORIGINAL_MX
    jp nz,mxLoadDos
    ELSE
    jp nz,loadDos
    ENDIF
    ld a,1
    ld (BIOS_BOOT_WARM),a
    jp dosLoaded

    INCLUDE "check-ram.inc"
    INCLUDE "install.inc"
    IFNDEF ORIGINAL_MX
    INCLUDE "splash.inc"
    ENDIF
    INCLUDE "memcpy.inc"
bootFontName:
    IFDEF ORIGINAL_MX
    DB 'Default '
mxRomFontName: DB 'Rotate  '
    ELSE
    DB BOOT_SELECTED_BASENAME
    ENDIF
    IFNDEF ORIGINAL_MX
bootRomDriver: INCBIN "bootstrap/RomMMX.bin"
bootRomDriverEnd:
    ENDIF
bootCtrl:    INCBIN "bootstrap/CtrlMXOS.bin"
bootCtrlEnd:
pageCount = BIOS_BOOT_PAGES
ramFresh:        DB 1
dosKind:         DB 2
    IFDEF ORIGINAL_MX
dosLocalA:       DW MX_DOS_LOCAL_A
dosNearCopy:     DW MX_DOS_NEAR_COPY
    ELSE
dosLocalA:       DW BOOT_DOS_LOCAL_A
dosNearCopy:     DW BOOT_DOS_NEAR_COPY
    ENDIF
dosContext:
    DB 1
    ; Число страниц после детектора копируется сюда перед установкой.
    DB 0,0,0,0
    DW BOOT_DOS_STACK_TOP,BOOT_DOS_STACK_BOTTOM+64
dosContextEnd:
memImage        = BOOT_MEM_ROM
transportImage  = memImage+MEM_TRANSPORT_OFFSET
transportEnd    = transportImage+MEM_TRANSPORT_SIZE
clientImage     = memImage+MEM_CLIENT_OFFSET
clientEnd       = clientImage+MEM_CLIENT_SIZE
mainClientImage = clientImage+BOOT_MAIN_CLIENT-BOOT_BANK_CLIENT
localBlockImage = memImage+MEM_LOCAL_OFFSET
localBlockEnd   = localBlockImage+MEM_LOCAL_SIZE
windowImage     = memImage+MEM_WINDOW_OFFSET
windowEnd       = windowImage+MEM_WINDOW_SIZE
    ENT
dataMoveStorage:
    DISP BOOT_DATA_MOVE
    INCLUDE "../mem/data-move.inc"
    ENT
dataMoveStorageEnd:
dataMoveImage = BOOT_STAGE_BASE+dataMoveStorage-stageImage
    ASSERT dataMoveStorageEnd-dataMoveStorage == BOOT_DATA_MOVE_BYTES
stageEnd:
    ASSERT stageEnd <= 03000h
    ; Холодный bootstrap временно занимает также свободную область RUN.
    ; Стек и переменные BIOS остаются выше BOOT_STAGE_LIMIT.
    ASSERT BOOT_STAGE_BASE+stageEnd-stageImage <= BOOT_STAGE_LIMIT
