    INCLUDE "../common/system.inc"
    INCLUDE "bios-imports.inc"

; Файловые диалоги из арены DOS. CtrlRF передаёт A=0 (чтение) или 1 (запись),
; BC=последний доступный байт, HL/DE=границы записи включительно.
; Результат: A=0 при отмене, A=1 и HL/DE=границы блока после успеха.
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
    jp nz,.block
    ld hl,0
    ld (first),hl
    ld hl,biosRunWorkspace+MX_REGS+32
    ld b,0
    ld a,MEM_OP_GET8
    call mx_memory
    ld c,e
    ld b,1
    ld hl,path
    ld de,screenBuf
    ld a,FILEPICK_RF_OPEN
    call filePick
    jp c,.block
    or a
    ret z
    cp 2
    jp nz,.block
    ld a,c
    ld (key),a
.block:
    ld hl,first
    ld (fpRegs),hl
    ld hl,screenBuf
    ld (fpRegs+2),hl
    ld a,(key)
    ld (fpRegs+4),a
    ld a,(saving)
    ld (fpRegs+7),a
    ld hl,blockModule
    ld a,MODULE_TARGET_DOS
    jp filePickCall

    DEFINE FILEPICK_RF_CLIENT
    INCLUDE "../../sdk/asm/lib/filepick.inc"
    INCLUDE "geometry.inc"

blockModule: DB BOOT_VOLUME_LETTER,":/DOS/RFBLOCK.DLL",0
saving: DB 0
key:    DB 0
first:  DW 0
last:   DW 0
limit:  DW 0
rfEnd:
path      = rfEnd
screenBuf = path+MAX_PATH
    IF FILEPICK_RF_PIXELS > SCREEN_SAVE_SIZE
rfWorkEnd = screenBuf+FILEPICK_RF_PIXELS
    ELSE
rfWorkEnd = screenBuf+SCREEN_SAVE_SIZE
    ENDIF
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
