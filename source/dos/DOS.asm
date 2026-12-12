; Файловое ядро и CLI в физической странице ДОЗУ 0.
; Bootstrap заполняет 0000h–00FFh эталоном накладок MAIN. Файл ядра начинается с 0100h.
    DEFINE FAT_CACHE_ADDR DOS_BANK_CACHE_ADDR
    DEFINE FAT_CACHE_TABLE_ADDR DOS_BANK_CACHE_TABLE
    DEFINE BANKED_DOS_BUILD 1
    INCLUDE "../common/system.inc"
    INCLUDE "../common/versions/mxos.inc"
    INCLUDE "../mem/diskabi.inc"
    INCLUDE "../mem/abi.inc"
    INCLUDE "banked/transport-imports.inc"
    INCLUDE "banked/flash-imports.inc"
    INCLUDE "banked/timer-imports.inc"
; Локальные данные не должны пересекать общий хвост и стек F400h–F7FFh.
    DEFINE CMD_LINE DOS_BANK_CMD_ADDR
BANK_KERNEL_CACHE = DOS_BANK_CACHE_ADDR
bankKernelCommand = DOS_BANK_CMD_ADDR
; BIOS вызывается через F866h; функции над NEAR-памятью остаются локальными.
    DEFINE mon2_printCharOld bankDosPrintChar
    DEFINE mon2_printStringOld bankDosPrintString
    DEFINE printDecWord bankDosPrintDecWord
    DEFINE mon2_getchOld bankDosGetch
    ORG DOS_CODE_START
dosCoreStart:
    INCLUDE "banked/kernel-layout.inc"
    INCLUDE "kernel-drivers.inc"
    INCLUDE "kernel-bios.inc"
    INCLUDE "kernel-dispatch.inc"
    INCLUDE "kernel-stream.inc"
    INCLUDE "kernel-batch.inc"
    INCLUDE "kernel-ranges.inc"
    INCLUDE "kernel-list.inc"
    INCLUDE "kernel-meta.inc"
    INCLUDE "kernel-observer.inc"
    INCLUDE "kernel-image.inc"
    INCLUDE "kernel-copy.inc"
    INCLUDE "kernel-fileops.inc"
    INCLUDE "kernel-enumerate.inc"
dosCoreEnd:
dosExtensionStart:
    INCLUDE "kernel-exec.inc"
    INCLUDE "kernel-system.inc"
    INCLUDE "font-state.inc"
    INCLUDE "kernel-localio.inc"
    INCLUDE "kernel-registry.inc"
    INCLUDE "memory.inc"
    INCLUDE "modules.inc"
    INCLUDE "pressure.inc"
    INCLUDE "arena.inc"
; Длина десятичной версии меняется в конце свободного участка, после кода ядра.
kernelVersion:       DB "DOS "
kernelVersionNumber: DB MXOS_VERSION,'.',VERSION_REVISION,'.',VERSION_BUILD
kernelVersionBytes = $-kernelVersionNumber
                     DB 0Dh,0Ah,0
    ASSERT $ <= DOS_LAUNCH_FONT_ADDR
    DS DOS_LAUNCH_FONT_ADDR-$,0
    MODULE launchFontDos
    INCLUDE "../bios/launch-font.inc"
    ENDMODULE
    ASSERT $ == DOS_LAUNCH_FONT_ADDR+DOS_LAUNCH_FONT_SIZE
kernelEnd:
dosImageEnd = kernelEnd
    ASSERT $ <= DOS_CODE_END_MAX
    ASSERT kernelEnd <= dosWorkStart
    ASSERT $ <= DOS_BANK_OBJECT_ADDR
    ASSERT FAT_CACHE_ADDR+FAT_CACHE_SIZE <= DOS_BANK_STACK_BOTTOM
    INCLUDE "variables.inc"   ; Холодный шаблон сборщик отделяет от DOS.SYS.
    END
