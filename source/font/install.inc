; Attach only consumes already prepared resources. No DOS calls or allocation.
; DE=lower packed planes, or zero for a rotating module.
attach:
    ; Reattach is idempotent even after a physical KOI7 switch.
    xor a
    call setEncoding
    ex de,hl
    ld (fontPreBase),hl
    ex de,hl
    IFDEF FONT4_FAST
    ld a,d
    ld (fast6.normalZRightPage+1),a
    ld (fast6.normalRawZRightPage+1),a
    ld (fast6.normalLimRightPage+1),a
    ld (fast6.inverseZRightPage+1),a
    ld (fast6.inverseRawZRightPage+1),a
    ld (fast6.inverseLimRightPage+1),a
    ENDIF
    ld hl,FONT_RASTER_ADDR+(FONT_TOP_OFFSET-7)*256
    ld (bios_upper.charGen),hl
    xor a
    ld (bios_upper.koi7),a
    IFDEF FONT4_COMPACT
    call refreshCompactReverse
    ENDIF
    IF FONT_MODE
    MACRO COLUMN_PAGES normal, inverse, upNormal, upInverse
    ld (normal+1),a
    ld (inverse+1),a
    add a,FONT_ROWS-1
    ld (upNormal+1),a
    ld (upInverse+1),a
    sub FONT_ROWS-1
    ENDM
    ld a,d
    COLUMN_PAGES fast6.pre0Normal,fast6.pre0,fast6.pre0NormalUp,fast6.pre0Up
    IF FONT_MODE == 1
    COLUMN_PAGES fast6.pre1Normal,fast6.pre1,fast6.pre1NormalUp,fast6.pre1Up
    ld (packedScalar.page0_0+1),a
    ld (packedScalar.page0_1+1),a
    add a,FONT_ROWS
    COLUMN_PAGES fast6.pre2Normal,fast6.pre2,fast6.pre2NormalUp,fast6.pre2Up
    COLUMN_PAGES fast6.pre3Normal,fast6.pre3,fast6.pre3NormalUp,fast6.pre3Up
    ld (packedScalar.page1_0+1),a
    ld (packedScalar.page1_1+1),a
    ld a,FONT_RASTER_ADDR >> 8
    COLUMN_PAGES fast6.pre4Normal,fast6.pre4,fast6.pre4NormalUp,fast6.pre4Up
    ld (packedScalar.page2_0+1),a
    ld (packedScalar.page2_1+1),a
    ELSE
    ld (scalarPre.phase0+1),a
    add a,3*FONT_ROWS
    ld (scalarPre.phase6+1),a
    COLUMN_PAGES fast6.pre1Normal,fast6.pre1,fast6.pre1NormalUp,fast6.pre1Up
    add a,FONT_ROWS
    COLUMN_PAGES fast6.pre2Normal,fast6.pre2,fast6.pre2NormalUp,fast6.pre2Up
    sub 3*FONT_ROWS
    ld (scalarPre.left4+1),a
    COLUMN_PAGES fast6.pre3Normal,fast6.pre3,fast6.pre3NormalUp,fast6.pre3Up
    add a,FONT_ROWS
    COLUMN_PAGES fast6.pre4Normal,fast6.pre4,fast6.pre4NormalUp,fast6.pre4Up
    ld a,FONT_RASTER_ADDR >> 8
    ENDIF
    COLUMN_PAGES fast6.pre5Normal,fast6.pre5,fast6.pre5NormalUp,fast6.pre5Up
    ENDIF
    INCLUDE "bind.inc"
    IFDEF FONT_SPLIT
    IFDEF FONT_TALL
    ld a,(fontRfSource)
    or a
    ret z
    ld hl,readRfPlanes
    ld (FONT_BIOS_READ_GLYPH+1),hl
    ENDIF
    ENDIF
    xor a
    ret
    DEFINE ENCODING_RASTER FONT_RASTER_ADDR
    DEFINE ENCODING_PAGES FONT_ROWS
    DEFINE ENCODING_LOWER_SIZE FONT_LOWER_BYTES
    DEFINE ENCODING_LOWER_BASE fontPreBase
    INCLUDE "encoding-pages.inc"

; The module owns its mode. Switching is an installation, not a hot flag.
service:
    or a
    jp z,query
    cp FONT_RENDER_DISABLE
    jp nz,unsupported
    IF FONT_LOWER_BYTES
    jp unsupported
    ENDIF
query:
    ld hl,(fontPreBase)
    ld de,FONT_RASTER_ADDR+(FONT_TOP_OFFSET-7)*256
    ld bc,FONT_LOWER_BYTES
    IF FONT_LOWER_BYTES
    ld a,1
    ELSE
    xor a
    ENDIF
    or a
    ret
unsupported:
    ld a,DOS_ERR_UNSUPPORTED
    scf
    ret
fontPreBase: DW 0
