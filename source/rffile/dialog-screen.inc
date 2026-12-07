; Три прямоугольника в раздельных экранных столбцах. Подложка и растровые
; столбцы рамки хранятся в банке DOS лишь на время одного диалога.
    INCLUDE "geometry.inc"
PATH_VISIBLE     = 34
PATH_ORIGIN      = 187Ch

;----------------------------------------------------------------------------
; MXOS
; Сохранение участков растра и состояния вывода перед отрисовкой окна.
; вход: startDrive и saving заданы, screenBuf доступен в банке DLL.
; выход: окно и панели нарисованы, курсор GETCH выключен до screenClose.
; AF/BC/DE/HL и флаги свободны.
;----------------------------------------------------------------------------
screenOpen:
    call mx_getCursorPos
    ld (oldCursor),hl
    ld b,0
    ; Поля рисуют свой маркер. GETCH не должен мигать в конце последней надписи.
    ld hl,bios_upper.cursorCfg
    ld a,MEM_OP_GET8
    call mx_memory
    ld a,e
    ld (oldCursorCfg),a
    ld e,0
    ld a,MEM_OP_PUT8
    call mx_memory
    ld hl,mx_vars.inverse
    ld a,MEM_OP_GET16
    call mx_memory
    ex de,hl
    ld (oldInverse),hl
    ld hl,mx_vars.inverse
    ld de,0
    ld a,MEM_OP_PUT16
    call mx_memory
    ld hl,biosRunWorkspace+MX_REGS+32
    ld a,MEM_OP_GET8
    call mx_memory
    ld a,e
    ld (oldColor),a
    xor a
    call screenRegions
    ld a,01Fh
    ld (IO_COLOR),a
    ld hl,0208h
    ld de,txtBar
    call printAt
    ld hl,8C08h
    ld de,txtDrive
    call printAt
    ld a,(startDrive)
    add a,'A'
    call mx_printCharRaw
    ld a,':'
    call mx_printCharRaw
    ld hl,keysBar
.key:
    ld a,(hl)
    inc hl
    or a
    jp z,.heading
    ld (IO_COLOR),a
    ld b,(hl)
    inc hl
    ld e,(hl)
    inc hl
    ld d,(hl)
    inc hl
    push hl
    ld h,b
    ld l,253
    call printAt
    pop hl
    jp .key
.heading:
    ld a,0F1h
    ld (IO_COLOR),a
    ld a,(saving)
    or a
    ld de,txtOpen
    jp z,.title
    ld de,txtSave
.title:
    ld hl,186Eh
    jp printAt

;----------------------------------------------------------------------------
; MXOS
; Восстановление экрана и курсора редактора после файлового диалога.
; вход: сохранённые screenOpen растр, цвет, инверсия и настройки курсора.
; выход: состояние вывода восстановлено. AF/BC/DE/HL и флаги свободны.
;----------------------------------------------------------------------------
screenClose:
    ld a,(oldColor)
    ld (IO_COLOR),a
    ld a,1
    call screenRegions
    ld hl,(oldInverse)
    ex de,hl
    ld b,0
    ld hl,mx_vars.inverse
    ld a,MEM_OP_PUT16
    call mx_memory
    ld hl,bios_upper.cursorCfg
    ld a,(oldCursorCfg)
    ld e,a
    ld a,MEM_OP_PUT8
    call mx_memory
    ld hl,(oldCursor)
    jp mx_setCursorPos

screenRegions:
    ld (restoring),a
    ld hl,(screenPtr)
    ld (backPos),hl
    ld hl,MX_SCREEN_BASE
    ld bc,48*256+BAR_HEIGHT
    ld de,barColumn
    call region
    ld hl,MX_SCREEN_BASE+256-FOOT_HEIGHT
    ld bc,48*256+FOOT_HEIGHT
    ld de,barColumn
    call region
    ld hl,MX_SCREEN_BASE+4*256+100
    ld bc,BOX_COLUMNS*256+BOX_HEIGHT
    ld de,boxColumn
region:
    ld (capture+MEM_COPY_REQUEST.sourceOffset),hl
    ex de,hl
    ld (brush+MEM_COPY_REQUEST.sourceOffset),hl
    ld l,c
    ld h,0
    ld (capture+MEM_COPY_REQUEST.count),hl
    ld (brush+MEM_COPY_REQUEST.count),hl
.column:
    ld hl,(capture+MEM_COPY_REQUEST.sourceOffset)
    ld (brush+MEM_COPY_REQUEST.destinationOffset),hl
    ld hl,(backPos)
    ld (capture+MEM_COPY_REQUEST.destinationOffset),hl
    ld a,(restoring)
    or a
    jp z,.save
    ld (brush+MEM_COPY_REQUEST.sourceOffset),hl
    jp .paint
.save:
    ld hl,capture
    call mx_memcpyFar
    ld a,01Fh
    ld (IO_COLOR),a
    ld a,c
    cp BOX_HEIGHT
    jp nz,.paint
    ld a,0F1h
    ld (IO_COLOR),a
    ld hl,leftColumn
    ld a,b
    cp BOX_COLUMNS
    jp z,.brush
    ld hl,rightColumn
    dec a
    jp z,.brush
    ld hl,boxColumn
.brush:
    ld (brush+MEM_COPY_REQUEST.sourceOffset),hl
.paint:
    ld hl,brush
    call mx_memcpyFar
    ld hl,(backPos)
    ld e,c
    ld d,0
    add hl,de
    ld (backPos),hl
    ld hl,(capture+MEM_COPY_REQUEST.sourceOffset)
    inc h
    ld (capture+MEM_COPY_REQUEST.sourceOffset),hl
    dec b
    jp nz,.column
    ret

;----------------------------------------------------------------------------
; MXOS
; Начальное содержимое формы. Координаты полей берутся у текущего шрифта.
; вход: окно и панели нарисованы, путь пуст, фокус на пути, first/last заданы.
; выход: поля и подсказка видимы, позиции курсоров сохранены до закрытия формы.
; AF/BC/DE/HL и флаги свободны.
;----------------------------------------------------------------------------
drawFields:
    ld a,0F1h
    ld (IO_COLOR),a
    ld hl,PATH_ORIGIN
    ld (pathCaret),hl
    call mx_setCursorPos
    ld a,'_'
    call mx_printCharRaw
    call mx_getCursorPos
    ld a,h
    sub high PATH_ORIGIN
    ld (pathStep),a
    ld hl,188Ah
    ld a,(saving)
    or a
    ld de,txtLoadAt
    jp z,.label
    ld de,txtSaveRange
.label:
    call printAt
    call mx_getCursorPos
    ld (addressDigits),hl
    ld hl,(first)
    call mx_printHexWord
    ld a,(saving)
    or a
    jp nz,.end
    call mx_getCursorPos
    ld (addressCaret),hl
    jp showHint
.end:
    ld a,'-'
    call mx_printCharRaw
    ld hl,(last)
    call mx_printHexWord
    jp showHint

;----------------------------------------------------------------------------
; MXOS
; Обновление хвоста пути после добавления или удаления последнего символа.
; вход: path и pathLength уже обновлены, pathCaret указывает на прежний маркер.
; Для appendPathChar C содержит добавленный символ. Фокус находится на пути.
; выход: перерисованы изменённые ячейки или видимая часть при сдвиге строки,
; pathCaret указывает на новый маркер. AF/BC/DE/HL и флаги свободны.
;----------------------------------------------------------------------------
appendPathChar:
    ld a,(pathLength)
    cp PATH_VISIBLE
    jp nc,scrollPath
    ld hl,(pathCaret)
    call mx_setCursorPos
    ld a,c
    call mx_printCharRaw
    jp markPathEnd
erasePathChar:
    ld a,(pathLength)
    cp PATH_VISIBLE-1
    jp nc,scrollPath
    ld hl,(pathCaret)
    call mx_setCursorPos
    ld a,' '
    call mx_printCharRaw
    ld a,(pathStep)
    ld b,a
    ld a,h
    sub b
    ld h,a
    call mx_setCursorPos
    jp markPathEnd
scrollPath:
drawSelectedPath:
    sub PATH_VISIBLE-1
    jp nc,pathSuffix
    xor a
pathSuffix:
    call pathAt
    ex de,hl
    ld hl,PATH_ORIGIN
    call printAt
markPathEnd:
    call mx_getCursorPos
    ld (pathCaret),hl
    ld a,'_'
    jp mx_printCharRaw

;----------------------------------------------------------------------------
; MXOS
; Переключение маркера между полями без перепечатывания их содержимого.
; вход: addrFocus уже переключён, pathCaret и addressCaret заданы.
; выход: изменены только две ячейки маркеров. AF/HL и флаги свободны.
;----------------------------------------------------------------------------
drawFocus:
    ld hl,(pathCaret)
    call mx_setCursorPos
    ld a,(addrFocus)
    xor 1
    call .mark
    ld hl,(addressCaret)
    call mx_setCursorPos
    ld a,(addrFocus)
.mark:
    or a
    ld a,' '
    jp z,mx_printCharRaw
    ld a,'_'
    jp mx_printCharRaw

;----------------------------------------------------------------------------
; MXOS
; Подсказка формы или временный запрос/ошибка в нижней строке окна.
; вход: для showHint заданы saving и limit. Для statusText DE указывает на
; строку ASCIIZ в банке DLL. Цвет формы уже установлен.
; выход: statusChanged=1 только для временного текста. AF/BC/DE/HL свободны.
;----------------------------------------------------------------------------
showHint:
    xor a
    ld (statusChanged),a
    ld a,(saving)
    or a
    ld de,txtSaveKeys
    jp nz,replaceStatus
    ld de,txtLoadKeys
    call replaceStatus
    ld hl,(limit)
    jp mx_printHexWord
statusText:
    ld a,1
    ld (statusChanged),a
replaceStatus:
    push de
    ld hl,1895h
    ld de,blankStatus
    call printAt
    pop de
    ld hl,1895h
printAt:
    call mx_setCursorPos
    ex de,hl
    MXOS_CALL_REGS MXOS_BIOS_PRINT_STRING_RAW_Z
    ret

capture:       MEM_COPY_REQUEST 0,0,1,0,0
brush:         MEM_COPY_REQUEST 1,0,0,0,0
backPos:       DW 0
restoring:     DB 0
oldCursor:     DW 0
oldInverse:    DW 0
oldColor:      DB 0
oldCursorCfg:  DB 0
pathStep:      DB 0
pathCaret:     DW 0
addressDigits: DW 0
addressCaret:  DW 0
statusChanged: DB 0
barColumn:  DS FOOT_HEIGHT,0
boxColumn:  DB 0FFh
            DS BOX_HEIGHT-2,0
            DB 0FFh
leftColumn: DB 0FFh
            DS BOX_HEIGHT-2,080h
            DB 0FFh
rightColumn: DB 0FFh
            DS BOX_HEIGHT-2,1
            DB 0FFh
txtBar:     DB "RAMFOS  |  DOS files",0
txtDrive:   DB "Drive ",0
; Каждая запись задаёт цвет, координату X в шагах по два пикселя и строку.
keysBar:    DB 0F1h,2
            DW keyEnter
            DB 01Fh,31
            DW labelAccept
            DB 0F1h,53
            DW keyEsc
            DB 01Fh,75
            DW labelCancel
            DB 0F1h,121
            DW keyBs
            DB 01Fh,139
            DW labelErase
            DB 0
keyEnter:   DB " Enter ",0
labelAccept: DB "OK",0
keyEsc:     DB " Esc ",0
labelCancel: DB "Cancel",0
keyBs:      DB " BS ",0
labelErase: DB "Erase",0
txtOpen:      DB "Open file   |   Path",0
txtSave:      DB "Save file   |   Path",0
txtLoadAt:    DB "Load address (hex)  ",0
txtSaveRange: DB "Save range (hex)  ",0
txtLoadKeys:  DB "Tab: change   Last byte: ",0
txtSaveKeys:  DB "Selected memory range",0
txtReplace:   DB "Replace existing file?  Y / N",0
txtError:     DB "Error  ",0
txtRange:     DB "Check path, address and file size",0
blankStatus:  DS PATH_VISIBLE,' '
              DB 0
