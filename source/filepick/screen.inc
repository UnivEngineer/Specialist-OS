;----------------------------------------------------------------------------
; MXOS. Обмен подложкой. A=0 сохранить, A=1 восстановить. Буфер у клиента.
; Выход: CF/A от FAR при ошибке, иначе CF=0. AF/BC/DE/HL рабочие.
;----------------------------------------------------------------------------
    IFNDEF PICK_GFX
copyScreen:
    ld (screenDirection),a
    ld hl,(underlay)
    ld a,h
    or l
    ret z
    ld a,(frameTop)
    ld l,a
    IFDEF PICK_RF_ONLY
    ld h,high PICK_VIDEO
    ELSE
    ld a,(pickVideo+1)
    ld h,a
    ENDIF
    ld (capture+1),hl
    ld (restore+4),hl
    IFNDEF PICK_RF_ONLY
    ld a,(frameHeight)
    ld (capture+MEM_COPY_REQUEST.count),a
    ld (restore+MEM_COPY_REQUEST.count),a
    ENDIF
    ld hl,(underlay)
    ld (capture+4),hl
    ld (restore+1),hl
    IFDEF PICK_RF_ONLY
    ld b,PICK_BYTES
    ELSE
    ld a,(pickWidth)
    ld b,a
    ENDIF
.loop:
    ld a,(screenDirection)
    or a
    ld hl,capture
    jp z,.run
    ld hl,restore
.run:
    call mx_memcpyFar
    ret c
    ld hl,(capture+4)
    ld a,(frameHeight)
    ld e,a
    ld d,0
    add hl,de
    ld (capture+4),hl
    ld (restore+1),hl
    ld hl,(capture+1)
    inc h
    ld (capture+1),hl
    ld (restore+4),hl
    dec b
    jp nz,.loop
    xor a
    ret
screenDirection: DB 0
    ENDIF

;----------------------------------------------------------------------------
; MXOS. Фон и рамка в MAIN через общий транспорт MEM. Регистры рабочие.
;----------------------------------------------------------------------------
drawFrame:
    ld a,(pickTruncated)
    ld (frameTruncated),a
    call frameState
    call pickOpenModal
    jp pickPanelTrack
frameState:
    ld hl,(offset)
    ld a,h
    or l
    ld c,0
    jp z,.more
    inc c
.more:
    ld a,(rows)
    ld e,a
    ld d,0
    add hl,de
    ex de,hl
    ld hl,(total)
    call compare16
    jp z,.scroll
    jp c,.scroll
    inc c
    inc c
.scroll:
    ld a,c
    ld (frameScroll),a
    ld hl,(offset)
    ld b,h
    ld c,l
    ld a,(pageSize)
    ld e,a
    ld d,0
    ld hl,(total)
    ld a,PICK_TABLE_HEIGHT-UI_COMPACT_THUMB
    call uiCompactPosition
    jp nc,.thumbReady
    xor a
.thumbReady:
    add a,PICK_TABLE_Y
    ld (frameThumb),a
    ld a,071h
    call panelColor
    ld (framePalette),a
    ret
pickTruncated:  DB 0
frameTruncated: DB 0
framePalette:   DB 0
frameScroll:  DB 0
frameThumb:   DB 0


    INCLUDE "modal.inc"
    INCLUDE "../../sdk/asm/lib/ui-scroll-scale.inc"
    INCLUDE "../../sdk/asm/lib/ui-compact-column.inc"

; Сохранить цвет переднего плана и установить серый фон в теме EDIT.
panelColor:
    push af
    ld a,(grayPanel)
    or a
    jp z,.normal
    pop af
    and 0F0h
    cp 0B0h
    jp nz,.contrast
    ld a,010h
.contrast:
    cp 0F0h
    jp z,.black
    cp 070h
    jp nz,.gray
.black:
    xor a
.gray:
    or 7
    ret
.normal:
    pop af
    ret

;----------------------------------------------------------------------------
; MXOS. Панель, выделение, полный путь и подсказки. Вход: pageRows, rows,
; choice и sortMode. Выход: растр формы обновлён. AF/BC/DE/HL рабочие.
;----------------------------------------------------------------------------

drawPage:
    call drawTitle
    call drawEntries
    IFNDEF PICK_RF_ONLY
    call drawPathBackground
    ENDIF
    jp drawPath

;----------------------------------------------------------------------------
; MXOS. Вывести заголовок операции в центре окна.
; вход: manual содержит режим вызова.
; выход: notice сброшен, AF/BC/DE/HL рабочие.
;----------------------------------------------------------------------------
drawTitle:
    xor a
    ld (notice),a
    IFDEF PICK_RF_ONLY
    ld de,openTitle
    ld a,(pickTruncated)
    or a
    jp z,drawTitleText
    ld de,rfWarningTitle
    jp drawTitleText
rfWarningTitle: DB "Open File  WARNING: >255",0
    ELSE
    ld a,(manual)
    cp FILEPICK_INSERT
    ld de,insertTitle
    jp z,.title
    cp FILEPICK_SAVE
    ld de,openTitle
    jp nz,.title
    ld de,saveTitle
.title:
    ld a,(pickTruncated)
    or a
    jp nz,pickDrawLimitTitle
    jp drawTitleText

; DE=название операции. Заголовок остаётся доступен, пока каталог усечён.
; На узкой строке заголовка выбираем короткий текст по оставшимся знакоместам.
pickDrawLimitTitle:
    push de
    ld de,pickEmptyTitle
    call drawTitleText
    pop de
    ld a,(frameTop)
    add a,PICK_TITLE_Y
    ld l,a
    ld a,(textX)
    ld h,a
    push hl
    push de
    ld a,(framePalette)
    call textAtColor
    pop de
    pop hl
    ld a,(fontStep)
    ld b,a
    ld c,1
    cp 4
    jp z,.space
    inc c
.space:
    ld a,h
    add a,b
    ld h,a
    dec c
    jp nz,.space
    ld a,(pathCells)
    dec a
    dec a                       ; Зарезервировать два пробела перед предупреждением.
    ld c,a
.caption:
    ld a,(de)
    or a
    jp z,.warning
    inc de
    dec c
    ld a,h
    add a,b
    ld h,a
    jp .caption
.warning:
    ld a,c
    cp pickWarningLongEnd-pickWarningLong-1
    ld de,pickWarningShort
    jp c,.paint
    ld de,pickWarningLong
.paint:
    ld a,PICK_WARNING_COLOR
    jp textAt
pickEmptyTitle:   DB 0
pickWarningLong:  DB "WARNING: Directory is too large",0
pickWarningLongEnd:
pickWarningShort: DB "WARNING: List >255",0
    ENDIF

; MXOS. Обновить список, подписи и изменившуюся дорожку. Статические
; части формы уже нарисованы. AF/BC/DE/HL рабочие.
refreshPage:
    ld a,(pickTruncated)
    ld hl,frameTruncated
    cp (hl)
    jp nz,.frame
    ld hl,(frameScroll)
    ld a,l
    and 3
    ld l,a
    push hl
    call frameState
    pop de
    ld hl,(frameScroll)
    ld a,h
    cp d
    jp nz,.track
    ld a,l
    cp e
    jp z,.caption
.track:
    ld a,l
    call pickPanelTrack
.caption:
    IFDEF PICK_GFX
    call scrollEntries
    call nc,drawEntries
    ELSE
    call drawEntries
    ENDIF
    call drawPath
    jp restoreTitle
.frame:
    xor a
    ld (paintedRows),a
    call drawFrame
    jp drawPage

drawEntries:
    ld c,0
.row:
    ld a,(rows)
    cp c
    jp z,.tail
    push bc
    ld a,(choice)
    cp c
    ld b,1
    jp nz,.plain
    IFNDEF PICK_RF_ONLY
    ld a,(pickFocus)
    or a
    ENDIF
    jp z,.render
.plain:
    ld a,(paintedRows)
    cp c
    ld b,0                      ; Затереть прежнее имя до конца ячейки.
    jp c,.short
    jp nz,.render
.short:
    ld b,2
.render:
    ld a,c
    call drawRow
    pop bc
    inc c
    jp .row
.tail:
    ld a,(paintedRows)
    cp c
    jp c,.end
    jp z,.end
    push bc
    ld a,c
    ld b,3                      ; Освободившаяся ячейка.
    call drawRow
    pop bc
    inc c
    jp .tail
.end:
    ld a,(rows)
    ld (paintedRows),a
    ret
paintedRows:   DB 0

    IFDEF PICK_GFX
    INCLUDE "scroll.inc"
    ENDIF

restoreTitle:
    ld a,(notice)
    or a
    ret z
    jp drawTitle

; MXOS. Показать сообщение HL в заголовке. Выход: кнопки доступны,
; регистры рабочие. При следующем обновлении восстанавливается заголовок.
showNotice:
    ex de,hl
    ld a,1
    ld (notice),a
drawTitleText:
    ld a,(framePalette)
    call pickSetColor
    ex de,hl
    jp pickModalTitle
notice: DB 0

sortLabel:    DB "Sort [F1]",0
cancelLabel:  DB "Cancel [Esc]",0
openLabel:    DB "Open [Enter]",0
sortLabel8:   DB "Sort",0
cancelLabel8: DB "Cancel",0
openLabel8:   DB "Open",0
    IFNDEF PICK_RF_ONLY
saveLabel:    DB "Save [Enter]",0
saveLabel8:   DB "Save",0
    ENDIF

; A=номер ячейки (0..pageSize-1), B=1 выделить. На выходе AF/BC/DE/HL рабочие.
    IFDEF PICK_RF_ONLY
    DEFINE PANEL_SLOT_NAME pickSlotPosition
    DEFINE PANEL_SLOT_XY PICK_TABLE_Y+PICK_ROW_STEP-2
    DEFINE PANEL_SLOT_LINES FILEPICK_LINES
    DEFINE PANEL_SLOT_DYNAMIC
    DEFINE PANEL_SLOT_STEP columnStep
    DEFINE PANEL_SLOT_HEIGHT PICK_ROW_STEP
    INCLUDE "../common/panel-slot.inc"
    ENDIF

drawRow:
    push bc
    push af
    IFDEF PICK_RF_ONLY
    call pickSlotPosition
    ld a,(textX)
    add a,d
    ld d,a
    ld a,(frameTop)
    add a,e
    ld e,a
    ELSE
    ld hl,(pickView)
    call panelViewSlotPosition
    ENDIF
    ex de,hl
    IFDEF PICK_GFX
    ld (gfxCursor),hl
    ELSE
    call mx_setCursorPos
    ENDIF
    ld hl,column
    IFDEF PICK_RF_ONLY
    ld b,13
    ELSE
    ld b,12                       ; Полное имя 8.3, косая черта только если помещается.
    ENDIF
    ld a,' '
.pad:
    ld (hl),a
    inc hl
    dec b
    jp nz,.pad
    ld (hl),b
    pop af
    pop bc
    push bc
    ld c,a
    ld a,b
    cp 3
    ld a,c
    jp nz,.record
    pop bc
    ld a,071h
    jp .print
.record:
    call rowAt
    ld de,column
    call compactName
    IFNDEF PICK_RF_ONLY
    push hl
    ld hl,column+12
    call compare16
    pop hl
    jp z,.color
    ENDIF
    push de
    push hl
    ld de,FILE_INFO.attrib
    add hl,de
    ld a,(hl)
    and 010h
    pop hl
    pop de
    jp z,.file
    ld a,'/'
    ld (de),a
    inc de
    jp .color
.file:
    ld a,' '
    ld (de),a
.color:
    ; DE всё ещё нужен для короткой строки свежей ячейки.
    push de
    ld de,FILE_INFO-1
    add hl,de
    pop de
    ld a,(hl)
    pop bc
    dec b
    jp m,.print
    jp z,.selected
    xor a
    ld (de),a
    ld a,(hl)
    jp .print
.selected:
    ld a,003h
    jp .paint
.print:
    call panelColor
.paint:
    IFDEF PICK_GFX
    ld hl,column
    jp gfxText
    ELSE
    ld (IO_COLOR),a
    ld hl,column
    MXOS_CALL_REGS MXOS_BIOS_PRINT_STRING_RAW_Z
    ret
    ENDIF

; Полный путь выбранного файла/каталога. GETCWD был прочитан при загрузке
; страницы. При превышении MAX_PATH возвращает CF=1, без усечения имени.
buildPath:
    ld a,(driveListActive)
    or a
    jp z,.disk
    ld a,(rows)
    or a
    jp z,.disk
    call selected
    ld a,(hl)
    ld (fullPath),a
    ld hl,05C3Ah
    ld (fullPath+1),hl
    xor a
    ld (fullPath+3),a
    ld hl,4
    ret
.disk:
    xor a
    ld (leaf),a
    ld a,(rows)
    or a
    jp z,joinLeaf
    call selected
    ld de,leaf
    call compactName
joinLeaf:
    ld hl,dirPath
joinLeafFrom:
    ld de,fullPath
    ld b,MAX_PATH
.dir:
    ld a,(hl)
    ld (de),a
    or a
    jp z,.join
    inc hl
    inc de
    dec b
    jp nz,.dir
    jp .long
.join:
    ld a,(leaf)
    or a
    jp z,.ready
    dec de
    ld a,(de)
    inc de
    cp 05Ch
    jp z,.leaf
    dec b
    jp z,.long
    ld a,05Ch
    ld (de),a
    inc de
.leaf:
    ld hl,leaf
.copy:
    ld a,(hl)
    ld (de),a
    or a
    jp z,.ready
    inc hl
    inc de
    dec b
    jp nz,.copy
.long:
    ld a,DOS_ERR_ARGUMENT
    scf
    ret
.ready:
    ld a,MAX_PATH+1
    sub b
    ld l,a
    ld h,0
    or a
    ret

drawPath:
    IFNDEF PICK_RF_ONLY
    ld a,(pickFocus)
    cp PICK_FOCUS_PATH
    jp z,lineEditRedraw
    ENDIF
    call pathSource
    call pathWindow
printPath:
    call pathBaseline
    ld l,a
    IFDEF PICK_RF_ONLY
    ld a,PICK_LEFT_BYTE*4+4
    ld h,a
    ld a,(rfPathPalette)
    jp textAtColor
    ELSE
    ld a,(textX)
    ld h,a
    ld a,1
    call pathInverse
    ld a,071h
    call textAt
    xor a
    jp pathInverse
    ENDIF
    IFNDEF PICK_RF_ONLY
pathSource:
    ld a,(pickFocus)
    or a
    jp z,selectedPathSource
    ld a,(editing)
    or a
    ld de,typed
    ret nz
    ELSE
pathSource:
    ENDIF
selectedPathSource:
    call buildPath
    ld de,fullPath
    ret nc
    ld de,longPath
    ret

    IFNDEF PICK_RF_ONLY
; Вход: геометрия активного поля. Рисует инверсный фон с отступом от глифов.
; AF/BC/DE/HL разрушены. При уходе из поля восстанавливает фон под курсором.
drawPathBackground:
    ld a,0FFh
    ld (pickCaretCell),a
    ld a,071h
    call panelColor
    call pickSetColor
    call pathBaseline
    ld d,a
    ld a,(pickWidth)
    sub 2
    ld l,a
    ld h,0
    add hl,hl
    add hl,hl
    add hl,hl
    ld b,h
    ld c,l
    ld a,(textX)
    ld l,a
    ld h,0
    add hl,hl
    ld a,8
    jp uiInputFieldPixels
    ENDIF

; Показывать правый край пути. DE — строка, результат — поле шириной pathCells.
PATH_CELLS = PICK_BYTES*2-2    ; Ёмкость рабочего буфера строки.
pathWindow:
    call pathTail
    jp .fill
pathTail:
    push de
    ld b,0
.count:
    ld a,(de)
    or a
    jp z,.window
    inc de
    inc b
    jp .count
.window:
    pop de
    push bc
    ld a,(pathCells)
    ld c,a
    ld a,b
    inc a
    sub c
    pop bc
    jp c,.ready
    jp z,.ready
.skip:
    inc de
    dec a
    jp nz,.skip
.ready:
    ret
pathWindow.fill:
    ld hl,column
    ld a,(pathCells)
    ld b,a
fillPathCells:
.char:
    ld a,(de)
    or a
    jp z,.space
    inc de
    jp .store
.space:
    ld a,' '
.store:
    ld (hl),a
    inc hl
    dec b
    jp nz,.char
    ld (hl),b
    ld de,column
    ret

; AF рабочие, остальные регистры сохранены. Базовая линия пути над кнопками.
; RAW очищает также строку после базовой линии. Путь занимает девять пикселей.
pathBaseline:
    IFDEF PICK_RF_ONLY
    push hl
    ld hl,frameHeight
    ld a,(frameTop)
    add a,(hl)
    sub PICK_PATH_END
    pop hl
    ELSE
    ld a,(frameTop)
    add a,PICK_TABLE_Y+PICK_TABLE_HEIGHT+FILEPICK_PATH_BASELINE
    ENDIF
    ret

;----------------------------------------------------------------------------
; MXOS. Задать инверсию глифов, как в поле ввода NC.
; вход: A=1 для пути, 0 для остального окна. Выход: BC/DE/HL сохранены.
;----------------------------------------------------------------------------
    IFNDEF PICK_RF_ONLY
pathInverse:
    IFDEF PICK_GFX
    ld (gfxInverse),a
    ELSE
    push bc
    push de
    push hl
    ld e,a
    ld b,0
    ld hl,mx_vars.inverse
    ld a,MEM_OP_PUT8
    call mx_memory
    pop hl
    pop de
    pop bc
    ENDIF
    ret
    ENDIF

textAt:
    call panelColor
textAtColor:
    IFDEF PICK_GFX
    ld (gfxCursor),hl
    ex de,hl
    jp gfxText
    ELSE
    ld (IO_COLOR),a
    call mx_setCursorPos
    ex de,hl
    MXOS_CALL_REGS MXOS_BIOS_PRINT_STRING_RAW_Z
    ret
    ENDIF
openTitle:  DB "Open File",0
    IFNDEF PICK_RF_ONLY
insertTitle: DB "Insert File",0
saveTitle:   DB "Save File",0
    ENDIF
driveError: DB "Drive not ready",0
longPath:   DB "Path too long",0
