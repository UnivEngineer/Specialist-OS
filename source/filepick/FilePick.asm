    INCLUDE "../common/system.inc"
    INCLUDE "../../sdk/asm/abi/filepick.inc"
    INCLUDE "../../sdk/asm/abi/ui-gfx.inc"
    INCLUDE "../../sdk/asm/lib/ui.inc"
    INCLUDE "../common/panel-view-abi.inc"
    IFNDEF PICK_RESIDENT
    INCLUDE "../mem/abi.inc"
    INCLUDE "banked/transport-imports.inc"
    ENDIF
    IFNDEF PICK_GFX
    IFNDEF PICK_RF_ONLY
    DEFINE PICK_LITE
    ENDIF
    ENDIF
    IFDEF PICK_RF_ONLY
PICK_BYTES     = FILEPICK_RF_WIDTH
PICK_HEIGHT    = FILEPICK_RF_HEIGHT
PICK_LINES     = FILEPICK_RF_LINES
PICK_TABLE_Y   = 18
PICK_PATH_END  = 25
PICK_TITLE_Y   = 13
PICK_BTN_END   = 9
PICK_ROW_STEP  = FILEPICK_RF_ROW_STEP
    ELSE
PICK_BYTES     = FILEPICK_WIDTH_6
    IFDEF PICK_LITE
PICK_LINES     = FILEPICK_RF_LINES
PICK_HEIGHT    = FILEPICK_HEIGHT_ONE_ROW-(FILEPICK_LINES-PICK_LINES)*FILEPICK_ROW_STEP
    ELSE
PICK_LINES     = FILEPICK_LINES
PICK_HEIGHT    = FILEPICK_HEIGHT_ONE_ROW
    ENDIF
PICK_TABLE_Y   = FILEPICK_TABLE_Y
PICK_TITLE_Y   = FILEPICK_BASELINE
PICK_BTN_END   = FILEPICK_BUTTON_END
PICK_ROW_STEP  = FILEPICK_ROW_STEP
    ENDIF
PICK_TABLE_HEIGHT = PICK_LINES*PICK_ROW_STEP
PICK_BODY_HEIGHT  = PICK_TABLE_HEIGHT+FILEPICK_PATH_BODY_HEIGHT
PICK_LEFT_BYTE    = (48-PICK_BYTES)/2
PICK_LEFT         = PICK_LEFT_BYTE*8
PICK_Y            = (256-PICK_HEIGHT)/2
PICK_VIDEO        = 09000h+PICK_LEFT_BYTE*256+PICK_Y
    IFNDEF PICK_RESIDENT
    ORG 0
    RELOCATE_START
    ENDIF
;----------------------------------------------------------------------------
; MXOS. Модальный выбор существующего файла. Контракт — abi/filepick.inc.
; PICKGFX исполняется в EXEC, компактные варианты — в DOS.
; Каталоги, диск и курсор клиента восстанавливаются.
;----------------------------------------------------------------------------
entry:
    IFDEF PICK_GFX
    cp FILEPICK_GFX_RESUME
    jp z,gfxResume
    cp FILEPICK_QUERY
    jp z,geometry
    jp gfxStart
pickEntry:
    ENDIF
    push af
    and FILEPICK_GRAY
    ld (grayPanel),a
    pop af
    and 07Fh
    cp FILEPICK_QUERY
    jp z,geometry
    IFNDEF PICK_RF_ONLY
    cp FILEPICK_RF_OPEN
    jp z,.bad
    ENDIF
    IFDEF PICK_RF_ONLY
    cp FILEPICK_RF_OPEN
    jp z,.open
    cp FILEPICK_RF_SAVE
    jp z,.open
    ELSE
    cp FILEPICK_INSERT+1
    jp c,.open
    ENDIF
.bad:
    ld a,DOS_ERR_ARGUMENT
    scf
    ret
.open:
    ld (manual),a
    ld a,c
    ld (oldColor),a
    ld a,b
    ld (outCopy+3),a
    ld (outCopy+4),hl
    IFDEF PICK_GFX
    push bc
    push hl
    push de
    call mx_memInfo
    ld (pickBank),a
    ld (outCopy+MEM_COPY_REQUEST.sourceBank),a
    ld (seedCopy+MEM_COPY_REQUEST.destinationBank),a
    pop de
    pop hl
    pop bc
    ENDIF
    IFNDEF PICK_RF_ONLY
    ld (seedCopy+1),hl
    ld a,b
    ld (seedCopy),a
    ENDIF
    IFNDEF PICK_RF_ONLY
    ex de,hl
    ld (underlay),hl
    ld a,h
    or l
    jp z,.buffersReady
    ld de,APP_MEMORY_END-FILEPICK_WIDTH*PICK_HEIGHT
    ex de,hl
    call compare16
    ld a,DOS_ERR_ARGUMENT
    ret c
.buffersReady:
    ENDIF
    xor a
    ld (editing),a
    ld (typed),a
    ld (pickFocus),a
    ld (pickDraftFromSelection),a
    IFNDEF PICK_RF_ONLY
    ld a,(manual)
    cp FILEPICK_SAVE
    jp nz,.cursor
    ld hl,seedCopy
    call mx_memcpyFar
    ret c
    xor a
    ld (typed+MAX_PATH-1),a
    ld a,(typed)
    or a
    jp z,.cursor
    ld a,PICK_FOCUS_PATH
    ld (pickFocus),a
.cursor:
    ENDIF
    call mx_getCursorPos
    ld (oldCursor),hl
    ld b,0
    ld hl,bios_upper.cursorCfg
    ld a,MEM_OP_GET8
    call mx_memory
    ld a,e
    ld (oldCfg),a
    ld hl,mx_vars.inverse
    ld a,MEM_OP_GET16
    call mx_memory
    ex de,hl
    ld (oldInverse),hl
    ld hl,FONT_ENGINE_HEADER+5
    ld a,MEM_OP_GET8
    call mx_memory
    ld a,e
    rrca
    ld (fontStep),a
    IFNDEF PICK_RF_ONLY
    call pickInitLayout
    ENDIF
    ld a,(fontStep)
    ld e,a
    ld d,0
    ld hl,cellCounts-2
    add hl,de
    ld a,(hl)
    ld (pathCells),a
    IFDEF PICK_RF_ONLY
    ld a,PICK_LEFT_BYTE*4+4
    ELSE
    ld a,(pickVideo+1)
    sub high MX_SCREEN_BASE
    add a,a
    add a,a
    add a,4                     ; Один байт между внешней рамкой и именами.
    ENDIF
    ld (textX),a
    ld a,PICK_LINES
    ld (visibleLines),a
    IFDEF PICK_RF_ONLY
    ld a,e
    cp 4
    ld a,PICK_LINES*2
    ld d,PICK_BYTES*2
    jp z,.rfColumns
    ld a,PICK_LINES*FILEPICK_RF_COLUMNS
    ld d,PICK_BYTES*4/FILEPICK_RF_COLUMNS
.rfColumns:
    ld (pageSize),a
    ld a,d
    ld (columnStep),a
    ENDIF
    ld e,0
    MXOS_CALL_REGS MXOS_DOS_FILE_GET_SET_DRIVE
    ld (oldDrive),a
    ld (drive),a
    call getDirectory
    ret c
    ex de,hl
    ld (originalDir),hl
    IFNDEF PICK_RF_ONLY
    ld a,(pickFocus)
    or a
    jp z,.sortContext
    call pickSeedDirectory
    call initPathEditor
.sortContext:
    ENDIF
    IFNDEF PICK_RESIDENT
    ld de,NC_BANK_KEY
    ld a,RESIDENT_FIND
    MXOS_CALL_REGS MXOS_DOS_RESIDENT
    ld (ncHandle),hl
    ld a,c
    ld (ncPage),a
    ENDIF
    xor a
    ld (driveListActive),a
    ld (paintedRows),a
    ld (pickViewHistory),a
    ld (notice),a
    ld (keyResult),a
    IFDEF PICK_GFX
    ld (gfxUsed),a
    ld (gfxError),a
    ENDIF
    call pickDefaultSort
    ld (sortMode),a
    call resetPage
    call loadPage
    jp c,pickOpenFailed
    IFNDEF PICK_RF_ONLY
    xor a
    call copyScreen
    jp c,pickOpenFailed
    ENDIF
    ld b,0
    ld de,0080h                  ; Скрыть мигающий курсор BIOS на время диалога.
    ld hl,bios_upper.cursorCfg
    ld a,MEM_OP_PUT8
    call mx_memory
    ld e,0
    ld hl,mx_vars.inverse
    ld a,MEM_OP_PUT16
    call mx_memory
    call drawFrame
    call drawPage
    call keys
    push af
    call pickRestoreContext
    ld a,(oldColor)
    ld (IO_COLOR),a
    IFDEF PICK_GFX
    ; После отказа исполнителя отбросить остаток кадра и вернуть снимок.
    xor a
    ld (gfxUsed),a
    ld (gfxError),a
    ENDIF
    IFDEF PICK_RF_ONLY
    call rfClearFrame
    ELSE
    ld a,1
    call copyScreen
    ENDIF
    jp nc,.restoreCursor
    pop hl
    push af
.restoreCursor:
    ld b,0
    ld hl,(oldInverse)
    ex de,hl
    ld hl,mx_vars.inverse
    ld a,MEM_OP_PUT16
    call mx_memory
    ld a,(oldCfg)
    ld e,a
    ld hl,bios_upper.cursorCfg
    ld a,MEM_OP_PUT8
    call mx_memory
    ld hl,(oldCursor)
    call mx_setCursorPos
    ld a,(keyResult)
    ld c,a
    pop af
    ret
pickOpenFailed:
    push af
    call pickRestoreContext
    pop af
    ret
pickRestoreContext:
    call restoreDirectory
    ld a,(oldDrive)
    jp selectDrive

geometry:
    IFDEF PICK_RF_ONLY
    ld hl,PICK_VIDEO
    ld bc,PICK_BYTES*256+PICK_HEIGHT
    ld de,0
    ELSE
    IFDEF PICK_LITE
    ld hl,09000h+FILEPICK_X_BYTE*256+(256-PICK_HEIGHT)/2
    ld bc,FILEPICK_WIDTH*256+PICK_HEIGHT
    ld de,FILEPICK_WIDTH*PICK_HEIGHT
    ELSE
    ld hl,FILEPICK_VIDEO
    ld bc,FILEPICK_WIDTH*256+FILEPICK_HEIGHT
    ld de,FILEPICK_PIXELS
    ENDIF
    ENDIF
    xor a
    ret

;----------------------------------------------------------------------------
; MXOS. Цикл выбора. Вход: страница выведена. Выход: как у entry.
;----------------------------------------------------------------------------
pickReadKey:
    IFDEF PICK_GFX
    call gfxFlush
    ld a,(gfxError)
    or a
    scf
    ret nz
    ld a,FILEPICK_GFX_KEY
    jp gfxSuspend
    ELSE
    MXOS_CALL_REGS MXOS_BIOS_GETCH
    or a
    ret
    ENDIF

keys:
    call pickReadKey
    ret c
    cp 01Fh                     ; СТР на клавиатуре Специалиста.
    jp z,.cancel
    cp 01Bh
    jp z,.cancel
    or a                        ; F1 = 00h, в том числе при вводе пути.
    jp z,.cycleSort
    cp 9
    jp z,.input
    IFNDEF PICK_RF_ONLY
    ld c,a
    ld a,(pickFocus)
    or a
    jp z,.browse
    dec a
    ld a,c
    jp z,editPathKey
    jp pickButtonsKey
.browse:
    ld a,c
    cp 07Fh
    jp z,editPathShortcut
    ELSE
    ld c,a
    ld a,(pickFocus)
    or a
    ld a,c
    jp nz,editPathKey
    cp 07Fh
    jp z,.backPath
    ENDIF
    cp 0Dh
    jp z,.enter
    ld e,a
    ld hl,(total)
    ld a,h
    or l
    jp z,.otherKey
    dec hl
    ld d,l
    ld hl,(offset)
    ld a,(choice)
    add a,l
    ld c,a
    ld a,(visibleLines)
    ld b,a
    ld a,e
    call panelViewKey
    jp c,.navigate
.otherKey:
    ld a,e
    cp 2
    jp z,.name
    cp 3
    jp z,.ext
    cp 4
    jp z,.disk
    ld c,a
    cp ' '
    jp c,keys
    IFNDEF PICK_RF_ONLY
    jp editPathShortcut
.input:
    jp toggleFocus
    ELSE
    ld a,(manual)
    cp FILEPICK_RF_SAVE
    ld a,c
    jp z,editPathShortcut
    jp .passKey
.input:
    ld a,(manual)
    cp FILEPICK_RF_SAVE
    jp z,toggleFocus
    jp .manualPath
.passKey:
    ld a,c
    ld (keyResult),a
.manualPath:
    ld a,2
    or a
    ret
    ENDIF
    IFDEF PICK_RF_ONLY
.backPath:
    ld a,(manual)
    cp FILEPICK_RF_SAVE
    ld a,07Fh
    jp z,editPathShortcut
    call buildPath
    jp c,.manualPath
    call returnPath
    ret c
    ld c,07Fh
    jp .passKey
    ENDIF
.cancel:
    xor a
    ret
.cycleSort:
    ld a,(sortMode)
    inc a
    cp 3
    jp c,.sort
    xor a
    jp .sort
.name:
    ld a,1
    jp .sort
.ext:
    ld a,2
    jp .sort
.disk:
    xor a
.sort:
    ld (sortMode),a
    call resetSelection
    jp .page
.reload:
    xor a
    ld (editing),a
    call pickChangedPage
    jp .loaded
.page:
    call loadPage
.loaded:
    ret c
    ld a,(choice)
    ld b,a
    ld a,(rows)
    or a
    jp z,.paint
    cp b
    jp c,.clamp
    jp nz,.paint
.clamp:
    dec a
    ld (choice),a
.paint:
    call refreshPage
    jp keys
.drive:
    ; При переходе между томами сначала вернуть рабочий каталог исходного.
    call selected
    ld a,(hl)
    sub 'A'
    push af
    call restoreDirectory
    pop bc
    ld a,b
    call panelRootOpenDrive
    jp c,.driveFailed
    ex de,hl
    ld (originalDir),hl
    ld e,0
    MXOS_CALL_REGS MXOS_DOS_FILE_GET_SET_DRIVE
    ld (drive),a
    xor a
    ld (driveListActive),a
    ld (pickViewHistory),a
    call resetPage
    call loadPage
    jp nc,.paint
    ; Съёмный носитель может отсутствовать и при зарегистрированном драйвере.
    ld a,1
    ld (driveListActive),a
    call loadPage
    ret c
    call refreshPage
.driveFailed:
    ld a,(drive)
    call selectDrive
    ld hl,driveError
    call showNotice
    jp keys
.repaint:
    call drawPath
    call restoreTitle
    jp keys
.enter:
    ld a,(rows)
    or a
    jp z,keys
    ld a,(driveListActive)
    or a
    jp nz,.drive
    ld a,(hasParent)
    or a
    jp z,.record
    ld a,(choice)
    or a
    jp nz,.record
    inc a
    ld (driveListActive),a
    jp .reload
.record:
    call selected
    ld de,FILE_INFO.attrib
    add hl,de
    ld a,(hl)
    and 010h
    jp z,.file
    call selected
    ld de,leaf
    call compactName
    ld hl,leaf
    ld a,DIR_OP_CHDIR
    MXOS_CALL_REGS MXOS_DOS_DIRECTORY
    ret c
    jp .reload
.file:
    call buildPath
    jp c,inputError
    IFNDEF PICK_RF_ONLY
    push hl
    ld a,(manual)
    cp FILEPICK_SAVE
    jp nz,.accept
    call confirmReplace
    jp c,.declined
.accept:
    pop hl
    ENDIF
    jp returnPath
    IFNDEF PICK_RF_ONLY
.declined:
    pop hl
    jp inputError
    ENDIF
.navigate:
    cp c
    jp z,keys
    ld l,a
    ld h,0
    push de                     ; Клавиша нужна для прямого перехода к краю.
    ex de,hl
    ld hl,(offset)
    ex de,hl
    ld a,(pageSize)
    ld b,a
    call panelViewReveal
    pop bc                      ; E исходной пары — клавиша.
    ld b,c
    ld c,a
    ld a,l
    sub e
    jp z,.samePage
    ld a,b
    cp 0Ch
    jp z,.firstPage
    cp 0Ah
    jp z,.lastPage
    ld a,l
    sub e
    jp c,.backShift
.forwardShift:
    ld b,1
    ld de,-1
    jp .shift
.backShift:
    cpl
    inc a
    ld b,2
    ld de,0
.shift:
    IFDEF PICK_GFX
    call prepareBitmapScroll
    ENDIF
    ld (offset),hl
    push bc
    ld h,0
    ld l,a
    dec b
    jp z,.anchor
    ld b,a
    ld a,(pageSize)
    sub b
    ld l,a
.anchor:
    add hl,de
    ld a,l
    call rowAt
    ld de,anchor
    call copyRecord
    pop bc
    ld a,c
    ld (choice),a
    ld a,b
    ld (direction),a
    jp .page
.lastPage:
    ld a,3                      ; Отобрать последние имена без граничной записи.
    jp .edgePage
.firstPage:
    xor a
.edgePage:
    ld (direction),a
    ld (offset),hl
    ld a,c
    ld (choice),a
    xor a
    ld (editing),a
    jp .page
.samePage:
    ld a,c
    push af
    xor a
    ld (editing),a
    ld a,(choice)
    ld b,0
    call drawRow
    pop af
    ld (choice),a
    ld b,1
    call drawRow
    call drawPath
    jp keys

returnPath:
    ld (outCopy+6),hl
    ld hl,outCopy
    call mx_memcpyFar
    ret c
    ld a,1
    or a
    ret
resetPage:
    ld a,1
    ld (directoryDirty),a
    ld a,NC_PICK_NEW_DIR
    ld (cacheRequest),a
resetSelection:
    xor a
    ld (choice),a
    ld (direction),a
    IFDEF PICK_GFX
    ld (pickScrollRows),a
    ENDIF
    ld hl,0
    ld (offset),hl
    ret
getDirectory:
    ld a,DIR_OP_GET
    MXOS_CALL_REGS MXOS_DOS_DIRECTORY
    ret
restoreDirectory:
    ld hl,(originalDir)
    ex de,hl
    ld a,DIR_OP_SET
    MXOS_CALL_REGS MXOS_DOS_DIRECTORY
    ret
selectDrive:
    ld e,1
    MXOS_CALL_REGS MXOS_DOS_FILE_SELECT_DRIVE
    ret
compare16:
    ld a,h
    cp d
    ret nz
    ld a,l
    cp e
    ret
selected:
    ld a,(choice)
rowAt:
    ld l,a
    ld a,(hasParent)
    ld de,pageRows
    jp panelRootRow
copyRecord:
    ld b,FILE_INFO
.copy:
    ld a,(hl)
    ld (de),a
    inc hl
    inc de
    dec b
    jp nz,.copy
    ret

    INCLUDE "input.inc"
    INCLUDE "catalog.inc"
    INCLUDE "parent.inc"
    IFDEF PICK_RESIDENT
pickDefaultSort = @ncPickDefault
    ELSE
    INCLUDE "default-sort.inc"
    ENDIF
    INCLUDE "screen.inc"
    IFDEF PICK_GFX
    INCLUDE "gfx.inc"
    ENDIF
    IFDEF PICK_RESIDENT
compactName = @compactName
panelViewSlotPosition = @panelViewSlotPosition
panelViewSlotAt = @panelViewSlotAt
panelDirectoryChange = @panelDirectoryChange
panelEntryMatches = @panelEntryMatches
panelViewKey = @panelViewKey
panelViewReveal = @panelViewReveal
panelViewScroll = @panelViewScroll
    ELSE
    INCLUDE "../common/panel-parent.inc"
    INCLUDE "../common/compactName.inc"
    IFDEF PICK_GFX
    DEFINE PANEL_VIEW_SCROLL
    ENDIF
    INCLUDE "../common/panel-view.inc"
    ENDIF

outCopy:     MEM_COPY_REQUEST 1,fullPath,0,0,0
    IFNDEF PICK_RF_ONLY
seedCopy:    MEM_COPY_REQUEST 0,0,1,typed,MAX_PATH
    ENDIF
    IFNDEF PICK_GFX
    IFDEF PICK_RF_ONLY
brush:       MEM_COPY_REQUEST 1,column,0,0,PICK_HEIGHT
    ELSE
capture:     MEM_COPY_REQUEST 0,0,0,0,PICK_HEIGHT
restore:     MEM_COPY_REQUEST 0,0,0,0,PICK_HEIGHT
    ENDIF
    ENDIF
    IFNDEF PICK_RESIDENT
ncHandle:    DW 0
ncPage:      DB 0
    ENDIF
pickBank:    DB DOS_BANK_PAGE
directoryDirty: DB 0
cacheRequest: DB 0             ; Новый каталог, готовый слот (0) или потоковый обход (FFh).
oldCursor:   DW 0
oldInverse:  DW 0
    IFNDEF PICK_RF_ONLY
underlay:    DW 0
    ENDIF
originalDir: DW 0
offset:      DW 0
total:       DW 0
manual:      DB 0
oldColor:    DB 0
grayPanel:   DB 0
frameHeight: DB PICK_HEIGHT
visibleLines: DB 0
oldCfg:      DB 0
oldDrive:    DB 0
drive:       DB 0
keyResult:   DB 0
sortMode:    DB 0
direction:   DB 0
driveListActive: DB 0
hasParent:       DB 0
choice:      DB 0
fontStep:    DB 0
textX:       DB 0
pathCells:   DB 0
    IFDEF PICK_RF_ONLY
cellCounts:  DB (PICK_BYTES-2)*8/4,(PICK_BYTES-2)*8/6,PICK_BYTES-2
    ELSE
cellCounts:  DB FILEPICK_WIDTH_4*2-4,(FILEPICK_WIDTH_6-2)*8/6,FILEPICK_WIDTH_8-2
    ENDIF
columnStep:  DB PICK_BYTES*2
frameTop:    DB PICK_Y
pageSize:    DB 0
rows:        DB 0
bodyEnd:
    IFDEF PICK_RESIDENT
pageRows = @NC_END
    ELSE
pageRows = bodyEnd
    ENDIF
    IFDEF PICK_RF_ONLY
anchor   = pageRows+FILEPICK_RF_COLUMNS*FILEPICK_RF_LINES*FILE_INFO+1
    ELSE
    IFDEF PICK_LITE
anchor   = pageRows+2*PICK_LINES*FILE_INFO+1
    ELSE
anchor   = pageRows+FILEPICK_ROWS*FILE_INFO+1
    ENDIF
    ENDIF
batch    = anchor+FILE_INFO
fullPath = batch+BATCH_ROWS*FILE_INFO+1
cfgTokenText = fullPath
dirPath  = fullPath+MAX_PATH
leaf     = dirPath+MAX_PATH
pickViewHistory = leaf+16
pickParentTop   = pickViewHistory+1+MAX_PATH/2
typed    = pickParentTop+1
    IFDEF PICK_GFX
column   = typed+MAX_PATH
; Перечисление каталога и вывод чередуются. Перед чтением клавиши
; очередь сбрасывается, следующая страница снова может занять batch.
gfxPacket = batch
    ASSERT GFX_PICK_PACKET_SIZE <= BATCH_ROWS*FILE_INFO
pickCopySource = column+PICK_TABLE_HEIGHT
pickCopyDest   = pickCopySource+2
pickCopyWidth  = pickCopyDest+2
pickCopyHeight = pickCopyWidth+1
pickCopyColors = pickCopyHeight+1
    IFDEF PICK_RESIDENT
pickSavedLineEdit = pickCopyColors+PICK_LINES
pickSavedModal    = pickSavedLineEdit+@lineEditStateEnd-@lineEditOrigin
gfxStack         = pickSavedModal+@uiModalStateEnd-@uiModalFocusIndex
    ELSE
gfxStack  = pickCopyColors+PICK_LINES
    ENDIF
gfxStackTop = gfxStack+512      ; Верх частного стека формы в EXEC.
pickBuffersEnd = gfxStackTop
    ELSE
; После перечисления FAT автономная форма использует batch для растра и текста.
column    = batch
    IFDEF PICK_RF_ONLY
    ASSERT FILEPICK_RF_HEIGHT <= BATCH_ROWS*FILE_INFO
    ELSE
    ASSERT FILEPICK_HEIGHT <= BATCH_ROWS*FILE_INFO
    ENDIF
pickBuffersEnd = typed+MAX_PATH
    ENDIF
shortName    = pickBuffersEnd
pickInputEnd = shortName+11
    IFDEF PICK_RESIDENT
workEnd = pickInputEnd
    ELSE
ncRegs  = pickInputEnd
workEnd = ncRegs+MX_REGS
    ENDIF
    IFNDEF PICK_RESIDENT
    RELOCATE_END
    IFDEF PICK_GFX
IMAGE_FLAGS      = IMAGE_FLAG_BANK
    ELSE
IMAGE_FLAGS      = IMAGE_FLAG_DRIVER
    ENDIF
IMAGE_MEM_BEGIN  = 0
IMAGE_MEM_END    = workEnd-entry
IMAGE_BODY_SIZE  = bodyEnd-entry
IMAGE_BSS_SIZE   = workEnd-bodyEnd
IMAGE_RELOC_KIND = 0
IMAGE_ALIGN_LOG2 = 0
    RELOCATE_TABLE entry
    END
    ENDIF
