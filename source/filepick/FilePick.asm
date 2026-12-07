    INCLUDE "../common/system.inc"
    INCLUDE "../../sdk/asm/abi/filepick.inc"
    INCLUDE "../../sdk/asm/abi/ui-gfx.inc"
    ORG 0
    RELOCATE_START
;----------------------------------------------------------------------------
; MXOS. Модальный выбор существующего файла. Контракт — abi/filepick.inc.
; Весь код в банке DOS. Каталоги, диск и курсор клиента восстанавливаются.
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
    IFDEF PICK_GFX
    cp FILEPICK_RF_OPEN
    jp z,gfxBadRequest
    ENDIF
    IFDEF PICK_RF_ONLY
    cp FILEPICK_RF_OPEN
    jp z,.open
    ELSE
    cp FILEPICK_INSERT+1
    jp c,.open
    ENDIF
    ld a,DOS_ERR_ARGUMENT
    scf
    ret
.open:
    ld (manual),a
    IFNDEF PICK_GFX
    cp FILEPICK_RF_OPEN
    ld a,0
    jp nz,.backupBank
    inc a                     ; Подложка переходника RAMFOS находится в его DLL в DOS.
.backupBank:
    push bc
    ld b,a
    ld a,FILEPICK_HEIGHT
    dec b
    jp nz,.height
    ld a,FILEPICK_RF_HEIGHT
.height:
    ld (frameHeight),a
    ld (capture+6),a
    ld (restore+6),a
    ld (brush+6),a
    ; Обе формы центрированы. BIOS принимает X/2 и нижнюю линию глифа.
    rrca
    cpl
    add a,129
    ld (frameTop),a
    inc b
    ld a,b
    pop bc
    ld (capture+3),a
    ld (restore),a
    ENDIF
    ld a,c
    ld (oldColor),a
    ld a,b
    ld (outCopy+3),a
    ld (outCopy+4),hl
    IFNDEF PICK_RF_ONLY
    ld (seedCopy+1),hl
    ld a,b
    ld (seedCopy),a
    ENDIF
    ex de,hl
    ld (underlay),hl
    ld a,h
    or l
    jp z,.buffersReady
    ld de,APP_MEMORY_END-FILEPICK_PIXELS
    IFNDEF PICK_GFX
    ld a,(capture+3)
    or a
    jp z,.checkBackup
    ld de,MEM_DATA_LIMIT-FILEPICK_RF_PIXELS
.checkBackup:
    ENDIF
    ex de,hl
    call compare16
    ld a,DOS_ERR_ARGUMENT
    ret c
.buffersReady:
    IFNDEF PICK_RF_ONLY
    xor a
    ld (editing),a
    ld (typed),a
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
    ld a,1
    ld (editing),a
    ld (replaceSeed),a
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
    ld e,a
    ld d,0
    ld hl,cellCounts-2
    add hl,de
    ld a,(hl)
    ld (pathCells),a
    ld a,e
    cp 4
    jp z,.textInset
    add a,a
.textInset:
    add a,FILEPICK_X_BYTE*4
    ld (textX),a
    ld a,(frameHeight)
    cp FILEPICK_RF_HEIGHT
    ld a,FILEPICK_LINES
    jp nz,.layout
    ld a,FILEPICK_RF_LINES
.layout:
    ld (visibleLines),a
    add a,a
    ld (pageSize),a
    ld e,0
    MXOS_CALL_REGS MXOS_DOS_FILE_GET_SET_DRIVE
    ld (oldDrive),a
    ld (drive),a
    call getDirectory
    ret c
    ex de,hl
    ld (originalDir),hl
    ld de,NC_BANK_KEY
    ld a,RESIDENT_FIND
    MXOS_CALL_REGS MXOS_DOS_RESIDENT
    ld (ncHandle),hl
    xor a
    ld (driveListActive),a
    ld (paintedRows),a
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
    ret c
    xor a
    call copyScreen
    ret c
    ld b,0
    ld de,0
    ld hl,bios_upper.cursorCfg
    ld a,MEM_OP_PUT8
    call mx_memory
    ld hl,mx_vars.inverse
    ld a,MEM_OP_PUT16
    call mx_memory
    IFNDEF PICK_GFX
    ; Исторический GETCH запускает BIOS beep и меняет режим каналов ВИ53.
    ld a,TIMER_QUERY
    MXOS_CALL_REGS MXOS_DOS_TIMER
    ld (timerBusy),a
    ENDIF
    call drawFrame
    call drawPage
    call keys
    push af
    call restoreDirectory
    ld a,(oldDrive)
    call selectDrive
    ld a,(oldColor)
    ld (IO_COLOR),a
    IFDEF PICK_GFX
    ; После отказа исполнителя отбросить остаток кадра и вернуть снимок.
    xor a
    ld (gfxUsed),a
    ld (gfxError),a
    ENDIF
    ld a,1
    call copyScreen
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
geometry:
    IFDEF PICK_RF_ONLY
    ld hl,FILEPICK_VIDEO+(FILEPICK_HEIGHT-FILEPICK_RF_HEIGHT)/2
    ld bc,FILEPICK_WIDTH*256+FILEPICK_RF_HEIGHT
    ld de,FILEPICK_RF_PIXELS
    ELSE
    ld hl,FILEPICK_VIDEO
    ld bc,FILEPICK_WIDTH*256+FILEPICK_HEIGHT
    ld de,FILEPICK_PIXELS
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
    ld a,(timerBusy)
    or a
    jp nz,.private
    MXOS_CALL_REGS MXOS_BIOS_GETCH
    or a
    ret
.private:
    ld hl,pickKeyState
    call io_bankGetCh
    or a
    ret
timerBusy: DB 0
pickKeyState: IO_KEY_STATE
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
    ld a,(editing)
    or a
    ld a,c
    jp z,.browse
    cp 0Dh
    jp z,acceptTyped
    cp 8
    jp z,editBack
    cp 07Fh
    jp z,editBack
    cp ' '
    jp nc,editAppend
    xor a
    ld (editing),a
    ld a,c
.browse:
    cp 07Fh
    jp z,editSelectedBack
    ELSE
    cp 07Fh
    jp z,.backPath
    ENDIF
    cp 0Dh
    jp z,.enter
    cp 019h
    jp z,.prev
    cp 01Ah
    jp z,.next
    cp 018h
    jp z,.right
    cp 8
    jp z,.left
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
    ld a,(manual)
    cp FILEPICK_RF_OPEN
    jp z,.pass
    xor a
    ld (typed),a
    inc a
    ld (replaceSeed),a
    ld (editing),a
    ld a,c
    jp editAppend
.input:
    ld c,a
    ld a,(manual)
    cp FILEPICK_RF_OPEN
    jp nz,toggleInput
    jp .empty
.pass:
    ELSE
.input:
    cp 9
    jp z,.empty
    ENDIF
.passKey:
    ld a,c
    ld (keyResult),a
.empty:
    ld a,2
    or a
    ret
    IFDEF PICK_RF_ONLY
.backPath:
    call buildPath
    jp c,.empty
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
    ld a,1                      ; Заголовок рисуется после чтения каталога в batch.
    ld (notice),a
.reload:
    call resetPage
.page:
    call loadPage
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
.left:
    ld a,(visibleLines)
    ld b,a
    jp .back
.prev:
    ld b,1
.back:
    ld a,(choice)
    sub b
    jp nc,.move
    cpl
    inc a
    ld c,a                      ; Сколько строк требуется открыть сверху.
    ld hl,(offset)
    ld a,h
    or a
    jp nz,.backShift
    ld a,l
    cp c
    jp nc,.backShift
    ld c,a
.backShift:
    ld a,c
    or a
    jp z,.move
    xor a
    ld (choice),a
    ld e,c
    ld d,0
    ld a,l
    sub e
    ld l,a
    ld a,h
    sbc a,d
    ld h,a
    ld (offset),hl
    ld a,(pageSize)
    sub c                       ; Первый исключённый элемент справа.
    call rowAt
    ld de,anchor
    call copyRecord
    ld a,2
    ld (direction),a
    jp .page
.right:
    ld a,(visibleLines)
    ld b,a
    jp .forward
.next:
    ld b,1
.forward:
    ld a,(choice)
    add a,b
    ld b,a
    ld a,(rows)
    or a
    jp z,keys
    cp b
    ld a,b
    jp z,.shift
    jp nc,.move
.shift:
    ld a,(rows)
    dec a
    ld c,a
    ld a,b
    sub c
    ld b,a                      ; Желаемый сдвиг окна.
    ld hl,(offset)
    ld a,(rows)
    ld e,a
    ld d,0
    add hl,de
    ex de,hl
    ld hl,(total)
    ld a,l
    sub e
    ld c,a
    ld a,h
    sbc a,d
    jp nz,.forwardShift
    ld a,c
    cp b
    jp nc,.forwardShift
    ld b,c
.forwardShift:
    ld a,(rows)
    dec a
    ld c,a
    ld a,b
    or a
    ld a,c
    jp z,.move
    ld (choice),a
    ld hl,(offset)
    ld e,b
    ld d,0
    add hl,de
    ld (offset),hl
    ld a,b
    dec a                       ; Последний исключённый элемент слева.
    call rowAt
    ld de,anchor
    call copyRecord
    ld a,1
    ld (direction),a
    jp .page
.move:
    push af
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
    ld (headerDirty),a
    xor a
    ld (choice),a
    ld (direction),a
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

    IFNDEF PICK_RF_ONLY
    INCLUDE "input.inc"
    ELSE
inputError:
    ld hl,longPath
    call showNotice
    jp keys
    ENDIF
    INCLUDE "catalog.inc"
    INCLUDE "default-sort.inc"
    INCLUDE "screen.inc"
    IFDEF PICK_GFX
    INCLUDE "gfx.inc"
    ENDIF
    INCLUDE "../nc/compactName.inc"

outCopy:     MEM_COPY_REQUEST 1,fullPath,0,0,0
    IFNDEF PICK_RF_ONLY
seedCopy:    MEM_COPY_REQUEST 0,0,1,typed,MAX_PATH
    ENDIF
    IFNDEF PICK_GFX
capture:     MEM_COPY_REQUEST 0,0,0,0,FILEPICK_HEIGHT
restore:     MEM_COPY_REQUEST 0,0,0,0,FILEPICK_HEIGHT
brush:       MEM_COPY_REQUEST 1,column,0,0,FILEPICK_HEIGHT
frameDestination = brush+4
    ENDIF
ncRegs:      MX_REGS
ncHandle:    DW 0
oldCursor:   DW 0
oldInverse:  DW 0
underlay:    DW 0
originalDir: DW 0
offset:      DW 0
total:       DW 0
manual:      DB 0
oldColor:    DB 0
grayPanel:   DB 0
frameHeight: DB FILEPICK_HEIGHT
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
cellCounts:  DB FILEPICK_WIDTH*8/4-4,FILEPICK_WIDTH*8/6-4,FILEPICK_WIDTH-2
columnStep:  DB FILEPICK_WIDTH*2
frameTop:    DB low FILEPICK_VIDEO
pageSize:    DB 0
rows:        DB 0
bodyEnd:
pageRows = bodyEnd
    IFDEF PICK_RF_ONLY
anchor   = pageRows+2*FILEPICK_RF_LINES*FILE_INFO+1
    ELSE
anchor   = pageRows+FILEPICK_ROWS*FILE_INFO+1
    ENDIF
batch    = anchor+FILE_INFO
fullPath = batch+BATCH_ROWS*FILE_INFO+1
cfgTokenText = fullPath
dirPath  = fullPath+MAX_PATH
leaf     = dirPath+MAX_PATH
typed    = leaf+16
    IFDEF PICK_GFX
column   = typed+MAX_PATH
; Перечисление каталога и вывод чередуются. Перед чтением клавиши
; очередь сбрасывается, следующая страница снова может занять batch.
gfxPacket = batch
    ASSERT GFX_PICK_PACKET_SIZE <= BATCH_ROWS*FILE_INFO
gfxStack  = column+PATH_CELLS+1
workEnd   = gfxStack+512
    ELSE
; После перечисления FAT автономная форма использует batch для растра и текста.
column    = batch
    IFDEF PICK_RF_ONLY
    ASSERT FILEPICK_RF_HEIGHT <= BATCH_ROWS*FILE_INFO
workEnd   = typed
    ELSE
    ASSERT FILEPICK_HEIGHT <= BATCH_ROWS*FILE_INFO
workEnd   = typed+MAX_PATH
    ENDIF
    ENDIF
    RELOCATE_END
IMAGE_FLAGS      = IMAGE_FLAG_DRIVER
IMAGE_MEM_BEGIN  = 0
IMAGE_MEM_END    = workEnd-entry
IMAGE_BODY_SIZE  = bodyEnd-entry
IMAGE_BSS_SIZE   = workEnd-bodyEnd
IMAGE_RELOC_KIND = 0
IMAGE_ALIGN_LOG2 = 0
    RELOCATE_TABLE entry
    END
