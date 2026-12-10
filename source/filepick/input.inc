;----------------------------------------------------------------------------
; MXOS. Переключить фокус между файловой таблицей, путём и кнопками.
; Вход: pickFocus. Черновик и курсор сохраняются до нового выбора в таблице.
; Выход: в цикл keys с обновлённым выделением. AF/BC/DE/HL разрушены.
;----------------------------------------------------------------------------
PICK_FOCUS_TABLE   = 0
PICK_FOCUS_PATH    = 1
PICK_FOCUS_BUTTONS = 2

toggleFocus:
    ld a,(pickFocus)
    or a
    jp z,.path
    IFNDEF PICK_RF_ONLY
    dec a
    jp z,.buttons
    ld a,(uiModalFocusIndex)
    call uiFocusButtonAt
    xor a
    call uiSelectButton
    ENDIF
    xor a
    ld (pickFocus),a
    call pickPaintFocusRow
    jp keys.repaint
.path:
    call pickFocusPath
    jp c,inputError
    jp keys.repaint
    IFNDEF PICK_RF_ONLY
.buttons:
    ld a,PICK_FOCUS_BUTTONS
    ld (pickFocus),a
    call drawPathBackground
    call drawPath
    ld c,3
    ld a,2
    call uiModalFocusLinear
    jp keys
    ENDIF

; Первая печатная клавиша из таблицы заменяет путь. Backspace и движение
; внутри поля используют редактор NC без специальной обработки строки.
editPathShortcut:
    push af
    xor a
    ld (editing),a
    call pickFocusPath
    jp c,.failed
    pop af
    jp editPathKey
.failed:
    pop bc
    jp inputError
pickFocusPath:
    ld a,(editing)
    or a
    jp nz,.focus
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
    ld (pickDraftFromSelection),a
    call initPathEditor
.focus:
    ld a,PICK_FOCUS_PATH
    ld (pickFocus),a
    call pickPaintFocusRow
    or a
    ret
pickPaintFocusRow:
    ld a,(rows)
    or a
    ret z
    ld a,(pickFocus)
    or a
    ld b,0
    jp nz,.draw
    inc b
.draw:
    ld a,(choice)
    jp drawRow

; Вход: typed=ASCIIZ, pathCells готовы. Инициализирует общие указатели.
initPathEditor:
    ld a,1
    ld (editing),a
    ld hl,typed
    ld d,h
    ld e,l
.end:
    ld a,(de)
    or a
    jp z,.begin
    inc de
    jp .end
.begin:
    ld a,(pathCells)
    ld c,a
    IFDEF PICK_RESIDENT
    ld b,91h
    ELSE
    ld b,11h
    ENDIF
    jp lineEdit

editPathKey:
    cp 0Dh
    jp z,acceptTyped
    cp 07Fh
    jp z,.changed
    cp ' '
    jp c,.dispatch
.changed:
    push af
    xor a
    ld (pickDraftFromSelection),a
    pop af
.dispatch:
    call lineEditKey
    jp keys

    IFNDEF PICK_RF_ONLY
pickButtonsKey:
    cp 0Dh
    jp nz,.focus
    ld a,(uiModalFocusIndex)
    or a
    jp z,keys.cycleSort
    dec a
    jp z,keys.cancel
    ld a,(editing)
    or a
    jp z,keys.enter
    ld a,(pickDraftFromSelection)
    or a
    jp nz,keys.enter
    jp acceptTyped
.focus:
    call uiModalFocusKey
    jp keys
    ENDIF

pickEditPaint:
    ex de,hl
    ld hl,column
    call fillPathCells
    jp printPath
pickEditCursor:
    IFDEF PICK_RF_ONLY
    ; Поле уже напечатано. Показать курсор сменой полярности одного глифа.
    ld e,a
    ld d,0
    ld hl,column
    add hl,de
    ld a,(hl)
    ld (rfCaretText),a
    ld a,(textX)
    ld h,a
    ld a,(fontStep)
    ld d,a
    inc e
    jp .position
.advance:
    ld a,h
    add a,d
    ld h,a
.position:
    dec e
    jp nz,.advance
    call pathBaseline
    ld l,a
    ld a,(framePalette)
    ld de,rfCaretText
    jp textAtColor
rfCaretText: DB 0,0
    ELSE
    push af
    ld a,(pickCaretCell)
    cp 0FFh
    ld e,0FFh
    call nz,pickCaretPaint
    pop af
    ld (pickCaretCell),a
    ld e,0
pickCaretPaint:
    ld c,a
    call pathBaseline
    inc a
    ld l,a
    ld a,(fontStep)
    ld b,a
    ld a,c
    or a
    ld a,(textX)
    jp z,.place
.x:
    add a,b
    dec c
    jp nz,.x
.place:
    ld d,l
    ld l,a
    ld h,0
    add hl,hl
    push de
    push hl
    ld a,071h
    call panelColor
    call pickSetColor
    pop hl
    pop de
    ld a,(fontStep)
    add a,a
    ld c,a
    ld b,0
    ld a,e
    ld e,1
    jp uiFillRectPixels
    ENDIF

    IFDEF PICK_RESIDENT
lineEdit       = @lineEdit
lineEditKey    = @lineEditKey
lineEditRedraw = @lineEditRedraw
    ELSE
    DEFINE LINEEDIT_EMBEDDED
    DEFINE LINEEDIT_RECALL
    DEFINE LINEEDIT_PAINT pickEditPaint
    DEFINE LINEEDIT_CURSOR pickEditCursor
    INCLUDE "../../sdk/asm/lib/lineedit.inc"
    UNDEFINE LINEEDIT_EMBEDDED
    UNDEFINE LINEEDIT_RECALL
    UNDEFINE LINEEDIT_PAINT
    UNDEFINE LINEEDIT_CURSOR
    ENDIF

;----------------------------------------------------------------------------
; MXOS. Применить путь из редактора строки, пользуясь службами DOS.
; Вход: typed — буфер MAX_PATH со строкой ASCIIZ, drive — диск формы.
; Выход: каталог открывается в форме, файл передаётся в returnPath.
; При ошибке остаёмся в диалоге. AF/BC/DE/HL рабочие.
;----------------------------------------------------------------------------
acceptTyped:
    ld hl,typed
    ld a,(hl)
    or a
    jp z,keys
    call enterTypedDirectory
    jp nc,.directory
    ld hl,typed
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
.directory:
    IFNDEF PICK_RF_ONLY
    ld a,(pickFocus)
    cp PICK_FOCUS_BUTTONS
    jp nz,.table
    ld a,(uiModalFocusIndex)
    call uiFocusButtonAt
    xor a
    call uiSelectButton
.table:
    ENDIF
    xor a
    ld (pickFocus),a
    ld (driveListActive),a
    IFNDEF PICK_RF_ONLY
    call drawPathBackground
    ENDIF
    IFDEF PICK_GFX
    call gfxFlush
    ENDIF
    jp keys.reload

;----------------------------------------------------------------------------
; MXOS. Открыть каталог исходного имени в форме Save.
; Вход: typed содержит непустое исходное имя, drive/originalDir уже заданы.
; Выход: каталог формы изменён при успехе. Относительный путь с каталогом
; сокращён до имени, чтобы его можно было принять в открытом каталоге.
; Если исходный каталог недоступен, форма открывается в текущем. Регистры рабочие.
;----------------------------------------------------------------------------
    IFNDEF PICK_RF_ONLY
pickSeedDirectory:
    ld hl,typed
    ld de,typed
.scan:
    ld a,(hl)
    or a
    jp z,.end
    inc hl
    cp ':'
    jp z,.separator
    cp '/'
    jp z,.separator
    cp 05Ch
    jp nz,.scan
.separator:
    ld d,h
    ld e,l
    jp .scan
.end:
    ex de,hl
    ld de,typed
    call compare16
    ret z
    ld b,(hl)
    push bc
    push hl
    ld (hl),0
    call enterTypedDirectory
    pop hl
    pop bc
    ld (hl),b
    ret c
    ld a,b
    or a
    ret z
    ld a,(typed+1)
    cp ':'
    ld a,(typed)
    jp nz,.rooted
    ld a,(typed+2)
.rooted:
    cp '/'
    ret z
    cp 05Ch
    ret z
    ld de,typed
.copyLeaf:
    ld a,(hl)
    ld (de),a
    inc hl
    inc de
    or a
    jp nz,.copyLeaf
    ret
    ENDIF

;----------------------------------------------------------------------------
; MXOS. Открыть каталог по относительному или абсолютному пути.
; Вход: typed — буфер MAX_PATH со строкой ASCIIZ, drive и originalDir —
; диск формы и его исходный рабочий каталог.
; Выход: CF=0 после перехода. При смене диска обновлены drive и originalDir,
; рабочий каталог покинутого диска восстановлен. CF=1 при отказе.
; AF/BC/DE/HL рабочие.
;----------------------------------------------------------------------------
enterTypedDirectory:
    ld a,(typed+1)
    cp ':'
    jp nz,.chdir
    ld a,(typed)
    and 0DFh
    cp BOOT_VOLUME_LETTER
    jp nz,.letter
    ld e,DRIVE_GET_BOOT
    MXOS_CALL_REGS MXOS_DOS_FILE_GET_SET_DRIVE
    jp .compare
.letter:
    sub 'A'
    cp 8
    ccf
    ret c
.compare:
    ld b,a
    ld a,(drive)
    cp b
    jp z,.chdir
    ld a,b
    ld (typedDrive),a
    call selectDrive
    jp c,.stay
    call getDirectory
    jp c,.stay
    push de
    call .chdir
    pop hl
    jp c,.stay
    push hl
    ld a,(drive)
    call selectDrive
    call nc,restoreDirectory
    ld a,(typedDrive)
    call selectDrive
    pop hl
    ret c
    ld (originalDir),hl
    ld a,(typedDrive)
    ld (drive),a
    or a
    ret
.stay:
    ld a,(drive)
    call selectDrive
    scf
    ret
.chdir:
    ld hl,typed
    ld a,DIR_OP_CHDIR
    MXOS_CALL_REGS MXOS_DOS_DIRECTORY
    ret

checkName:
    ld hl,shortName
    ld bc,0
    MXOS_CALL_REGS MXOS_DOS_FILE_GET_SET_ATTR
    jp nc,.exists
    MXOS_CALL_REGS MXOS_DOS_GET_ERROR
    cp DOS_ERR_NOT_FOUND
    jp nz,.bad
    ld a,(manual)
    IFDEF PICK_RF_ONLY
    cp FILEPICK_RF_SAVE
    ELSE
    cp FILEPICK_SAVE
    ENDIF
    ld a,DOS_ERR_NOT_FOUND
    jp nz,.bad
    jp .path
.exists:
    and 010h
    ld a,DOS_ERR_ARGUMENT
    jp nz,.bad
    IFNDEF PICK_RF_ONLY
    ld a,(manual)
    cp FILEPICK_SAVE
    jp nz,.path
    call confirmReplace
    ret c
    ENDIF
.path:
    ld hl,fullPath
    ld a,DIR_OP_GETCWD
    MXOS_CALL_REGS MXOS_DOS_DIRECTORY
    ret c
    ld hl,shortName
    ld de,leaf
    call compactName
    ld hl,fullPath
    call joinLeafFrom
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
    IFNDEF PICK_RF_ONLY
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
replaceText: DB "Replace existing file?  Y / N",0
    ENDIF
inputError:
    cp DOS_ERR_CANCELLED
    jp z,keys.cancel
    or a
    jp z,keys.repaint
    ld hl,errorText
    call showNotice
    jp keys
errorText:   DB "Check path or drive",0
acceptedLen: DW 0
typedDrive:  DB 0
pickFocus:              DB 0
pickDraftFromSelection: DB 0
pickCaretCell:          DB 0FFh
editing:                DB 0
