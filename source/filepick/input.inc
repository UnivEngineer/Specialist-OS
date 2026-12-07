;----------------------------------------------------------------------------
; MXOS. Ввод пути внутри формы. Первый печатный символ заменяет предложенное
; имя, Backspace снимает один знак. Выход Enter проверяет путь через DOS.
;----------------------------------------------------------------------------
toggleInput:
    ld a,(editing)
    xor 1
    ld (editing),a
    jp z,keys.repaint
    call seedSelectedPath
    jp c,inputError
    jp keys.repaint
editSelectedBack:
    call seedSelectedPath
    jp c,inputError
    jp editBack
seedSelectedPath:
    call buildPath
    ret c
    ld hl,fullPath
    ld de,typed
.copy:
    ld a,(hl)
    ld (de),a
    inc hl
    inc de
    or a
    jp nz,.copy
    inc a
    ld (replaceSeed),a
    ld (editing),a
    ret
editAppend:
    ld c,a
    ld a,(replaceSeed)
    or a
    jp z,.tail
    xor a
    ld (replaceSeed),a
    ld (typed),a
    push bc
    call drawPath
    pop bc
.tail:
    call typedEnd
    ld a,b
    cp MAX_PATH-1
    jp nc,keys
    ld (hl),c
    inc hl
    ld (hl),0
    ld a,(pathCells)
    dec a
    cp b
    jp z,editRedraw
    jp c,editRedraw
    call editPosition
    ld a,c
    call pickPrintChar
    inc b
    call drawCaret
    jp keys
editBack:
    xor a
    ld (replaceSeed),a
    call typedEnd
    ld a,b
    or a
    jp z,keys
    dec hl
    ld (hl),0
    ld a,(pathCells)
    cp b
    jp z,editRedraw
    jp c,editRedraw
    call editPosition
    ld a,' '
    call pickPrintChar
    dec b
    call drawCaret
    jp keys
editRedraw:
    call drawPath
    jp keys
typedEnd:
    ld hl,typed
    ld b,0
.loop:
    ld a,(hl)
    or a
    ret z
    inc b
    inc hl
    jp .loop
drawCaret:
    call editPosition
    ld a,'_'
    jp pickPrintChar
editPosition:
    ld a,0B1h
    call panelColor
    IFDEF PICK_GFX
    ld (gfxColor),a
    ELSE
    ld (IO_COLOR),a
    ENDIF
    ld a,(pathCells)
    dec a
    cp b
    jp c,.cell
    ld a,b
.cell:
    push af
    call pathBaseline
    ld l,a
    pop af
    push bc
    ld b,a
    ld a,(fontStep)
    ld c,a
    ld a,b
    or a
    ld a,(textX)
    jp z,.place
.x:
    add a,c
    dec b
    jp nz,.x
.place:
    ld h,a
    pop bc
    IFDEF PICK_GFX
    ld (gfxCursor),hl
    ret
    ELSE
    jp mx_setCursorPos
pickPrintChar = mx_printCharRaw
    ENDIF

; Преобразовать введённый путь в абсолютный. Результат возвращается только
; после проверки типа записи и подтверждения замены. Смежные диски и каталоги
; восстанавливаются также при ошибке разбора или отказе от замены.
acceptTyped:
    ld hl,typed
    ld a,(hl)
    or a
    jp z,keys
    call validateInput
    jp c,inputError
    ld hl,typed
    ld de,shortName
    MXOS_CALL_REGS MXOS_DOS_FILE_NAME_PREPARE
    jp c,.failed
    ld a,DIR_OP_RESOLVED
    MXOS_CALL_REGS MXOS_DOS_DIRECTORY
    jp c,.failed
    push de
    call getDirectory
    pop hl
    jp c,.failed
    push de
    ex de,hl
    ld a,DIR_OP_SET
    MXOS_CALL_REGS MXOS_DOS_DIRECTORY
    call nc,checkName
    push af
    pop bc
    pop de
    push bc
    ld a,DIR_OP_SET
    MXOS_CALL_REGS MXOS_DOS_DIRECTORY
    pop af
.failed:
    push af
    ld a,(drive)
    call selectDrive
    pop af
    jp c,inputError
    ld hl,(acceptedLen)
    jp returnPath
checkName:
    ld hl,shortName
    ld bc,0
    MXOS_CALL_REGS MXOS_DOS_FILE_GET_SET_ATTR
    jp nc,.exists
    MXOS_CALL_REGS MXOS_DOS_GET_ERROR
    cp DOS_ERR_NOT_FOUND
    jp nz,.bad
    ld a,(manual)
    cp FILEPICK_SAVE
    ld a,DOS_ERR_NOT_FOUND
    jp nz,.bad
    jp .path
.exists:
    and 010h
    ld a,DOS_ERR_ARGUMENT
    jp nz,.bad
    ld a,(manual)
    cp FILEPICK_SAVE
    jp nz,.path
    call confirmReplace
    ret c
.path:
    ld hl,dirPath
    ld a,DIR_OP_GETCWD
    MXOS_CALL_REGS MXOS_DOS_DIRECTORY
    ret c
    ld hl,shortName
    ld de,leaf
    call compactName
    call joinLeaf
    ld (acceptedLen),hl
    ret
.bad:
    scf
    ret
; Разборщик DOS допускает усечение длинного имени. До вызова проверяем
; компоненты 8.3, чтобы введённый путь однозначно называл выбранный файл.
validateInput:
    inc hl
    ld a,(hl)
    dec hl
    cp ':'
    jp nz,.root
    inc hl
    inc hl
.root:
    ld a,(hl)
    call .separator
    jp nz,.component
    inc hl
.component:
    ld b,8
    ld c,0
    ld a,(hl)
    cp '.'
    jp nz,.next
    inc hl
    ld a,(hl)
    cp '.'
    jp nz,.dotDir
    inc hl
    ld a,(hl)
.dotDir:
    call .separator
    jp nz,.bad
    inc hl
    jp .component
.next:
    ld a,(hl)
    or a
    jp z,.end
    call .separator
    jp z,.folder
    cp '.'
    jp z,.ext
    cp ' '+1
    jp c,.bad
    ld de,forbidden
    push hl
.check:
    ld a,(de)
    or a
    jp z,.valid
    cp (hl)
    inc de
    jp nz,.check
    pop hl
    jp .bad
.valid:
    pop hl
    dec b
    jp m,.bad
    inc c
    inc hl
    jp .next
.ext:
    ld a,c
    or a
    jp z,.bad
    and 080h
    jp nz,.bad
    ld c,080h
    ld b,3
    inc hl
    jp .next
.folder:
    call .end
    ret c
    inc hl
    jp .component
.end:
    ld a,c
    and 07Fh
    ret nz
.bad:
    ld a,DOS_ERR_ARGUMENT
    scf
    ret
.separator:
    cp '/'
    ret z
    cp 05Ch
    ret
forbidden: DB ':*?"<>|+,;=[]',0
confirmReplace:
    ld hl,replaceText
    call showNotice
    call pickReadKey
    ret c
    cp 01Bh
    jp z,.cancel
    cp 01Fh
    jp z,.cancel
    and 0DFh
    cp 'Y'
    ret z
    xor a                       ; Отказ от замены возвращает к списку или вводу.
    scf
    ret
.cancel:
    ld a,DOS_ERR_CANCELLED
    scf
    ret
inputError:
    cp DOS_ERR_CANCELLED
    jp z,keys.cancel
    or a
    jp z,keys.repaint
    ld hl,errorText
    call showNotice
    jp keys
replaceText: DB "Replace existing file?  Y / N",0
errorText:   DB "Check path or drive",0
shortName:   DS 11,0
acceptedLen: DW 0
replaceSeed: DB 0
editing:     DB 0
