; Таблица служб установленного шрифта. Bootstrap поставляет автономный Default.
fontBiosVectors:
    DUP 10,i
    jp FONT_ENGINE_BASE+3*i
    EDUP
    DW FONT_ENGINE_BASE+48
    DB "FNT1",FONT_ENGINE_VERSION,6,8,0
    DW 0,FONT_ADDR,0,0
    jp FONT_ENGINE_BASE+48
ramfosGetGlyph:
    jp fontNoGlyph
fontNoGlyph:
    ld a,0FFh
    ret
fontControlKind: DB FONT_CONFIG_CTRL_MXOS
fontCacheCeiling: DW FONT_ENGINE_END
fontImageOrigin: DW FONT_ENGINE_BASE
