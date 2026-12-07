; FONT: stage a fixed-slot engine, invoke its disposable initializer, publish.
; DE is the normal MAIN application argument string. PRE reads go directly
; into reserved memory; a failed read is repaired before any text output.
    INCLUDE "../common/system.inc"
    INCLUDE "bios-imports.inc"
    INCLUDE "ctrl-arena.inc"
    INCLUDE "../../sdk/asm/formats/font-init.inc"
IMAGE_FLAGS = IMAGE_FLAG_MAIN
; Optional PIT instrumentation: no emitted bytes in the production build.
; One local timestamp per phase; preserve the phase result registers/flags.
    MACRO FONT_STAMP offset
    IFDEF FONT_BENCH
    push af
    push hl
    call io_pitRead
    ld (benchStamps+offset),hl
    pop hl
    pop af
    ENDIF
    ENDM
    ORG 0
start:
    call rememberCommand
    jp c,usage
    ex de,hl
skipSpace:
    ld a,(hl)
    cp ' '
    jp nz,argument
    inc hl
    jp skipSpace
argument:
    ld a,(hl)                   ; Вложенный аргумент из FONT.CFG тоже начинается в HL.
    or a
    jp z,usage
    cp '-'
    jp z,fontOption
    cp '4'
    jp z,.family
    cp '6'
    jp z,.family
    cp '8'
    jp nz,.name
.family:
    push hl
    inc hl
    ld a,(hl)
    and 0DFh
    cp 'X'
    jp nz,.other
    inc hl
    ld a,(hl)
    cp '8'
    jp nz,.other
    inc hl
    ld a,(hl)
    cp ' '+1
    jp nc,.other
    ld a,(fromDefaults)
    or a
    jp nz,.configured
    ld (familyTail),hl
.configured:
    pop hl
    ld a,(hl)
    ld (familyWidth),a
    ld de,familyKey
    jp resolveConfigKey
.other:
    pop hl
.name:
    ld de,relativeEnginePath
    call fontExpandShortName
    jp c,fontPathReady
    ld c,0
    jp pathDone
fontPathReady:
    ld b,MAX_PATH-(relativeEnginePath-path)-5 ; Reserve .fnt and its terminator.
    ld c,0
copyArgument:
    ld a,(hl)
    or a
    jp z,pathDone
    cp ' '
    jp z,pathDone
    cp '/'
    jp z,fontSeparator
    cp 05Ch
    jp nz,notSlash
fontSeparator:
    ld c,0
    ld a,05Ch
notSlash:
    cp '.'
    jp nz,notDot
    ld c,a
notDot:
    ld (de),a
    inc de
    inc hl
    dec b
    jp nz,copyArgument
    jp usage
pathDone:
    push hl
    ld hl,(familyTail)
    ld a,h
    or l
    jp z,.tail
    ex (sp),hl
.tail:
    pop hl
    ld (argTail),hl
    ld a,c
    ld (typedExtension),a
    or a
    jp nz,terminatePath
    ld hl,extension
    ld b,4
appendExtension:
    ld a,(hl)
    ld (de),a
    inc hl
    inc de
    dec b
    jp nz,appendExtension
terminatePath:
    xor a
    ld (de),a
    call parseOption
    jp c,usage
    IFDEF FONT_BENCH
    ld a,TIMER_RAW
    MXOS_CALL_REGS MXOS_DOS_TIMER
    jp c,error
    ld a,1
    ld (benchTimerHeld),a
    call pitTimerInit
    ld a,DOS_ERR_UNSUPPORTED
    jp c,error
    ENDIF
    ld e,0
    MXOS_CALL_REGS MXOS_DOS_FILE_GET_SET_DRIVE
    ld (oldDrive),a
fontRequestCheck:
    FONT_STAMP 0
    ld a,(importPath)
    ld hl,useFile
    or (hl)
    ld hl,outputPath
    or (hl)
    jp nz,fontNeedEngine
    call fontRememberPath
    ld a,(forceReload)
    or a
    jp nz,fontNeedEngine
    ld a,(absoluteRequest)
    ld b,a
    ld hl,resumeCommand
    ld a,FONT_CONFIG_MATCH
    MXOS_CALL_REGS MXOS_DOS_FONT_CONFIG
    jp c,error
    or a
    jp nz,fontAlreadyInstalled
fontNeedEngine:
    call fontReadEngine
    FONT_STAMP 2
    jp c,error
    call validateNative
    jp c,error
    ld hl,(imageBytes)
    ld de,FONT_PRESET_SIZE
    call mon2_cmp_hl_de
    jp nz,engineReady
    ; Короткий полный FNT1 также имеет право на собственный исполняемый вход.
    ld hl,(staging+IMAGE_HEADER_SIZE)
    ld de,04E46h             ; "FN"
    call mon2_cmp_hl_de
    jp nz,engineReady
    ld hl,staging
    ld de,nativeHeader
    ld bc,IMAGE_HEADER_SIZE
    call moveBytesForwardForFont
    ld a,(biosFontCtrlKind)
    cp FONT_CONFIG_CTRL_RF
    ld hl,CTRL_NORMAL_END
    jp nz,.endSelected
    ld hl,CTRL_BASE+RF_CONTROL_CAPACITY
.endSelected:
    ld (fontPair.parserEnd),hl
    call fontPair.resolve
    jp c,error
engineReady:
    ld a,(biosFontCtrlKind)
    cp FONT_CONFIG_CTRL_RF
    jp nz,.profileReady
    ; В MXRF требуется RF-движок с чтением глифа под курсором.
    ld a,(splitImage)
    or a
    jp z,needsMemory
    ld a,(fontPair.packing)
    cp 10
    jp nz,needsMemory
.profileReady:
    call validateEngine
    jp c,error
    call checkWorkspace
    jp c,error
    FONT_STAMP 4
    ld a,(fontPair.reuseUpper)
    or a
    call nz,checkReadyTables
    jp c,error
    ld a,(reuseAll)
    or a
    jp nz,resourcesReady
    call loadInitializer
    jp c,error
    call prepareInitRaster
    jp c,error
    call importFont
    jp c,error
    FONT_STAMP 6
    ; Reserve only after the executable and optional flat input are checked.
    ; PRE is the sole destructive I/O phase; failed reads are regenerated.
    ld hl,(workspaceEnd)
    ex de,hl
    ld hl,(staging+IMAGE_HEADER_SIZE+44)
    ld bc,0100h+MEM_RESIDENT_FONT
    ld a,MEM_OP_RESIDENT
    MXOS_CALL_REGS MXOS_DOS_MEMORY
    jp c,error
    ld (lowerBase),hl
    FONT_STAMP 8
    call loadPrepared
    jp nc,resourcesReady
    ; A failed direct read may have destroyed the old planes. Rebuild the
    ; NEW table before any text output, then publish the new engine.
    ld (preparedError),a
    call generateResources
resourcesReady:
    call restoreNativeStaging
    ld hl,(physicalRaster)
    ld (staging+IMAGE_HEADER_SIZE+42),hl
    FONT_STAMP 10
    ; The resident image is already complete. No file access, allocation or
    ; output is allowed between this copy and publication of the entry points.
    ld a,(splitImage)
    or a
    jp z,.native
    ld a,(fontPair.reuseUpper)
    or a
    jp nz,.keepRaster
    ld hl,(fontPair.rasterBytes)
    ld b,h
    ld c,l
    ld hl,(fontPair.prefixBytes)
    ex de,hl
    ld hl,(fontPair.rasterTarget)
    call moveBytesForwardForFont
.keepRaster:
    ld hl,(fontPair.codeBytes)
    jp .copyCode
.native:
    ld hl,(imageBytes)
.copyCode:
    ld b,h
    ld c,l
    ld hl,(staging+6)
    ex de,hl
    ld hl,staging+IMAGE_HEADER_SIZE
    call moveBytesForwardForFont
    FONT_STAMP 12
    ld hl,(fontPair.cacheCeiling)
    ld (biosFontCacheCeiling),hl
    ld hl,(lowerBase)
    ex de,hl
    ld hl,(staging+6)
    call fontJumpHL
    FONT_STAMP 14
committed:
    ld hl,fontPair.tableKey
    ld de,bios_upper.fontTableKey
    ld bc,4
    call moveBytesForwardForFont
    ld hl,fontPair.saveTablePath
    call mx_memcpyFar
    jp c,error
    IFDEF FONT_BENCH
    call fontBenchReleaseTimer
    ENDIF
    ld a,3
    MXOS_CALL_REGS MXOS_BIOS_GLYPH_CACHE
    ld hl,request+FILE_PATH_IO.descriptor
    ld de,request+FILE_PATH_IO.descriptor+8
    ld bc,io_vars.fontName
    call mon2_memcpy_bc_hl
    ld hl,resumeCommand
    xor a
    MXOS_CALL_REGS MXOS_DOS_FONT_CONFIG
    jp c,error
    ld a,1
    ld (bios_upper.fontTableKey+4),a
    ld a,b
    or a
    jp nz,fontExportReady
    call saveImported
    jp c,error
fontAlreadyInstalled:
    IFDEF FONT_BENCH
    call fontBenchReleaseTimer
    ENDIF
fontExportReady:
    call applyEncoding
    ld a,(preparedError)
    or a
    jp nz,error
    ld hl,installed
    call mon2_printStringOld
    call printEngineName
printMemTop:
    ld hl,memTopText
    call mon2_printStringOld
    call mx_getMemTop
    ex de,hl
    call statusWord
    ld hl,newline
    jp mon2_printStringOld

;----------------------------------------------------------------------------
; MXOS. Напечатать геометрию и имя установленного движка.
; вход: нет. выход: AF/BC/DE/HL рабочие, состояние шрифта сохранено.
;----------------------------------------------------------------------------
printEngineName:
    ld a,(FONT_ENGINE_HEADER+5)
    call statusNumber
    ld c,'x'
    ld a,(bios_upper.koi7)
    or a
    jp z,.separator
    ld c,'X'                  ; В KOI7 строчная x занята кириллицей.
.separator:
    call mon2_printCharOld
    ld a,(FONT_ENGINE_HEADER+6)
    call statusNumber
    ld c,'/'
    call mon2_printCharOld
    ld hl,io_vars.fontName
    ld b,8
.name:
    ld a,(hl)
    cp ' '+1
    ret c
    push bc
    push hl
    call biosEngineUppercase
    ld c,a
    call mon2_printCharOld
    pop hl
    pop bc
    inc hl
    dec b
    jp nz,.name
    ret
statusNumber:
    ld e,a
    ld d,0
statusWord:
    ld b,0
    MXOS_CALL_REGS MXOS_BIOS_PRINT_DEC_WORD
    ret

;----------------------------------------------------------------------------
; MXOS. Применить выбранную кодировку к активному движку.
; вход: requestedEncoding = 00h/FFh для KOI8/KOI7, 1 сохраняет режим.
; setProfileCharset != 0 разрешает обновить кодировку профиля BIOS.
; выход: обновлены кодировка движка и переменная RAMFOS. AF/C рабочие,
; остальные регистры сохраняются.
;----------------------------------------------------------------------------
applyEncoding:
    ld a,(requestedEncoding)
    cp 1
    ret z
    ld c,a
    ld a,(setProfileCharset)
    or a
    ld a,c
    jp z,.apply
    ld (biosProfileEncoding),a
.apply:
    ld (biosRamfosEncoding),a
    jp FONT_ENGINE_ENCODING

;----------------------------------------------------------------------------
; MXOS
;
; Открыть движок для FONT или ассоциации CLI.EXT.
; вход: relativeEnginePath = путь ASCIIZ с расширением; typedExtension != 0,
;   если расширение ввёл вызывающий. oldDrive содержит исходный диск.
; выход: cf=0, staging содержит файл, request — его путь, размер и дескриптор.
;   cf=1/a — ошибка чтения. Восстанавливает диск, af/bc/de/hl рабочие.
;----------------------------------------------------------------------------
fontReadEngine:
    call fontPrimaryPath
    jp z,fontReadSelected
    call fontReadSelected
    ret nc
    cp DOS_ERR_NOT_FOUND
    scf
    ret nz
fontReadLibrary:
    ld hl,path
fontReadSelected:
    ld (request+FILE_PATH_IO.path),hl
    ld hl,request
    jp loadPath
; MXOS. Выбрать первый путь FNT. HL = путь, NZ допускает поиск в FONTS
; после отказа относительного имени с явно указанным расширением. AF рабочие.
fontPrimaryPath:
    ld hl,path
    ld a,(fromDefaults)
    or a
    jp nz,.one
    ld hl,relativeEnginePath
    ld a,(hl)
    cp 05Ch
    ret z
    cp '.'
    ret z
    inc hl
    ld a,(hl)
    dec hl
    cp ':'
    ret z
    ld a,(typedExtension)
    or a
    ret nz
    ld hl,path
.one:
    xor a
    ret
; MXOS. Запомнить путь простой команды в формате восстановления. Полный путь
; допускает сравнение независимо от CWD. Входов нет, AF/BC/DE/HL рабочие.
fontRememberPath:
    call fontPrimaryPath
    push hl
    inc hl
    ld a,(hl)
    cp ':'
    jp nz,.copy
    inc hl
    ld a,(hl)
    cp 05Ch
    jp nz,.copy
    ld a,1
    ld (absoluteRequest),a
.copy:
    pop hl
    push hl
    ld b,MAX_PATH-(resumeArguments-resumeCommand)
.length:
    ld a,(hl)
    inc hl
    or a
    jp z,.fits
    dec b
    jp nz,.length
    pop hl
    xor a
    ld (absoluteRequest),a
    ret
.fits:
    pop hl
    ld de,resumeArguments
    jp copyPath
absoluteRequest: DB 0
;----------------------------------------------------------------------------
; MXOS
;
; Развернуть короткое имя штатного шрифта в путь относительно C:\FONTS.
;
; вход:
;   hl = начало аргумента, имя заканчивается пробелом или нулём.
;   de = начало свободной области длиной не менее 10 байтов.
;
; выход:
;   cf = 0 при совпадении, hl указывает на разделитель, de — за записанным
;   путём без нуля. При cf = 1 hl, de и буфер сохранены. af и bc разрушены.
;----------------------------------------------------------------------------
fontExpandShortName:
    ld bc,fontAliases
fontAliasNext:
    ld a,(bc)
    or a
    jp z,fontAliasMiss
    push hl
fontAliasCompare:
    ld a,(bc)
    or a
    jp z,fontAliasEnd
    push de
    ld d,a
    ld a,(hl)
    call biosEngineUppercase
    cp d
    pop de
    jp nz,fontAliasMismatch
    inc hl
    inc bc
    jp fontAliasCompare
fontAliasEnd:
    ld a,(hl)
    cp ' '+1
    jp nc,fontAliasMismatch
    pop af
    inc bc
fontAliasCopy:
    ld a,(bc)
    or a
    ret z
    ld (de),a
    inc bc
    inc de
    jp fontAliasCopy
fontAliasMismatch:
    pop hl
fontAliasSkipName:
    ld a,(bc)
    inc bc
    or a
    jp nz,fontAliasSkipName
fontAliasSkipPath:
    ld a,(bc)
    inc bc
    or a
    jp nz,fontAliasSkipPath
    jp fontAliasNext
fontAliasMiss:
    scf
    ret
fontAliases:
    DB "ROTATE",0,"6x8",05Ch,"Rotate",0
    DB "FAST8",0,"8x8",05Ch,"Fast",0
    DB "CPM4",0,"4x8",05Ch,"Packed",0
    DB 0

checkReadyTables:
    ld hl,(staging+IMAGE_HEADER_SIZE+42)
    ld (physicalRaster),hl
    ld bc,MEM_RESIDENT_FONT
    ld a,MEM_OP_RESIDENT
    MXOS_CALL_REGS MXOS_DOS_MEMORY
    ret c
    ld (lowerBase),hl
    ld hl,(staging+IMAGE_HEADER_SIZE+44)
    ld a,h
    or l
    jp nz,.lower
    ld a,d
    or e
    jp z,.ready
    ld hl,(workspaceEnd)
    ex de,hl
    ld hl,0
    ld bc,0100h+MEM_RESIDENT_FONT
    ld a,MEM_OP_RESIDENT
    MXOS_CALL_REGS MXOS_DOS_MEMORY
    ret c
    ld (lowerBase),hl
    jp .ready
.lower:
    call mon2_cmp_hl_de
    jp nz,.stage
    ld a,(FONT_ENGINE_HEADER+7)
    ld hl,staging+IMAGE_HEADER_SIZE+39
    cp (hl)
    jp nz,.stage
    xor a
    call FONT_ENGINE_SERVICE
    jp c,.stage
    ex de,hl
    ld hl,(lowerBase)
    call mon2_cmp_hl_de
    jp nz,.stage
.ready:
    ld a,1
    ld (reuseAll),a
    or a
    ret
.stage:
    ; FIN1 читает уже готовый верхний растр из staging для новых нижних фаз.
    ld hl,(fontPair.rasterBytes)
    ld b,h
    ld c,l
    ld hl,(fontPair.rasterTarget)
    ex de,hl
    ld hl,(fontPair.prefixBytes)
    call moveBytesForwardForFont
    or a
    ret
reuseAll: DB 0

fontOption:
    push hl
    call fontDefaults.parseEncoding
    jp c,.default
    pop de
    ld (requestedEncoding),a
    ld a,(hl)
    or a
    jp z,fontExportReady
    jp argument
.default:
    pop hl
    inc hl
    ld a,(hl)
    and 0DFh
    cp 'S'
    jp z,fontStatus
    cp 'P'
    jp nz,usage
    inc hl
    ld a,(hl)
    cp '='
    jp nz,usage
    inc hl
    ld de,profileKeys
    ld c,BIOS_PROFILE_RAMFOS
.next:
    push hl
    push de
    push hl
    ld hl,7                   ; Сравнить имя после общего префикса PROFILE.
    add hl,de
    ex de,hl
    pop hl
.match:
    ld a,(de)
    or a
    jp z,.tail
    ld b,a
    ld a,(hl)
    and 0DFh
    cp b
    jp nz,.skip
    inc hl
    inc de
    jp .match
.skip:
    ld a,(de)
    inc de
    or a
    jp nz,.skip
    pop hl
    pop hl
    inc c
    ld a,c
    cp BIOS_PROFILE_MXOS+1
    jp c,.next
    jp usage
.tail:
    ld a,(hl)
    inc hl
    cp ' '
    jp z,.tail
    cp 9
    jp z,.tail
    or a
    jp nz,usage
    pop de
    pop hl
    ld a,c
    ld (namedProfile),a
    push de
    ld a,BIOS_PROFILE_QUERY
    MXOS_CALL_REGS MXOS_BIOS_PROFILE
    pop de
    cp c
    jp nz,resolveConfigKey
    ld (setProfileCharset),a
resolveConfigKey:
    push de
    ld e,0
    MXOS_CALL_REGS MXOS_DOS_FILE_GET_SET_DRIVE
    ld (oldDrive),a
    ld hl,defaultIO
    call loadPath
    pop de
    jp c,error
    push de
    ld hl,(defaultIO+FILE_PATH_IO.actual)
    ld de,FONT_IMPORT_ADDR
    add hl,de
    ld (hl),0
    ex de,hl
    pop de
    call fontDefaults.findDefault
    jp c,error
    ld a,(fromDefaults)
    cp 2
    jp nc,badConfig
    inc a
    ld (fromDefaults),a
    ld a,(hl)
    cp '-'
    jp z,.encoding
    ld a,(fromDefaults)
    dec a
    jp nz,argument
    ld a,(namedProfile)
    cp BIOS_PROFILE_MXOS
    jp z,.mxos
    jp argument
.encoding:
    call fontDefaults.parseEncoding
    jp c,badConfig
    ld (requestedEncoding),a
    ld a,(namedProfile)
    cp BIOS_PROFILE_MXOS
    jp z,.mxos
    cp BIOS_PROFILE_MON2
    jp nz,.rf
    ld a,(hl)
    or a
    jp nz,badConfig
    jp fontExportReady
.rf:
    cp BIOS_PROFILE_RAMFOS
    jp nz,.selection
    call fontDefaults.parseRfPath
    jp c,badConfig
    ld a,(fontDefaults.keepRF)
    or a
    jp z,.selection
    push hl
    call biosCheckRfLayout
    pop hl
    jp nc,fontExportReady
    jp .selection
.mxos:
    ; AUTOEXEC применяет кодировку. После Reset BIOS повторит сохранённую команду.
    push hl
    ld a,FONT_CONFIG_SKIP_BOOT_DEFAULT
    MXOS_CALL_REGS MXOS_DOS_FONT_CONFIG
    pop hl
    jp c,error
    or a
    jp z,.selection
    call applyEncoding
    xor a
    ret
.selection:
    ld a,(hl)
    or a
    jp z,fontExportReady
    cp '-'
    jp z,badConfig
    jp argument
setProfileCharset: DB 0
requestedEncoding: DB 1  ; 00h/FFh задают KOI8/KOI7, 1 сохраняет результат установки.
familyTail: DW 0
familyKey: DB 'FASTEST'
familyWidth: DB '6','X8',0
fromDefaults: DB 0
badConfig:
    ld a,DOS_ERR_BAD_IMAGE
    jp error
namedProfile: DB 0
profileKeys: DB 'PROFILERAMFOS',0,'PROFILESTD',0,'PROFILEMXOS',0

;----------------------------------------------------------------------------
; MXOS. Проверить ключ STATUS и вывести состояние активного шрифта.
; вход: HL указывает на S после дефиса в строке ASCIIZ.
; выход: печатает имя, KOI, размер резерва шрифта в MAIN и MemTop BIOS.
; При лишних аргументах выводит справку, при ошибке MEM — CF=1 и A=код.
; AF/BC/DE/HL рабочие. Запрос сохраняет шрифт, кодировку и резерв.
;----------------------------------------------------------------------------
fontStatus:
    ld de,statusOption
.match:
    ld a,(de)
    or a
    jp z,.tail
    ld b,a
    ld a,(hl)
    and 0DFh
    cp b
    jp nz,usage
    inc hl
    inc de
    jp .match
.tail:
    ld a,(hl)
    inc hl
    cp ' '
    jp z,.tail
    cp 9
    jp z,.tail
    or a
    jp nz,usage
    ld bc,MEM_RESIDENT_FONT   ; B=0 запрашивает фактический размер в DE.
    ld a,MEM_OP_RESIDENT
    MXOS_CALL_REGS MXOS_DOS_MEMORY
    jp c,error
    push de
    ld hl,statusTitle
    call mon2_printStringOld
    call printEngineName
    ld hl,koiText
    call mon2_printStringOld
    ld a,(bios_upper.koi7)
    or a
    ld c,'8'
    jp z,.encoding
    ld c,'7'
.encoding:
    call mon2_printCharOld
    ld hl,fontMainText
    call mon2_printStringOld
    pop de
    call statusWord
    ld c,' '
    call mon2_printCharOld
    ld c,'B'
    call mon2_printCharOld
    jp printMemTop

defaultPath: DB BOOT_VOLUME_LETTER,':',05Ch,'FONTS',05Ch,'FONT.CFG',0
defaultIO: DW defaultPath,FONT_IMPORT_ADDR,1023,0
    DS FILE_DESCRIPTOR,0
    MODULE fontDefaults
imageError: jp badImage
    INCLUDE "../fontload/config-key.inc"
    INCLUDE "../fontload/encoding-option.inc"
    INCLUDE "../fontload/keep-rf.inc"
    ENDMODULE

rememberCommand:
    push hl
    push bc
    push de
    ex de,hl
    ld de,resumeArguments
    ld b,MAX_PATH-(resumeArguments-resumeCommand)
rememberCommandByte:
    ld a,(hl)
    ld (de),a
    inc hl
    inc de
    or a
    jp z,rememberCommandDone
    dec b
    jp nz,rememberCommandByte
    scf
rememberCommandDone:
    pop de
    pop bc
    pop hl
    ret
resumeCommand: DB BOOT_VOLUME_LETTER,':',05Ch,'FONTS',05Ch,'FONT.COM '
resumeArguments:
    DS MAX_PATH-(resumeArguments-resumeCommand),0
validateNative:
    ld hl,(request+FILE_PATH_IO.actual)
    ld de,IMAGE_HEADER_SIZE+48
    call mon2_cmp_hl_de
    jp c,badImage
    ld hl,staging
    ld de,magic
    ld b,6
magicLoop:
    ld a,(de)
    cp (hl)
    jp nz,badImage
    inc hl
    inc de
    dec b
    jp nz,magicLoop
    ld hl,(staging+6)
    ld de,CTRL_NORMAL_END
    call mon2_cmp_hl_de
    jp c,badImage
    ex de,hl
    ld hl,(staging+8)
    call mon2_cmp_hl_de
    jp nz,badImage
    ld hl,(staging+10)
    ld (imageBytes),hl
    push hl
    ld hl,(staging+6)
    ex de,hl
    pop hl
    add hl,de
    jp c,badImage
    ld de,FONT_ENGINE_END
    call mon2_cmp_hl_de
    jp c,.endOk
    jp nz,badImage
.endOk:
    ld hl,(imageBytes)
    ld de,FONT_STAGE_CAPACITY
    call mon2_cmp_hl_de
    jp c,sizeFits
    jp nz,badImage
sizeFits:
    ld de,48
    call mon2_cmp_hl_de
    jp c,badImage
    ld de,IMAGE_HEADER_SIZE
    add hl,de
    ex de,hl
    ld hl,(request+FILE_PATH_IO.actual)
    call mon2_cmp_hl_de
    jp nz,badImage
    ld hl,staging
    ld de,staging+IMAGE_HEADER_CHECKSUM-1
    call bios_calcCS
    ld hl,(staging+IMAGE_HEADER_CHECKSUM)
    ld d,b
    ld e,c
    call mon2_cmp_hl_de
    jp nz,badImage
    ld hl,(imageBytes)
    ld de,staging+IMAGE_HEADER_SIZE-1
    add hl,de
    ex de,hl
    ld hl,staging+IMAGE_HEADER_SIZE
    call bios_calcCS
    ld hl,(staging+12)
    ld d,b
    ld e,c
    call mon2_cmp_hl_de
    jp nz,badImage
    ret
validateEngine:
    ld hl,staging+IMAGE_HEADER_SIZE+32
    ld de,engineMagic
    ld b,5
engineMagicLoop:
    ld a,(de)
    cp (hl)
    jp nz,badImage
    inc hl
    inc de
    dec b
    jp nz,engineMagicLoop
    ld a,(splitImage)
    or a
    ld hl,(imageBytes)
    jp z,.bodySize
    ld hl,(fontPair.codeBytes)
.bodySize:
    ex de,hl
    ld hl,(staging+IMAGE_HEADER_SIZE+40)
    call mon2_cmp_hl_de
    jp nz,badImage
    ; Lower allocation is opaque to FONT. MEM requires page-sized blocks;
    ; bitmap geometry and the transformation belong to the initializer.
    ld hl,(staging+IMAGE_HEADER_SIZE+44)
    ld a,l
    or a
    jp nz,badImage
    xor a
    ret
badImage:
    ld a,DOS_ERR_BAD_IMAGE
    scf
    ret
needsMemory:
    ld a,MEM_ERROR_NOMEM
    scf
    ret
error:
    ld (errorCode),a
    IFDEF FONT_BENCH
    call fontBenchReleaseTimer
    ENDIF
    ld hl,failed
    call mon2_printStringOld
    ld a,(errorCode)
    call bios_printHexByte
    ld hl,errorSeparator
    call mon2_printStringOld
    ld hl,errorMessages
errorFind:
    ld a,(hl)
    cp 0FFh
    jp z,errorUnknown
    ld b,a
    ld a,(errorCode)
    inc hl
    ld e,(hl)
    inc hl
    ld d,(hl)
    inc hl
    cp b
    jp nz,errorFind
    ex de,hl
    jp errorExplain
errorUnknown:
    ld hl,msgUnknown
errorExplain:
    call mon2_printStringOld
    ld hl,newline
    call mon2_printStringOld
    ld a,(errorCode)
    scf
    ret
usage:
    ld hl,help
    jp mon2_printStringOld

    IFDEF FONT_BENCH
fontBenchReleaseTimer:
    ld a,(benchTimerHeld)
    or a
    ret z
    xor a
    ld (benchTimerHeld),a
    ld a,TIMER_RELEASE
    MXOS_CALL_REGS MXOS_DOS_TIMER
    ret
    INCLUDE "../../sdk/asm/lib/timing-pit.inc"
benchStamps:    DS 20,0
benchTimerHeld: DB 0
    ENDIF
    INCLUDE "resolve-pair.inc"
    INCLUDE "import.inc"
    INCLUDE "export.inc"
    INCLUDE "prepared-file.inc"
lowerBase: DW 0
magic: MXOS_IMAGE_SIGNATURE
    DB IMAGE_FLAG_MAIN
engineMagic:        DB 'FNT1',FONT_ENGINE_VERSION
extension:          DB '.fnt',0
help:               DB 'FONT -STATUS | -P=MXOS|STD|RAMFOS | -KOI7|-KOI8',13,10
                    DB 'FONT NAME|PATH [-RELOAD] [-FILE]',13,10
                    DB '               [-IMPORT FILE.PF [-OUT PATH]]',13,10,0
statusOption:       DB 'STATUS',0
statusTitle:        DB 'FONT: ',0
koiText:            DB ', KOI',0
fontMainText:       DB 13,10,'FONT MAIN=',0
installed:          DB 'FONT INSTALLED: ',0
memTopText:         DB ', MEMTOP=',0
failed:             DB 'FONT ERROR: ',0
errorSeparator:     DB ' - ',0
errorCode:          DB 0
; Public DOS and MEM status codes; keep the number for diagnostics.
errorMessages:
    DB DOS_ERR_IO
    DW msgIO
    DB DOS_ERR_NOT_FOUND
    DW msgMissing
    DB DOS_ERR_EXISTS
    DW msgExists
    DB DOS_ERR_FULL
    DW msgFull
    DB DOS_ERR_DIR_FULL
    DW msgDirFull
    DB DOS_ERR_ACCESS
    DW msgAccess
    DB DOS_ERR_ARGUMENT
    DW msgArgument
    DB DOS_ERR_CORRUPT
    DW msgCorrupt
    DB DOS_ERR_NO_DRIVER
    DW msgDriver
    DB DOS_ERR_UNSUPPORTED
    DW msgUnsupported
    DB DOS_ERR_BAD_IMAGE
    DW msgImage
    DB MEM_ERROR_BANK
    DW msgBank
    DB MEM_ERROR_STACK
    DW msgStack
    DB MEM_ERROR_RANGE
    DW msgRange
    DB MEM_ERROR_NOMEM
    DW msgMemory
    DB MEM_ERROR_OWNER
    DW msgOwner
    DB MEM_ERROR_HANDLE
    DW msgHandle
    DB MEM_ERROR_ACTIVE
    DW msgActive
    DB 0FFh
msgIO:              DB 'DISK READ OR WRITE FAILED',0
msgMissing:         DB 'ENGINE OR REQUIRED FILE NOT FOUND',0
msgExists:          DB 'OUTPUT FILE ALREADY EXISTS',0
msgFull:            DB 'DISK FULL',0
msgDirFull:         DB 'DIRECTORY FULL',0
msgAccess:          DB 'FILE ACCESS DENIED',0
msgArgument:        DB 'INVALID ARGUMENT, SIZE OR FORMAT',0
msgCorrupt:         DB 'DAMAGED FILESYSTEM',0
msgDriver:          DB 'DISK DRIVER NOT INSTALLED',0
msgUnsupported:     DB 'UNSUPPORTED FORMAT OR OPERATION',0
msgImage:           DB 'NOT A VALID FONT ENGINE',0
msgBank:            DB 'INVALID MEMORY BANK',0
msgStack:           DB 'BANK CALL STACK ERROR',0
msgRange:           DB 'MEMORY ADDRESS OUT OF RANGE',0
msgMemory:          DB 'NOT ENOUGH MAIN MEMORY',0
msgOwner:           DB 'MEMORY OWNER MISMATCH',0
msgHandle:          DB 'INVALID MEMORY HANDLE',0
msgActive:          DB 'MEMORY RESOURCE IS BUSY',0
msgUnknown:         DB 'UNKNOWN ERROR',0
newline:            DB 13,10,0
fontJumpHL: jp (hl)
moveBytesForwardForFont = fontPair.moveBytesForward
splitImage: DB 0
nativeHeader: DS IMAGE_HEADER_SIZE,0
imageBytes:         DW 0
typedExtension:     DB 0
oldDrive:           DB 0
path:               DB BOOT_VOLUME_LETTER,':',05Ch,'FONTS',05Ch
relativeEnginePath:
    DS MAX_PATH-(relativeEnginePath-path),0
request: DW path,staging,FONT_STAGE_CAPACITY+IMAGE_HEADER_SIZE,0
    DS FILE_DESCRIPTOR,0
    DEFINE FILE_IO_QUERY_PARENT fontPair.pairIO
    INCLUDE "../../sdk/asm/lib/file-io.inc"
    DS 8,0                     ; Расширение v3 перед staging.
    DS (-$-IMAGE_HEADER_SIZE) & 255,0 ; Body starts on a page boundary after its DLL header.
staging: DS FONT_STAGE_CAPACITY+IMAGE_HEADER_SIZE+255,0
preStage = $ ; Uninitialized MAIN workspace, not zeroes in FONT.COM on disk.
    ASSERT preStage <= FONT_IMPORT_ADDR
programEnd = FONT_INIT_END
    ASSERT programEnd <= 06400h
