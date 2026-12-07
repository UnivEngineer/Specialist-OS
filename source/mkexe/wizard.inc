;----------------------------------------------------------------------------
; MXOS
;
; Запросить источник и привести его путь к виду для открытия DOS.
;
; вход:
;   work.sourcePath = 0 или указатель на переданный в командной строке ASCIIZ.
;
; выход:
;   cf = 0, work.sourcePath указывает на собственный буфер пути до конца работы.
;   cf = 1 при Escape или пустом имени. af, bc, de и hl рабочие.
;----------------------------------------------------------------------------

wizardSource:
    ld hl,(work.sourcePath)
    ld a,h
    or l
    jp nz,.given
    ld hl,wizardSourcePrompt
    call mon2_printStringOld
    call wizardEmptyLine
    ret c
    ld hl,work.wizard.line
.given:
    ld a,(hl)
    or a
    jp z,invalid
    ld de,work.wizard.sourceName
    call wizardPath
    ret c
    ld hl,work.wizard.sourceName
    ld (work.sourcePath),hl
    or a
    ret

;----------------------------------------------------------------------------
; MXOS
;
; Запросить формат, открывающие адреса, среду и имя выходного файла.
;
; вход:
;   work.sourcePath содержит путь импорта. work.header, work.monitorTail,
;   work.monitorTailBytes и work.cpu.cpuMonitor заполнены импортом. work.hasAddresses
;   равен 0 при отсутствии адресов, 1 после импорта контейнера, 2 после CPU/I80.
;
; выход:
;   cf = 0, work.targetPath указывает на собственный буфер пути. work.header и
;   хвост монитора отражают выбор. work.wizard.container = 1 EXE, 2 COM, 3 RKS,
;   4 CPU/I80, 5 DLL, 6 FNT. cf = 1 при отмене или невозможности собрать путь.
;----------------------------------------------------------------------------

wizardOptions:
    ld hl,wizardConvert
    call mon2_printStringOld
    ld hl,(work.sourcePath)
    call mon2_printStringOld
    ld hl,wizardToContainer
    call mon2_printStringOld
.container:
    ld hl,wizardContainerMenu
    call wizardMenu
    ret c
    cp '1'
    jp c,.container
    cp '7'
    jp nc,.container
    sub '0'
    ld (work.wizard.container),a
    dec a
    add a,a
    ld e,a
    ld d,0
    ld hl,wizardExtensions
    add hl,de
    ld e,(hl)
    inc hl
    ld d,(hl)
    ex de,hl
    ld (work.wizard.suffix),hl

    ld a,(work.reloc.active)
    or a
    jp z,.regularAddresses
    ld a,(work.wizard.container)
    cp 3
    jp nz,.addressesDone
    call relocWizardBase
    ret c
    jp .target

.regularAddresses:
    ld a,(work.hasAddresses)
    cp 1
    jp z,.addressesDone
.retryLoad:
    ld hl,wizardLoadPrompt
    call mon2_printStringOld
    ld hl,(work.header+HDR_LOAD)
    call wizardAddress
    ret c
    jp z,.retryLoad
    ld (work.header+HDR_LOAD),hl
.retryEntry:
    ld hl,wizardEntryPrompt
    call mon2_printStringOld
    ld hl,(work.header+HDR_ENTRY)
    call wizardAddress
    ret c
    jp z,.retryEntry
    ld (work.header+HDR_ENTRY),hl
    ld a,(work.overrides)
    or OPT_LOAD|OPT_ENTRY
    ld (work.overrides),a
.addressesDone:
    ld a,(work.wizard.container)
    cp 3
    jp z,.rksAddresses
    cp 5
    jp c,.programProfile
    xor a
    ld (work.header+IMAGE_MODE),a
    ld (work.header+IMAGE_MONITOR_BYTES),a
    ld (work.monitorTailBytes),a
    ld b,a
    call wizardHardware
    jp .memory
.programProfile:
    call wizardProfile
    ret c
.memory:
    call wizardMemory
    ret c
    call relocWizardFixed
    ret c
    jp .target
.rksAddresses:
    ld hl,(work.header+HDR_LOAD)
    GET_DE work.header+HDR_ENTRY
    call mon2_cmp_hl_de
    jp z,.target
    ld hl,wizardRksAddressError
    call mon2_printStringOld
    ld a,(work.hasAddresses)
    or a
    jp z,.cancel
    ld hl,wizardRksUseLoad
    call wizardMenu
    ret c
    and 0DFh
    cp 'Y'
    jp nz,.cancel
    ld hl,(work.header+HDR_LOAD)
    ld (work.header+HDR_ENTRY),hl
    jp .target
.cancel:
    scf
    ret
.target:
    ld hl,(work.targetPath)
    ld a,h
    or l
    jp z,.suggest
    ld de,work.wizard.targetName
    call wizardPath
    ret c
    jp .targetPrompt
.suggest:
    ld hl,(work.sourcePath)
    ld de,work.wizard.targetName
    call wizardPath
    ret c
    ld hl,work.wizard.targetName
    call extension
    call wizardAppendSuffix
    ret c

.targetPrompt:
    ld hl,wizardTargetPrompt
    call mon2_printStringOld
    ld hl,work.wizard.targetName
    call wizardLength
    call wizardInput
    ret c
    ld hl,work.wizard.targetName
    ld a,(hl)
    or a
    jp z,.target
    call extension
    ld a,(hl)
    or a
    jp z,.suffix
    GET_DE work.wizard.suffix
    call sameText
    jp z,.targetPath
    ld a,(work.wizard.container)
    cp 4
    jp nz,.badExtension
    ld de,wizardI80
    call sameText
    jp z,.targetPath
.badExtension:
    ld hl,wizardBadExtension
    call mon2_printStringOld
    jp .targetPrompt
.suffix:
    call wizardAppendSuffix
    ret c
.targetPath:
    ld hl,work.wizard.targetName
    ld de,work.wizard.line
    call wizardPath
    ret c
    ld hl,work.wizard.line
    call wizardLength
    inc de
    ld bc,work.wizard.targetName
    call mon2_memcpy_bc_hl
    ld hl,work.wizard.targetName
    ld (work.targetPath),hl
    or a
    ret

;----------------------------------------------------------------------------
; MXOS
;
; Получить атрибуты FAT после разрешения создания или перезаписи.
;
; вход:
;   Цель выбрана, вызывающий получил разрешение пользователя на перезапись.
;
; выход:
;   cf = 0, work.wizard.attr = 04h System, 01h Read Only, 05h оба или FFh Skip.
;   cf = 1 при Escape. af, bc, de и hl рабочие. Файл не открывается.
;----------------------------------------------------------------------------

wizardAttributes:
    ld hl,wizardAttrMenu
    call wizardMenu
    ret c
    or a
    ld a,0FFh
    jp z,.save
    ; Сравнения идут по исходному ответу в буфере.
    ld a,(work.wizard.line)
    cp '1'
    ld a,004h
    jp z,.save
    ld a,(work.wizard.line)
    cp '2'
    ld a,001h
    jp z,.save
    ld a,(work.wizard.line)
    cp '3'
    ld a,005h
    jp nz,wizardAttributes
.save:
    ld (work.wizard.attr),a
    or a
    ret

;----------------------------------------------------------------------------
; MXOS
;
; Прочитать выбор пункта или пустой ответ.
;
; вход:
;   hl = ASCIIZ-текст меню.
;
; выход:
;   cf = 1 при Escape, иначе a = введённый символ или 0 при Enter.
;   При нескольких символах выводится новый запрос. af, bc, de и hl рабочие.
;----------------------------------------------------------------------------

wizardMenu:
.retry:
    push hl
    call mon2_printStringOld
    call wizardEmptyLine
    pop hl
    ret c
    ld de,work.wizard.line
    ld a,(de)
    or a
    ret z
    ld b,a
    inc de
    ld a,(de)
    or a
    jp nz,.retry
    ld a,b
    ret

;----------------------------------------------------------------------------
; MXOS
;
; Считать адрес с редактируемым четырёхзначным значением из CPU/I80.
;
; вход:
;   hl = начальный адрес, work.hasAddresses = 0 или 2.
;
; выход:
;   cf = 1 при Escape. Иначе при z = 1 нужен повтор ввода, при z = 0 hl =
;   разобранное шестнадцатеричное слово. af, bc и de рабочие.
;----------------------------------------------------------------------------

wizardAddress:
    ld a,(work.hasAddresses)
    or a
    jp z,.empty
    jp wizardPrefillHex
.empty:
    call wizardEmptyLine
    jp wizardParseAddress

;----------------------------------------------------------------------------
; MXOS
;
; Ввести шестнадцатеричное слово с подстановкой.
;
; вход:
;   hl = начальное значение, приглашение уже выведено.
;
; выход:
;   cf = 1 при Escape. При cf = 0 и z = 1 требуется новый ввод, при z = 0
;   hl = введённое слово. af, bc и de рабочие.
;----------------------------------------------------------------------------

wizardPrefillHex:
    ld de,work.wizard.line
    ld a,h
    call wizardHexByte
    ld a,l
    call wizardHexByte
    ld hl,work.wizard.line
    call wizardInput
wizardParseAddress:
    ret c
    ld de,work.wizard.line
    call parseHex
    jp c,.bad
    ld a,1
    or a
    ret
.bad:
    ld hl,wizardBadAddress
    call mon2_printStringOld
    xor a
    ret

;----------------------------------------------------------------------------
; MXOS
;
; Записать в буфер две шестнадцатеричные цифры.
;
; вход:
;   a = байт, de = первый из двух свободных байтов.
;
; выход:
;   de продвинут на два байта. hl и bc сохранены, af рабочий.
;----------------------------------------------------------------------------

wizardHexByte:
    push af
    rrca
    rrca
    rrca
    rrca
    call .digit
    pop af
.digit:
    and 0Fh
    add a,'0'
    cp '9'+1
    jp c,.store
    add a,'A'-'9'-1
.store:
    ld (de),a
    inc de
    ret

;----------------------------------------------------------------------------
; MXOS
;
; Выбрать встроенный профиль или именованное сменное ядро.
;
; вход:
;   work.header и work.monitorTail содержат импортированные сведения.
;
; выход:
;   cf = 0, профиль, опции оборудования и хвост монитора согласованы, либо
;   импортированные значения сохранены по Enter. cf = 1 при отмене. Регистры рабочие.
;----------------------------------------------------------------------------

wizardProfile:
    ld a,(work.header+IMAGE_MODE)
    ld de,modes
    call wizardCurrent
    ld a,(work.header+IMAGE_MONITOR_BYTES)
    or a
    jp z,.menu
    ld b,a
    ld hl,work.monitorTail
.printCore:
    push bc
    push hl
    ld c,(hl)
    call mon2_printCharOld
    pop hl
    pop bc
    inc hl
    dec b
    jp nz,.printCore
    call wizardNewline
.menu:
    ld hl,wizardProfileMenu
    call wizardMenu
    ret c
    or a
    ret z
    cp '4'
    jp z,wizardCustomCore
    cp '1'
    jp c,wizardProfile
    cp '4'
    jp nc,wizardProfile
    sub '1'
    add a,a
    ld e,a
    ld d,0
    ld hl,wizardProfiles
    add hl,de
    ld a,(hl)
    ld (work.header+IMAGE_MODE),a
    inc hl
    ld b,(hl)
    call wizardHardware
    xor a
    ld (work.header+IMAGE_MONITOR_BYTES),a
    ld (work.monitorTailBytes),a
    ret

;----------------------------------------------------------------------------
; MXOS
;
; Обновить аппаратный выбор, оставив прочие биты опций заголовка.
;
; вход:
;   b = IMAGE_OPTION_HW_MX, IMAGE_OPTION_HW_STD или 0.
;
; выход:
;   В work.header обновлён IMAGE_OPTIONS. При b != 0 остаётся только явный
;   аппаратный выбор, сменное ядро не использует резидентные опции. af рабочий,
;   bc, de и hl сохранены.
;----------------------------------------------------------------------------

wizardHardware:
    ld a,b
    or a
    jp nz,.save
    ld a,(work.header+IMAGE_OPTIONS)
    and 0FFh-IMAGE_OPTION_HW_MASK
.save:
    ld (work.header+IMAGE_OPTIONS),a
    ret

;----------------------------------------------------------------------------
; MXOS
;
; Получить путь сменного ядра и записать его с контрольной суммой.
;
; вход:
;   work.cpu.cpuMonitor = ASCIIZ-имя из CPU, первый байт 0 при отсутствии.
;
; выход:
;   cf = 0, work.monitorTail содержит имя и два байта суммы, выбран MON и
;   установлен аппаратный бит. cf = 1 при отмене. af, bc, de и hl рабочие.
;----------------------------------------------------------------------------

wizardCustomCore:
    ld hl,wizardCoreMenu
    call mon2_printStringOld
    ld a,(work.cpu.cpuHasDescriptor)
    or a
    jp z,.noCpu
    ld a,(work.cpu.cpuMonitor)
    or a
    jp z,.noCpu
    ld hl,wizardReadCpu
    call mon2_printStringOld
    ld hl,work.cpu.cpuDescPath
    call mon2_printStringOld
    ld hl,wizardColon
    call mon2_printStringOld
    ld hl,work.cpu.cpuMonitor
    call mon2_printStringOld
    call wizardNewline
.noCpu:
    ld hl,wizardCustomMenu
    call wizardMenu
    ret c
    cp '1'
    jp z,.ramfos
    ld hl,wizardCoreMonitor2
    cp '2'
    jp z,.coreReady
    ld hl,wizardCoreSp580
    cp '3'
    jp z,.coreReady
    cp '4'
    jp nz,.custom
    ld a,(work.cpu.cpuHasDescriptor)
    or a
    jp z,wizardCustomCore
    ld hl,work.cpu.cpuMonitor
    ld a,(hl)
    or a
    jp z,wizardCustomCore
    jp .coreReady
.custom:
    cp '5'
    jp nz,wizardCustomCore
.customPrompt:
    ld hl,wizardCorePrompt
    call mon2_printStringOld
    call wizardEmptyLine
    ret c
    ld hl,work.wizard.line
.coreReady:
    call storeMonitorName
    jp c,.bad
    jp .hardware
.ramfos:
    xor a
    ld (work.header+IMAGE_MONITOR_BYTES),a
    ld (work.monitorTailBytes),a
    ld a,IMAGE_MODE_RF
    ld (work.header+IMAGE_MODE),a
.hardware:
    ld hl,wizardHardwareMenu
    call wizardMenu
    ret c
    cp '1'
    ld b,IMAGE_OPTION_HW_MX
    jp z,wizardHardware
    cp '2'
    ld b,IMAGE_OPTION_HW_STD
    jp z,wizardHardware
    jp .hardware
.bad:
    ld hl,wizardBadMonitor
    call mon2_printStringOld
    jp .customPrompt

;----------------------------------------------------------------------------
; MXOS
;
; Ввести строку в буфер wizardLine без начального текста.
;
; вход:
;   Нет параметров. На экране напечатано приглашение.
;
; выход:
;   Нулевая строка остаётся в work.wizard.line. cf = 1 при Escape. Регистры рабочие.
;----------------------------------------------------------------------------

wizardEmptyLine:
    ld hl,work.wizard.line
    ld d,h
    ld e,l

;----------------------------------------------------------------------------
; MXOS
;
; Вызвать общий однострочный редактор и завершить строку на экране.
;
; вход:
;   hl = буфер MAX_PATH, de = конец начальной строки в нём.
;
; выход:
;   Буфер содержит ASCIIZ. cf = 0 после Enter, 1 после Escape. Регистры рабочие.
;----------------------------------------------------------------------------

wizardInput:
    ld bc,01100h
    call lineEdit
    push af
    call wizardNewline
    pop af
    cp 01Bh
    jp z,invalid
    or a
    ret

;----------------------------------------------------------------------------
; MXOS
;
; Перевести строку текстовой консоли.
;
; вход:
;   Нет параметров.
;
; выход:
;   На консоли выведен LF. Регистры и флаги рабочие.
;----------------------------------------------------------------------------

wizardNewline:
    ld c,0Ah
    jp mon2_printCharOld

;----------------------------------------------------------------------------
; MXOS
;
; Найти конец строки для подстановки редактора.
;
; вход:
;   hl = ASCIIZ в буфере MAX_PATH.
;
; выход:
;   hl сохранён, de указывает на ноль. af рабочий, bc сохранён.
;----------------------------------------------------------------------------

wizardLength:
    ld d,h
    ld e,l
.next:
    ld a,(de)
    or a
    ret z
    inc de
    jp .next

;----------------------------------------------------------------------------
; MXOS
;
; Добавить расширение выбранного формата к рабочему имени.
;
; вход:
;   hl = позиция точки либо нуля в work.wizard.targetName.
;
; выход:
;   cf = 0, расширение и завершающий ноль в буфере. cf = 1 при нехватке
;   места. af, bc, de и hl рабочие.
;----------------------------------------------------------------------------

wizardAppendSuffix:
    ld de,work.wizard.targetName+MAX_PATH-5
    call mon2_cmp_hl_de
    jp z,.fits
    jp nc,invalid
.fits:
    GET_DE work.wizard.suffix
    ld b,5
.next:
    ld a,(de)
    ld (hl),a
    inc de
    inc hl
    dec b
    jp nz,.next
    or a
    ret

;----------------------------------------------------------------------------
; MXOS
;
; Скопировать путь, добавив текущий диск и каталог для относительного имени.
;
; вход:
;   hl = ASCIIZ, de = другой буфер MAX_PATH. DOS доступна.
;
; выход:
;   При cf = 0 в буфере путь с единым разделителем. Если DOS не смогла прочесть
;   каталог, сохраняется исходная относительность. cf = 1, если путь не вмещается.
;   af, bc, de и hl рабочие, текущий диск и каталог сохранены.
;----------------------------------------------------------------------------

wizardPath:
    ld (work.wizard.pathInput),hl
    ex de,hl
    ld (work.wizard.pathOutput),hl
    ex de,hl
    inc hl
    ld a,(hl)
    cp ':'
    ld b,MAX_PATH-1
    jp z,.copyInput
    ld hl,work.wizard.cwd
    ld a,DIR_OP_GETCWD
    MXOS_CALL_REGS MXOS_DOS_DIRECTORY
    ld b,MAX_PATH-1
    jp c,.copyInput
    ld hl,work.wizard.cwd
    GET_DE work.wizard.pathOutput
    ld a,(hl)
    ld (de),a
    inc hl
    inc de
    ld a,(hl)
    ld (de),a
    inc hl
    inc de
    dec b
    dec b
    push hl
    ld hl,(work.wizard.pathInput)
    ld a,(hl)
    pop hl
    cp '/'
    jp z,.copy
    cp 05Ch
    jp z,.copy
.cwd:
    ld a,(hl)
    or a
    jp z,.join
    ld (de),a
    inc hl
    inc de
    dec b
    jp nz,.cwd
    jp invalid
.join:
    dec de
    ld a,(de)
    inc de
    cp 05Ch
    jp z,.copy
    ld a,05Ch
    ld (de),a
    inc de
    dec b
    jp z,invalid
    jp .copy
.copyInput:
    GET_DE work.wizard.pathOutput
.copy:
    ld hl,(work.wizard.pathInput)
.next:
    ld a,(hl)
    or a
    jp z,.end
    ld c,a
    ld a,b
    or a
    jp z,invalid
    ld a,c
    cp '/'
    jp nz,.put
    ld a,05Ch
.put:
    ld (de),a
    inc de
    inc hl
    dec b
    jp .next
.end:
    ld (de),a
    ret


;----------------------------------------------------------------------------
; MXOS
;
; Отредактировать размещение MAIN, EXEC или DOS и параметры памяти.
;
; вход:
;   work.header содержит адреса и выбранный профиль. work.overrides содержит
;   установленные ранее признаки адресов. work.bodySize = размер тела.
;
; выход:
;   При cf = 0 значения из заголовка сохранены по Enter или изменены, при cf = 1
;   редактор отменён. Изменяемые поля остаются в рабочем заголовке. Регистры рабочие.
;----------------------------------------------------------------------------

wizardMemory:
.ask:
    ld hl,wizardMemoryPrompt
    call wizardMenu
    ret c
    or a
    ret z
    MXOS_CALL_REGS MXOS_BIOS_UPPERCASE
    cp 'N'
    jp z,.keep
    cp 'Y'
    jp nz,.ask
.type:
    ld a,(work.header+HDR_FLAGS)
    ld de,flags
    call wizardCurrent
    ld hl,wizardTypeMenu
    call wizardMenu
    ret c
    or a
    jp z,.bss
    sub '1'
    cp 4
    jp nc,.type
    ld e,a
    ld d,0
    ld hl,wizardTypes
    add hl,de
    ld a,(hl)
    ld hl,work.header+HDR_FLAGS
    cp (hl)
    jp z,.bss
    ld (hl),a
    or a
    jp z,.api
    ld a,IMAGE_API
.api:
    ld (work.header+IMAGE_API_VERSION),a
    xor a
    ld (work.header+IMAGE_POLICY),a
    ld a,(work.overrides)
    or OPT_POLICY
    ld (work.overrides),a
.bss:
    ld hl,wizardBssPrompt
    ld a,IMAGE_BSS
    call wizardMemoryWord
    ret c
.policy:
    ld a,(work.header+IMAGE_POLICY)
    ld de,policies
    call wizardCurrent
    ld hl,wizardPolicyMenu
    call wizardMenu
    ret c
    or a
    jp z,.begin
    sub '1'
    cp 4
    jp nc,.policy
    ld (work.header+IMAGE_POLICY),a
    ld a,(work.overrides)
    or OPT_POLICY
    ld (work.overrides),a
.begin:
    ld a,(work.reloc.active)
    or a
    jp nz,.beginInput
    ld a,(work.overrides)
    and OPT_BEGIN
    jp nz,.beginInput
    ld a,(work.bodyOffset)
    cp IMAGE_HEADER_SIZE
    jp nz,.beginDefault
    ld a,(work.overrides)
    and OPT_LOAD
    jp z,.beginInput
.beginDefault:
    ld hl,(work.header+HDR_LOAD)
    ld (work.header+IMAGE_MEMORY_BEGIN),hl
.beginInput:
    ld hl,wizardBeginPrompt
    ld a,IMAGE_MEMORY_BEGIN
    call wizardMemoryWord
    ret c
    ld a,(work.overrides)
    or OPT_BEGIN
    ld (work.overrides),a

    ld hl,(work.header+HDR_LOAD)
    GET_DE work.bodySize
    add hl,de
    ret c
    GET_DE work.header+IMAGE_BSS
    ld a,d
    and e
    inc a
    jp z,.endDefault
    add hl,de
    ret c
.endDefault:
    GET_DE work.header+IMAGE_MEMORY_END
    call mon2_cmp_hl_de
    jp c,.endInput
    ld (work.header+IMAGE_MEMORY_END),hl
.endInput:
    ld hl,wizardEndPrompt
    ld a,IMAGE_MEMORY_END
    call wizardMemoryWord
    ret c
    ld a,(work.overrides)
    or OPT_END
    ld (work.overrides),a
    ld hl,wizardHeapPrompt
    ld a,IMAGE_MIN_HEAP
    call wizardMemoryWord
    ret c
    ld hl,wizardStackPrompt
    ld a,IMAGE_STACK
    call wizardMemoryWord
    ret c
    ld a,(work.header+IMAGE_OPTIONS)
    and IMAGE_OPTION_HW_MASK
    jp nz,.keep
.options:
    ld a,(work.header+IMAGE_OPTIONS)
    ld de,wizardOptionNames
    call wizardCurrent
    ld hl,wizardOptionsMenu
    call wizardMenu
    ret c
    or a
    ret z
    sub '0'
    cp 5
    jp nc,.options
    ld e,a
    ld d,0
    ld hl,wizardOptionBits
    add hl,de
    ld a,(hl)
    ld (work.header+IMAGE_OPTIONS),a
.keep:
    or a
    ret

;----------------------------------------------------------------------------
; MXOS
;
; Заменить слово заголовка значением из редактора.
;
; вход:
;   a = смещение слова, hl = ASCIIZ-приглашение.
;
; выход:
;   cf = 0, слово записано в work.header. cf = 1 при отмене. Регистры рабочие.
;----------------------------------------------------------------------------

wizardMemoryWord:
    push af
    push hl
    call mon2_printStringOld
    pop hl
    pop af
    push af
    push hl
    call headerField
    ld e,(hl)
    inc hl
    ld d,(hl)
    ex de,hl
    call wizardPrefillHex
    ex de,hl
    pop hl
    jp c,.cancel
    jp z,.retry
    pop af
    call headerField
    ld (hl),e
    inc hl
    ld (hl),d
    or a
    ret
.retry:
    pop af
    jp wizardMemoryWord
.cancel:
    pop hl
    scf
    ret

;----------------------------------------------------------------------------
; MXOS
;
; Показать текущее именованное значение поля перед меню редактирования.
;
; вход:
;   a = значение, de = таблица пар «байт, ASCIIZ» с ограничителем FFh.
;
; выход:
;   При совпадении выведены имя и перевод строки. При неизвестном значении
;   экран сохранён. Регистры рабочие.
;----------------------------------------------------------------------------

wizardCurrent:
    ld b,a
.next:
    ld a,(de)
    inc de
    cp 0FFh
    ret z
    cp b
    jp z,.found
.skip:
    ld a,(de)
    inc de
    or a
    jp nz,.skip
    jp .next
.found:
    push de
    ld hl,wizardCurrentText
    call mon2_printStringOld
    pop hl
    call mon2_printStringOld
    jp wizardNewline

wizardCurrentText:  DB "Current: ",0
wizardSourcePrompt: DB "Source file: ",0
wizardConvert:      DB "Convert ",0
wizardToContainer:  DB " to executable container.",10,0
wizardContainerMenu:
    DB "Select container:",10
    DB "[1] exe  [2] com  [3] rks  [4] cpu/i80  [5] dll  [6] fnt",10,0
wizardLoadPrompt:   DB "Load address (hex): ",0
wizardEntryPrompt:  DB "Entry address (hex): ",0
wizardBadAddress:   DB "Enter one to four hex digits.",10,0
wizardProfileMenu:
    DB "Select BIOS core profile:",10
    DB "[1] Native, hardware mode: MX",10
    DB "[2] RAMFOS, hardware mode: MX",10
    DB "[3] Monitor2, hardware mode: STD",10
    DB "[4] Custom   [Enter] Keep current profile",10
    DB 0
wizardCoreMenu:
    DB "Select replaceable BIOS core:",10
    DB "[1] RAMFOS.MON  [2] MONITOR2.MON  [3] SP580.MON",10,0
wizardReadCpu:      DB "[4] Read from ",0
wizardColon:        DB ": ",0
wizardCustomMenu:   DB "[5] Custom",10,0
wizardCorePrompt:   DB "Enter replaceable BIOS core path: ",0
wizardBadMonitor:   DB "Enter an ASCII core path of up to 63 bytes.",10,0
wizardHardwareMenu:
    DB "Select hardware mode:",10
    DB "[1] MX, 16 colors  [2] STD, 8 colors",10,0
wizardTargetPrompt: DB "Choose file name: ",0
wizardBadExtension: DB "Use the extension of the selected container.",10,0
wizardAttrMenu:
    DB "Choose FAT attributes:",10
    DB "[1] SYSTEM  [2] READ ONLY  [3] SYSTEM + READ ONLY",10
    DB "[Enter] SKIP",10,0

wizardRksAddressError:
    DB "RKS stores one address. Entry must equal load.",10,0
wizardRksUseLoad:   DB "Use load address as RKS entry? [y/N] ",0
wizardMemoryPrompt: DB "Edit memory settings? [y/N] ",0
wizardTypeMenu:
    DB "Image type:",10
    DB "[1] LEGACY  [2] MAIN  [3] BANK (EXEC)  [4] DOS",10
    DB "[Enter] Keep",10,0
wizardPolicyMenu:
    DB "Memory ownership:",10
    DB "[1] EXCLUSIVE  [2] PRESERVE  [3] MANAGED  [4] TRANSIENT",10
    DB "[Enter] Keep",10,0
wizardBssPrompt:      DB "BSS size (hex, FFFF unknown): ",0
wizardBeginPrompt:    DB "Memory begin (hex): ",0
wizardEndPrompt:      DB "Memory end, exclusive (hex): ",0
wizardHeapPrompt:     DB "Minimum heap size (hex): ",0
wizardStackPrompt:    DB "Stack size (hex): ",0
wizardOptionsMenu:
    DB "Image options:",10,"[0] Default  [1] Cacheable  [2] Cacheable + reusable",10
    DB "[3] Fastest font  [4] Smallest font  [Enter] Keep",10,0
wizardOptionBits:
    DB 0,IMAGE_OPTION_CACHEABLE,IMAGE_OPTION_CACHEABLE|IMAGE_OPTION_REUSABLE
    DB IMAGE_OPTION_FONT_FAST,IMAGE_OPTION_FONT_FREE
wizardOptionNames:
    DB 0,"Default",0, IMAGE_OPTION_CACHEABLE,"Cacheable",0
    DB IMAGE_OPTION_CACHEABLE|IMAGE_OPTION_REUSABLE,"Cacheable + reusable",0
    DB IMAGE_OPTION_FONT_FAST,"Fastest font",0, IMAGE_OPTION_FONT_FREE,"Smallest font",0, 0FFh

wizardTypes:
    DB 0,IMAGE_FLAG_MAIN,IMAGE_FLAG_BANK,IMAGE_FLAG_DRIVER
wizardProfiles:
    DB IMAGE_MODE_MXOS,0
    DB IMAGE_MODE_MXRF,0
    DB IMAGE_MODE_STD,0
wizardExtensions:
    DW wizardExe,wizardCom,wizardRks,wizardCpu,wizardDll,wizardFnt
wizardExe:          DB ".exe",0
wizardCom:          DB ".com",0
wizardRks:          DB ".rks",0
wizardCpu:          DB ".cpu",0
wizardI80:          DB ".i80",0
wizardDll:          DB ".dll",0
wizardFnt:          DB ".fnt",0
wizardCoreMonitor2: DB "MONITOR2.MON",0
wizardCoreSp580:    DB "SP580.MON",0

    DEFINE LINEEDIT_RECALL
    INCLUDE "../../sdk/asm/lib/lineedit.inc"
