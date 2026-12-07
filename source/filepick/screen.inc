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
    ld h,high FILEPICK_VIDEO
    ld (capture+1),hl
    ld (restore+4),hl
    ld hl,(underlay)
    ld (capture+4),hl
    ld (restore+1),hl
    ld b,FILEPICK_WIDTH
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
    call frameState
    jp pickPanelFrame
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
    or a
    ld a,0
    jp z,.thumbReady
    ld a,c
    and 2
    push af
    ld a,(frameHeight)
    sub 56
    ld (thumbTravel),a
    pop af
    ld a,(thumbTravel)
    jp z,.thumbReady
    ld hl,(offset)
    ld b,h
    ld c,l
    ld hl,(total)
    ex de,hl
    ld a,(thumbTravel)
    call scrollScale
.thumbReady:
    add a,2*FILEPICK_ROW_STEP
    ld (frameThumb),a
    ld a,071h
    call panelColor
    ld (framePalette),a
    ret
framePalette: DB 0
frameScroll:  DB 0
frameThumb:   DB 0
thumbTravel:  DB 0

    IFNDEF PICK_GFX
    INCLUDE "../common/pick-panel-frame.inc"
    ENDIF
    INCLUDE "../../sdk/asm/lib/ui-scroll-scale.inc"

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
    call drawDirectory
    call drawEntries
    call drawPath
    jp drawButtons

; MXOS. Вывести заголовок и текущую сортировку. Вход: manual, sortMode.
; Выход: строка сообщения очищена, AF/BC/DE/HL рабочие.
drawTitle:
    xor a
    ld (notice),a
    ld a,(manual)
    cp FILEPICK_INSERT
    ld de,insertTitle
    jp z,.title
    cp FILEPICK_SAVE
    ld de,openTitle
    jp nz,.title
    ld de,saveTitle
.title:
    call drawTitleText
    ld a,(sortMode)
    ld de,diskLabel
    or a
    jp z,.mode
    dec a
    ld de,nameLabel
    jp z,.mode
    ld de,extLabel
.mode:
    ld a,(frameTop)
    add a,FILEPICK_BASELINE
    ld l,a
    ld a,(fontStep)
    add a,a
    add a,a
    ld h,a                      ; Четыре буквы и отступ от правого края.
    ld a,(textX)
    add a,h
    ld h,a
    ld a,48*4
    sub h
    ld h,a
    ld a,071h
    jp textAt

; MXOS. Обновить список, подписи и изменившуюся дорожку. Статические
; части формы уже нарисованы. AF/BC/DE/HL рабочие.
refreshPage:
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
    ld a,l
    jp z,.mode
.track:
    ld a,l
    or 020h
.mode:
    ld c,a
    ld a,(headerDirty)
    or a
    jp z,.patch
    ld de,dirPath
    call pathTail
    ld a,b
    ld hl,headingLength
    cp (hl)
    jp nc,.patch
    ld a,c
    or 040h
    ld c,a
.patch:
    ld a,c
    and 060h
    jp z,.caption
    ld a,c
    or 080h
    ld (frameScroll),a
    call pickPanelFrame
.caption:
    ld a,(headerDirty)
    or a
    call nz,drawDirectory
    call drawEntries
    call drawPath
    jp restoreTitle

drawDirectory:
    xor a
    ld (headerDirty),a
    ld de,dirPath
    call pathTail
    ld a,b
    ld (headingLength),a
    ld a,(frameTop)
    add a,FILEPICK_ROW_STEP+FILEPICK_BASELINE
    ld l,a
    ld a,(textX)
    ld h,a
    ld a,071h
    jp textAt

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
    jp z,.render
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
headerDirty:   DB 0
headingLength: DB 0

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
    call pathWindow.fill
    ld a,(frameTop)
    add a,FILEPICK_BASELINE
    ld l,a
    ld a,(textX)
    ld h,a
    ld a,071h
    jp textAt
notice: DB 0

; MXOS. Центрировать подписи в трёх уже нарисованных кнопках. Для каждого
; шрифта начала подписей лежат на сетке от левого края формы.
; Вход: fontStep, manual. Выход: AF/BC/DE/HL рабочие.
drawButtons:
    ld hl,buttonColumns
    ld a,(fontStep)
    sub 2
    ld e,a
    add a,a
    add a,e
    ld e,a
    ld d,0
    add hl,de
    ld de,sortLabel
    call .label
    ld de,cancelLabel
    call .label
    ld a,(manual)
    cp FILEPICK_SAVE
    ld de,openLabel
    jp nz,.label
    ld de,saveLabel
.label:
    ld a,(hl)
    inc hl
    push hl
    add a,FILEPICK_X_BYTE*4
    ld h,a
    call pathBaseline
    add a,FILEPICK_ROW_STEP+3    ; Зазор между полем пути и контуром кнопок.
    ld l,a
    ld a,071h
    call textAt
    pop hl
    ret
; Смещения X/2 от левого края формы для 4×8, 6×8 и 8×8.
buttonColumns: DB 12,60,112
               DB  9,54,108
               DB  4,48,104
sortLabel:   DB "Sort [F1]",0
cancelLabel: DB "Cancel [Esc]",0
openLabel:   DB "Open [Ok]",0
saveLabel:   DB "Save [Ok]",0
diskLabel:   DB "Disk",0
nameLabel:   DB "Name",0
extLabel:    DB "Ext ",0

; A=номер ячейки (0..pageSize-1), B=1 выделить. На выходе AF/BC/DE/HL рабочие.
    DEFINE PANEL_SLOT_NAME pickSlotPosition
    DEFINE PANEL_SLOT_XY 2*FILEPICK_ROW_STEP+FILEPICK_BASELINE
    DEFINE PANEL_SLOT_LINES FILEPICK_LINES
    DEFINE PANEL_SLOT_DYNAMIC
    DEFINE PANEL_SLOT_STEP columnStep
    DEFINE PANEL_SLOT_HEIGHT FILEPICK_ROW_STEP
    INCLUDE "../common/panel-slot.inc"

drawRow:
    push bc
    push af
    call pickSlotPosition
    ld a,(textX)
    add a,d
    ld d,a
    ld a,(frameTop)
    add a,e
    ld e,a
    ex de,hl
    IFDEF PICK_GFX
    ld (gfxCursor),hl
    ELSE
    call mx_setCursorPos
    ENDIF
    ld hl,column
    ld b,13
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
    push de
    ld de,FILE_INFO.attrib
    add hl,de
    ld a,(hl)
    and 010h
    pop de
    jp z,.file
    ld a,'/'
    ld (de),a
    inc de
.file:
    ld a,' '
    ld (de),a
    inc hl
    inc hl
    inc hl
    inc hl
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
    call pathSource
    call pathWindow
printPath:
    call pathBaseline
    ld l,a
    ld a,(textX)
    ld h,a
    ld a,0B1h
    IFNDEF PICK_RF_ONLY
    call textAt
    ld a,(editing)
    or a
    ret z
    call typedEnd
    jp drawCaret

    ELSE
    jp textAt
    ENDIF
    IFNDEF PICK_RF_ONLY
pathSource:
    ld a,(editing)
    or a
    ld de,typed
    ret nz
    ELSE
pathSource:
    ENDIF
    call buildPath
    ld de,fullPath
    ret nc
    ld de,longPath
    ret

; Показывать правый край пути. DE — строка, результат — поле шириной pathCells.
PATH_CELLS = FILEPICK_WIDTH*2-2    ; Ёмкость рабочего буфера строки.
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
    push hl
    ld hl,frameHeight
    ld a,(frameTop)
    add a,(hl)
    sub 15                      ; Строка пути под нижней линией таблицы.
    pop hl
    ret

textAt:
    call panelColor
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
insertTitle: DB "Insert File",0
openTitle:  DB "Open File",0
saveTitle:  DB "Save File",0
driveError: DB "Drive not ready",0
longPath:   DB "Path too long",0
