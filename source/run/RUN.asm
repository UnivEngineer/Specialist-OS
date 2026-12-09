; RUN.COM v3: общий запуск COM/EXE/RKS в MX/STD/MON/RAMFOS.
; DE=аргументы, CF=ошибка до передачи. Регистры/флаги разрушаются.
; Тело читается прямо по месту; подготовка и меню не остаются резидентными.
; Разбор и меню в нижней MAIN. Открытый FILE_HANDLE, проверка тела и вход
; резидентных MX/STD находятся в верхней MAIN до F000h.
; Исторические MON/RF используют короткое продолжение и аргументы в 8C00h.
    INCLUDE "../common/system.inc"
    INCLUDE "../io/timer-hardware.inc"
    INCLUDE "ramfos.inc"
    INCLUDE "adapter-request.inc"
    INCLUDE "bios-imports.inc"
IMAGE_FLAGS      = IMAGE_FLAG_MAIN
RUN_BODY_HANDLE  = BIOS_TEMP_BUFFER
RUN_LOAD_STAGE   = MAIN_COMMAND_ADDR
RUN_STAGE_SP     = BIOS_TEMP_BUFFER_END
RUN_FILE_SP      = 0F800h          ; Стек файловых вызовов только в MAIN/MX.
RUN_MODE_MXBOOT  = 5
    MACRO GET_DE address
        push hl
        ld hl,(address)
        ex de,hl
        pop hl
    ENDM
    MACRO PUT_DE address
        ex de,hl
        ld (address),hl
        ex de,hl
    ENDM
    ORG 0000h
start:
    ld hl,0
    ld (cacheToken),hl
    ld a,(bios_upper.koi7)
    ld (callerKoi),a
    push de
    ld e,0                      ; Текущий диск вызывающего, независимо от загрузочного тома.
    MXOS_CALL_REGS MXOS_DOS_FILE_GET_SET_DRIVE
    ld (callerDrive),a
    pop de
    xor a
    call FONT_ENGINE_ENCODING
    ex de,hl
    xor a
    ld (appName),a
    ld (gameHardware),a
    ld de,appArgs
    ld b,127
    ld a,0FFh
    ld (mode),a
; Один проход: ключи RUN удаляются, остальные аргументы сохраняют порядок.
nextArgument:
    push bc
    push de
    MXOS_CALL_REGS MXOS_BIOS_ARG_NEXT
    jp c,argumentsDone
    push hl                 ; Курсор следующего слова, отдельно от его начала.
    ex de,hl
    ld a,(hl)
    cp '-'
    jp nz,argument
    inc hl
    ld de,keyKOI7
    ld c,4
    call option
    jp nz,runtimeOption
    ld a,0FFh
    ld (launchKoi),a
    inc hl
    inc hl
    inc hl
    inc hl
    jp endOption
runtimeOption:
    ld de,keyExclusive
    ld c,9
    call option
    jp nz,.other
    ld a,1
    ld (explicitExclusive),a
    ld de,9
    add hl,de
    jp endOption
.other:
    ld de,keyMXBOOT
    ld c,6
    call option
    jp nz,residentOption
    ld a,RUN_MODE_MXBOOT
    ld (mode),a
    ld de,6
    add hl,de
    jp endOption
residentOption:
    ld de,keyMXRF
    ld c,4
    call option
    ld a,4
    jp z,fourLetterMode
    ld de,keyMXOS
    ld c,4
    call option
    ld a,0
    jp nz,olderMode
fourLetterMode:
    ld (mode),a
    inc hl
    inc hl
    inc hl
    inc hl
    jp endOption
olderMode:
    ld de,keyMX
    ld c,2
    call option
    ld a,0
    jp z,shortOption
    ld de,keyRF
    call option
    ld a,3
    jp z,shortOption
    ld de,keySTD
    ld c,3
    call option
    ld a,1
    jp z,longOption
    ld de,keyMON
    call option
    jp nz,unknownOption
    ld a,2
    ld (mode),a
    xor a
    ld (monitorGiven),a
    inc hl
    inc hl
    inc hl
    ld a,(hl)
    cp ':'
    jp nz,endOption
    inc hl
    call coreName
    jp c,argumentError
    ld a,1
    ld (monitorGiven),a
    jp endOption
shortOption:
    ld (mode),a
    inc hl
    inc hl
    jp endOption
longOption:
    ld (mode),a
    inc hl
    inc hl
    inc hl
endOption:
    ld a,(hl)
    cp ' '+1
    jp c,argumentParsed
    cp ' '
    jp nz,argumentError
argumentParsed:
    pop hl
    pop de
    pop bc
    jp nextArgument
unknownOption:
    dec hl
    ld a,(appName)
    or a
    jp z,argumentError
argument:
    ld a,(appName)
    or a
    jp nz,programArgument
filename:
    push hl
    ld de,appName
    ld b,MAX_PATH-1
nameCopy:
    ld a,(hl)
    cp ' '+1
    jp c,nameDone
    ld (de),a
    inc hl
    inc de
    dec b
    jp nz,nameCopy
    pop hl
    jp argumentError
nameDone:
    xor a
    ld (de),a
    pop hl
    jp argumentParsed
programArgument:
    pop af                  ; Курсор восстановит проход копирования слова.
    pop de
    pop bc
    ld a,b
    cp 127
    jp z,argsCopy
    or a
    jp z,usage
    ld a,' '
    ld (de),a
    inc de
    dec b
argsCopy:
    ld a,(hl)
    cp ' '+1
    jp c,nextArgument
    inc b
    dec b
    jp z,usage
    ld (de),a
    inc hl
    inc de
    dec b
    jp argsCopy
argumentError:
    pop hl
    pop de
    pop bc
    jp usage
argumentsDone:
    pop de
    pop bc
    xor a
    ld (de),a
    ld a,(appName)
    or a
    jp z,usage
    ld hl,appName
    call runOpenPath
    jp c,notFound
    ld hl,runHandle+FILE_DESCRIPTOR.ext
    ld de,monExtension
    ld c,3
    call option
    jp z,monitorOpen
    ld a,(runHandle+FILE_DESCRIPTOR.ext)
    and 0DFh
    cp 'R'
    jp z,rksOpen
    cp 'C'
    jp z,nativeOpen
    cp 'E'
    jp nz,badImage
    jp nativeOpen
    INCLUDE "monitor.inc"
    INCLUDE "adapter.inc"
nativeOpen:
    ld hl,rksHeader
    ld bc,IMAGE_HEADER_SIZE
    call rksRead
    jp c,badImage
    ld a,c
    cp IMAGE_HEADER_SIZE
    jp nz,badImage
    ; Только поля выбора маршрута. Полную проверку выполнит получатель тела.
    ld hl,(rksHeader+6)
    ld (appLoad),hl
    ld a,(mode)
    inc a
    jp nz,nativeModeReady
    ; Явный ключ RUN целиком выбирает профиль, включая его штатную карту.
    ld a,(rksHeader+IMAGE_OPTIONS)
    and IMAGE_OPTION_HW_MASK
    ld (gameHardware),a
    ld a,(rksHeader+IMAGE_MODE)
    cp IMAGE_MODE_STD
    jp nc,nativeModeFromHeader
    ld a,1
nativeModeFromHeader:
    dec a
    ld (mode),a
nativeModeReady:
    call resolveMxrf
    jp c,upperRamfos
nativeDispatch:
    ld a,(rksHeader+5)
    or a
    jp z,nativeLoadLegacy
    ld a,(mode)
    or a
    jp nz,nativeLegacyAllowed
    ld a,(rksHeader+IMAGE_MODE)
    cp IMAGE_MODE_STD
    jp c,nativeForward
nativeLegacyAllowed:
    ld a,(rksHeader+5)
    cp IMAGE_FLAG_MAIN
    jp nz,usage
nativeLoadLegacy:
    call runNativeHeader
    jp c,badImage
    ld a,(rksHeader+IMAGE_MONITOR_BYTES)
    or a
    jp z,.ready
    call readNamedMonitor
    jp c,badImage
    ld a,(mode)
    cp 2
    jp nz,.ready
    ld a,(monitorGiven)
    or a
    jp nz,.ready
    ld hl,monitorTrailer
    call coreName
    jp c,badImage
    ld a,1
    ld (monitorGiven),a
.ready:
    ld hl,(rksHeader+12)
    ld (loadStageChecksum+1),hl
    jp ready
; Подтверждённый MAIN/DRIVER/BANK исполняет DOS без CLI/PATH/ассоциаций.
; Нативный загрузчик сохраняет продолжение и аргументы на служебном стеке.
nativeForward:
    ld hl,runHandle+FILE_DESCRIPTOR.firstCluster
    ld de,rksHeader+FILE_EXEC_PREFIX.firstCluster
    ld bc,6
    call copyBytes
    ld a,(runHandle+FH_DRIVE)
    ld (de),a
    call runFileClose
    jp c,badImage
    ld a,(residentProfile)
    MXOS_CALL_REGS MXOS_BIOS_PROFILE
    jp c,profileError
    ld a,(residentProfile)
    dec a
    ld hl,runHandle
    ld de,biosCtrlBase+3
    call z,runFontFileName
    ld a,(launchKoi)
    or a
    call nz,FONT_ENGINE_ENCODING
    ld hl,appName
    ld de,coreInput
    ld b,MAX_PATH-1
    call nativeCopyArgument
    jp c,usage
    ld a,' '
    ld (de),a
    inc de
    dec b
    jp z,usage
    ld hl,appArgs
    call nativeCopyArgument
    jp c,usage
    xor a
    ld (de),a
    ; Пакет живёт на служебном стеке, а строку DOS читает до загрузки тела.
    ld hl,coreInput
    ld de,rksHeader
    push af
    push bc
    push de
    push hl
    ld hl,0
    add hl,sp
    ex de,hl
    ld bc,MXOS_DOS_FILE_EXEC_OPEN
    ld hl,biosCliExecReturn
    push hl
    jp mx_callPacket

;----------------------------------------------------------------------------
; MXOS
;
; Перенести аргумент программы в строку банкового переходника.
;
; вход:
;   hl = строка с завершающим нулём, de = свободное место назначения, b = ненулевой
;   лимит.
;
; выход:
;   При cf = 0 hl указывает на исходный ноль, de — на место для следующего байта. Ноль
;   не копируется. При исчерпании b выставлен cf, скопированный префикс остаётся в
;   назначении.
;----------------------------------------------------------------------------

nativeCopyArgument:
    ld a,(hl)
    or a
    ret z
    ld (de),a
    inc hl
    inc de
    dec b
    jp nz,nativeCopyArgument
    scf
    ret
rksOpen:
    ld hl,(runHandle+FILE_DESCRIPTOR.size+2)
    ld a,h
    or l
    jp nz,badImage
    ld hl,(runHandle+FILE_DESCRIPTOR.size)
    ld de,6
    call mon2_cmp_hl_de
    jp c,badImage
    ld hl,rksHeader
    ld bc,4
    call rksRead
    jp c,badImage
    ld hl,(rksHeader)
    ex de,hl
    ld hl,(rksHeader+2)
    PUT_DE appLoad
    PUT_DE appEntry
    PUT_DE rksHeader+IMAGE_MEMORY_BEGIN
    call runMath.sub_hl_de
    jp c,badImage
    inc hl
    ld (appSize),hl
    ld a,h
    or l
    jp z,badImage
    ld de,6
    add hl,de
    jp c,badImage
    GET_DE runHandle+FILE_DESCRIPTOR.size
    call mon2_cmp_hl_de
    jp nz,badImage
    ld a,(mode)
    inc a
    jp nz,ready
    ld a,1                      ; RKS без явного ключа использует резидентный Monitor-2 и STD.
    ld (mode),a
ready:
    call resolveMxrf
    jp c,upperRamfos
    ld a,(mode)
    cp RUN_MODE_MXBOOT
    call nz,announceMode
    ld hl,(appSize)
    ld a,(runHandle+FILE_DESCRIPTOR.ext)
    and 0DFh
    cp 'R'
    jp z,.imageSize
    ; Неизвестная BSS (FFFFh) не входит в известный размер программы.
    GET_DE rksHeader+IMAGE_BSS
    ld a,d
    and e
    inc a
    jp z,.imageSize
    add hl,de
    jp c,badImage
.imageSize:
    ld (imageBytes),hl
    GET_DE appLoad
    add hl,de
    jp c,badImage
    ld a,(runHandle+FILE_DESCRIPTOR.ext)
    and 0DFh
    cp 'R'
    jp z,runMemoryRange
    GET_DE rksHeader+IMAGE_MEMORY_END
    call mon2_cmp_hl_de
    jp z,runMemoryEndReady
    jp nc,badImage
runMemoryEndReady:
    ex de,hl
    GET_DE rksHeader+IMAGE_MIN_HEAP
    add hl,de
    jp c,badImage
runMemoryRange:
    ld (appMemoryEnd),hl
    ; RUN занимает MAIN до передачи управления. Сменное ядро и неизвестная BSS требуют всего окна.
    ld bc,APP_MEMORY_END
    ld a,(mode)
    cp RUN_MODE_MXBOOT
    jp z,.claim
    cp 2
    jp z,.claim
    cp 3
    jp z,.claim
    ld a,(runHandle+FILE_DESCRIPTOR.ext)
    and 0DFh
    cp 'R'
    jp z,.known
    ld hl,(rksHeader+IMAGE_BSS)
    inc hl
    ld a,h
    or l
    jp z,.claim
.known:
    ld hl,(appMemoryEnd)
    ld a,h
    cp high APP_MEMORY_END
    jp nc,.claim
    ld b,h
    ld c,l
.claim:
    ld hl,0
    ld a,MEM_OP_RUN_CLAIM
    MXOS_CALL_REGS MXOS_DOS_MEMORY
    jp c,claimError
    ld a,(mode)
    cp RUN_MODE_MXBOOT
    jp z,mxBootPrepare
    cp 2
    jp z,tryAdapterGame
    cp 3
    jp z,tryAdapterGame
legacyRange:
    ld a,(mode)
    cp 2
    jp c,residentRange
    ld hl,(appMemoryEnd)
    cp 3
    jp z,rfRange
    ld de,RAMFOS_BRIDGE
    jp rangeEnd
rfRange:
    ld de,RAMFOS_BRIDGE
    ld a,(appLoad+1)
    cp 0D3h
    jp c,rangeEnd
    ld de,RAMFOS_HIGH_ADDR
rangeEnd:
    call mon2_cmp_hl_de
    jp c,cacheRangeReady
    jp nz,badImage
cacheRangeReady:
    ; DOS сохранила в курсоре том, каталог и позицию первого байта тела.
    ld hl,runHandle
    ld de,bodyHandle
    ld bc,FILE_HANDLE
    call copyBytes
    xor a
    ld (runHandle+FH_STATE),a
    ld (staged),a
    inc a
    ld (bodyHandleLive),a
    ld hl,(appLoad)
    ld (bodyHandle+FH_BUFFER),hl
    ; Верхняя программа RF может затереть ещё выполняемый BIOS.
    ; Проверенное тело сначала читается в 0000h, затем переносится без BIOS.
    ld a,(mode)
    cp 3
    jp nz,bodyDestinationReady
    ld a,(appLoad+1)
    cp 0D3h
    jp c,bodyDestinationReady
    ld a,1
    ld (staged),a
    ld hl,0
    ld (bodyHandle+FH_BUFFER),hl
bodyDestinationReady:
    ld hl,(appSize)
    ld (bodyHandle+FH_COUNT),hl
    ld (loadStageCount+1),hl
    ld hl,(bodyHandle+FH_BUFFER)
    ld (loadStageBegin+1),hl
    GET_DE appSize
    add hl,de
    dec hl
    ld (loadStageEndAddress+1),hl
    ld a,(runHandle+FILE_DESCRIPTOR.ext)
    and 0DFh
    cp 'R'
    ld a,0
    jp nz,.formatReady
    inc a
.formatReady:
    ld (loadStageRks+1),a
    ld a,(mode)
    cp 2
    jp c,installResident
openCore:
    cp 3
    jp nz,.usual
    ld a,(appLoad+1)
    cp 0D3h
    jp c,.usual
    ; Верхнее приложение получает исходные сегменты RAMFOS. На MX 32 КиБ
    ; сжатая копия C: предназначена для Bootstrap, полная лежит на A:.
    ld hl,rfPath
    call runOpenPath
    jp .opened
.usual:
    call runOpenCore
.opened:
    jp c,notFound
    ld hl,(runHandle+FILE_DESCRIPTOR.size+2)
    ld a,h
    or l
    jp nz,badImage
    ld hl,(runHandle+FILE_DESCRIPTOR.size)
    ld de,01000h
    ld a,(mode)
    cp 3
    jp nz,coreSize
    ld de,RAMFOS_IMAGE_SIZE
coreSize:
    call mon2_cmp_hl_de
    jp z,.accepted
    ; Верхнее приложение RAMFOS загружается поверх временного хвоста.
    ; Его переносит прежний переходник, используя исходный префикс адаптера.
    call adapterProfile
    cp 2
    jp nz,badImage
    ld a,(mode)
    cp 3
    jp nz,badImage
.accepted:
    xor a
    ld (IO_COLOR),a
    call mon2_clearScreenOld
    call readCoreToScreen
    jp c,notFound
    ld a,(mode)
    cp 3
    jp z,validateClassicRF
    ; Два известных пролога Monitor-2: оригинальный JMP и старый POP B.
    ld a,(RAMFOS_TEMP+0800h)
    cp 0C3h
    jp nz,badImage
    ld hl,RAMFOS_TEMP+4
    ld a,(RAMFOS_TEMP)
    cp 0C1h
    jp z,monitorOld
    cp 0C3h
    jp nz,badImage
    dec hl
monitorOld:
    ld a,(hl)
    cp 031h
    jp nz,badImage
    inc hl
    ld e,(hl)
    inc hl
    ld d,(hl)
    PUT_DE monSP
    inc hl
    inc hl
    inc hl
    inc hl
    inc hl
    ; После LXI SP идут MVI A,03h; STA F7FAh; PUSH B; JMP init.
    inc hl
    inc hl
    ld a,(hl)
    cp 0C3h
    jp nz,badImage
    inc hl
    ld e,(hl)
    inc hl
    ld d,(hl)
    PUT_DE monInit
    ld a,d
    cp 0C0h
    jp c,badImage
    cp 0D0h
    jp nc,badImage
    ld hl,(monSP)
    ld a,h
    cp 08Eh
    jp nc,badImage
    or a
    jp z,badImage
    GET_DE appLoad
    call mon2_cmp_hl_de
    jp c,install
    jp z,install
    ld de,64
    call runMath.sub_hl_de
    GET_DE appMemoryEnd
    call mon2_cmp_hl_de
    jp c,badImage
    jp install
validateClassicRF:
    ld a,(gameHardware)
    cp IMAGE_OPTION_HW_STD
    jp z,badImage
    ld a,(RAMFOS_TEMP+0800h)
    cp 0C3h
    jp nz,badImage
    ld a,(RAMFOS_TEMP+RAMFOS_CORE_SIZE+RAMFOS_START-RAMFOS_HIGH_ADDR)
    cp 0C3h
    jp nz,badImage
install:
    ld a,(callerDrive)
    ld (loadStageDrive+1),a
    ; Кодировка независима от MX/STD; сменные ядра задают её сами.
    ld a,(launchKoi)
    call FONT_ENGINE_ENCODING
    ; Переходник остаётся доступным после переключения в STD.
    ld hl,FONT_ADDR
    ld a,(staged)
    or a
    jp z,coreBridgeReady
    ld hl,RAMFOS_VIDEO_BRIDGE
coreBridgeReady:
    ld (bridgeBase),hl
    ld hl,0
    ld a,(staged)
    or a
    jp z,bridgeNoBodyCopy
    ld hl,(appSize)
bridgeNoBodyCopy:
    ld (bridgeSize+1-bridge+bridgeImage),hl
    ld hl,(appLoad)
    ld (bridgeLoad+1-bridge+bridgeImage),hl
    ld hl,(appEntry)
    ld (monAfterInitEntry+1),hl
    ld (rfAfterInitEntry+1),hl
    ld hl,(monSP)
    ld (monAfterInitSP+1),hl
    ld a,(gameHardware)
    ld (monAfterInitHardware+1),a
    cp IMAGE_OPTION_HW_MX
    ld a,0
    jp nz,bridgeColorReady
    ld a,COLOR_BIOS
bridgeColorReady:
    ld (bridgeMxColor+1-bridge+bridgeImage),a
    ld hl,(monInit)
    ld (bridgeInit+1-bridge+bridgeImage),hl
    ld a,(mode)
    ld (bridgeMode-bridge+bridgeImage),a
    ld hl,RAMFOS_ARGS
    ld (monAfterInitArgs+1),hl
    ld (rfAfterInitArgs+1),hl
    ; Все внутренние адреса переходника корректируются один раз при установке.
    ld hl,(bridgeBase)
    ld de,bridge
    call runMath.sub_hl_de
    ld (bridgeDelta),hl
    ld hl,bridgeRelocations
    ld a,bridgeRelocationsEnd-bridgeRelocations
bridgeRelocate:
    ld e,(hl)
    ld d,0
    push hl
    ld hl,bridgeImage
    add hl,de
    push hl
    ld c,(hl)
    inc hl
    ld b,(hl)
    ld hl,(bridgeDelta)
    add hl,bc
    ex de,hl
    pop hl
    ld (hl),e
    inc hl
    ld (hl),d
    pop hl
    inc hl
    dec a
    jp nz,bridgeRelocate
    ; MON не возвращается в экранный код: его инициализация стирает экран.
    xor a
    ld (IO_COLOR),a
    ld hl,foreignBridge
    ld de,RAMFOS_BRIDGE
    ld bc,foreignBridgeEnd-foreignBridge
    call copyBytes
    ld hl,appArgs
    ld de,RAMFOS_ARGS
    ld bc,128
    call copyBytes
    ld hl,bridgeImage
    GET_DE bridgeBase
    ld bc,bridgeEnd-bridge
    call copyBytes
    ld hl,(bridgeBase)
    ld (loadStageBridge+1),hl
    ld hl,loadStage
    ld de,RUN_LOAD_STAGE
    ld bc,loadStageEnd-loadStage
    call copyBytes
runBodyReady:
    ; Публикация последнего курсора после всех вызовов подготовки.
    ; DOS забирает курсор перед дисковым обменом и возвращает его после.
    ld hl,bodyHandle
    ld de,RUN_BODY_HANDLE
    ld bc,FILE_HANDLE
    call copyBytes
    ld sp,RUN_FILE_SP
    jp RUN_LOAD_STAGE

    INCLUDE "resident.inc"
    INCLUDE "mx-boot.inc"

;----------------------------------------------------------------------------
; MXOS
; Открыть назначенное сменное ядро. Короткие имена сначала искать на C:,
; затем на загрузочном томе. Явное имя с диском использовать буквально.
; вход: mode, monitorGiven, corePath после разбора команды.
; выход: CF/A и runHandle по OPEN_PATH, прочие регистры рабочие.
;----------------------------------------------------------------------------
runOpenCore:
    ld hl,rfPath
    ld a,(mode)
    cp 3
    jp z,.search
    ld hl,coreDefaultPath
    ld a,(monitorGiven)
    or a
    jp z,.search
    ld hl,corePath
    ld a,(coreImplicitDrive)
    or a
    jp z,runOpenPath
.search:
    ld (hl),'C'
    push hl
    call runOpenPath
    pop hl
    ld (hl),BOOT_VOLUME_LETTER
    ret nc
    cp DOS_ERR_NOT_FOUND
    jp z,runOpenPath
    cp DOS_ERR_NO_DRIVER
    jp z,runOpenPath
    ; На MX с ПЗУ 2 КиБ DOS возвращает ARGUMENT для отсутствующего тома C:.
    cp DOS_ERR_ARGUMENT
    jp z,runOpenPath
    cp DOS_ERR_NO_MEDIA
    jp z,runOpenPath
    scf
    ret

; HL = путь ASCIIZ. DOS заполняет runHandle и позиционирует его на начало файла.
; CF/A передают результат OPEN_PATH. AF, BC, DE, HL рабочие.
runOpenPath:
    push hl
    ld hl,runHandle
    ld b,FILE_HANDLE
    xor a
runHandleClear:
    ld (hl),a
    inc hl
    dec b
    jp nz,runHandleClear
    pop hl
    ld (runHandle+FH_BUFFER),hl
    ld a,FILE_MODE_READ
    ld (runHandle+FH_MODE),a
    ld a,FILE_OP_OPEN_PATH
    ld hl,runHandle
    MXOS_CALL_REGS MXOS_DOS_FILEHANDLE
    ret

; Прочитать MON/RF из уже открытого runHandle и скопировать в экран.
readCoreToScreen:
    ld hl,(runHandle+FILE_DESCRIPTOR.size)
    ld (coreRemaining),hl
    ld hl,RAMFOS_TEMP
    ld (coreScreenCursor),hl
coreScreenRead:
    ld hl,(coreRemaining)
    ld a,h
    or a
    jp z,coreScreenCount
    ld hl,0100h
coreScreenCount:
    ld b,h
    ld c,l
    push bc
    ld hl,coreReadBuffer
    call rksRead
    pop de
    ret c
    ld h,b
    ld l,c
    call mon2_cmp_hl_de
    jp nz,runHeaderBad
    push de
    ld hl,coreReadBuffer
    GET_DE coreScreenCursor
    call copyBytes
    PUT_DE coreScreenCursor
    pop de
    ld hl,(coreRemaining)
    ld a,l
    sub e
    ld l,a
    ld a,h
    sbc a,d
    ld h,a
    ld (coreRemaining),hl
    or l
    jp nz,coreScreenRead
    jp runFileClose

coreRemaining: DW 0
coreScreenCursor: DW 0
; Команда для DOS, имя из хвоста EXE и порция сменного ядра нужны
; на разных этапах. К моменту чтения ядра имя уже разобрано в corePath.
coreInput:
monitorTrailer:
coreReadBuffer: DS 0100h,0
    ASSERT MAX_PATH <= 0100h && IMAGE_MONITOR_MAX+2 <= 0100h

;----------------------------------------------------------------------------
; MXOS
;
; Прочитать часть файла RKS через открытый дескриптор.
;
; вход:
;   hl = буфер назначения, bc = запрошенная длина, runHandle открыт на чтение.
;
; выход:
;   При cf = 0 bc = фактическая длина, hl указывает за прочитанными данными. Короткое
;   чтение проверяет вызывающий. При cf = 1 возвращается ошибка DOS.
;----------------------------------------------------------------------------

runFileClose:
    ld hl,runHandle
    ld a,FILE_OP_CLOSE
    MXOS_CALL_REGS MXOS_DOS_FILEHANDLE
    ret

rksRead:
    ld (runHandle+FH_BUFFER),hl
    ld h,b
    ld l,c
    ld (runHandle+FH_COUNT),hl
    ld hl,runHandle
    ld a,FILE_OP_READ
    MXOS_CALL_REGS MXOS_DOS_FILEHANDLE
    ret c
    ld hl,(runHandle+FH_COUNT)
    ld b,h
    ld c,l
    ld hl,(runHandle+FH_BUFFER)
    add hl,bc
    or a
    ret
runNativeHeader:
    ld hl,rksHeader
    ld de,runImageMagic
    ld b,5
runMagicLoop:
    ld a,(de)
    cp (hl)
    jp nz,runHeaderBad
    inc de
    inc hl
    dec b
    jp nz,runMagicLoop
    ld a,(hl)
    cp IMAGE_FLAG_MAIN
    jp z,runHeaderFlagsReady
    cp IMAGE_FLAG_BANK+1
    jp nc,runHeaderBad
runHeaderFlagsReady:
    ld a,(rksHeader+IMAGE_HEADER_BYTES)
    cp IMAGE_HEADER_SIZE
    jp nz,runHeaderBad
    ld a,(rksHeader+IMAGE_MONITOR_BYTES)
    or a
    jp z,runHeaderMode
    cp IMAGE_MONITOR_MAX+1
    jp nc,runHeaderBad
    ld a,(rksHeader+IMAGE_MODE)
    cp IMAGE_MODE_MON
    jp nz,runHeaderBad
    ld a,(rksHeader+5)
    or a
    jp z,runHeaderMode
    cp IMAGE_FLAG_MAIN
    jp nz,runHeaderBad
runHeaderMode:
    ld a,(rksHeader+IMAGE_MODE)
    cp IMAGE_MODE_MXRF+1
    jp nc,runHeaderBad
    ld a,(rksHeader+IMAGE_OPTIONS)
    and IMAGE_OPTION_HW_MASK
    jp z,runHeaderChecksum
    ld hl,runHandle+FILE_DESCRIPTOR.ext
    ld de,exeExtension
    ld c,3
    call option
    jp z,runHeaderHardware
    ld de,comExtension
    ld c,3
    call option
    jp nz,runHeaderBad
runHeaderHardware:
    ld a,(rksHeader+5)
    and IMAGE_FLAG_BANK
    jp nz,runHeaderBad
    ld a,(rksHeader+IMAGE_MODE)
    sub IMAGE_MODE_MON
    cp 2
    jp nc,runHeaderBad
    ld a,(rksHeader+IMAGE_OPTIONS)
    cp IMAGE_OPTION_HW_MX
    jp z,runHeaderChecksum
    cp IMAGE_OPTION_HW_STD
    jp nz,runHeaderBad
runHeaderChecksum:
    ld hl,rksHeader
    ld de,rksHeader+IMAGE_HEADER_CHECKSUM-1
    call bios_calcCS
    ld hl,(rksHeader+IMAGE_HEADER_CHECKSUM)
    ld d,b
    ld e,c
    call mon2_cmp_hl_de
    jp nz,runHeaderBad
    ld hl,(runHandle+FILE_DESCRIPTOR.size+2)
    ld a,h
    or l
    jp nz,runHeaderBad
    ld hl,(rksHeader+10)
    ld a,h
    or l
    jp z,runHeaderBad
    ld (appSize),hl
    ld de,IMAGE_HEADER_SIZE
    ld a,(rksHeader+IMAGE_MONITOR_BYTES)
    or a
    jp z,runHeaderSize
    add a,IMAGE_HEADER_SIZE+2
    ld e,a
runHeaderSize:
    add hl,de
    jp c,runHeaderBad
    GET_DE runHandle+FILE_DESCRIPTOR.size
    call mon2_cmp_hl_de
    jp nz,runHeaderBad
    ld hl,(rksHeader+8)
    ld (appEntry),hl
    GET_DE appLoad
    call mon2_cmp_hl_de
    jp c,runHeaderBad
    ld hl,(appLoad)
    GET_DE appSize
    add hl,de
    jp c,runHeaderBad
    GET_DE appEntry
    call mon2_cmp_hl_de
    jp c,runHeaderBad
    jp z,runHeaderBad
    xor a
    ret
runHeaderBad:
    scf
    ret
;----------------------------------------------------------------------------
; MXOS
;
; Прочитать и проверить назначенный монитор до чтения тела.
; вход: runHandle открыт, IMAGE_MONITOR_BYTES > 0, appSize проверен.
; выход: CF=0 имя ASCIIZ в monitorTrailer, иначе CF=1. AF/BC/DE/HL рабочие.
;----------------------------------------------------------------------------
readNamedMonitor:
    ld hl,(appSize)
    ld de,IMAGE_HEADER_SIZE
    add hl,de
    ld (runHandle+FH_SEEK),hl
    ld hl,0
    ld (runHandle+FH_SEEK+2),hl
    xor a
    ld (runHandle+FH_ORIGIN),a
    ld hl,runHandle
    ld a,FILE_OP_SEEK
    MXOS_CALL_REGS MXOS_DOS_FILEHANDLE
    ret c
    ld a,(rksHeader+IMAGE_MONITOR_BYTES)
    add a,2
    ld b,0
    ld c,a
    ld hl,monitorTrailer
    call rksRead
    ret c
    ld a,(rksHeader+IMAGE_MONITOR_BYTES)
    add a,2
    cp c
    jp nz,runHeaderBad
    ld hl,monitorTrailer
    dec c
    dec c
    add hl,bc
    push hl
    dec hl
    ex de,hl
    ld hl,monitorTrailer
    call bios_calcCS
    pop hl
    ld e,(hl)
    ld (hl),0
    inc hl
    ld d,(hl)
    ld h,b
    ld l,c
    call mon2_cmp_hl_de
    jp nz,runHeaderBad
    ld hl,monitorTrailer
    ld a,(rksHeader+IMAGE_MONITOR_BYTES)
    ld b,a
namedMonitorChar:
    ld a,(hl)
    cp 021h
    jp c,runHeaderBad
    cp 07Fh
    jp nc,runHeaderBad
    inc hl
    dec b
    jp nz,namedMonitorChar
    ; После проверки именованного хвоста вернуть курсор к первому байту программы.
    ld hl,IMAGE_HEADER_SIZE
    ld (runHandle+FH_SEEK),hl
    ld hl,0
    ld (runHandle+FH_SEEK+2),hl
    xor a
    ld (runHandle+FH_ORIGIN),a
    ld hl,runHandle
    ld a,FILE_OP_SEEK
    MXOS_CALL_REGS MXOS_DOS_FILEHANDLE
    ret
runImageMagic:
    MXOS_IMAGE_SIGNATURE
runHandle: DS FILE_HANDLE,0
bodyHandle: DS FILE_HANDLE,0
; BC=вычисленная сумма, HL=два байта суммы из RKS; CF=несовпадение.
rksChecksum:
    ld e,(hl)
    inc hl
    ld d,(hl)
    ld h,b
    ld l,c
    call mon2_cmp_hl_de
    ret z
    scf
    ret
foreignBridge:
; Monitor-2 может очистить и экранный код, и весь экранный стек.
; После его инициализации продолжаем из 8C00h, затем ставим стек игры.
monAfterInitSP:
    ld sp,0
monAfterInitHardware:
    ld a,0
    or a
    ld hl,0C800h
    jp z,RAMFOS_BRIDGE+monAfterInitGo-foreignBridge
    cp IMAGE_OPTION_HW_MX
    jp nz,RAMFOS_BRIDGE+monAfterInitReturn-foreignBridge
    xor a
    ld (IO_PAGE_RAM-0800h),a
monAfterInitReturn:
    ld hl,RAMFOS_BRIDGE+monClassicReturn-foreignBridge
    ld a,0C3h
    ld (0C000h),a
    ld (0C001h),hl
    ld (0C801h),hl
monAfterInitGo:
    push hl
monAfterInitArgs:
    ld de,0
monAfterInitEntry:
    ld hl,0
    jp (hl)
monClassicReturn:
    xor a
    ld (IO_PAGE_RAM-0800h),a
    ld (IO_PAGE_ROM),a
    jp 0

; Верхняя программа уже на месте. Вход RAMFOS принимает HL/DE,
; устанавливает свой стек и адрес возврата в MXOS2.
rfAfterCopy:
rfAfterInitArgs:
    ld de,0
rfAfterInitEntry:
    ld hl,0
    jp RAMFOS_START
foreignBridgeEnd:
    ASSERT foreignBridgeEnd-foreignBridge <= RAMFOS_ARGS-RAMFOS_BRIDGE

;----------------------------------------------------------------------------
; MXOS
;
; Сравнить ключ RUN с именем без учёта регистра.
;
; вход:
;   hl и de указывают на сравниваемые строки, c задаёт число символов для bios_stricmp.
;
; выход:
;   z = 1 при совпадении, hl сохранён. Для остальных регистров действует контракт
;   bios_stricmp.
;----------------------------------------------------------------------------

option:
    push hl
    MXOS_CALL_REGS MXOS_BIOS_STRICMP
    pop hl
    ret
; HL — имя до пробела/терминатора, сохраняется позиция разделителя.

;----------------------------------------------------------------------------
; MXOS
;
; Сформировать путь сменного ядра по аргументу команды RUN.
;
; вход:
;   hl указывает на первый символ имени. Завершает имя пробел или байт ниже 20h.
;   Рабочий буфер corePath вмещает MAX_PATH байтов.
;
; выход:
;   При cf = 0 в corePath находится строка с нулём, hl указывает на разделитель. При
;   отсутствии явных диска и расширения подставляются C:\DOS и суффикс monSuffix
;   соответственно. При пустом или слишком длинном имени cf = 1.
;----------------------------------------------------------------------------

coreName:
    xor a
    ld (coreImplicitDrive),a
    ld a,(hl)
    cp 021h
    jp c,coreBad
    ld b,MAX_PATH-1
    ld de,corePath
    push hl
    inc hl
    ld a,(hl)
    cp ':'
    pop hl
    jp z,coreCopyStart
    ld a,1
    ld (coreImplicitDrive),a
    push hl
    ld hl,monSystemDirectory
    ld bc,monSystemDirectoryEnd-monSystemDirectory
    call copyBytes
    pop hl
    ld b,MAX_PATH-1-(monSystemDirectoryEnd-monSystemDirectory)
coreCopyStart:
    ld c,0
coreCopy:
    ld a,(hl)
    cp ' '+1
    jp c,coreEnd
    cp '.'
    jp nz,coreChar
    inc c
coreChar:
    ld (de),a
    inc de
    inc hl
    dec b
    jp nz,coreCopy
    scf
    ret
coreEnd:
    ld a,c
    or a
    jp nz,coreTerm
    ld a,b
    cp 4
    jp c,coreBad
    push hl
    ld hl,monSuffix
    ld bc,4
    call copyBytes
    pop hl
coreTerm:
    xor a
    ld (de),a
    ret
coreBad:
    scf
    ret

;----------------------------------------------------------------------------
; MXOS
;
; Последовательно скопировать блок для загрузчика RUN.
;
; вход:
;   hl = источник, de = назначение, bc = ненулевая длина. Запись вперёд не должна
;   уничтожать ещё не прочитанные байты.
;
; выход:
;   hl и de продвинуты на длину, bc = 0, a = 0, z = 1, cf = 0.
;----------------------------------------------------------------------------

copyBytes:
    ld a,(hl)
    ld (de),a
    inc hl
    inc de
    dec bc
    ld a,b
    or c
    jp nz,copyBytes
    ret
usage:
    ld hl,txtUsage
    jp error
notFound:
    ld hl,txtNotFound
    jp error
badImage:
    ld hl,txtBad
    jp error
;----------------------------------------------------------------------------
; MXOS. Объяснить отказ заявки нижней MAIN до переключения профиля.
; вход: claimError — A = ошибка DOS, BC = запрошено байт от нуля.
;   mainMemoryError — HL = требуемая исключающая граница нижней MAIN.
; выход: через error, CF=1, регистры рабочие.
;----------------------------------------------------------------------------
claimError:
    ld h,b
    ld l,c
    cp MEM_ERROR_NOMEM
    jp z,mainMemoryError
    ld hl,txtMainBusy
    cp MEM_ERROR_ACTIVE
    jp z,error
    ld hl,txtClaimError
    jp reportError
mainMemoryError:
    ld (mainClaimEnd),hl
    ld hl,txtMainMemory
    jp error
profileError:
    ld hl,txtProfile
    jp reportError
upperRamfos:
    ld hl,txtUpperRamfos
;----------------------------------------------------------------------------
; MXOS. Закрыть ресурсы RUN и показать причину отказа до возврата в оболочку.
; вход: HL = сообщение ASCIIZ, управление и аппаратура ещё в MAIN/MX.
; reportError дополнительно принимает A = код для печати в hex, 0 без кода.
; выход: CF=1 после нового нажатия клавиши. Восстановлены диск и кодировка
; вызывающего, регистры рабочие. Матрица MX доступна и при выбранном CtrlMon2.
;----------------------------------------------------------------------------
error:
    xor a
reportError:
    push af
    push hl
    ld a,(adapterGameOpen)
    or a
    jp z,.core
    ld hl,adapterRequest+MON_LOAD.game
    ld a,FILE_OP_CLOSE
    MXOS_CALL_REGS MXOS_DOS_FILEHANDLE
.core:
    ld a,(runHandle+FH_STATE)
    or a
    call nz,runFileClose
    ld a,(bodyHandleLive)
    or a
    jp z,.drive
    ld hl,bodyHandle
    ld a,FILE_OP_CLOSE
    MXOS_CALL_REGS MXOS_DOS_FILEHANDLE
.drive:
    ld a,(callerDrive)
    ld e,1
    MXOS_CALL_REGS MXOS_DOS_FILE_GET_SET_DRIVE
    ld hl,(cacheToken)
    ld a,h
    or l
    jp z,errorCacheReady
    ld a,1
    MXOS_CALL_REGS MXOS_BIOS_GLYPH_CACHE
errorCacheReady:
    xor a
    call FONT_ENGINE_ENCODING
    pop hl
    ld a,COLOR_BIOS
    ld (IO_COLOR),a
    call mon2_printStringOld
    pop af
    or a
    jp z,.sizes
    MXOS_CALL_REGS MXOS_BIOS_PRINT_HEX_BYTE
.sizes:
    ld hl,(mainClaimEnd)
    ld a,h
    or l
    jp z,.prompt
    ld hl,txtAvailable
    call mon2_printStringOld
    call mx_getMemTop
    inc hl
    ex de,hl
    ld b,0
    MXOS_CALL_REGS MXOS_BIOS_PRINT_DEC_WORD
    ld hl,txtRequired
    call mon2_printStringOld
    GET_DE imageBytes
    ld b,0
    MXOS_CALL_REGS MXOS_BIOS_PRINT_DEC_WORD
    ld hl,(mainClaimEnd)
    call mon2_cmp_hl_de
    jp z,.prompt
    ld hl,txtMainClaim
    call mon2_printStringOld
    GET_DE mainClaimEnd
    ld b,0
    MXOS_CALL_REGS MXOS_BIOS_PRINT_DEC_WORD
.prompt:
    ld hl,txtAnyKey
    call mon2_printStringOld
.release:
    call ioMxKeyScan
    inc a
    jp nz,.release
.key:
    call ioMxKeyScan
    inc a
    jp z,.key
    ld a,(callerKoi)
    call FONT_ENGINE_ENCODING
    scf
    ret

bridgeImage:
bridge:
    ld sp,RAMFOS_VIDEO_SP
    ld hl,0
bridgeSize:
    ld bc,0
bridgeLoad:
    ld de,0
    ld a,b
    or c
bridgeReloc0:
    call nz,bridgeMove
bridgeReloc1:
    ld a,(bridgeMode)
    ld hl,RAMFOS_TEMP
    ld de,0C000h
    ld bc,01000h
    cp 3
bridgeReloc3:
    jp nz,bridgeCore
    ld bc,RAMFOS_CORE_SIZE
bridgeCore:
bridgeReloc4:
    call bridgeMove
bridgeReloc5:
    ld a,(bridgeMode)
    cp 3
bridgeReloc6:
    jp nz,bridgeSTD
    ld hl,RAMFOS_TEMP+RAMFOS_CORE_SIZE
    ld de,RAMFOS_HIGH_ADDR
    ld bc,RAMFOS_HIGH_SIZE
bridgeReloc7:
    call bridgeMove
    jp RAMFOS_BRIDGE+rfAfterCopy-foreignBridge
bridgeSTD:
    ld a,0B6h
    ld (IO_TIMER_MODE),a
    ld a,076h
    ld (IO_TIMER_MODE),a
    ld a,036h
    ld (IO_TIMER_MODE),a
    ld a,00Ah
    ld (IO_KEYB_MODE),a
bridgeMxColor:
    ld a,0
    ld (IO_COLOR),a
    ld a,3
    ld (IO_PAGE_STD),a
    ld (IO_COLOR-07FEh),a
    ld a,082h
    ld (0F803h),a
    xor a
    ld (0F802h),a
bridgeMonSP:
    ld sp,MON2_STACK
    ld hl,RAMFOS_BRIDGE+monAfterInitSP-foreignBridge
    push hl
bridgeInit:
    jp 0C444h
; Неперекрывающиеся диапазоны: тело 0000h -> верхнее ОЗУ,
; ядро 9000h -> C000h/F800h. BC>0; AF/BC/DE/HL разрушаются.
; Свой копировальщик, без вызовов уже заменяемого DOS.
; Полный блок: 135 тактов/4 байта, четыре чтения и четыре записи.

;----------------------------------------------------------------------------
; MXOS
;
; Перенести тело программы или сменное ядро при переключении среды RUN.
;
; вход:
;   hl = начало источника, de = начало назначения, bc = ненулевой размер в байтах.
;   Диапазоны не перекрываются, код переходника доступен на всём протяжении переноса.
;
; выход:
;   Байты скопированы в порядке возрастания адресов без обращения к DOS. af, bc, de и
;   hl рабочие.
;----------------------------------------------------------------------------

bridgeMove:
    ld a,c
    and 3
bridgeReloc16:
    jp z,bridgeCopyBlocks
bridgeCopyByte:
    ld a,(hl)
    ld (de),a
    inc hl
    inc de
    dec bc
    ld a,c
    and 3
bridgeReloc17:
    jp nz,bridgeCopyByte
    ld a,b
    or c
    ret z
bridgeCopyBlocks:
    DUP 4
        ld a,(hl)
        ld (de),a
        inc hl
        inc de
    EDUP
    dec bc
    dec bc
    dec bc
    dec bc
    ld a,b
    or c
bridgeReloc18:
    jp nz,bridgeCopyBlocks
    ret
bridgeMode: DB 0
bridgeEnd:
    ASSERT bridgeEnd-bridge <= 0100h

bridgeRelocations:
    DB bridgeReloc0+1-bridge
    DB bridgeReloc1+1-bridge
    DB bridgeReloc3+1-bridge
    DB bridgeReloc4+1-bridge
    DB bridgeReloc5+1-bridge
    DB bridgeReloc6+1-bridge
    DB bridgeReloc7+1-bridge
    DB bridgeReloc16+1-bridge
    DB bridgeReloc17+1-bridge
    DB bridgeReloc18+1-bridge
bridgeRelocationsEnd:

; HL — дескриптор приложения, DE — приёмник имени RAMFOS (9+3).
runFontFileName:
    ld bc,8
    call copyBytes
    ld a,020h
    ld (de),a
    inc de
    ld bc,3
    jp copyBytes
; MXOS. Вывести ядро и аппаратуру по mode (MX, STD, MON, RF).
; Две строки, AF/BC/DE/HL рабочие.
announceMode:
    ld a,(mode)
    ld hl,launchMx
    or a
    jp z,mon2_printStringOld
    dec a
    ld hl,launchStd
    jp z,mon2_printStringOld
    dec a
    ld hl,launchMon
    jp z,.mon
    ld hl,launchRf
    call mon2_printStringOld
    ld hl,hardwareMx
    call announceHardware
    ld hl,rfFontText
    jp mon2_printStringOld
.mon:
    ld a,(monitorGiven)
    or a
    jp nz,.named
    call mon2_printStringOld
    ld hl,hardwareStd
    call announceHardware
    ld hl,monitorFontText
    jp mon2_printStringOld
.named:
    ld hl,launchNamed
    call mon2_printStringOld
    ld hl,hardwareProfile
    call announceHardware
    ld hl,foreignFontText
    jp mon2_printStringOld
announceHardware:
    ld a,(gameHardware)
    or a
    jp z,mon2_printStringOld
    cp IMAGE_OPTION_HW_MX
    ld hl,hardwareMx
    jp z,mon2_printStringOld
    ld hl,hardwareStd
    jp mon2_printStringOld

; Режим 4 (MODE=5) допускает только нижние программы. CF=1 требует -RF.
resolveMxrf:
    ld a,(mode)
    cp 4
    jp z,.mxrf
    or a
    ret
.mxrf:
    ld a,(appLoad+1)
    cp 0C0h
    ccf
    ret c
    ld a,BIOS_PROFILE_RAMFOS
    ld (residentProfile),a
    xor a
    ld (mode),a
    ret
keyMXBOOT: DB "MXBOOT"
keyMXRF: DB "MXRF"
keyMXOS: DB "MXOS"
keyMX:          DB "MX"
keyRF:          DB "RF"
keySTD:         DB "STD"
keyMON:         DB "MON"
keyKOI7:        DB "KOI7"
monSystemDirectory: DB BOOT_VOLUME_LETTER,':',05Ch,"DOS",05Ch
monSystemDirectoryEnd:
monSuffix:      DB ".MON"
monExtension:   DB "MON"
exeExtension:   DB "EXE"
comExtension:   DB "COM"
rfPath:         DB BOOT_VOLUME_LETTER,':',05Ch,"DOS",05Ch,"RAMFOS.MON",0
coreDefaultPath: DB BOOT_VOLUME_LETTER,':',05Ch,"DOS",05Ch,"MONITOR2.MON",0
coreImplicitDrive: DB 0
corePath:        BLOCK MAX_PATH,0
monitorGiven:    DB 0
appArgs:        BLOCK  128,0
mode:           DB     0FFh
gameHardware:   DB     0
appLoad:        DW     0
appEntry:       DW     0
appSize:        DW     0
imageBytes:     DW     0
appMemoryEnd:   DW     0
mainClaimEnd:   DW     0

rksHeader:      BLOCK  FILE_EXEC_PREFIX,0
bridgeBase:     DW     0
bridgeDelta:    DW     0
staged:         DB     0
callerDrive:    DB     0
callerKoi:      DB     0
residentProfile: DB BIOS_PROFILE_MXOS
launchKoi:      DB     0
bodyHandleLive: DB     0
monSP:          DW     07FFFh
monInit:        DW     0C444h
launchMx:  DB "BIOS: RAMFOS core",10,"Hardware: MX",10,0
launchStd: DB "BIOS: Monitor-2 core",10,"Hardware: STD",10,0
launchMon: DB "BIOS: Monitor-2 replace",10,0
launchNamed: DB "BIOS: named monitor",10,0
launchRf:  DB "BIOS: RAMFOS replace",10,0
hardwareMx: DB "Hardware: MX",10,0
hardwareStd: DB "Hardware: STD",10,0
hardwareProfile: DB "Hardware: monitor profile",10,0
monitorFontText: DB "FONT: Monitor-2  KOI-7",10,0
rfFontText:      DB "FONT: RAMFOS  KOI-8",10,0
foreignFontText: DB "FONT/KOI: supplied by core",10,0
txtUsage:       DB     "RUN 3: FILE [-MXOS|-MXRF|-STD|-MON[:FILE]|-RF|-MXBOOT] [-KOI7] [-EXCLUSIVE]",0
txtNotFound:    DB     "File not found",0
txtBad:         DB     "Bad image or address range",0
txtProfile:     DB     "BIOS profile error ",0
txtMainBusy:    DB     "MAIN memory in use",0
txtClaimError:  DB     "MAIN memory claim error ",0
txtMainMemory:  DB     "Not enough MAIN memory",0
txtAvailable:   DB     0Ah,"Bytes available: ",0
txtRequired:    DB     0Ah,"Bytes required: ",0
txtMainClaim:   DB     0Ah,"MAIN requested by RUN: ",0
txtAnyKey:      DB     0Ah,"Press any key to continue",0
txtUpperRamfos: DB     "Upper RAMFOS: use -RF",0
    MODULE runMath
    DEFINE MATH_SUB
    INCLUDE "../../sdk/asm/lib/math.inc"
    ENDMODULE
; RUN до входа проверил диапазон тела и сохранил курсор открытого FILE_HANDLE.
; DOS читает файл непосредственно в MAIN. После первой записи в 0000h отказ ведёт к Reset.
; Все внутренние ссылки блока вычисляются относительно конечного RUN_LOAD_STAGE.
loadStage:
    ld hl,RUN_BODY_HANDLE
    ld a,FILE_OP_READ
    MXOS_CALL_REGS MXOS_DOS_FILEHANDLE
    jp c,RUN_LOAD_STAGE+loadStageError-loadStage
    ld hl,(RUN_BODY_HANDLE+FH_COUNT)
loadStageCount:
    ld de,0
    call mon2_cmp_hl_de
    jp nz,RUN_LOAD_STAGE+loadStageError-loadStage
loadStageRks:
    ld a,0
    or a
    jp z,RUN_LOAD_STAGE+loadStageClose-loadStage
    ld hl,RUN_LOAD_STAGE+loadStageChecksum+1-loadStage
    ld (RUN_BODY_HANDLE+FH_BUFFER),hl
    ld hl,2
    ld (RUN_BODY_HANDLE+FH_COUNT),hl
    ld hl,RUN_BODY_HANDLE
    ld a,FILE_OP_READ
    MXOS_CALL_REGS MXOS_DOS_FILEHANDLE
    jp c,RUN_LOAD_STAGE+loadStageError-loadStage
    ld hl,(RUN_BODY_HANDLE+FH_COUNT)
    dec hl
    dec hl
    ld a,h
    or l
    jp nz,RUN_LOAD_STAGE+loadStageError-loadStage
loadStageClose:
    ld hl,RUN_BODY_HANDLE
    ld a,FILE_OP_CLOSE
    MXOS_CALL_REGS MXOS_DOS_FILEHANDLE
    jp c,RUN_LOAD_STAGE+loadStageError-loadStage
loadStageDrive:
    ld a,0
    ld e,1
    MXOS_CALL_REGS MXOS_DOS_FILE_GET_SET_DRIVE
    jp c,RUN_LOAD_STAGE+loadStageError-loadStage
loadStageBegin:
    ld hl,0
loadStageEndAddress:
    ld de,0
    call bios_calcCS
loadStageChecksum:
    ld hl,0
    ld d,b
    ld e,c
    call mon2_cmp_hl_de
    jp nz,RUN_LOAD_STAGE+loadStageError-loadStage
loadStageBridge:
    jp 0
loadStageError:
    xor a
    ld (IO_PAGE_ROM),a
    jp 0
loadStageEnd:
    ASSERT RAMFOS_ARGS+128 <= RAMFOS_CONTEXT_END
    ASSERT loadStageEnd-loadStage <= CMD_LINE_SIZE
    ASSERT RUN_BODY_HANDLE+FILE_HANDLE <= BIOS_TEMP_BUFFER_END
    ASSERT RUN_STAGE_SP <= 0F000h
    ASSERT RUN_FILE_SP-MEM_IO_SYSTEM == 0140h
    ASSERT $ < RAMFOS_BRIDGE

appName:        BLOCK  MAX_PATH,0
cacheToken:     DW     0
    END
