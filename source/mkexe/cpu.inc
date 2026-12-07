;----------------------------------------------------------------------------
; MXOS
;
; Построить имена соседних файлов CPU и I80.
;
; вход:
;   hl = путь с нулём и расширением CPU или I80, не длиннее ARG_LIMIT байтов.
;
; выход:
;   cf = 0, hl = work.cpu.cpuDescPath, de = work.cpu.cpuBodyPath; cf = 1 при неверном
;   расширении или переполнении. Буферы действуют до следующего вызова. af, bc,
;   de и hl изменяются.
;----------------------------------------------------------------------------
cpuMakePairPaths:
    push hl
    call extension
    push hl
    ld de,cpuExt
    call sameText
    jp z,.extensionOK
    ld de,i80Ext
    call sameText
    jp nz,.badExtension
.extensionOK:
    pop de                      ; начало расширения в исходном пути
    pop hl                      ; начало исходного пути
    ld bc,work.cpu.cpuDescPath
.copyBase:
    ld a,h
    cp d
    jp nz,.copyByte
    ld a,l
    cp e
    jp z,.baseCopied
.copyByte:
    ld a,(hl)
    or a
    jp z,invalid
    push hl
    ld hl,work.cpu.cpuDescPath+CPU_PATH_CAPACITY-6
    push de
    ld d,b
    ld e,c
    call mon2_cmp_hl_de
    pop de
    pop hl
    jp c,invalid
    ld a,(hl)
    ld (bc),a
    inc hl
    inc bc
    jp .copyBase
.baseCopied:
    ld a,'.'
    ld (bc),a
    inc bc
    ld a,'C'
    ld (bc),a
    inc bc
    ld a,'P'
    ld (bc),a
    inc bc
    ld a,'U'
    ld (bc),a
    inc bc
    xor a
    ld (bc),a
    ld hl,work.cpu.cpuDescPath
    ld de,work.cpu.cpuBodyPath
.copyPath:
    ld a,(hl)
    ld (de),a
    inc hl
    inc de
    or a
    jp nz,.copyPath
    dec de
    dec de
    ld a,'0'
    ld (de),a
    dec de
    ld a,'8'
    ld (de),a
    dec de
    ld a,'I'
    ld (de),a
    ld hl,work.cpu.cpuDescPath
    ld de,work.cpu.cpuBodyPath
    or a
    ret
.badExtension:
    pop hl
    pop hl
    jp invalid

;----------------------------------------------------------------------------
; MXOS
;
; Открыть источник, а при наличии CPU/I80 прочитать описатель и открыть тело.
;
; вход:
;   work.sourcePath = путь источника, work.rawInput = ненуль для явного RAW.
;
; выход:
;   cf = 0 и work.inputHandle открыт на теле; cpuHasDescriptor указывает, что
;   cpuImport должен разобрать сохранённый текст. cf = 1 при ошибке ввода или
;   недопустимом описателе. af, bc, de и hl изменяются.
;----------------------------------------------------------------------------
cpuOpenSource:
    xor a
    ld (work.cpu.cpuHasDescriptor),a
    ld (work.cpu.cpuMonitor),a
    ld a,(work.rawInput)
    or a
    jp nz,.openOriginal
    ld hl,(work.sourcePath)
    call extension
    ld de,cpuExt
    call sameText
    jp z,.cpu
    ld de,i80Ext
    call sameText
    jp nz,.openOriginal
    ld hl,(work.sourcePath)
    call cpuMakePairPaths
    ret c
    ld de,work.cpu.cpuDescPath
    ld hl,work.inputHandle
    ld a,FILE_MODE_READ
    call openPath
    jp nc,.readDescriptor
    cp DOS_ERR_NOT_FOUND
    jp nz,invalid
    ld a,1
    ld (work.rawInput),a
    jp .openOriginal
.cpu:
    ld hl,(work.sourcePath)
    call cpuMakePairPaths
    ret c
    ld de,work.cpu.cpuBodyPath
    ld hl,work.inputHandle
    ld a,FILE_MODE_READ
    call openPath
    jp c,.missingBody
    call closeInput
    ret c
    ld de,work.cpu.cpuDescPath
    ld hl,work.inputHandle
    ld a,FILE_MODE_READ
    call openPath
    ret c
.readDescriptor:
    ld hl,(work.inputHandle+FILE_DESCRIPTOR.size+2)
    ld a,h
    or l
    jp nz,.badOpen
    ld hl,(work.inputHandle+FILE_DESCRIPTOR.size)
    ld a,h
    cp 4
    jp nc,.badOpen
    ld a,h
    or l
    jp z,.badOpen
    ld (work.cpu.cpuTextSize),hl
    ld b,h
    ld c,l
    ld de,work.cpu.cpuText
    call readInput
    jp c,.badOpen
    ld hl,(work.cpu.cpuTextSize)
    ld b,h
    ld c,l
    ld hl,work.cpu.cpuText
.checkText:
    ld a,(hl)
    or a
    jp z,.badOpen
    cp 80h
    jp nc,.badOpen
    cp ' '
    jp nc,.textByteOK
    cp 9
    jp z,.textByteOK
    cp 10
    jp z,.textByteOK
    cp 13
    jp nz,.badOpen
.textByteOK:
    inc hl
    dec bc
    ld a,b
    or c
    jp nz,.checkText
    ld hl,(work.cpu.cpuTextSize)
    ld de,work.cpu.cpuText
    add hl,de
    ld (hl),0
    call closeInput
    ret c
    ld a,1
    ld (work.cpu.cpuHasDescriptor),a
    ld (work.rawInput),a
    ld de,work.cpu.cpuBodyPath
    ld hl,work.inputHandle
    ld a,FILE_MODE_READ
    jp openPath
.missingBody:
    cp DOS_ERR_NOT_FOUND
    jp nz,invalid
    ; Исторический бинарный CPU без I80 разрешён, текстовый описатель — нет.
    call .openOriginal
    ret c
    ld hl,(work.inputHandle+FILE_DESCRIPTOR.size+2)
    ld a,h
    or l
    jp nz,.rawCPU
    ld hl,(work.inputHandle+FILE_DESCRIPTOR.size)
    ld de,64
    call mon2_cmp_hl_de
    jp c,.probeLength
    ld hl,64
.probeLength:
    ld a,h
    or l
    jp z,.rawCPU
    ld (work.cpu.cpuTextSize),hl
    ld b,h
    ld c,l
    ld de,work.cpu.cpuText
    call readInput
    jp c,.badOpen
    ld a,(work.cpu.cpuTextSize)
    ld b,a
    ld hl,work.cpu.cpuText
.rawProbe:
    ld a,(hl)
    cp 10
    jp z,.rawNext
    cp 13
    jp z,.rawNext
    cp 9
    jp z,.rawNext
    cp ' '
    jp c,.rawCPU
    cp 7Fh
    jp nc,.rawCPU
.rawNext:
    inc hl
    dec b
    jp nz,.rawProbe
    jp .badOpen
.rawCPU:
    ld a,1
    ld (work.rawInput),a
    ld hl,0
    jp seekInput
.badOpen:
    call closeInput
    jp invalid
.openOriginal:
    GET_DE work.sourcePath
    ld hl,work.inputHandle
    ld a,FILE_MODE_READ
    jp openPath

cpuExt: DB ".CPU",0
i80Ext: DB ".I80",0

;----------------------------------------------------------------------------
; MXOS
;
; Разобрать сохранённый описатель и перенести поддерживаемые поля в заголовок.
;
; вход:
;   work.cpu.cpuHasDescriptor и work.cpu.cpuText заданы cpuOpenSource; work.header уже
;   содержит базовые значения RAW. При отсутствии описателя используется хвост
;   монитора ранее импортированного контейнера.
;
; выход:
;   cf = 0 при успехе, work.header и work.cpu.cpuMonitor заполнены. При наличии пары
;   work.hasAddresses = 2. cf = 1 при повреждённом или неподдержанном поле.
;   af, bc, de и hl изменяются.
;----------------------------------------------------------------------------
cpuImport:
    ld a,(work.cpu.cpuHasDescriptor)
    or a
    jp z,cpuSyncMonitor
    ld hl,work.cpu.cpuSeen
    ld b,16
    call clearBytes
    ld hl,work.cpu.cpuText
    ld (work.cpu.cpuCursor),hl
    call cpuNextLine
    jp c,invalid
    ex de,hl
    call parseHex
    ret c
    ld (work.header+HDR_LOAD),hl
    call cpuNextLine
    jp c,invalid
    ex de,hl
    call parseHex
    ret c
    ld (work.header+HDR_ENTRY),hl
    ld a,2
    ld (work.hasAddresses),a
    ld a,(work.overrides)
    or OPT_LOAD|OPT_ENTRY
    ld (work.overrides),a
    call cpuNextLine
    jp c,.defaults
    ld a,(hl)
    or a
    jp z,.extra
    ld de,work.cpu.cpuMonitor
    ld b,IMAGE_MONITOR_MAX
.monitor:
    ld a,(hl)
    or a
    jp z,.monitorEnd
    cp '!'
    jp c,invalid
    cp 7Fh
    jp nc,invalid
    cp '='
    jp z,invalid
    ld (de),a
    inc de
    inc hl
    dec b
    jp nz,.monitor
    ld a,(hl)
    or a
    jp nz,invalid
.monitorEnd:
    xor a
    ld (de),a
    ld de,work.cpu.cpuMonitor
    call parseHex
    jp nc,invalid
.extra:
    call cpuNextLine
    jp c,.defaults
    ld a,(hl)
    or a
    jp z,.extra
    ld a,(work.cpu.cpuMonitor)
    or a
    jp z,invalid
    push hl
    ld b,'='
    call findByte
    jp z,.badField
    ld (hl),0
    inc hl
    call cpuTrimLine
    ld (work.cpu.cpuValue),hl
    pop hl
    ld (work.cpu.cpuFieldName),hl
    call cpuCheckFieldName
    ret c
    ld hl,(work.cpu.cpuFieldName)
    ld de,cpuFields
    call lookup
    jp c,.extra                 ; произвольные допустимые поля не входят в MX v2
    ld c,a
    ld b,0
    ld hl,work.cpu.cpuSeen
    add hl,bc
    ld a,(hl)
    or a
    jp nz,invalid
    inc (hl)
    ld a,c
    cp 15
    jp z,.reusable
    cp 12
    jp nc,.relocation
    cp 11
    jp z,.hardware
    cp 6
    jp z,.policy
    cp 8
    jp z,.mode
    push bc
    GET_DE work.cpu.cpuValue
    call parseHex
    pop bc
    ret c
    ld a,c
    or a
    jp z,.flags
    cp 7
    jp z,.api
    cp 9
    jp z,.cache
    cp 10
    jp z,.font
    dec a
    add a,a
    ld e,a
    ld d,0
    push hl
    ld hl,cpuWordFields
    add hl,de
    ld a,(hl)
    inc hl
    ld b,(hl)
    call headerField
    pop de
    ld (hl),e
    inc hl
    ld (hl),d
    ld a,(work.overrides)
    or b
    ld (work.overrides),a
    jp .extra
.flags:
    ld a,h
    or a
    jp nz,invalid
    ld a,l
    cp 5
    jp nc,invalid
    cp 3
    jp z,invalid
    ld (work.header+HDR_FLAGS),a
    jp .extra
.api:
    ld a,h
    or a
    jp nz,invalid
    ld a,l
    ld (work.header+IMAGE_API_VERSION),a
    jp .extra
.cache:
    ld a,h
    or a
    jp nz,invalid
    ld a,l
    cp 4
    jp nc,invalid
    push af
    and IMAGE_OPTION_REUSABLE
    jp z,.cacheMerge
    ld a,(work.cpu.cpuSeen+15)
    or a
    jp z,.cacheMerge
    ld a,(work.header+IMAGE_OPTIONS)
    and IMAGE_OPTION_REUSABLE
    jp nz,.cacheMerge
    pop af
    jp invalid
.cacheMerge:
    pop af
    ld hl,work.header+IMAGE_OPTIONS
    or (hl)
    ld (hl),a
    jp .extra
.reusable:
    GET_DE work.cpu.cpuValue
    call parseHex
    ret c
    ld a,h
    or a
    jp nz,invalid
    ld a,l
    cp 2
    jp nc,invalid
    or a
    jp nz,.reusableSet
    ld a,(work.cpu.cpuSeen+9)
    or a
    jp z,.reusableSet
    ld a,(work.header+IMAGE_OPTIONS)
    and IMAGE_OPTION_REUSABLE
    jp nz,invalid
.reusableSet:
    ld a,l
    add a,a
    ld hl,work.header+IMAGE_OPTIONS
    or (hl)
    ld (hl),a
    jp .extra
.font:
    ld a,h
    or a
    jp nz,invalid
    ld a,l
    and 0F3h
    jp nz,invalid
    ld a,l
    ld hl,work.header+IMAGE_OPTIONS
    or (hl)
    ld (hl),a
    jp .extra
.policy:
    ld hl,(work.cpu.cpuValue)
    ld de,cpuPolicies
    call lookup
    jp nc,.policyValue
    GET_DE work.cpu.cpuValue
    call parseHex
    ret c
    ld a,h
    or a
    jp nz,invalid
    ld a,l
.policyValue:
    cp IMAGE_POLICY_TRANSIENT+1
    jp nc,invalid
    ld (work.header+IMAGE_POLICY),a
    ld a,(work.overrides)
    or OPT_POLICY
    ld (work.overrides),a
    jp .extra
.mode:
    ld hl,(work.cpu.cpuValue)
    ld de,cpuModes
    call lookup
    jp nc,.modeValue
    GET_DE work.cpu.cpuValue
    call parseHex
    ret c
    ld a,h
    or a
    jp nz,invalid
    ld a,l
.modeValue:
    cp IMAGE_MODE_MXRF+1
    jp nc,invalid
    ld (work.header+IMAGE_MODE),a
    jp .extra
.hardware:
    ld hl,(work.cpu.cpuValue)
    ld de,cpuHardware
    call lookup
    ret c
    ld hl,work.header+IMAGE_OPTIONS
    or (hl)
    ld (hl),a
    jp .extra
.relocation:
    push bc
    GET_DE work.cpu.cpuValue
    call parseHex
    pop bc
    ret c
    ld a,c
    cp 14
    jp z,.relocBody
    ld a,h
    or a
    jp nz,invalid
    ld a,c
    cp 12
    jp nz,.relocAlign
    ld a,l
    ld (work.cpu.cpuRelocKind),a
    jp .extra
.relocAlign:
    ld a,l
    ld (work.cpu.cpuRelocAlign),a
    jp .extra
.relocBody:
    ld (work.cpu.cpuRelocBody),hl
    jp .extra
.badField:
    pop hl
    jp invalid
.defaults:
    ld a,(work.cpu.cpuSeen+12)
    ld b,a
    ld a,(work.cpu.cpuSeen+13)
    or b
    ld b,a
    ld a,(work.cpu.cpuSeen+14)
    or b
    jp z,.nonReloc
    ld a,(work.cpu.cpuSeen+12)
    ld b,a
    ld a,(work.cpu.cpuSeen+13)
    and b
    ld b,a
    ld a,(work.cpu.cpuSeen+14)
    and b
    jp z,invalid
    ld hl,(work.cpu.cpuRelocBody)
    ld a,(work.cpu.cpuRelocKind)
    ld c,a
    ld a,(work.cpu.cpuRelocAlign)
    ld b,a
    call relocImportCpu
    ret c
.nonReloc:
    ld a,(work.cpu.cpuSeen)
    or a
    jp nz,.apiDefault
    ld hl,work.cpu.cpuMonitor
    ld de,cpuMxosMonitor
    call sameText
    jp nz,.apiDefault
    ld a,IMAGE_FLAG_MAIN
    ld (work.header+HDR_FLAGS),a
.apiDefault:
    ld a,(work.cpu.cpuSeen+7)
    or a
    jp nz,.selectMonitor
    ld a,(work.header+HDR_FLAGS)
    or a
    jp z,.selectMonitor
    ld a,IMAGE_API
    ld (work.header+IMAGE_API_VERSION),a
.selectMonitor:
    ld a,(work.header+HDR_FLAGS)
    and 0FFh-IMAGE_FLAG_MAIN
    jp nz,.done
    ld hl,work.cpu.cpuMonitor
    ld de,cpuMon2
    call sameText
    jp z,.mon2
    ld de,cpuMonitor2
    call sameText
    jp z,.mon2
    ld a,(work.header+IMAGE_MODE)
    cp IMAGE_MODE_MON
    jp nz,.done
    ld de,cpuMxosMonitor
    call sameText
    jp z,.done
    ld a,(hl)
    or a
    jp z,.done
    jp cpuSaveMonitor
.mon2:
    ld a,IMAGE_MODE_MON
    ld (work.header+IMAGE_MODE),a
    ld hl,cpuCanonicalMonitor
    jp cpuSaveMonitorFromHL
.done:
    or a
    ret

;----------------------------------------------------------------------------
; MXOS
;
; Выделить строку описателя и удалить граничные пробелы.
;
; вход:
;   work.cpu.cpuCursor указывает внутрь work.cpu.cpuText с завершающим нулём.
;
; выход:
;   cf = 0, hl = ASCIIZ-строка; cf = 1 при конце текста. CR/LF заменяются
;   нулями, курсор перемещён к следующей строке. af, de и hl изменяются.
;----------------------------------------------------------------------------
cpuNextLine:
    ld hl,(work.cpu.cpuCursor)
    ld a,(hl)
    or a
    jp z,invalid
    push hl
.scan:
    ld a,(hl)
    or a
    jp z,.last
    cp 10
    jp z,.newline
    cp 13
    jp z,.newline
    inc hl
    jp .scan
.newline:
    push af
    ld (hl),0
    inc hl
    pop af
    cp 13
    jp nz,.save
    ld a,(hl)
    cp 10
    jp nz,.save
    inc hl
.save:
    ld (work.cpu.cpuCursor),hl
    pop hl
    jp cpuTrimLine
.last:
    ld (work.cpu.cpuCursor),hl
    pop hl
    jp cpuTrimLine

;----------------------------------------------------------------------------
; MXOS
;
; Удалить граничные пробелы и табуляции строки на месте.
;
; вход:
;   hl = ASCIIZ-строка в доступной для записи памяти.
;
; выход:
;   hl = начало очищенной строки, cf = 0. Концевые пробелы заменены нулями;
;   af и de изменяются, bc сохранён.
;----------------------------------------------------------------------------
cpuTrimLine:
.leading:
    ld a,(hl)
    cp ' '
    jp z,.skipLeading
    cp 9
    jp nz,.findEnd
.skipLeading:
    inc hl
    jp .leading
.findEnd:
    push hl
.scanEnd:
    ld a,(hl)
    or a
    jp z,.trimEnd
    inc hl
    jp .scanEnd
.trimEnd:
    pop de
.back:
    ld a,h
    cp d
    jp nz,.previous
    ld a,l
    cp e
    jp z,.trimmed
.previous:
    dec hl
    ld a,(hl)
    cp ' '
    jp z,.erase
    cp 9
    jp nz,.trimmed
.erase:
    ld (hl),0
    jp .back
.trimmed:
    ex de,hl
    or a
    ret

;----------------------------------------------------------------------------
; MXOS
;
; Проверить имя поля и его уникальность в одном описателе.
;
; вход:
;   work.cpu.cpuFieldName и work.cpu.cpuValue указывают на ASCIIZ-имя и значение;
;   список work.cpu.cpuKeyNames содержит ранее проверенные имена.
;
; выход:
;   cf = 0 и ссылки добавлены в список, cf = 1 при неверном имени, повторе или
;   переполнении списка. af, bc, de и hl изменяются.
;----------------------------------------------------------------------------
cpuCheckFieldName:
    ld hl,(work.cpu.cpuFieldName)
    ld a,(hl)
    and 0DFh
    cp 'A'
    jp c,invalid
    cp 'Z'+1
    jp nc,invalid
.characters:
    inc hl
    ld a,(hl)
    or a
    jp z,.unique
    cp '_'
    jp z,.characters
    cp '0'
    jp c,invalid
    cp '9'+1
    jp c,.characters
    and 0DFh
    cp 'A'
    jp c,invalid
    cp 'Z'+1
    jp nc,invalid
    jp .characters
.unique:
    ld a,(work.cpu.cpuKeyCount)
    cp 32
    jp nc,invalid
    ld b,a
    ld hl,work.cpu.cpuKeyNames
    or a
    jp z,.append
.compare:
    ld (work.cpu.cpuKeyScan),hl
    ld e,(hl)
    inc hl
    ld d,(hl)
    ld hl,(work.cpu.cpuFieldName)
    push bc
    call sameText
    pop bc
    jp z,invalid
    ld hl,(work.cpu.cpuKeyScan)
    inc hl
    inc hl
    dec b
    jp nz,.compare
.append:
    GET_DE work.cpu.cpuFieldName
    ld (hl),e
    inc hl
    ld (hl),d
    ld a,(work.cpu.cpuKeyCount)
    add a,a
    ld e,a
    ld d,0
    ld hl,work.cpu.cpuKeyValues
    add hl,de
    GET_DE work.cpu.cpuValue
    ld (hl),e
    inc hl
    ld (hl),d
    ld a,(work.cpu.cpuKeyCount)
    inc a
    ld (work.cpu.cpuKeyCount),a
    or a
    ret

;----------------------------------------------------------------------------
; MXOS
;
; Скопировать имя монитора из проверенного хвоста контейнера для интерфейса.
;
; вход:
;   work.header+IMAGE_MONITOR_BYTES задаёт длину имени в work.monitorTail.
;
; выход:
;   cf = 0, work.cpu.cpuMonitor содержит ASCIIZ-имя, если длина ненулевая.
;   af, bc, de и hl изменяются; без имени прежнее содержимое не меняется.
;----------------------------------------------------------------------------
cpuSyncMonitor:
    ld a,(work.header+IMAGE_MONITOR_BYTES)
    or a
    ret z
    ld b,a
    ld hl,work.monitorTail
    ld de,work.cpu.cpuMonitor
.copy:
    ld a,(hl)
    ld (de),a
    inc hl
    inc de
    dec b
    jp nz,.copy
    xor a
    ld (de),a
    ret

;----------------------------------------------------------------------------
; MXOS
;
; Сформировать хвост монитора и его штатную сумму.
;
; вход:
;   cpuSaveMonitor: work.cpu.cpuMonitor = ASCIIZ-имя длиной 1..63 байта.
;   cpuSaveMonitorFromHL: hl = ASCIIZ-имя длиной 1..63 байта.
;
; выход:
;   cf = 0 и заполнены work.monitorTail, work.monitorTailBytes и длина имени
;   в work.header; cf = 1 при пустом имени. af, bc, de и hl изменяются.
;----------------------------------------------------------------------------
cpuSaveMonitor:
    ld hl,work.cpu.cpuMonitor
cpuSaveMonitorFromHL:
    jp storeMonitorName

cpuFields:
    DB 0,"FLAGS",0, 1,"BSS",0, 2,"MEM_BEGIN",0, 3,"MEM_END",0
    DB 4,"MIN_HEAP",0, 5,"STACK",0, 6,"POLICY",0, 7,"API",0
    DB 8,"MODE",0, 9,"CACHEABLE",0, 10,"FONT_OPTION",0, 11,"HW",0
    DB 12,"RELOC_KIND",0, 13,"ALIGN_LOG2",0, 14,"BODY_SIZE",0
    DB 15,"REUSABLE",0, 0FFh
cpuWordFields:
    DB IMAGE_BSS,0, IMAGE_MEMORY_BEGIN,OPT_BEGIN, IMAGE_MEMORY_END,OPT_END
    DB IMAGE_MIN_HEAP,0, IMAGE_STACK,0
cpuPolicies:
    DB 0,"EXCLUSIVE",0, 1,"PRESERVE",0, 2,"MANAGED",0, 3,"TRANSIENT",0, 0FFh
cpuModes:
    DB 0,"AUTO",0, 1,"MX",0, 1,"MXOS",0, 2,"STD",0, 3,"MON",0
    DB 4,"RF",0, 5,"MXRF",0, 0FFh
cpuHardware:
    DB 10h,"MX",0, 20h,"STD",0, 0FFh
cpuMxosMonitor: DB "mxos2.mon",0
cpuMon2:        DB "mon2.mon",0
cpuMonitor2:    DB "monitor2.mon",0
cpuCanonicalMonitor: DB "MONITOR2.MON",0

;----------------------------------------------------------------------------
; MXOS
;
; Записать CPU-описатель к уже подготовленному заголовку и телу I80.
;
; вход:
;   work.outputHandle открыт на запись; work.header и work.monitorTail содержат
;   итоговые метаданные. При отсутствии хвоста используется work.cpu.cpuMonitor.
;
; выход:
;   cf = 0 при полной записи; cf = 1 при ошибке DOS. work.buffer перезаписан,
;   af, bc, de и hl изменяются.
;----------------------------------------------------------------------------
cpuWriteDescriptor:
    ld hl,work.buffer
    ld (work.cpu.cpuOutputPos),hl
    xor a
    ld (work.cpu.cpuOverflow),a
    ld hl,(work.header+HDR_LOAD)
    call cpuEmitWord
    ld a,10
    call cpuEmitByte
    ld hl,(work.header+HDR_ENTRY)
    call cpuEmitWord
    ld a,10
    call cpuEmitByte
    ld a,(work.header+IMAGE_MONITOR_BYTES)
    or a
    jp z,.textMonitor
    ld b,a
    ld hl,work.monitorTail
.tail:
    ld a,(hl)
    call cpuEmitByte
    inc hl
    dec b
    jp nz,.tail
    jp .fields
.textMonitor:
    ld hl,work.cpu.cpuMonitor
    ld a,(hl)
    or a
    jp nz,.monitorName
    ld hl,cpuMxosMonitor
.monitorName:
    ; MON2 — не только подсказка: повторный импорт назначает сменный монитор.
    ; После явного выбора другого режима нельзя восстановить это назначение.
    ld a,(work.header+IMAGE_MODE)
    cp IMAGE_MODE_MON
    jp z,.emitMonitorName
    ld de,cpuMon2
    call sameText
    jp z,.defaultMonitorName
    ld de,cpuMonitor2
    call sameText
    jp nz,.emitMonitorName
.defaultMonitorName:
    ld hl,cpuMxosMonitor
.emitMonitorName:
    call cpuEmitString
.fields:
    ld a,10
    call cpuEmitByte
    ld hl,cpuOutFlags
    call cpuEmitString
    ld a,(work.header+HDR_FLAGS)
    ld l,a
    ld h,0
    call cpuEmitWord
    ld hl,(work.header+IMAGE_BSS)
    ld a,h
    and l
    inc a
    jp z,.begin
    ld hl,cpuOutBss
    call cpuEmitString
    ld hl,(work.header+IMAGE_BSS)
    call cpuEmitWord
.begin:
    ld hl,cpuOutBegin
    call cpuEmitString
    ld hl,(work.header+IMAGE_MEMORY_BEGIN)
    call cpuEmitWord
    ld hl,cpuOutEnd
    call cpuEmitString
    ld hl,(work.header+IMAGE_MEMORY_END)
    call cpuEmitWord
    ld hl,cpuOutHeap
    call cpuEmitString
    ld hl,(work.header+IMAGE_MIN_HEAP)
    call cpuEmitWord
    ld hl,cpuOutStack
    call cpuEmitString
    ld hl,(work.header+IMAGE_STACK)
    call cpuEmitWord
    ld hl,cpuOutPolicy
    call cpuEmitString
    ld a,(work.header+IMAGE_POLICY)
    ld l,a
    ld h,0
    call cpuEmitWord
    ld hl,cpuOutApi
    call cpuEmitString
    ld a,(work.header+IMAGE_API_VERSION)
    ld l,a
    ld h,0
    call cpuEmitWord
    ld hl,cpuOutMode
    call cpuEmitString
    ld a,(work.header+IMAGE_MODE)
    ld l,a
    ld h,0
    call cpuEmitWord
    ld hl,cpuOutCache
    call cpuEmitString
    ld a,(work.header+IMAGE_OPTIONS)
    and IMAGE_OPTION_CACHEABLE
    ld l,a
    ld h,0
    call cpuEmitWord
    ld hl,cpuOutFont
    call cpuEmitString
    ld a,(work.header+IMAGE_OPTIONS)
    and IMAGE_OPTION_FONT_FAST|IMAGE_OPTION_FONT_FREE
    ld l,a
    ld h,0
    call cpuEmitWord
    ld hl,cpuOutReusable
    call cpuEmitString
    ld a,(work.header+IMAGE_OPTIONS)
    and IMAGE_OPTION_REUSABLE
    rrca
    ld l,a
    ld h,0
    call cpuEmitWord
    ld a,(work.header+IMAGE_OPTIONS)
    and 30h
    jp z,.finish
    cp 10h
    ld hl,cpuOutHwMx
    jp z,.emitHw
    cp 20h
    jp nz,invalid
    ld hl,cpuOutHwStd
.emitHw:
    call cpuEmitString
.finish:
    ld a,(work.reloc.keep)
    or a
    jp z,.writeText
    ld hl,cpuOutRelocKind
    call cpuEmitString
    ld a,(work.reloc.kind)
    ld l,a
    ld h,0
    call cpuEmitWord
    ld hl,cpuOutRelocAlign
    call cpuEmitString
    ld a,(work.reloc.align)
    ld l,a
    ld h,0
    call cpuEmitWord
    ld hl,cpuOutRelocBody
    call cpuEmitString
    ld hl,(work.bodySize)
    call cpuEmitWord
.writeText:
    ; Поля, которые не представлены в заголовке MX, сохраняются при CPU→CPU.
    ld a,(work.cpu.cpuHasDescriptor)
    or a
    jp z,.textComplete
    ld a,(work.cpu.cpuKeyCount)
    ld b,a
    or a
    jp z,.textComplete
    ld hl,work.cpu.cpuKeyNames
    ld (work.cpu.cpuKeyScan),hl
.extraField:
    ld hl,(work.cpu.cpuKeyScan)
    ld e,(hl)
    inc hl
    ld d,(hl)
    inc hl
    ld (work.cpu.cpuKeyScan),hl
    ex de,hl
    push bc
    ld de,cpuFields
    call lookup
    pop bc
    jp nc,.nextField
    ld a,10
    call cpuEmitByte
    call cpuEmitString
    ld a,'='
    call cpuEmitByte
    ld hl,(work.cpu.cpuKeyScan)
    ld de,work.cpu.cpuKeyNames+2
    call subtract
    ld de,work.cpu.cpuKeyValues
    add hl,de
    ld e,(hl)
    inc hl
    ld d,(hl)
    ex de,hl
    call cpuEmitString
.nextField:
    dec b
    jp nz,.extraField
.textComplete:
    ld a,10
    call cpuEmitByte
    ld a,(work.cpu.cpuOverflow)
    or a
    jp nz,invalid
    ld hl,(work.cpu.cpuOutputPos)
    ld de,work.buffer
    call subtract
    ld b,h
    ld c,l
    ld de,work.buffer
    jp writeOutput

;----------------------------------------------------------------------------
; MXOS
;
; Добавить ASCIIZ-строку в буфер описателя.
;
; вход:
;   hl = строка, work.cpu.cpuOutputPos = следующий байт work.buffer.
;
; выход:
;   hl указывает на ноль исходной строки; work.cpu.cpuOutputPos увеличен. При
;   нехватке буфера установлен work.cpu.cpuOverflow. af изменяется, bc и de
;   сохранены; флаги не определены.
;----------------------------------------------------------------------------
cpuEmitString:
    ld a,(hl)
    or a
    ret z
    call cpuEmitByte
    inc hl
    jp cpuEmitString

;----------------------------------------------------------------------------
; MXOS
;
; Добавить слово, байт или тетраду в шестнадцатеричном виде.
;
; вход:
;   cpuEmitWord: hl = слово; cpuEmitHexByte: a = байт; cpuEmitNibble: a = число,
;   его младшие 4 бита используются как цифра. work.cpu.cpuOutputPos указывает
;   на следующий свободный байт work.buffer.
;
; выход:
;   Добавлены соответственно 4, 2 или 1 цифра, при переполнении установлен
;   work.cpu.cpuOverflow. bc, de и hl сохранены, af и флаги изменяются.
;----------------------------------------------------------------------------
cpuEmitWord:
    ld a,h
    call cpuEmitHexByte
    ld a,l
cpuEmitHexByte:
    push af
    rrca
    rrca
    rrca
    rrca
    call cpuEmitNibble
    pop af
cpuEmitNibble:
    and 0Fh
    add a,'0'
    cp '9'+1
    jp c,cpuEmitByte
    add a,'A'-'9'-1
;----------------------------------------------------------------------------
; MXOS
;
; Добавить байт к формируемому описателю.
;
; вход:
;   a = байт; work.cpu.cpuOutputPos указывает внутрь work.buffer или за его конец.
;
; выход:
;   При наличии места байт записан, указатель увеличен. Иначе установлен
;   work.cpu.cpuOverflow и запись не выполняется. bc, de и hl сохранены; af и
;   флаги изменяются.
;----------------------------------------------------------------------------
cpuEmitByte:
    push hl
    push de
    push af
    ld hl,(work.cpu.cpuOutputPos)
    ld de,work.buffer+BLOCK_SIZE
    call mon2_cmp_hl_de
    jp nc,.overflow
    pop af
    pop de
    ld (hl),a
    inc hl
    ld (work.cpu.cpuOutputPos),hl
    pop hl
    ret
.overflow:
    pop af
    pop de
    ld a,1
    ld (work.cpu.cpuOverflow),a
    pop hl
    ret

cpuOutFlags:  DB "FLAGS=",0
cpuOutBss:    DB 10,"BSS=",0
cpuOutBegin:  DB 10,"MEM_BEGIN=",0
cpuOutEnd:    DB 10,"MEM_END=",0
cpuOutHeap:   DB 10,"MIN_HEAP=",0
cpuOutStack:  DB 10,"STACK=",0
cpuOutPolicy: DB 10,"POLICY=",0
cpuOutApi:    DB 10,"API=",0
cpuOutMode:   DB 10,"MODE=",0
cpuOutCache:  DB 10,"CACHEABLE=",0
cpuOutFont:   DB 10,"FONT_OPTION=",0
cpuOutReusable: DB 10,"REUSABLE=",0
cpuOutHwMx:   DB 10,"HW=MX",0
cpuOutHwStd:  DB 10,"HW=STD",0
cpuOutRelocKind: DB 10,"RELOC_KIND=",0
cpuOutRelocAlign: DB 10,"ALIGN_LOG2=",0
cpuOutRelocBody: DB 10,"BODY_SIZE=",0
