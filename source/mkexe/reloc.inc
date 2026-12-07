;----------------------------------------------------------------------------
; MXOS
;
; Импортировать заголовок MX v3, проверить сумму и границы таблицы.
;
; вход:
;   В work.prefix прочитаны первые 32 байта, work.bodySize = полный размер файла.
;   Вход открыт, курсор у восьми дополнительных байтов заголовка.
;
; выход:
;   CF=0, work.header и сведения о таблице загружены, позиция в конце заголовка.
;   CF=1 при неверной длине, формате или сумме. Регистры рабочие.
;----------------------------------------------------------------------------

relocImportHeader:
    ld hl,(work.sourcePath)
    call extension
    ld de,relocDllExt
    call sameText
    jp z,.read
    ld a,(work.prefix+HDR_FLAGS)
    cp IMAGE_FLAG_DRIVER
    jp nz,invalid
    ld de,relocExeExt
    call sameText
    jp z,.read
    ld de,relocComExt
    call sameText
    jp nz,invalid
.read:
    ld de,work.prefix+IMAGE_HEADER_SIZE
    ld bc,IMAGE_RELOC_HEADER-IMAGE_HEADER_SIZE
    call readInput
    ret c
    ld a,(work.prefix+IMAGE_HEADER_BYTES)
    cp IMAGE_RELOC_HEADER
    jp nz,invalid
    ld a,(work.prefix+IMAGE_MONITOR_BYTES)
    or a
    jp nz,invalid
    ld hl,(work.prefix+IMAGE_RELOC_RESERVED)
    ld a,h
    or l
    jp nz,invalid
    ld hl,(work.prefix+IMAGE_HEADER_CHECKSUM)
    push hl
    ld hl,0
    ld (work.prefix+IMAGE_HEADER_CHECKSUM),hl
    ld hl,work.prefix
    ld de,work.prefix+IMAGE_RELOC_HEADER-1
    call bios_calcCS
    pop de
    ld h,b
    ld l,c
    call mon2_cmp_hl_de
    jp nz,invalid

    ld hl,work.prefix
    ld de,work.prefix+IMAGE_HEADER_SIZE
    ld bc,work.header
    call mon2_memcpy_bc_hl
    ld hl,(work.prefix+HDR_SUM)
    ld (work.expectedSum),hl
    ld hl,(work.prefix+IMAGE_RELOC_CHECKSUM)
    ld (work.reloc.tableSum),hl
    ld hl,IMAGE_RELOC_HEADER
    ld (work.bodyOffset),hl
    GET_DE work.prefix+HDR_SIZE
    add hl,de
    ret c
    ld (work.reloc.tableOffset),hl
    ld hl,(work.bodySize)
    GET_DE work.reloc.tableOffset
    call subtract
    ret c
    ld (work.reloc.tableBytes),hl
    ex de,hl
    ld hl,(work.prefix+IMAGE_RELOC_COUNT)
    add hl,hl
    ret c
    call mon2_cmp_hl_de
    jp nz,invalid
    ld hl,(work.prefix+HDR_SIZE)
    ld (work.bodySize),hl
    ld a,1
    ld (work.hasAddresses),a
    ld (work.reloc.externalSum),a
    ld a,(work.prefix+IMAGE_RELOC_MODE)
    ld c,a
    ld a,(work.prefix+IMAGE_RELOC_ALIGN)
    ld b,a
    jp relocSetKind

;----------------------------------------------------------------------------
; MXOS
;
; Отделить таблицу поправок от тела CPU/I80 по размеру в описателе.
;
; вход:
;   HL=BODY_SIZE, B=ALIGN_LOG2, C=RELOC_KIND. work.bodySize = размер всего I80.
;
; выход:
;   CF=0, сохранены размер тела и положение таблицы, CF=1 при ошибке.
;   Регистры рабочие.
;----------------------------------------------------------------------------

relocImportCpu:
    ld (work.reloc.tableOffset),hl
    ex de,hl
    ld hl,(work.bodySize)
    call subtract
    ret c
    ld (work.reloc.tableBytes),hl
    ex de,hl
    ld (work.bodySize),hl

;----------------------------------------------------------------------------
; MXOS
;
; Зафиксировать вид и выравнивание поправок.
;
; вход:
;   B=ALIGN_LOG2, C=RELOC_KIND. work.reloc.tableBytes = число байтов таблицы.
;
; выход:
;   CF=0 и active=1 после валидации. CF=1 при ошибке. Регистры рабочие.
;----------------------------------------------------------------------------

relocSetKind:
    ld hl,(work.reloc.tableBytes)
    ld a,l
    and 1
    jp nz,invalid
    ld a,b
    cp 16
    jp nc,invalid
    ld (work.reloc.align),a
    ld a,c
    cp IMAGE_RELOC_HIGH8
    jp z,.high
    or a
    jp nz,invalid
    jp .save
.high:
    ld a,b
    cp 8
    jp c,invalid
    ld a,c
.save:
    ld (work.reloc.kind),a
    ld a,1
    ld (work.reloc.active),a
    or a
    ret

;----------------------------------------------------------------------------
; MXOS
;
; Сверить всю таблицу и исходный интервал, включая отсутствие пересечений.
;
; вход:
;   work.reloc.active указывает на v3, work.inputHandle открыт. Раскладка
;   work.header заполнена. При обычном входе active=0.
;
; выход:
;   CF=0 при корректном интервале и таблице. CF=1 при ошибке. Для CPU/I80
;   вычисленная сумма записана в work.reloc.tableSum. Регистры рабочие.
;----------------------------------------------------------------------------

relocValidate:
    ld a,(work.reloc.active)
    or a
    ret z
    ld hl,(work.header+HDR_LOAD)
    ld (work.reloc.originalLoad),hl
    ld hl,(work.header+HDR_ENTRY)
    ld (work.reloc.originalEntry),hl
    ld hl,(work.header+IMAGE_MEMORY_END)
    ld (work.reloc.originalEnd),hl
    ; Адреса из CPU описывают смещения. Для развёртки база поступает отдельно.
    ld a,(work.overrides)
    and 0FFh-(OPT_LOAD|OPT_ENTRY|OPT_BEGIN|OPT_END)
    ld (work.overrides),a
    call relocInterval
    ret c
    call relocOpenTable
    ret c
    ld hl,0
    ld (work.reloc.minimum),hl
    ld (work.reloc.pair),hl
    ld bc,0
.loop:
    push bc
    call relocReadPair
    pop bc
    ret c
    jp z,.done
    push bc
    ld hl,(work.reloc.minimum)
    call mon2_cmp_hl_de
    jp z,.ordered
    jp nc,.badPair
.ordered:
    ex de,hl
    GET_DE work.bodySize
    call mon2_cmp_hl_de
    jp nc,.badPair
    ld a,(work.reloc.kind)
    inc hl
    or a
    jp nz,.end
    inc hl
.end:
    ld (work.reloc.minimum),hl
    GET_DE work.bodySize
    call mon2_cmp_hl_de
    jp c,.add
    jp nz,.badPair
.add:
    pop bc
    ld hl,(work.reloc.pair)
    ld a,l
    add a,c
    ld c,a
    ld a,b
    adc a,l
    ld b,a
    ld a,h
    add a,c
    ld c,a
    ld a,b
    adc a,h
    ld b,a
    jp .loop
.badPair:
    pop bc
    jp invalid
.done:
    ld hl,(work.reloc.pair)
    ld a,b
    sub h
    ld h,a
    ld l,c
    ld a,(work.reloc.externalSum)
    or a
    jp z,.storeSum
    GET_DE work.reloc.tableSum
    call mon2_cmp_hl_de
    jp nz,invalid
.storeSum:
    ld (work.reloc.tableSum),hl
    or a
    ret

;----------------------------------------------------------------------------
; MXOS
;
; Проверить диапазон v3 относительно нулевой базы.
;
; вход:
;   work.header и work.bodySize заполнены.
;
; выход:
;   CF=0 при действительных адресах, резерве, политике и опциях. Регистры рабочие.
;----------------------------------------------------------------------------

relocInterval:
    ld hl,(work.reloc.tableBytes)
    GET_DE work.bodySize
    add hl,de
    ret c
    ld de,IMAGE_RELOC_HEADER
    add hl,de
    ret c
    ld hl,(work.header+IMAGE_MEMORY_BEGIN)
    ld a,h
    or l
    jp nz,invalid
    ld hl,(work.header+HDR_ENTRY)
    GET_DE work.header+HDR_LOAD
    call mon2_cmp_hl_de
    jp c,invalid
    ld hl,(work.bodySize)
    ld a,h
    or l
    jp z,invalid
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
    jp z,invalid
    add hl,de
    ret c
    GET_DE work.header+IMAGE_MEMORY_END
    call mon2_cmp_hl_de
    jp z,.end
    jp nc,invalid
.end:
    ex de,hl
    GET_DE work.header+IMAGE_MIN_HEAP
    add hl,de
    ret c
    ld a,(work.header+IMAGE_POLICY)
    cp IMAGE_POLICY_TRANSIENT
    jp nc,invalid
    ld a,(work.header+IMAGE_API_VERSION)
    or a
    jp z,.mode
    cp IMAGE_API
    jp nz,invalid
.mode:
    ld a,(work.header+IMAGE_MODE)
    cp IMAGE_MODE_MXRF+1
    jp nc,invalid
    ld a,(work.header+HDR_FLAGS)
    or a
    jp z,.options
    cp IMAGE_FLAG_DRIVER
    jp z,.options
    cp IMAGE_FLAG_BANK
    jp z,.options
    cp IMAGE_FLAG_MAIN
    jp nz,invalid
.options:
    ld a,(work.header+IMAGE_OPTIONS)
    or a
    jp z,.tail
    cp IMAGE_OPTION_CACHEABLE
    jp z,.tail
    cp IMAGE_OPTION_FONT_FAST
    jp z,.tail
    cp IMAGE_OPTION_FONT_FREE
    jp z,.tail
    cp IMAGE_OPTION_CACHEABLE|IMAGE_OPTION_REUSABLE
    jp nz,invalid
    ld a,(work.header+HDR_FLAGS)
    and 0FFh-IMAGE_FLAG_MAIN
    jp nz,invalid
.tail:
    ld a,(work.monitorTailBytes)
    or a
    jp nz,invalid
    ret

;----------------------------------------------------------------------------
; MXOS
;
; Подготовить независимый курсор чтения таблицы того же файла.
;
; вход:
;   work.inputHandle открыт на чтение, work.reloc.tableOffset/Bytes заполнены.
;
; выход:
;   Курсор таблицы готов, основной дескриптор не изменён. CF/A от DOS.
;   BC, DE и HL рабочие.
;----------------------------------------------------------------------------

relocOpenTable:
    ld hl,work.inputHandle
    ld de,work.inputHandle+FILE_HANDLE
    ld bc,work.reloc.tableHandle
    call mon2_memcpy_bc_hl
    ld hl,(work.reloc.tableOffset)
    ld (work.reloc.tableHandle+FH_SEEK),hl
    ld hl,0
    ld (work.reloc.tableHandle+FH_SEEK+2),hl
    xor a
    ld (work.reloc.tableHandle+FH_ORIGIN),a
    ld (work.reloc.bufferLeft),a
    ld hl,(work.reloc.tableBytes)
    ld (work.reloc.remaining),hl
    ld hl,work.reloc.tableHandle
    ld a,FILE_OP_SEEK
    jp fileHandle

;----------------------------------------------------------------------------
; MXOS
;
; Прочитать следующее слово таблицы с буферизацией до 64 записей.
;
; вход:
;   Вспомогательный дескриптор таблицы подготовлен relocOpenTable.
;
; выход:
;   CF=1 при ошибке чтения, Z=1 в конце таблицы, иначе DE = смещение.
;   AF, BC и HL рабочие.
;----------------------------------------------------------------------------

relocReadPair:
    ld a,(work.reloc.bufferLeft)
    or a
    jp nz,.take
    ld hl,(work.reloc.remaining)
    ld a,h
    or l
    ret z
    ld bc,128
    ld de,128
    call mon2_cmp_hl_de
    jp nc,.size
    ld b,h
    ld c,l
.size:
    ld d,b
    ld e,c
    call subtract
    ld (work.reloc.remaining),hl
    ld a,c
    ld (work.reloc.bufferLeft),a
    ld de,work.reloc.tableBuffer
    ex de,hl
    ld (work.reloc.cursor),hl
    ex de,hl
    ld hl,work.reloc.tableHandle
    ld a,FILE_OP_READ
    call transfer
    ret c
    ld a,(work.reloc.bufferLeft)
.take:
    dec a
    dec a
    ld (work.reloc.bufferLeft),a
    ld hl,(work.reloc.cursor)
    ld e,(hl)
    inc hl
    ld d,(hl)
    inc hl
    ld (work.reloc.cursor),hl
    ex de,hl
    ld (work.reloc.pair),hl
    ex de,hl
    ld a,1
    or a
    ret

;----------------------------------------------------------------------------
; MXOS
;
; Определить формат результата v3 или подготовить развёртку в RKS.
;
; вход:
;   relocValidate уже проверил источник. work.outputKind и параметры CLI готовы.
;
; выход:
;   CF=0 после проверки. Для фиксированного вывода в заголовке выставлены абсолютные
;   адреса, поставлен patch и посчитана новая сумма. При сохранении v3
;   установлен keep. CF=1 при несовместимом формате, адресе или ошибке чтения.
;   Регистры рабочие.
;----------------------------------------------------------------------------

relocPrepareOutput:
    ld a,(work.reloc.active)
    or a
    ret z
    ld a,(work.outputKind)
    cp 1
    jp z,relocPrepareFixed
    cp 3
    jp z,.retain
    cp 2
    jp nz,.driver
    ld hl,(work.targetPath)
    call extension
    ld de,relocDllExt
    call sameText
    jp nz,relocPrepareFixed
    jp .retain
.driver:
    ld a,(work.header+HDR_FLAGS)
    cp IMAGE_FLAG_DRIVER
    jp nz,relocPrepareFixed
.retain:
    ld hl,(work.header+HDR_LOAD)
    GET_DE work.reloc.originalLoad
    call mon2_cmp_hl_de
    jp nz,invalid
    call relocInterval
    ret c
    ld a,1
    ld (work.reloc.keep),a
    ld a,(work.overrides)
    or OPT_LOAD|OPT_ENTRY|OPT_BEGIN|OPT_END|OPT_POLICY
    ld (work.overrides),a
    or a
    ret

relocPrepareFixed:
    ld hl,0
    ld a,(work.overrides)
    and OPT_LOAD
    jp z,.base
    ld hl,(work.header+HDR_LOAD)
.base:
    ld (work.reloc.base),hl
    ld a,(work.reloc.align)
    or a
    jp z,.aligned
    ld b,a
    ld d,h
    ld e,l
.align:
    xor a
    ld a,d
    rra
    ld d,a
    ld a,e
    rra
    ld e,a
    jp c,invalid
    dec b
    jp nz,.align
.aligned:
    GET_DE work.reloc.originalLoad
    add hl,de
    ret c
    ld (work.header+HDR_LOAD),hl
    ld a,(work.overrides)
    and OPT_ENTRY
    jp nz,.entryReady
    ld hl,(work.reloc.base)
    GET_DE work.reloc.originalEntry
    add hl,de
    ret c
    ld (work.header+HDR_ENTRY),hl
.entryReady:
    ; Исходный интервал должен поместиться целиком даже при явном новом резерве.
    ld hl,(work.reloc.base)
    GET_DE work.reloc.originalEnd
    add hl,de
    ret c
    ld a,(work.overrides)
    and OPT_END
    jp z,.setEnd
    ld a,(work.batch)
    or a
    jp nz,.begin
    ld hl,(work.reloc.base)
    GET_DE work.header+IMAGE_MEMORY_END
    add hl,de
    ret c
.setEnd:
    ld (work.header+IMAGE_MEMORY_END),hl
.begin:
    ld hl,(work.reloc.base)
    ld a,(work.overrides)
    and OPT_BEGIN
    jp z,.setBegin
    ld a,(work.batch)
    or a
    jp nz,.memoryReady
    GET_DE work.header+IMAGE_MEMORY_BEGIN
    add hl,de
    ret c
.setBegin:
    ld (work.header+IMAGE_MEMORY_BEGIN),hl
.memoryReady:
    ld a,(work.overrides)
    or OPT_LOAD|OPT_ENTRY|OPT_BEGIN|OPT_END|OPT_POLICY
    ld (work.overrides),a
    ld a,1
    ld (work.reloc.patch),a
    call relocStartPatch
    ret c
    ld hl,0
    ld (work.bodySum),hl
    jp scanBody

;----------------------------------------------------------------------------
; MXOS
;
; Сбросить курсор развёртки перед подсчётом суммы или повторным чтением.
;
; вход:
;   work.reloc.patch = 1 для развёртки.
;
; выход:
;   CF=0 при готовом курсоре, CF=1 при ошибке чтения; основной файловый
;   дескриптор сохранён. Регистры рабочие.
;----------------------------------------------------------------------------

relocStartPatch:
    ld a,(work.reloc.patch)
    or a
    ret z
    ld hl,0
    ld (work.reloc.position),hl
    xor a
    ld (work.reloc.cross),a
    call relocOpenTable
    ret c

;----------------------------------------------------------------------------
; MXOS
;
; Получить следующее смещение для развёртки в текущем проходе.
;
; вход:
;   Вторичный курсор находится в таблице поправок.
;
; выход:
;   При CF=0 work.reloc.next содержит смещение или FFFFh в конце таблицы.
;   При CF=1 ошибка чтения. Регистры рабочие.
;----------------------------------------------------------------------------

relocAdvance:
    call relocReadPair
    ret c
    jp nz,.store
    ld de,0FFFFh
.store:
    ex de,hl
    ld (work.reloc.next),hl
    or a
    ret

;----------------------------------------------------------------------------
; MXOS
;
; Прочитать блок нагрузки, применив поправки при развёртке.
;
; вход:
;   Файл расположен на начале следующего блока, relocStartPatch подготовил
;   вспомогательный поток. work.remaining содержит оставшийся размер.
;
; выход:
;   CF=0, BC=длина блока, work.buffer содержит подготовленные данные.
;   CF=1 при ошибке чтения. AF, DE и HL рабочие.
;----------------------------------------------------------------------------

relocBodyBlock:
    call readBlock
    ret c
    ld a,(work.reloc.patch)
    or a
    ret z
    push bc
    ld hl,(work.reloc.position)
    add hl,bc
    ld (work.reloc.blockEnd),hl
    ld a,(work.reloc.cross)
    or a
    jp z,.next
    xor a
    ld (work.reloc.cross),a
    ld hl,work.buffer
    ld a,(work.reloc.crossAdd)
    add a,(hl)
    ld (hl),a
.next:
    ld hl,(work.reloc.next)
    GET_DE work.reloc.blockEnd
    call mon2_cmp_hl_de
    jp nc,.done
    GET_DE work.reloc.position
    call subtract
    ld de,work.buffer
    add hl,de
    ld a,(work.reloc.kind)
    or a
    jp nz,.high
    ld a,(work.reloc.base)
    add a,(hl)
    ld (hl),a
    ld a,(work.reloc.base+1)
    adc a,0
    ld (work.reloc.crossAdd),a
    inc hl
    push hl
    ld hl,(work.reloc.next)
    inc hl
    GET_DE work.reloc.blockEnd
    call mon2_cmp_hl_de
    pop hl
    ld a,(work.reloc.crossAdd)
    jp nz,.addHigh
    ld a,1
    ld (work.reloc.cross),a
    jp .advance
.high:
    ld a,(work.reloc.base+1)
.addHigh:
    add a,(hl)
    ld (hl),a
.advance:
    call relocAdvance
    jp nc,.next
    pop bc
    ret
.done:
    ex de,hl
    ld (work.reloc.position),hl
    pop bc
    or a
    ret

;----------------------------------------------------------------------------
; MXOS
;
; Записать заголовок сохраняемого v3 независимо от исходного контейнера.
;
; вход:
;   work.header подготовлен, размер и суммы известны, целевой файл открыт.
;
; выход:
;   CF/A от записи, позиция в начале тела при успехе. Регистры рабочие.
;----------------------------------------------------------------------------

relocWriteHeader:
    ld hl,imageMagic
    ld de,imageMagic+HDR_FLAGS
    ld bc,work.header
    call mon2_memcpy_bc_hl
    ld a,IMAGE_RELOC_VERSION
    ld (work.header+HDR_VERSION),a
    ld hl,(work.bodySize)
    ld (work.header+HDR_SIZE),hl
    ld hl,(work.bodySum)
    ld (work.header+HDR_SUM),hl
    ld a,IMAGE_RELOC_HEADER
    ld (work.header+IMAGE_HEADER_BYTES),a
    ld hl,0
    ld (work.header+IMAGE_HEADER_CHECKSUM),hl
    ld hl,work.header
    ld de,work.header+IMAGE_HEADER_SIZE
    ld bc,work.prefix
    call mon2_memcpy_bc_hl
    ld a,(work.reloc.kind)
    ld (work.prefix+IMAGE_RELOC_MODE),a
    ld a,(work.reloc.align)
    ld (work.prefix+IMAGE_RELOC_ALIGN),a
    ld hl,(work.reloc.tableBytes)
    ld a,h
    or a
    rra
    ld h,a
    ld a,l
    rra
    ld l,a
    ld (work.prefix+IMAGE_RELOC_COUNT),hl
    ld hl,(work.reloc.tableSum)
    ld (work.prefix+IMAGE_RELOC_CHECKSUM),hl
    ld hl,0
    ld (work.prefix+IMAGE_RELOC_RESERVED),hl
    ld hl,work.prefix
    ld de,work.prefix+IMAGE_RELOC_HEADER-1
    call bios_calcCS
    ld h,b
    ld l,c
    ld (work.prefix+IMAGE_HEADER_CHECKSUM),hl
    ld de,work.prefix
    ld bc,IMAGE_RELOC_HEADER
    jp writeOutput

;----------------------------------------------------------------------------
; MXOS
;
; Переписать неизменённую таблицу v3 после тела.
;
; вход:
;   work.reloc.keep=1, входной и выходной дескрипторы открыты.
;
; выход:
;   CF=0 по завершении записи, CF=1 при ошибке. Регистры рабочие.
;----------------------------------------------------------------------------

relocWriteTable:
    call relocOpenTable
    ret c
.next:
    ld hl,(work.reloc.remaining)
    ld a,h
    or l
    ret z
    ld de,BLOCK_SIZE
    call mon2_cmp_hl_de
    jp nc,.count
    ex de,hl
    ld hl,(work.reloc.remaining)
.count:
    ld b,d
    ld c,e
    call subtract
    ld (work.reloc.remaining),hl
    ld de,work.buffer
    push bc
    ld hl,work.reloc.tableHandle
    ld a,FILE_OP_READ
    call transfer
    pop bc
    ret c
    ld de,work.buffer
    call writeOutput
    ret c
    jp .next

relocDllExt: DB ".DLL",0
relocExeExt: DB ".EXE",0
relocComExt: DB ".COM",0

;----------------------------------------------------------------------------
; MXOS
;
; Запросить базу развёртки в RKS и подтвердить замену отличающейся точки входа.
;
; вход:
;   Исходный v3 уже проверен, work.reloc.originalLoad/Entry содержат смещения.
;
; выход:
;   CF=0 после выбора базы, в HDR_LOAD пока хранится база, HDR_ENTRY при
;   OPT_ENTRY содержит абсолютную замену. CF=1 при отмене. Регистры рабочие.
;----------------------------------------------------------------------------

relocWizardBase:
    call relocWizardReadBase
    ret c
    ld hl,(work.reloc.originalLoad)
    GET_DE work.reloc.originalEntry
    call mon2_cmp_hl_de
    jp z,.same
    ld hl,wizardRksAddressError
    call mon2_printStringOld
    ld hl,wizardRksUseLoad
    call wizardMenu
    ret c
    and 0DFh
    cp 'Y'
    jp nz,invalid
    ld hl,(work.header+HDR_LOAD)
    GET_DE work.reloc.originalLoad
    add hl,de
    ret c
    ld (work.header+HDR_ENTRY),hl
    ld a,(work.overrides)
    or OPT_ENTRY
    ld (work.overrides),a
.same:
    or a
    ret

;----------------------------------------------------------------------------
; MXOS
;
; Запросить базу для фиксированных COM, EXE и FNT.
;
; вход:
;   Выбраны класс и формат результата. work.reloc.active = 1 для v3.
;
; выход:
;   CF=0, при фиксированном выводе записана база для relocPrepareFixed.
;   Смещение входа сохраняется. CF=1 при отмене. Регистры рабочие.
;----------------------------------------------------------------------------

relocWizardFixed:
    ld a,(work.reloc.active)
    or a
    ret z
    ld a,(work.wizard.container)
    cp 6
    jp z,relocWizardReadBase
    cp 3
    jp nc,.retain
    ld a,(work.header+HDR_FLAGS)
    cp IMAGE_FLAG_DRIVER
    jp nz,relocWizardReadBase
.retain:
    or a
    ret

;----------------------------------------------------------------------------
; MXOS
;
; Прочитать и сохранить базу развёртки.
;
; вход:
;   Выбран фиксированный формат v3.
;
; выход:
;   CF=0, HDR_LOAD содержит базу, OPT_LOAD установлен. CF=1 при Escape.
;   Регистры рабочие.
;----------------------------------------------------------------------------

relocWizardReadBase:
    ld hl,relocBasePrompt
    call mon2_printStringOld
    ld hl,0
    call wizardPrefillHex
    ret c
    jp z,relocWizardReadBase
    ld (work.header+HDR_LOAD),hl
    ld a,(work.overrides)
    and 0FFh-OPT_ENTRY
    or OPT_LOAD
    ld (work.overrides),a
    ret

relocBasePrompt: DB "Relocation base (hex): ",0
