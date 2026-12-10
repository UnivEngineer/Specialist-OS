    INCLUDE "../common/system.inc"
    INCLUDE "bios-imports.inc"

;----------------------------------------------------------------------------
; MXOS. Принять имя/адрес при открытии или подтвердить и записать блок.
; Вход: HL указывает на first/last/limit и путь ASCIIZ в активном модуле DOS.
;   A=0/1 чтение/запись, C — первая клавиша (0 для обычного ожидания).
; Выход: CF=0, A=0 при отмене или A=1 и HL/DE=границы блока включительно.
;   BC и остальные флаги рабочие.
;----------------------------------------------------------------------------
    ORG 0
    RELOCATE_START
rfImage:
    ld (saving),a
    ld a,c
    ld (pendingKey),a
    ld de,first
    ld b,6
.copyRange:
    ld a,(hl)
    ld (de),a
    inc hl
    inc de
    dec b
    jp nz,.copyRange
    ld de,path
    ld b,0
.copyName:
    ld a,(hl)
    ld (de),a
    inc hl
    inc de
    or a
    jp z,.copied
    inc b
    jp .copyName
.copied:
    ld a,b
    ld (pathLength),a
    xor a
    ld (addrFocus),a
    ld e,0
    MXOS_CALL_REGS MXOS_DOS_FILE_GET_SET_DRIVE
    ld (startDrive),a
.form:
    call screenOpen
    call dialog
    push af
    call screenClose
    pop af
    ld hl,(last)
    ex de,hl
    ld hl,(first)
    ret

;----------------------------------------------------------------------------
; MXOS
; Ввод пути DOS и адреса загрузки в открытой форме.
; вход: экран подготовлен, path пуст, first/last/limit и saving заданы.
; выход: A=0 при отмене или 1 после передачи, CF=0. BC/DE/HL разрушены.
;----------------------------------------------------------------------------
dialog:
    call drawFields
    ld a,(pathLength)
    or a
    call nz,drawSelectedPath
    ld a,(pendingKey)
    or a
    jp nz,.dispatch
.key:
    MXOS_CALL_REGS MXOS_BIOS_GETCH
.dispatch:
    cp 01Fh
    jp z,cancel
    cp 01Bh
    jp z,cancel
    cp 0Dh
    jp z,.accept
    cp 9
    jp z,.tab
    ld c,a
    ld a,(addrFocus)
    or a
    ld a,c
    jp nz,.hex
    ld hl,pathLength
    cp 8
    jp z,.back
    cp 07Fh
    jp z,.back
    cp 020h
    jp c,.key
    cp 07Fh
    jp c,.append
    cp 0C0h                    ; Коды управляющих клавиш ниже букв КОИ-8.
    jp c,.key
.append:
    ld a,(hl)
    cp MAX_PATH-1
    jp nc,.key
    inc (hl)
    call pathAt
    ld (hl),c
    inc hl
    ld (hl),0
    call appendPathChar
    jp .edited
.back:
    ld a,(hl)
    or a
    jp z,.key
    dec (hl)
    ld a,(hl)
    call pathAt
    ld (hl),0
    call erasePathChar
    jp .edited
.tab:
    ld a,(saving)
    or a
    jp nz,.key
    ld a,(addrFocus)
    xor 1
    ld (addrFocus),a
    call drawFocus
    jp .edited
.hex:
    cp '0'
    jp c,.key
    cp '9'+1
    jp c,.digit
    and 0DFh
    sub 'A'
    cp 6
    jp nc,.key
    add a,10+'0'
.digit:
    sub '0'
    ld hl,(first)
    DUP 4
        add hl,hl
    EDUP
    or l
    ld l,a
    ld (first),hl
    ld hl,(addressDigits)
    call mx_setCursorPos
    ld hl,(first)
    call mx_printHexWord
.edited:
    ld a,(statusChanged)
    or a
    call nz,showHint
    jp .key
.accept:
    ld a,(pathLength)
    or a
    jp z,.key
    call fileTransfer
    ret nc
    cp DOS_ERR_CANCELLED
    jp z,.edited
    cp DOS_ERR_ARGUMENT
    jp nz,.dosError
    ld de,txtRange
    call statusText
    jp .key
.dosError:
    push af
    ld de,txtError
    call statusText
    pop af
    call mx_printHexByte
    jp .key

cancel:
    xor a
    ret
pathAt:
    ld e,a
    ld d,0
    ld hl,path
    add hl,de
    ret

;----------------------------------------------------------------------------
; MXOS. Открыть введённый или выбранный файл через FILEHANDLE.
; Вход: A — FILE_MODE_*, path подготовлен в DOS.
; Выход: CF=0 и заполненный handle, при отказе CF=1 и A=код DOS.
; AF/BC/DE/HL рабочие. При повторном открытии handle инициализируется заново.
;----------------------------------------------------------------------------
openPath:
    push af
    ld hl,handle
    ld b,FILE_HANDLE
    xor a
.clear:
    ld (hl),a
    inc hl
    dec b
    jp nz,.clear
    pop af
    ld (handle+FH_MODE),a
    ld hl,path
    ld (handle+FH_BUFFER),hl
    ld a,FILE_OP_OPEN_PATH
fileOp:
    ld hl,handle
    MXOS_CALL_REGS MXOS_DOS_FILEHANDLE
    ret
closeFile:
    ld a,FILE_OP_CLOSE
    jp fileOp

fileTransfer:
    ld a,(startDrive)
    ld e,1
    MXOS_CALL_REGS MXOS_DOS_FILE_GET_SET_DRIVE
    ret c
    ld a,(saving)
    or a
    jp z,.open
    ld hl,(first)
    ex de,hl
    ld hl,(last)
    ld a,h
    cp high APP_MEMORY_END
    jp nc,badRange
    call subtract
    jp c,badRange
    inc hl
    ld (left),hl
    ld a,FILE_MODE_READ
    call openPath
    jp nc,.exists
    cp DOS_ERR_NOT_FOUND
    jp nz,ioError
    jp .create
.exists:
    call closeFile
    ret c
    ld de,txtReplace
    call statusText
    MXOS_CALL_REGS MXOS_BIOS_GETCH
    cp 01Fh
    jp z,cancel
    cp 01Bh
    jp z,cancel
    and 0DFh
    cp 'Y'
    ld a,DOS_ERR_CANCELLED
    jp nz,ioError
.create:
    ld a,FILE_MODE_WRITE|FILE_MODE_CREATE|FILE_MODE_TRUNCATE
    call openPath
    ret c
    jp copyFile
.open:
    ld a,FILE_MODE_READ
    call openPath
    ret c
    ld hl,(handle+FILE_DESCRIPTOR.size+2)
    ld a,h
    or l
    jp nz,.invalid
    ld hl,(handle+FILE_DESCRIPTOR.size)
    ld (left),hl
    ld a,h
    or l
    jp z,.invalid
    dec hl
    ex de,hl
    ld hl,(first)
    add hl,de
    jp c,.invalid
    ld (last),hl
    ex de,hl
    ld hl,(limit)
    call subtract
    jp nc,copyFile
.invalid:
    call closeFile
    ret c
badRange:
    ld a,DOS_ERR_ARGUMENT
ioError:
    scf
    ret
copyFile:
    ld hl,(first)
    ld (position),hl
.next:
    ld hl,(left)
    ld de,256
    ld a,h
    or a
    jp nz,.count
    ld e,l
    ld d,h
.count:
    call subtract
    ld (left),hl
    ex de,hl
    ld (handle+FH_COUNT),hl
    ld (readBlock+MEM_COPY_REQUEST.count),hl
    ld (writeBlock+MEM_COPY_REQUEST.count),hl
    ld hl,block
    ld (handle+FH_BUFFER),hl
    ld hl,(position)
    ld (readBlock+MEM_COPY_REQUEST.destinationOffset),hl
    ld (writeBlock+MEM_COPY_REQUEST.sourceOffset),hl
    ld a,(saving)
    or a
    jp z,.read
    ld hl,writeBlock
    call mx_memcpyFar
    jp c,.abort
    ld a,FILE_OP_WRITE
    jp .io
.read:
    ld a,FILE_OP_READ
.io:
    call fileOp
    jp c,.abort
    ld hl,(handle+FH_COUNT)
    ex de,hl
    ld hl,(readBlock+MEM_COPY_REQUEST.count)
    call subtract
    ld a,h
    or l
    ld a,DOS_ERR_IO
    jp nz,.abort
    ld hl,(position)
    add hl,de
    ld (position),hl
    ld a,(saving)
    or a
    ld hl,readBlock
    call z,mx_memcpyFar
    jp c,.abort
    ld hl,(left)
    ld a,h
    or l
    jp nz,.next
    call closeFile
    ret c
    ; Публикация имени RAMFOS: восемь байт, пробел и три байта расширения.
    ld hl,copyName
    call mx_memcpyFar
    ret c
    ld hl,copyExt
    call mx_memcpyFar
    ret c
    ld a,1
    or a
    ret
.abort:
    push af
    call closeFile
    pop af
    scf
    ret
subtract:
    ld a,l
    sub e
    ld l,a
    ld a,h
    sbc a,d
    ld h,a
    ret

    INCLUDE "dialog-screen.inc"


readBlock:  MEM_COPY_REQUEST 1,block,0,0,0
writeBlock: MEM_COPY_REQUEST 0,0,1,block,0
copyName:   MEM_COPY_REQUEST 1,handle,0,biosCtrlBase+RF_CTRL_NAME,8
copyExt:    MEM_COPY_REQUEST 1,handle+8,0,biosCtrlBase+RF_CTRL_EXT,3
saving:     DB 0
startDrive: DB 0
addrFocus:  DB 0
pendingKey: DB 0
pathLength: DB 0
first:      DW 0
last:       DW 0
limit:      DW 0
position:   DW 0
left:       DW 0
rfEnd:
handle    = rfEnd
path      = handle+FILE_HANDLE
block     = path+MAX_PATH
screenBuf = block+256
rfWorkEnd = screenBuf+SCREEN_SAVE_SIZE
    RELOCATE_END
IMAGE_FLAGS      = IMAGE_FLAG_DRIVER
IMAGE_MEM_BEGIN  = 0
IMAGE_MEM_END    = rfWorkEnd-rfImage
IMAGE_BODY_SIZE  = rfEnd-rfImage
IMAGE_BSS_SIZE   = rfWorkEnd-rfEnd
IMAGE_RELOC_KIND = 0
IMAGE_ALIGN_LOG2 = 0
    RELOCATE_TABLE rfImage
    END
