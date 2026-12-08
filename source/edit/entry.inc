; Файловые клавиши и вход с аргументом командной строки
; Порядок включения задан главным .asm; см. README.md.

;----------------------------------------------------------------------

        ; Обработка кода нажатой клавиши

keyInput:
        CALL editorGetch
        JP C,editorControlKey
        CP 8
        JP C,editorFunctionKey
        JP keyInput2
editorWriteDocument:
        LD A,FILEPICK_SAVE
        CALL editorPickDocument
        LD A,(editorFileCancelled)
        OR A
        RET NZ
        CALL  saveFile
        LD A,(hexActive)
        OR A
        RET NZ
        JP    synchronizeTopAndRedraw

;----------------------------------------------------------------------

        ; Сохранённый байт выравнивания исходной версии.
        NOP

; Проверка до загрузки: точный N и завершающий маркер должны войти в буфер.
; Выход: CF=1 — файл не помещается между v_textBeginLo и v_textLimitLo.
; Разрушает AF, DE, HL, флаги; BC сохраняет.
; Учитывает верхнее слово размера, размер вставки F6 проверяется по свободному зазору.
editorCheckFileSize:
    IF !STANDARD_EDITOR
        LD    HL,(fileDescSize + 2)
        LD    A,H
        OR    L
        JP    NZ,editorCheckFileSizeError
    ENDIF
        LD    HL,(v_textBeginLo)
        EX    DE,HL
        LD    HL,(v_textLimitLo)
        CALL  nativeMath.sub_hl_de
        EX    DE,HL
        LD    HL,(fileDescSize)
        CALL  mon2_cmp_hl_de
        JP    NC,editorCheckFileSizeError
        OR    A
        RET

editorCheckFileSizeError:
        SCF
        RET

editorShowFileTooLarge:
        LD HL,editorFileTooLargeMessage
        JP editorErrorModal

;----------------------------------------------------------------------------
; MXOS
;
; Инициализировать документ и обработать стартовый путь.
;
; вход:
;   de = аргументы ASCIIZ. В MAIN префикс -NC обозначает вызов из NC.
;   В EXEC путь передаётся напрямую, editorLaunchedFromNC уже установлен вызывающим входом.
;
; выход:
;   editorStart получает загруженный или пустой документ. MAIN регистрирует буфер в DOS
;   до первой записи. При нехватке памяти, недопустимом размере или пути к каталогу
;   ошибка показана в окне NC или в консоли, после подтверждения вызван mon2_init.
;----------------------------------------------------------------------------

openCommandLineFile:
        ; NC already drew its launch notice. A banked graphical caller
        ; supplies a plain path; the COM handoff prefixes it with -NC.
    IF !EDIT_BANKED
        PUSH DE
        EX DE,HL
        CALL editArgs.argNext
        JP C,editorConsoleBanner
        LD A,B
        CP 3
        JP NZ,editorConsoleBanner
        LD A,(DE)
        CP '-'
        JP NZ,editorConsoleBanner
        INC DE
        LD A,(DE)
        CP 'N'
        JP NZ,editorConsoleBanner
        INC DE
        LD A,(DE)
        CP 'C'
        JP NZ,editorConsoleBanner
        LD A,1
        LD (editorLaunchedFromNC),A
        POP DE
        EX DE,HL
        JP editorLoadingDone
editorConsoleBanner:
        CALL editorLoadingBanner
        POP DE
    ENDIF
editorLoadingDone:
        PUSH  DE
        CALL  mx_getMemTop
        LD    DE,EDITOR_MEMORY_END-1
        CALL  mon2_cmp_hl_de
        JP    C,editorLimitReady
        EX    DE,HL
editorLimitReady:
        INC   HL
        LD    (v_textLimitLo),HL
        LD    DE,EDITOR_TEXT_BEGIN+2
        CALL  mon2_cmp_hl_de
        POP   DE
        JP    C,editorMemoryTooSmall
    IF !EDIT_BANKED
        ; Register the whole gap/snapshot/document range before its first write.
        PUSH DE
        LD HL,(v_textBeginLo)
        EX DE,HL
        LD HL,(v_textLimitLo)
        CALL nativeMath.sub_hl_de
        EX DE,HL
        LD HL,(v_textBeginLo)
        LD B,0
        LD A,MEM_OP_MAINREGISTER
        MXOS_CALL_REGS MXOS_DOS_MEMORY
        POP DE
        JP C,editorMemoryTooSmall
    ENDIF
        ; Новый документ начинается пустым, даже если в памяти осталась NC.
        LD    HL,(v_textBeginLo)
        LD    (v_textEnd),HL
        LD    (HL),00h
        XOR   A
        call FONT_ENGINE_ENCODING      ; Файлы MXOS хранятся в KOI-8.
        EX    DE,HL
        CALL  editArgs.argNext
        JP    C,editorStart
        EX    DE,HL
        LD    DE,fileDescName
        PUSH  HL
        MXOS_CALL_REGS MXOS_DOS_FILE_NAME_PREPARE
        POP   HL
        JP    C,editorStart
        LD    DE,FILE_NAME_HISTORY
        LD    B,MAX_PATH-1
editorRememberPath:
        LD    A,(HL)
        CP    021h
        JP    C,editorPathEnd
        LD    (DE),A
        INC   HL
        INC   DE
        DEC   B
        JP    NZ,editorRememberPath
editorPathEnd:
        XOR   A
        LD    (DE),A
        LD    HL,fileDescName
        MXOS_CALL_REGS MXOS_DOS_FILE_LOAD_INFO
        JP    C,editorCheckStartupDirectory
        CALL  editorCheckFileSize
        JP    C,commandLineFileTooLarge
        LD    HL,(v_textBeginLo)
        EX    DE,HL
        LD    HL,fileDescName
        CALL  loadTextFile
        CALL  NC,editorDetectHex
        JP    editorStart

commandLineFileTooLarge:
        CALL  editorShowFileTooLarge
        JP    mon2_init

editorCheckStartupDirectory:
        LD HL,fileDescName
        LD BC,0
        MXOS_CALL_REGS MXOS_DOS_FILE_GET_SET_ATTR
        JP C,editorStart
        AND 10h
        JP Z,editorStart
        LD HL,editorDirectoryMessage
        LD DE,editorOpenErrorTitle
        CALL editorErrorWithTitle
        JP mon2_init

        DB    00H,00H

; Reject before even writing the initial NUL when no text space remains.
editorMemoryTooSmall:
        LD HL,editorMemoryMessage
        CALL editorErrorModal
        JP mon2_init
editorMemoryMessage:        DB 'No memory for text buffer.',0
editorFileTooLargeMessage:  DB 'File does not fit in memory.',0
editorDirectoryMessage:     DB 'Path is a directory.',0

editorControlKey:
        CP 0Ch
        JP Z,keyHandler_DocumentHome
        CP 0Ah
        JP Z,keyHandler_DocumentEnd
        CP 19h
        JP Z,editorWrapPageUp
        CP 1Ah
        JP Z,editorWrapPageDown
        CP 8
        JP Z,movePreviousWord
        CP 18h
        JP Z,moveNextWord
        AND 7Fh
        AND 0DFh
        CP 'Z'
        JP Z,editorUndoLine
        RET
