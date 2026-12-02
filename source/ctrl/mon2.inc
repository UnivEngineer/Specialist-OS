    ld a,c
    cp 021h
    jp nc,FONT_ENGINE_RAW
    jp LC0D4
LC09E:
    ret
LC22D:
    call mon2_readKeyRowsOld
    ret z
    jp mon2_getchOld
loader_clearScreen = clearScreen
    INCLUDE "../monitor2/console-controls.inc"
