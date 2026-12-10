    INCLUDE "../common/system.inc"
    INCLUDE "bios-imports.inc"

;----------------------------------------------------------------------------
; MXOS. Выбрать путь в RFPICK и передать его в RFBLOCK.
; Вход: A=0 (чтение) или 1 (запись), BC=последний доступный байт,
;   HL/DE=границы записи включительно. CtrlRF находится в MAIN, DLL в DOS.
; Выход: CF=0, A=0 при отмене или A=1 и HL/DE=границы блока при успехе.
;   При системной ошибке CF=1 и A=код DOS. BC и остальные флаги рабочие.
;----------------------------------------------------------------------------
    ORG 0
    RELOCATE_START
rfImage:
    ld (saving),a
    ld (first),hl
    ex de,hl
    ld (last),hl
    ld h,b
    ld l,c
    ld (limit),hl
    xor a
    ld (path),a
    ld (key),a
    ld a,(saving)
    or a
    jp nz,.pick
    ld hl,0
    ld (first),hl
.pick:
    ld hl,biosRunWorkspace+MX_REGS+32
    ld b,0
    ld a,MEM_OP_GET8
    call mx_memory
    ld c,e
    ld b,1
    ld hl,path
    ld de,0
    ld a,(saving)
    or a
    ld a,FILEPICK_RF_OPEN
    jp z,.call
    ld a,FILEPICK_RF_SAVE
.call:
    call filePick
    jp c,.block
    or a
    ret z
    cp 2
    jp nz,.selected
    ld a,c
    ld (key),a
    jp .block
.selected:
    ld a,(saving)
    or a
    jp z,.block
    ld a,0Dh                     ; Готовый путь. Начать запись или запросить замену.
    ld (key),a
.block:
    ld hl,first
    ld (fpRegs),hl
    ld a,(key)
    ld (fpRegs+4),a
    ld a,(saving)
    ld (fpRegs+7),a
    ld hl,blockModule
    ld a,MODULE_TARGET_DOS
    jp filePickCall

    DEFINE FILEPICK_RF_CLIENT
    INCLUDE "../../sdk/asm/lib/filepick.inc"

blockModule: DB BOOT_VOLUME_LETTER,":/DOS/RFBLOCK.DLL",0
saving: DB 0
key:    DB 0
first:  DW 0
last:   DW 0
limit:  DW 0
rfEnd:
path      = rfEnd
rfWorkEnd = path+MAX_PATH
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
