; Резидентный обработчик управляющих кодов. Вход C = байт, разрушает AF/BC/DE/HL.
    INCLUDE "../../sdk/asm/hardware/spec_mx.inc"
    INCLUDE "../../sdk/asm/mxos.inc"
    INCLUDE "../../sdk/asm/formats/font.inc"
    INCLUDE "ctrl-imports.inc"
    ORG 0
    RELOCATE_START
ctrlBase:
    IFDEF CTRL_MXOS
    INCLUDE "mxos.inc"
    ELSE
    IFDEF CTRL_MON2
    INCLUDE "mon2.inc"
    ELSE
    INCLUDE "rf.inc"
    ENDIF
    ENDIF
ctrlEnd:
    RELOCATE_END
IMAGE_BODY_SIZE  = ctrlEnd-ctrlBase
IMAGE_MEM_BEGIN  = 0
IMAGE_MEM_END    = IMAGE_BODY_SIZE
IMAGE_BSS_SIZE   = 0
IMAGE_RELOC_KIND = 0
IMAGE_ALIGN_LOG2 = 0
    RELOCATE_TABLE ctrlBase
