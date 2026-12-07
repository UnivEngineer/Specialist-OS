; MKEXE.COM — преобразование игровых и системных контейнеров на «Специалисте».
    INCLUDE "../../sdk/asm/mxos.inc"
    INCLUDE "../../sdk/asm/formats/font.inc"
    INCLUDE "../../sdk/asm/formats/relocations.inc"

MKEXE_LOAD_ADDR       = 0100h
IMAGE_FLAGS         = IMAGE_FLAG_MAIN
IMAGE_API           = 2
IMAGE_MEMORY_POLICY = IMAGE_POLICY_MANAGED

; Общие поля заголовков MX.
HDR_VERSION      = 4
HDR_FLAGS        = 5
HDR_LOAD         = 6
HDR_ENTRY        = 8
HDR_SIZE         = 10
HDR_SUM          = 12
V1_SIZE          = 16
RKS_HEADER_SIZE  = 4
RKS_TRAILER_SIZE = 2
BLOCK_SIZE       = 1024
ARG_LIMIT        = CMD_LINE_SIZE-2
OPT_LOAD         = 1
OPT_ENTRY        = 2
OPT_BEGIN        = 4
OPT_END          = 8
OPT_POLICY       = 16

    MACRO GET_DE address
        push hl
        ld hl,(address)
        ex de,hl
        pop hl
    ENDM

    ORG MKEXE_LOAD_ADDR

;----------------------------------------------------------------------------
; MXOS
;
; Запустить конвертер в MAIN с временной сменой кодировки консоли.
;
; вход:
;   de указывает на строку параметров с нулём в конце. DOS передал управление программе
;   через обычную точку входа.
;
; выход:
;   После convert прежняя кодировка восстанавливается через FONT_ENGINE_ENCODING. Вход
;   использует стек вызывающего.
;----------------------------------------------------------------------------

exeStart:
    ld hl,bssStart
    ld bc,EXE_WORK
.zero:
    ld (hl),0
    inc hl
    dec bc
    ld a,b
    or c
    jp nz,.zero
    ld a,0FFh
    ld (work.wizard.attr),a
    push de
    ld e,0
    MXOS_CALL_REGS MXOS_DOS_FILE_GET_SET_DRIVE
    ld (work.txn.savedDrive),a
    pop de
    ld a,(bios_upper.koi7)
    push af
    xor a
    call FONT_ENGINE_ENCODING
    call convert
exeRestoreEncoding:
    pop af
    push hl
    call FONT_ENGINE_ENCODING
    call selectCallerDrive
    pop hl
    ret

;----------------------------------------------------------------------------
; MXOS
;
; Преобразовать файл RAW, RKS или исполняемый контейнер по параметрам MKEXE.COM.
;
; вход:
;   de = адрес строки параметров с завершающим нулём. Доступны рабочая область
;   программы и службы файлового ввода-вывода DOS.
;
; выход:
;   hl = статус завершения. Выбранная операция создаёт или обновляет целевой файл;
;   диагностические сообщения выводятся на консоль. af, bc и de изменяются.
;----------------------------------------------------------------------------

convert:
    ld hl,work.command
    ld b,ARG_LIMIT
.copyArgs:
    ld a,(de)
    or a
    jp z,.copied
    ld (hl),a
    inc de
    inc hl
    dec b
    jp nz,.copyArgs
.copied:
    ld (hl),0
    ld (work.argEnd),hl
    ld hl,banner
    call mon2_printStringOld
    ld hl,work.command
    ld (work.argCursor),hl

.parsePaths:
    call nextArg
    jp z,.pathsDone
    ld a,(hl)
    cp '-'
    jp z,.earlyOption
    ex de,hl
    ld hl,(work.sourcePath)
    ld a,h
    or l
    jp z,.source
    ld hl,(work.targetPath)
    ld a,h
    or l
    jp nz,invalidCommand
    ex de,hl
    ld (work.targetPath),hl
    jp .parsePaths
.source:
    ex de,hl
    ld (work.sourcePath),hl
    jp .parsePaths
.earlyOption:
    ld a,1
    ld (work.batch),a
    inc hl
    ld de,helpName
    call sameText
    jp z,showUsage
    ld de,rawName
    call sameText
    jp nz,.parsePaths
    ld a,1
    ld (work.rawInput),a
    jp .parsePaths

.pathsDone:
    ld a,(work.batch)
    or a
    jp nz,.batchPaths
    call wizardSource
    jp c,cancelled
    jp .open
.batchPaths:
    ld hl,(work.sourcePath)
    ld a,h
    or l
    jp z,invalidCommand
    ld hl,(work.targetPath)
    ld a,h
    or l
    jp z,invalidCommand
.open:
    call cpuOpenSource
    jp c,openError

    ld hl,(work.inputHandle+FILE_DESCRIPTOR.size+2)
    ld a,h
    or l
    jp nz,tooLarge
    ld hl,(work.inputHandle+FILE_DESCRIPTOR.size)
    ld (work.bodySize),hl
    ld a,h
    or l
    jp z,badSource
    ld hl,IMAGE_BSS_UNKNOWN
    ld (work.header+IMAGE_BSS),hl
    call importHeader
    jp c,badSource
    call cpuImport
    jp c,badSource
    call relocValidate
    jp c,badSource
    call scanBody
    jp c,badSource
    call selectCallerDrive
    jp c,closeAndFailDrive
    ld a,(work.batch)
    or a
    jp nz,.switches
    call wizardOptions
    jp c,declined
    jp .optionsDone
.switches:

    ld hl,work.command
    ld (work.argCursor),hl
.parseOptions:
    call nextArg
    jp z,.optionsDone
    ld a,(hl)
    cp '-'
    jp nz,.parseOptions
    inc hl
    call applyOption
    jp nc,.parseOptions
    jp invalidMetadata
.optionsDone:
    ld hl,(work.targetPath)
    call extension
    ld de,outputTypes
    call lookup
    jp c,invalidMetadata
    ld (work.outputKind),a
    call relocPrepareOutput
    jp c,invalidMetadata
    call finishHeader
    jp c,invalidMetadata
    ld a,(work.outputKind)
    cp 1
    jp nz,.checkKind
    ld (work.rksOutput),a
    ld hl,(work.header+HDR_ENTRY)
    GET_DE work.header+HDR_LOAD
    call mon2_cmp_hl_de
    jp nz,invalidMetadata
.checkKind:
    ld a,(work.outputKind)
    cp 2
    jp nz,.save
    ld a,(work.monitorTailBytes)
    or a
    jp nz,invalidMetadata
.save:
    call saveTransaction
    ret c
    ld hl,savedText
    call mon2_printStringOld
    ld hl,(work.targetPath)
    call FONT_ENGINE_RAWZ
    ld hl,loadText
    call mon2_printStringOld
    ld hl,(work.header+HDR_LOAD)
    call mx_printHexWord
    ld hl,entryText
    call mon2_printStringOld
    ld hl,(work.header+HDR_ENTRY)
    call mx_printHexWord
    ld c,10
    call mon2_printCharOld
    ld hl,0
    ret

showUsage:
    ld hl,usage
    call mon2_printStringOld
    ld hl,0
    ret
invalidCommand:
    ld hl,invalidCommandText
    jp fail
openError:
    ld hl,openErrorText
    jp fail
tooLarge:
    ld hl,tooLargeText
    jp closeAndFail
invalidMetadata:
    ld hl,metadataErrorText
    jp closeAndFail
badSource:
    ld hl,readErrorText
    jp closeAndFail
closeAndFailDrive:
    ld hl,driveErrorText
    jp closeAndFail
closeAndFail:
    push hl
    call closeInput
    pop hl
fail:
    call mon2_printStringOld
    ld hl,1
    ret
declined:
    call closeInput
cancelled:
    ld hl,1
    ret

;----------------------------------------------------------------------------
; MXOS
;
; Выделить очередной аргумент в рабочей копии командной строки.
;
; вход:
;   work.argCursor = текущая позиция, work.argEnd = адрес завершающего нуля. Буфер
;   доступен для записи.
;
; выход:
;   z = 1 по достижении конца. При nz регистр hl указывает на аргумент с нулём в конце.
;   Разделительный пробел заменяется нулём, work.argCursor продвигается.
;----------------------------------------------------------------------------

nextArg:
    ld hl,(work.argCursor)
    GET_DE work.argEnd
.skip:
    call mon2_cmp_hl_de
    ret z
    ld a,(hl)
    inc hl
    or a
    jp z,.skip
    cp ' '
    jp z,.skip
    dec hl
    push hl
.scan:
    ld a,(hl)
    or a
    jp z,.end
    cp ' '
    jp z,.split
    inc hl
    jp .scan
.split:
    ld (hl),0
    inc hl
.end:
    ld (work.argCursor),hl
    pop hl
    ld a,1
    or a
    ret

;----------------------------------------------------------------------------
; MXOS
;
; Распознать контейнер MX v1/v2/v3 или RKS и выделить его полезную нагрузку.
;
; вход:
;   work.inputHandle открыт для чтения, work.bodySize = размер файла. Ненулевой
;   work.rawInput задаёт принудительный RAW.
;
; выход:
;   cf = 0 при успехе. Для контейнера заполнены смещение и длина нагрузки и данные
;   заголовка. Для RAW остаются исходные значения. cf = 1 при ошибке формата или
;   чтения. af, bc, de и hl рабочие.
;----------------------------------------------------------------------------

importHeader:
    ld a,(work.rawInput)
    or a
    ret nz
    ld hl,(work.bodySize)
    ld de,V1_SIZE
    call mon2_cmp_hl_de
    jp c,.tryRks
    ld de,IMAGE_HEADER_SIZE
    call mon2_cmp_hl_de
    jp c,.probe
    ex de,hl
.probe:
    ld b,h
    ld c,l
    ld de,work.prefix
    call readInput
    ret c
    ld hl,(work.prefix)
    ld de,020CDh
    call mon2_cmp_hl_de
    jp nz,.tryRks
    ld hl,(work.prefix+2)
    ld de,'M'+'X'*256
    call mon2_cmp_hl_de
    jp nz,.tryRks

    ld a,(work.prefix+HDR_VERSION)
    cp IMAGE_RELOC_VERSION
    jp z,relocImportHeader
    dec a
    ld hl,V1_SIZE
    jp z,.mxSize
    dec a
    jp nz,invalid
    ld hl,IMAGE_HEADER_SIZE
.mxSize:
    ld a,1
    ld (work.hasAddresses),a
    ld (work.bodyOffset),hl
    ex de,hl
    ld hl,(work.bodySize)
    call subtract
    ret c
    ld a,(work.bodyOffset)
    cp IMAGE_HEADER_SIZE
    jp nz,.checkBodySize
    ld a,(work.prefix+IMAGE_MONITOR_BYTES)
    or a
    jp z,.checkBodySize
    cp IMAGE_MONITOR_MAX+1
    jp nc,invalid
    add a,2
    ld (work.monitorTailBytes),a
    ld e,a
    ld d,0
    call subtract
    ret c
.checkBodySize:
    GET_DE work.prefix+HDR_SIZE
    call mon2_cmp_hl_de
    jp nz,invalid
    ld (work.bodySize),hl
    ld hl,(work.bodyOffset)
    ld de,work.prefix-3
    add hl,de
    ex de,hl
    ld hl,work.prefix
    call bios_calcCS
    inc hl
    ld e,(hl)
    inc hl
    ld d,(hl)
    ld h,b
    ld l,c
    call mon2_cmp_hl_de
    jp nz,invalid

    ld hl,(work.prefix+HDR_SUM)
    ld (work.expectedSum),hl
    ld hl,(work.bodyOffset)
    ld a,l
    cp IMAGE_HEADER_SIZE
    jp nz,.v1
    ld a,(work.prefix+IMAGE_HEADER_BYTES)
    cp IMAGE_HEADER_SIZE
    jp nz,invalid
    ld a,(work.monitorTailBytes)
    or a
    call nz,importMonitorTail
    ret c
    ld de,work.prefix+IMAGE_HEADER_SIZE
    jp .copyHeader
.v1:
    ld a,(work.prefix+HDR_FLAGS)
    or a
    jp z,.v1Copy
    ld hl,0
    ld (work.header+IMAGE_BSS),hl
    ld a,IMAGE_API
    ld (work.header+IMAGE_API_VERSION),a
.v1Copy:
    ld de,work.prefix+IMAGE_BSS
.copyHeader:
    ld hl,work.prefix
    ld bc,work.header
    call mon2_memcpy_bc_hl
    or a
    ret

.tryRks:
    ld hl,(work.sourcePath)
    call extension
    ld de,rksExtension
    call sameText
    jp nz,.raw
    ld a,1
    ld (work.hasAddresses),a
    ld hl,(work.bodySize)
    ld de,RKS_HEADER_SIZE+RKS_TRAILER_SIZE+1
    call mon2_cmp_hl_de
    jp c,invalid
    ld hl,0
    call seekInput
    ret c
    ld de,work.prefix
    ld bc,RKS_HEADER_SIZE
    call readInput
    ret c
    ld hl,(work.prefix)
    ld (work.header+HDR_LOAD),hl
    ld (work.header+HDR_ENTRY),hl
    ld hl,(work.prefix+2)
    GET_DE work.prefix
    call subtract
    ret c
    inc hl
    push hl
    ld hl,(work.bodySize)
    ld de,RKS_HEADER_SIZE+RKS_TRAILER_SIZE
    call subtract
    pop de
    call mon2_cmp_hl_de
    jp nz,invalid
    ld (work.bodySize),hl
    ld hl,RKS_HEADER_SIZE
    ld (work.bodyOffset),hl
    ld hl,(work.inputHandle+FILE_DESCRIPTOR.size)
    dec hl
    dec hl
    call seekInput
    ret c
    ld de,work.expectedSum
    ld bc,RKS_TRAILER_SIZE
    jp readInput
.raw:
    or a
    ret

;----------------------------------------------------------------------------
; MXOS
;
; Вычислить контрольную сумму нагрузки до записи выходного файла.
; Для склейки блоков учитывается последний байт каждого блока в старшей сумме.
; Вклад последнего байта всей нагрузки вычитается один раз в конце.
;
; вход:
;   work.inputHandle открыт, work.bodyOffset и work.bodySize задают нагрузку. Перед
;   первым блоком work.bodySum = 0.
;
; выход:
;   work.bodySum содержит сумму всей нагрузки при cf = 0. Для контейнера сумма сверена
;   с work.expectedSum. cf = 1 при пустой нагрузке, ошибке чтения или несовпадении
;   суммы. af, bc, de и hl рабочие.
;----------------------------------------------------------------------------

scanBody:
    ld hl,(work.bodySize)
    ld a,h
    or l
    jp z,invalid
    ld (work.remaining),hl
    ld hl,(work.bodyOffset)
    call seekInput
    ret c
.chunk:
    call relocBodyBlock
    ret c
    ld hl,work.buffer-1
    add hl,bc
    ex de,hl
    ld hl,work.buffer
    call bios_calcCS
    ld a,b
    adc a,(hl)
    ld b,a
    ld a,(hl)
    ld hl,(work.bodySum)
    add hl,bc
    ld (work.bodySum),hl
    ld e,a
    ld hl,(work.remaining)
    ld a,h
    or l
    jp nz,.chunk

    ld hl,(work.bodySum)
    ld a,l
    sub e
    ld a,h
    sbc a,e
    ld h,a
    ld (work.bodySum),hl
    ld a,(work.reloc.patch)
    or a
    ret nz
    ld a,(work.bodyOffset)
    or a
    ret z
    GET_DE work.expectedSum
    call mon2_cmp_hl_de
    ret z
invalid:
    scf
    ret

;----------------------------------------------------------------------------
; MXOS
;
; Проверить байт пути сменного ядра по правилам формата COM/EXE.
;
; вход:
;   A = символ, B = его смещение. Для двоеточия первая буква диска уже
;   находится в work.monitorTail.
;
; выход:
;   CF=0 для допустимого байта, CF=1 для ошибочного. AF рабочий.
;----------------------------------------------------------------------------

monitorCharacter:
    cp ':'
    jp nz,.character
    ld a,b
    cp 1
    jp nz,invalid
    ld a,(work.monitorTail)
    and 0DFh
    cp 'A'
    jp c,invalid
    cp 'Z'+1
    jp nc,invalid
    jp .valid
.character:
    cp '/'
    jp z,.valid
    cp 05Ch
    jp z,.valid
    cp '_'
    jp z,.valid
    cp '.'
    jp z,.valid
    cp '~'
    jp z,.valid
    cp '-'
    jp z,.valid
    cp '0'
    jp c,invalid
    cp '9'+1
    jp c,.valid
    and 0DFh
    cp 'A'
    jp c,invalid
    cp 'Z'+1
    jp nc,invalid
.valid:
    or a
    ret

;----------------------------------------------------------------------------
; MXOS
;
; Сохранить путь сменного ядра в хвосте контейнера.
;
; вход:
;   HL указывает на ASCIIZ-путь DOS длиной от 1 до IMAGE_MONITOR_MAX байт.
;
; выход:
;   CF=0 после установки MODE=MON, длины, имени и контрольной суммы.
;   При CF=1 имя непригодно, хвост нельзя использовать. Регистры рабочие.
;----------------------------------------------------------------------------
storeMonitorName:
    ld de,work.monitorTail
    ld b,0
.copy:
    ld a,(hl)
    or a
    jp z,.copied
    call monitorCharacter
    ret c
    ld a,b
    cp IMAGE_MONITOR_MAX
    jp nc,invalid
    ld a,(hl)
    ld (de),a
    inc hl
    inc de
    inc b
    jp .copy
.copied:
    ld a,b
    or a
    jp z,invalid
    ld (work.header+IMAGE_MONITOR_BYTES),a
    add a,2
    ld (work.monitorTailBytes),a
    push de
    dec de
    ld hl,work.monitorTail
    call bios_calcCS
    pop hl
    ld (hl),c
    inc hl
    ld (hl),b
    ld a,IMAGE_MODE_MON
    ld (work.header+IMAGE_MODE),a
    or a
    ret

;----------------------------------------------------------------------------
; MXOS
;
; Загрузить и проверить имя сменного ядра из фиксированного контейнера.
;
; вход:
;   Известны размер тела и длина хвоста, work.prefix содержит заголовок.
;
; выход:
;   CF=0 при корректном пути и сумме, work.monitorTail содержит хвост целиком.
;   CF=1 при ошибке формата или DOS. Регистры рабочие.
;----------------------------------------------------------------------------

importMonitorTail:
    ld a,(work.prefix+IMAGE_MODE)
    cp IMAGE_MODE_MON
    jp nz,invalid
    ld a,(work.prefix+HDR_FLAGS)
    and 0FFh-IMAGE_FLAG_MAIN
    jp nz,invalid
    ld hl,(work.bodySize)
    ld de,IMAGE_HEADER_SIZE
    add hl,de
    jp c,invalid
    call seekInput
    ret c
    ld a,(work.monitorTailBytes)
    ld c,a
    ld b,0
    ld de,work.monitorTail
    call readInput
    ret c
    ld a,(work.prefix+IMAGE_MONITOR_BYTES)
    ld c,a
    ld b,0
    ld hl,work.monitorTail
    add hl,bc
    push hl
    dec hl
    ex de,hl
    ld hl,work.monitorTail
    call bios_calcCS
    pop hl
    ld e,(hl)
    inc hl
    ld d,(hl)
    ld h,b
    ld l,c
    call mon2_cmp_hl_de
    jp nz,invalid
    ld hl,work.monitorTail
    ld a,(work.prefix+IMAGE_MONITOR_BYTES)
    ld c,a
    ld b,0
.checkName:
    ld a,(hl)
    call monitorCharacter
    ret c
    inc hl
    inc b
    dec c
    jp nz,.checkName
    xor a
    ret

;----------------------------------------------------------------------------
; MXOS
;
; Прочитать очередной блок нагрузки в work.buffer.
;
; вход:
;   work.inputHandle установлен на первый байт блока, work.remaining = ненулевое число
;   оставшихся байтов.
;
; выход:
;   bc = запрошенное число байтов, не более BLOCK_SIZE. work.remaining уменьшен на bc
;   ещё до обращения к DOS. cf = 1 при ошибке или коротком чтении, иначе cf = 0. af, de
;   и hl рабочие.
;----------------------------------------------------------------------------

readBlock:
    ld hl,(work.remaining)
    ld b,h
    ld c,l
    ld a,h
    cp BLOCK_SIZE/256
    jp c,.count
    ld bc,BLOCK_SIZE
.count:
    ld d,b
    ld e,c
    call subtract
    ld (work.remaining),hl
    ld de,work.buffer
    push bc
    call readInput
    pop bc
    ret

;----------------------------------------------------------------------------
; MXOS
;
; Разобрать один ключ конвертера и обновить параметры преобразования.
;
; вход:
;   hl указывает на имя ключа без начального дефиса в рабочей строке с завершающим
;   нулём.
;
; выход:
;   cf = 0, если ключ принят. cf = 1 при неизвестном имени или недопустимом значении.
;   af, bc, de и hl используются при разборе.
;----------------------------------------------------------------------------

applyOption:
    ld de,overwriteName
    call sameText
    jp nz,.tryRaw
    ld a,1
    ld (work.overwrite),a
    or a
    ret
.tryRaw:
    ld de,rawName
    call sameText
    ret z
    push hl
    ld b,'='
    call findByte
    pop de
    jp nz,.value
    ex de,hl
    push hl
    ld b,':'
    call findByte
    pop de
    jp z,invalid
.value:
    ld (hl),0
    inc hl
    push hl
    ex de,hl
    ld de,options
    call lookup
    pop de
    ret c
    cp 11
    jp z,.hardware
    cp 12
    jp z,.monitor
    cp 3
    jp c,.named
    push af
    call parseHex
    ex de,hl
    pop bc
    ret c
    ld a,b
    sub 3
    ld hl,numericOptions
    add a,a
    add a,l
    ld l,a
    jp nc,.numeric
    inc h
.numeric:
    ld a,(hl)
    inc hl
    ld b,(hl)
    cp IMAGE_OPTIONS
    jp nz,.word
    ld a,d
    or a
    jp nz,invalid
    ld a,e
    cp IMAGE_OPTION_CACHEABLE+1
    jp nc,invalid
    or a
    ld a,(work.header+IMAGE_OPTIONS)
    jp z,.disableCache
    or IMAGE_OPTION_CACHEABLE
    jp .saveCache
.disableCache:
    and 0FFh-IMAGE_OPTION_CACHEABLE-IMAGE_OPTION_REUSABLE
.saveCache:
    ld (work.header+IMAGE_OPTIONS),a
    or a
    ret
.word:
    call headerField
    ld (hl),e
    inc hl
    ld (hl),d
    ld hl,work.overrides
    ld a,(hl)
    or b
    ld (hl),a
    ret

.named:
    ex de,hl
    or a
    jp z,.flags
    dec a
    jp z,.policy
    ld de,modes
    call lookup
    ret c
    ld (work.header+IMAGE_MODE),a
    cp IMAGE_MODE_MON
    ret z
    cp IMAGE_MODE_RF
    jp z,.clearTail
    ld b,0
    call wizardHardware
.clearTail:
    xor a
    ld (work.header+IMAGE_MONITOR_BYTES),a
    ld (work.monitorTailBytes),a
    ret
.hardware:
    ex de,hl
    ld de,hardwareModes
    call lookup
    ret c
    ld b,a
    call wizardHardware
    or a
    ret
.monitor:
    ex de,hl
    jp storeMonitorName
.flags:
    ld de,flags
    call lookup
    ret c
    ld (work.header+HDR_FLAGS),a
    or a
    jp z,.api
    ld a,IMAGE_API
.api:
    ld (work.header+IMAGE_API_VERSION),a
    ret
.policy:
    ld de,policies
    call lookup
    ret c
    ld (work.header+IMAGE_POLICY),a
    ld a,(work.overrides)
    or OPT_POLICY
    ld (work.overrides),a
    ret

;----------------------------------------------------------------------------
; MXOS
;
; Вычислить адрес поля собираемого заголовка MX.
;
; вход:
;   a = байтовое смещение относительно work.header.
;
; выход:
;   hl = адрес поля с учётом переноса из младшего байта. a = старший байт адреса. bc и
;   de сохранены.
;----------------------------------------------------------------------------

headerField:
    add a,work.header & 0FFh
    ld l,a
    ld a,work.header >> 8
    adc a,0
    ld h,a
    ret

;----------------------------------------------------------------------------
; MXOS
;
; Подставить умолчания и проверить размещение исполняемого образа.
;
; вход:
;   work.header, work.bodySize, work.overrides и сведения об исходном формате заполнены
;   предыдущими шагами.
;
; выход:
;   cf = 0 при допустимой комбинации адресов и метаданных, заголовок подготовлен к
;   записи. При cf = 1 преобразование следует прекратить. af, bc, de и hl рабочие.
;----------------------------------------------------------------------------

finishHeader:
    ld a,(work.overrides)
    and OPT_LOAD|OPT_ENTRY
    cp OPT_LOAD
    jp nz,.defaults
    ld hl,(work.header+HDR_LOAD)
    ld (work.header+HDR_ENTRY),hl
.defaults:
    ld a,(work.overrides)
    and OPT_LOAD
    jp nz,.reset
    ld a,(work.bodyOffset)
    cp IMAGE_HEADER_SIZE
    jp z,.keep
.reset:
    ld a,(work.overrides)
    and OPT_POLICY
    jp nz,.defaultBegin
    ld a,(work.header+HDR_FLAGS)
    or a
    jp z,.setPolicy
    ld a,IMAGE_POLICY_MANAGED
.setPolicy:
    ld (work.header+IMAGE_POLICY),a
.defaultBegin:
    ld a,(work.overrides)
    and OPT_BEGIN
    jp nz,.keep
    ld hl,(work.header+HDR_LOAD)
    ld (work.header+IMAGE_MEMORY_BEGIN),hl
.keep:
    ld a,(work.reloc.active)
    or a
    jp nz,.checkLoad
    ld a,(work.header+HDR_FLAGS)
    or a
    jp nz,.checkLoad
    ld (work.header+IMAGE_API_VERSION),a

.checkLoad:
    ld hl,(work.header+HDR_ENTRY)
    GET_DE work.header+HDR_LOAD
    call mon2_cmp_hl_de
    jp c,invalid
    ld hl,(work.bodySize)
    add hl,de
    ret c
    GET_DE work.header+HDR_ENTRY
    call mon2_cmp_hl_de
    jp c,invalid
    jp z,invalid
    GET_DE work.header+IMAGE_BSS
    ld a,d
    and e
    inc a
    jp nz,.withBss
    ld a,(work.header+IMAGE_POLICY)
    or a
    jp nz,invalid
    jp .setEnd
.withBss:
    add hl,de
    ret c
.setEnd:
    ld a,(work.overrides)
    and OPT_END
    jp nz,.checkEnd
    ld a,(work.overrides)
    and OPT_LOAD
    jp nz,.defaultEnd
    ld a,(work.bodyOffset)
    cp IMAGE_HEADER_SIZE
    jp nz,.defaultEnd
    GET_DE work.header+IMAGE_MEMORY_END
    call mon2_cmp_hl_de
    jp c,.checkBegin
.defaultEnd:
    ld (work.header+IMAGE_MEMORY_END),hl
    jp .checkBegin
.checkEnd:
    GET_DE work.header+IMAGE_MEMORY_END
    call mon2_cmp_hl_de
    jp c,.checkBegin
    jp nz,invalid
.checkBegin:
    ld hl,(work.header+HDR_LOAD)
    GET_DE work.header+IMAGE_MEMORY_BEGIN
    call mon2_cmp_hl_de
    jp c,invalid
    ld hl,(work.header+IMAGE_MEMORY_END)
    GET_DE work.header+IMAGE_MIN_HEAP
    add hl,de
    ret c

    ld a,(work.header+IMAGE_POLICY)
    cp IMAGE_POLICY_TRANSIENT+1
    jp nc,invalid
    cp IMAGE_POLICY_TRANSIENT
    jp nz,.checkMode
    ld a,(work.outputKind)
    cp 2
    jp z,invalid
    ld a,(work.header+HDR_FLAGS)
    cp IMAGE_FLAG_MAIN
    jp nz,invalid
    ld hl,(work.header+IMAGE_MIN_HEAP)
    ld a,h
    or l
    jp nz,invalid
    ld a,(work.header+IMAGE_OPTIONS)
    or a
    jp nz,invalid
.checkMode:
    ld a,(work.header+IMAGE_MODE)
    cp IMAGE_MODE_MXRF+1
    jp nc,invalid
    ld a,(work.header+IMAGE_API_VERSION)
    or a
    jp z,.checkOptions
    cp IMAGE_API
    jp nz,invalid
.checkOptions:
    ld a,(work.header+IMAGE_OPTIONS)
    or a
    jp z,.tail
    cp IMAGE_OPTION_CACHEABLE
    jp z,.tail
    cp IMAGE_OPTION_CACHEABLE|IMAGE_OPTION_REUSABLE
    jp z,.reusable
    cp IMAGE_OPTION_FONT_FAST
    jp z,.tail
    cp IMAGE_OPTION_FONT_FREE
    jp z,.tail
    cp IMAGE_OPTION_HW_MX
    jp z,.hardware
    cp IMAGE_OPTION_HW_STD
    jp nz,invalid
.hardware:
    ld a,(work.reloc.keep)
    or a
    jp nz,invalid
    ld a,(work.outputKind)
    cp 2
    jp z,invalid
    ld a,(work.header+HDR_FLAGS)
    and 0FFh-IMAGE_FLAG_MAIN
    jp nz,invalid
    ld a,(work.header+IMAGE_MODE)
    cp IMAGE_MODE_RF
    jp z,.tail
    cp IMAGE_MODE_MON
    jp nz,invalid
    jp .tail
.reusable:
    ld a,(work.reloc.keep)
    or a
    jp z,.tail
    ld a,(work.header+HDR_FLAGS)
    and 0FFh-IMAGE_FLAG_MAIN
    jp nz,invalid
.tail:
    ld a,(work.monitorTailBytes)
    or a
    jp z,.checkFlags
    ld a,(work.header+HDR_FLAGS)
    and 0FFh-IMAGE_FLAG_MAIN
    jp nz,invalid
.checkFlags:
    ld a,(work.header+HDR_FLAGS)
    or a
    ret z
    cp IMAGE_FLAG_DRIVER
    ret z
    cp IMAGE_FLAG_BANK
    ret z
    cp IMAGE_FLAG_MAIN
    jp nz,invalid
    ret

;----------------------------------------------------------------------------
; MXOS
;
; Записать заголовок RKS или MX v2 перед полезной нагрузкой.
;
; вход:
;   work.outputHandle открыт для записи, work.header подготовлен. work.rksOutput
;   выбирает RKS, ноль выбирает MX. Длина и сумма нагрузки вычислены.
;
; выход:
;   При cf = 0 записан весь заголовок, позиция файла указывает на начало нагрузки. cf =
;   1 при ошибке DOS или короткой записи. af, bc, de и hl рабочие.
;----------------------------------------------------------------------------

writeHeader:
    ld a,(work.reloc.keep)
    or a
    jp nz,relocWriteHeader
    ld a,(work.rksOutput)
    or a
    jp z,.mx
    ld hl,(work.header+HDR_LOAD)
    ld (work.prefix),hl
    GET_DE work.bodySize
    add hl,de
    dec hl
    ld (work.prefix+2),hl
    ld de,work.prefix
    ld bc,RKS_HEADER_SIZE
    jp writeOutput
.mx:
    ld hl,imageMagic
    ld de,imageMagic+HDR_FLAGS
    ld bc,work.header
    call mon2_memcpy_bc_hl
    ld hl,(work.bodySize)
    ld (work.header+HDR_SIZE),hl
    ld hl,(work.bodySum)
    ld (work.header+HDR_SUM),hl
    ld a,IMAGE_HEADER_SIZE
    ld (work.header+IMAGE_HEADER_BYTES),a
    ld hl,work.header
    ld de,work.header+IMAGE_HEADER_CHECKSUM-1
    call bios_calcCS
    ld h,b
    ld l,c
    ld (work.header+IMAGE_HEADER_CHECKSUM),hl
    ld de,work.header
    ld bc,IMAGE_HEADER_SIZE
    jp writeOutput

;----------------------------------------------------------------------------
; MXOS
;
; Инициализировать FILE_HANDLE и открыть путь через DOS.
;
; вход:
;   hl = адрес доступной для записи структуры FILE_HANDLE, de = имя с завершающим
;   нулём, a = режим FILE_MODE_*.
;
; выход:
;   cf и a = результат FILE_OP_OPEN_PATH. При успехе структуру можно передавать
;   следующим файловым операциям. bc, de и hl рабочие.
;----------------------------------------------------------------------------

openPath:
    push hl
    push af
    push de
    ld b,FILE_HANDLE
    call clearBytes
    pop de
    pop af
    pop hl
    push hl
    push af
    ld b,FILE_NAME_LENGTH+3
.spaces:
    ld (hl),' '
    inc hl
    dec b
    jp nz,.spaces
    ld bc,FH_DRIVE-FILE_NAME_LENGTH-3
    add hl,bc
    push de
    push hl
    ld e,0
    MXOS_CALL_REGS MXOS_DOS_FILE_GET_SET_DRIVE
    pop hl
    pop de
    ld (hl),a
    inc hl
    pop af
    ld (hl),a
    ld bc,FH_BUFFER-FH_MODE
    add hl,bc
    ld (hl),e
    inc hl
    ld (hl),d
    pop hl
    ld a,FILE_OP_OPEN_PATH
    jp fileHandle

;----------------------------------------------------------------------------
; MXOS
;
; Установить абсолютную позицию во входном файле.
;
; вход:
;   hl = смещение в байтах от начала файла, work.inputHandle открыт.
;
; выход:
;   Старшее слово смещения обнулено. cf и a = результат FILE_OP_SEEK, bc, de и hl
;   рабочие.
;----------------------------------------------------------------------------

seekInput:
    ld (work.inputHandle+FH_SEEK),hl
    ld hl,0
    ld (work.inputHandle+FH_SEEK+2),hl
    xor a
    ld (work.inputHandle+FH_ORIGIN),a
    ld hl,work.inputHandle
    ld a,FILE_OP_SEEK
    jp fileHandle

;----------------------------------------------------------------------------
; MXOS
;
; Закрыть входной файл конвертера.
;
; вход:
;   work.inputHandle содержит открытый дескриптор.
;
; выход:
;   cf и a = результат FILE_OP_CLOSE. bc, de и hl рабочие.
;----------------------------------------------------------------------------

closeInput:
    ld hl,work.inputHandle
    jp closeHandle

;----------------------------------------------------------------------------
; MXOS
;
; Закрыть выходной файл и завершить отложенную запись DOS.
;
; вход:
;   work.outputHandle содержит открытый дескриптор.
;
; выход:
;   cf и a = результат FILE_OP_CLOSE, включая возможную ошибку сброса. bc, de и hl
;   рабочие.
;----------------------------------------------------------------------------

closeOutput:
    ld hl,work.outputHandle

;----------------------------------------------------------------------------
; MXOS
;
; Закрыть выбранный файловый дескриптор через DOS.
;
; вход:
;   hl = адрес открытого FILE_HANDLE.
;
; выход:
;   cf и a = результат FILE_OP_CLOSE. bc, de и hl рабочие.
;----------------------------------------------------------------------------

closeHandle:
    ld a,FILE_OP_CLOSE

;----------------------------------------------------------------------------
; MXOS
;
; Вызвать службу DOS для файлового дескриптора конвертера.
;
; вход:
;   a = FILE_OP_*, hl указывает на подготовленный FILE_HANDLE в MAIN.
;
; выход:
;   cf = 0 при успехе, при cf = 1 регистр a содержит ошибку DOS. Поля результата
;   определяются операцией. bc, de и hl рабочие.
;----------------------------------------------------------------------------

fileHandle:
    MXOS_CALL_REGS MXOS_DOS_FILEHANDLE
    ret

;----------------------------------------------------------------------------
; MXOS
;
; Прочитать точное число байтов через входной дескриптор.
;
; вход:
;   de = адрес доступного для записи буфера, bc = требуемое число байтов.
;   work.inputHandle открыт.
;
; выход:
;   cf = 0 только при полном чтении. cf = 1 также при коротком чтении у конца файла.
;   af, bc, de и hl рабочие.
;----------------------------------------------------------------------------

readInput:
    ld hl,work.inputHandle
    ld a,FILE_OP_READ
    jp transfer

;----------------------------------------------------------------------------
; MXOS
;
; Записать точное число байтов через выходной дескриптор.
;
; вход:
;   de = адрес данных, bc = размер блока в байтах. work.outputHandle открыт.
;
; выход:
;   cf = 0 только при полной записи. cf = 1 при ошибке DOS или короткой записи. af, bc,
;   de и hl рабочие.
;----------------------------------------------------------------------------

writeOutput:
    ld hl,work.outputHandle
    ld a,FILE_OP_WRITE

;----------------------------------------------------------------------------
; MXOS
;
; Заполнить параметры обмена и сверить фактическую длину с запрошенной.
;
; вход:
;   a = FILE_OP_READ или FILE_OP_WRITE, hl = FILE_HANDLE, de = адрес буфера, bc = число
;   байтов.
;
; выход:
;   cf = 0 при полном обмене. cf = 1 при ошибке DOS или несовпадении длины. Фактическая
;   длина успешной операции DOS остаётся в дескрипторе. af, bc, de и hl рабочие.
;----------------------------------------------------------------------------

transfer:
    push af
    push hl
    push bc
    ld bc,FH_BUFFER
    add hl,bc
    ld (hl),e
    inc hl
    ld (hl),d
    inc hl
    pop bc
    ld (hl),c
    inc hl
    ld (hl),b
    pop de
    pop af
    push bc
    push hl
    ex de,hl
    call fileHandle
    pop hl
    pop de
    ret c
    ld b,(hl)
    dec hl
    ld l,(hl)
    ld h,b
    call mon2_cmp_hl_de
    ret z
    scf
    ret

;----------------------------------------------------------------------------
; MXOS
;
; Преобразовать от одной до четырёх шестнадцатеричных цифр в слово.
;
; вход:
;   de указывает на строку с завершающим нулём. Буквы A–F допустимы в обоих регистрах.
;
; выход:
;   cf = 0, hl = число. При пустой строке, неверной цифре или длине более четырёх cf =
;   1. af, bc и de рабочие.
;----------------------------------------------------------------------------

parseHex:
    ld hl,0
    ld b,4
    ld a,(de)
    or a
    jp z,invalid
.digit:
    MXOS_CALL_REGS MXOS_BIOS_UPPERCASE
    sub '0'
    jp c,invalid
    cp 10
    jp c,.number
    sub 'A'-'0'-10
    cp 10
    jp c,invalid
    cp 16
    jp nc,invalid
.number:
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    or l
    ld l,a
    inc de
    ld a,(de)
    or a
    ret z
    dec b
    jp nz,.digit
    jp invalid

;----------------------------------------------------------------------------
; MXOS
;
; Найти строку в таблице именованных значений без учёта регистра.
;
; вход:
;   hl = строка с завершающим нулём, de = таблица пар «байт значения, строка с нулём».
;   Байт FFh на месте значения завершает таблицу.
;
; выход:
;   cf = 0 и a = значение при совпадении, иначе cf = 1. hl сохранён, bc и de рабочие.
;----------------------------------------------------------------------------

lookup:
    ld a,(de)
    cp 0FFh
    jp z,invalid
    push af
    inc de
    push de
    call sameText
    pop de
    jp z,.found
    pop af
.skip:
    ld a,(de)
    inc de
    or a
    jp nz,.skip
    jp lookup
.found:
    pop af
    or a
    ret

;----------------------------------------------------------------------------
; MXOS
;
; Сравнить две строки без учёта регистра.
;
; вход:
;   hl и de указывают на строки с завершающим нулём.
;
; выход:
;   z = 1, если строки равны целиком, иначе z = 0. hl сохранён, af, c и de используются
;   при сравнении.
;----------------------------------------------------------------------------

sameText:
    push hl
.next:
    ld a,(hl)
    MXOS_CALL_REGS MXOS_BIOS_UPPERCASE
    ld c,a
    ld a,(de)
    MXOS_CALL_REGS MXOS_BIOS_UPPERCASE
    cp c
    jp nz,.done
    or a
    jp z,.done
    inc hl
    inc de
    jp .next
.done:
    pop hl
    ret

;----------------------------------------------------------------------------
; MXOS
;
; Найти расширение последнего компонента пути.
;
; вход:
;   hl = ASCIIZ-путь.
;
; выход:
;   hl указывает на точку расширения либо завершающий ноль. af и de рабочие,
;   bc сохранён.
;----------------------------------------------------------------------------

extension:
    ld de,0
.next:
    ld a,(hl)
    or a
    jp z,.done
    cp '.'
    jp z,.dot
    cp '/'
    jp z,.separator
    cp 05Ch
    jp z,.separator
    cp ':'
    jp nz,.advance
.separator:
    ld de,0
    jp .advance
.dot:
    ld d,h
    ld e,l
.advance:
    inc hl
    jp .next
.done:
    ld a,d
    or e
    ret z
    ex de,hl
    ret

;----------------------------------------------------------------------------
; MXOS
;
; Найти первое вхождение байта в строку.
;
; вход:
;   hl = строка с завершающим нулём, b = искомый ненулевой байт.
;
; выход:
;   При nz регистр hl указывает на совпадение и a = b. При z регистр hl указывает на
;   завершающий ноль и a = 0. bc и de сохранены.
;----------------------------------------------------------------------------

findByte:
    ld a,(hl)
    or a
    ret z
    cp b
    jp z,.found
    inc hl
    jp findByte
.found:
    or a
    ret

;----------------------------------------------------------------------------
; MXOS
;
; Вычислить разность двух беззнаковых слов.
;
; вход:
;   hl = уменьшаемое, de = вычитаемое.
;
; выход:
;   hl = разность по модулю 65536, cf = заём. a содержит старший байт результата. bc и
;   de сохранены.
;----------------------------------------------------------------------------

subtract:
    ld a,l
    sub e
    ld l,a
    ld a,h
    sbc a,d
    ld h,a
    ret

;----------------------------------------------------------------------------
; MXOS
;
; Обнулить последовательные байты рабочей области.
;
; вход:
;   hl = первый адрес, b = число байтов. При нуле счётчика цикл проходит 256 раз.
;
; выход:
;   Указанный диапазон обнулён, hl = первый адрес за ним, a и b равны нулю. c и de
;   сохранены.
;----------------------------------------------------------------------------

clearBytes:
    xor a
.next:
    ld (hl),a
    inc hl
    dec b
    jp nz,.next
    ret

imageMagic:
    MXOS_IMAGE_SIGNATURE
options:
    DB 0,"F",0, 1,"P",0, 2,"MODE",0
    DB 3,"L",0, 4,"E",0, 5,"BEGIN",0, 6,"END",0
    DB 7,"B",0, 8,"HEAP",0, 9,"STACK",0, 10,"CACHE",0
    DB 11,"HW",0, 12,"MON",0, 0FFh
numericOptions:
    DB HDR_LOAD,OPT_LOAD, HDR_ENTRY,OPT_ENTRY
    DB IMAGE_MEMORY_BEGIN,OPT_BEGIN, IMAGE_MEMORY_END,OPT_END
    DB IMAGE_BSS,0, IMAGE_MIN_HEAP,0, IMAGE_STACK,0, IMAGE_OPTIONS,0
flags:
    DB IMAGE_FLAG_MAIN,"MAIN",0, IMAGE_FLAG_BANK,"BANK",0
    DB IMAGE_FLAG_DRIVER,"DOS",0, 0,"LEGACY",0, 0FFh
policies:
    DB IMAGE_POLICY_EXCLUSIVE,"EXCLUSIVE",0, IMAGE_POLICY_PRESERVE,"PRESERVE",0
    DB IMAGE_POLICY_MANAGED,"MANAGED",0, IMAGE_POLICY_TRANSIENT,"TRANSIENT",0, 0FFh
hardwareModes:
    DB 0,"AUTO",0, IMAGE_OPTION_HW_MX,"MX",0, IMAGE_OPTION_HW_STD,"STD",0, 0FFh
modes:
    DB IMAGE_MODE_AUTO,"AUTO",0, IMAGE_MODE_MXOS,"MXOS",0, IMAGE_MODE_MXOS,"MX",0, IMAGE_MODE_STD,"STD",0
    DB IMAGE_MODE_MON,"MON",0, IMAGE_MODE_RF,"RF",0, IMAGE_MODE_MXRF,"MXRF",0, 0FFh
outputTypes:
    DB 1,".RKS",0, 0,".EXE",0, 0,".COM",0, 2,".DLL",0, 2,".FNT",0, 3,".CPU",0, 3,".I80",0, 0FFh
rksExtension:   DB ".RKS",0
rawName:        DB "RAW",0
overwriteName:  DB "Y",0
helpName:       DB "?",0

banner: DB "MXOS2 executable converter 1.1",10,0
usage:
    DB "MKEXE [source [target]]  (interactive)",10
    DB "MKEXE source target [-F=MAIN|BANK|DOS|LEGACY] [-Y]",10
    DB "-B=hex -L=hex -E=hex -BEGIN=hex -END=hex",10
    DB "-P=EXCLUSIVE|PRESERVE|MANAGED|TRANSIENT -HEAP=hex -STACK=hex",10
    DB "-MODE=AUTO|MXOS|STD|MXRF|MON|RF -CACHE=0|1 -RAW",10
    DB "-MON=path -HW=AUTO|MX|STD",10
    DB "All numbers are hexadecimal.",10,0
invalidCommandText:     DB "Invalid arguments",10,0
openErrorText:          DB "Cannot open source",10,0
tooLargeText:           DB "Source is too large",10,0
metadataErrorText:      DB "Invalid metadata or arguments",10,0
readErrorText:          DB "Invalid source or read error",10,0
driveErrorText:         DB "Cannot select original drive",10,0
overwritePrompt:        DB "Overwrite file? [Y/N] ",0
savedText:              DB "Saved ",0
loadText:               DB " LOAD=",0
entryText:              DB " ENTRY=",0

    INCLUDE "cpu.inc"
    INCLUDE "wizard.inc"
    INCLUDE "save.inc"
    INCLUDE "reloc.inc"
    INCLUDE "cpu-bss.inc"
    INCLUDE "wizard-bss.inc"
    INCLUDE "reloc-bss.inc"

    STRUCT EXE_WORK
sourcePath      BLOCK 2
targetPath      BLOCK 2
argCursor       BLOCK 2
argEnd          BLOCK 2
bodySize        BLOCK 2
bodyOffset      BLOCK 2
bodySum         BLOCK 2
expectedSum     BLOCK 2
remaining       BLOCK 2
rawInput        BLOCK 1
overwrite       BLOCK 1
overrides       BLOCK 1
rksOutput       BLOCK 1
monitorTailBytes BLOCK 1
header          BLOCK IMAGE_HEADER_SIZE
prefix          BLOCK IMAGE_RELOC_HEADER
inputHandle     BLOCK FILE_HANDLE
outputHandle    BLOCK FILE_HANDLE
command         BLOCK ARG_LIMIT+1
buffer          BLOCK BLOCK_SIZE
monitorTail     BLOCK IMAGE_MONITOR_MAX+2
batch           BLOCK 1
hasAddresses    BLOCK 1
outputKind      BLOCK 1
wizard          WIZARD_WORK
cpu             CPU_WORK
txn             SAVE_WORK
reloc           RELOC_WORK
    ENDS

bssStart:
work EXE_WORK = bssStart
bssEnd = bssStart+EXE_WORK

IMAGE_BSS_SIZE = bssEnd-bssStart
IMAGE_MEM_END  = bssEnd
    ASSERT bssStart == $
    ASSERT BLOCK_SIZE % 256 == 0
    ASSERT bssEnd <= APP_MEMORY_END
