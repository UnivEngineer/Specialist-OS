; FNT1 RAMFOS 6×10. Управляющие коды разбирает BIOS.
    DEFINE FONT_MODULE
    INCLUDE "../common/system.inc"
    INCLUDE "bios-imports.inc"
IMAGE_FLAGS = IMAGE_FLAG_MAIN
    IFNDEF RF_PRE
RF_PRE = 0
    ENDIF
RF_PLANE = 256*10
    IF RF_PRE == 1
RF_FIRST_LOWER = 1
    ELSE
RF_FIRST_LOWER = 0
    ENDIF
    IF RF_PRE == 0
RF_LOWER = 0
    ELSE
RF_LOWER = (RF_PRE*3-1)*RF_PLANE
    ENDIF
    IFDEF FONT_SPLIT
    ORG ENGINE_LINK_ORIGIN
    ELSE
    IFDEF RF_PAGE_MODULE
    ORG 0
    RELOCATE_START HIGH
    ELSE
    ORG FONT_ENGINE_BASE
    ENDIF
    ENDIF
fontModuleStart:
rfImageStart:
    jp attach
    jp printChar
    jp printCharRaw
    jp printStringZ
    jp printStringRawZ
    jp printStringRawLim
    jp setEncoding
    jp scalar
    jp service
    jp printStringRawLim
    DW rfTextLim
    ASSERT $-rfImageStart == 32
    IFDEF RF_GROUP
    DB 'FNT1',FONT_ENGINE_VERSION,6,10,RF_PRE
    ELSE
    DB 'FNT1',FONT_ENGINE_VERSION,6,10,3 ; Карта перед линейными глифами.
    ENDIF
    DW imageEnd-rfImageStart,fontData,RF_LOWER,initializer
rfTextLim:
    jp printStringLim
    IFDEF RF_COMPACT_PROFILE
    DB "RFP1"                   ; Attach с DE=FFFFh переносит страницы шрифта.
    ENDIF
    IF RF_PRE
initializer: DB 'InitRF.dll',0
    ELSE
initializer: DB 'Init7.dll',0
    ENDIF
printChar2 = biosEngineControl
    INCLUDE "char.inc"

; Вход C — явный код. Обновить экран и курсор; регистры рабочие.
printCharRawHelper:
    call scalar
    ld hl,(mon2_vars.cursorY)
    ld a,h
    cp 192
    ret c
    jp biosEngineNewLine

; HL — строка, для ограниченного входа BC — длина. На выходе HL — первый
; непрочитанный байт (для ASCIIZ — нуль); AF/BC/DE сохранены.
    MACRO STRING_ENTRY name,draw,limited,raw
name:
    push af
    push bc
    push de
.next:
    IF limited
    ld a,b
    or c
    ELSE
    ld a,(hl)
    or a
    ENDIF
    jp z,stringEnd
    IFDEF RF_GROUP
    IF limited
    ld a,b
    or a
    jp nz,.room
    ld a,c
    cp 4
    jp c,.single
.room:
    ENDIF
    ld a,(mon2_vars.cursorX)
    cp 181
    jp nc,.single
    and 3
    jp nz,.single
    IF !raw
    ld a,(bios_upper.escMode)
    inc a
    jp nz,.single
    ld a,(bios_upper.koi7)
    or a
    call nz,rfKoiGroup
    jp c,.single
    ENDIF
    IF !limited || !raw
    push hl
    DUP 4,i
    ld a,(hl)
    IF raw
    or a
    jp z,.incomplete
    ELSE
    cp 20h
    jp c,.incomplete
    ENDIF
    IF i != 3
    inc hl
    ENDIF
    EDUP
    pop hl
    ENDIF
    push bc
    call rfQuad
    pop bc
    IF limited
    DUP 4
    dec bc
    EDUP
    ENDIF
    jp .next
    IF !limited || !raw
.incomplete:
    pop hl
    ENDIF
.single:
    ENDIF
    push bc
    push hl
    ld c,(hl)
    call draw
    pop hl
    pop bc
    inc hl
    IF limited
    dec bc
    ENDIF
    jp .next
    ENDM
    STRING_ENTRY printStringZ,biosEngineControl,0,0
    STRING_ENTRY printStringLim,biosEngineControl,1,0
    STRING_ENTRY printStringRawZ,printCharRawHelper,0,1
    STRING_ENTRY printStringRawLim,printCharRawHelper,1,1
stringEnd:
    pop de
    pop bc
    pop af
    ret

; Attach подключает векторы. Для пререндера DE = база подготовленных
; страниц MEM. Возвращает A=0, CF=0.
attach:
    xor a
    call setEncoding
    IF RF_PRE
    ex de,hl
    ld (rfLower),hl
    ENDIF
rfAttachData:
    ld hl,fontData
    ld (bios_upper.charGen),hl
    xor a
    ld (bios_upper.koi7),a
    INCLUDE "bind.inc"
    IFNDEF RF_GROUP
    ld hl,ramfosGetGlyph
    ld (FONT_BIOS_READ_GLYPH+1),hl
    ENDIF
    xor a
    ret
; QUERY: DE — исходный шрифт, HL — нижняя таблица, BC — её размер,
; A=1 при наличии таблицы. Варианты без нижних страниц также принимают
; BUILD/DISABLE. Неизвестная операция возвращает CF=1.
service:
    IF RF_PRE
    or a
    jp nz,rfBadMode
    ld de,fontData
    ld hl,(rfLower)
    ld bc,RF_LOWER
    ld a,1
    ret
    ELSE
    cp FONT_RENDER_DISABLE+1
    jp nc,rfBadMode
rfQueryData:
    ld de,fontData
    ld hl,0
    ld bc,0
    xor a
    ret
    ENDIF
rfBadMode:
    ld a,DOS_ERR_UNSUPPORTED
    scf
    ret
    IF RF_PRE
rfLower: DW 0
    ENDIF
interfaceEnd:
    IFNDEF FONT_SPLIT
    DS (-(interfaceEnd-rfImageStart)) & 0FFh,0
    ENDIF
    IFDEF RF_GROUP
rfRaster:
    INCBIN "fonts/ramfos-paged.bin"
    ASSERT $-rfRaster == RF_PLANE
fontData = rfRaster+256       ; Восемь строк тела для чтения символа через BIOS.
    DEFINE ENCODING_RASTER rfRaster
    DEFINE ENCODING_PAGES 10
    DEFINE ENCODING_LOWER_SIZE RF_LOWER
    DEFINE ENCODING_LOWER_BASE rfLower
    INCLUDE "encoding-pages.inc"
    ELSE
    IFDEF FONT_SPLIT
glyphMap = FONT_ADDR-256
fontData = FONT_ADDR
    ELSE
glyphMap:
    DUP 256,index
    IF index >= 0C0h
    DB index-040h
    ELSEIF index >= 080h && index <= 086h
    DB index-07Fh
    ELSE
    DB index
    ENDIF
    EDUP
fontData:
FAST_PRINT = 1
ALL_CHARS = 1
    INCBIN "../../assets/system-rom/fonts/6x8-RF.pf"
    ASSERT $-fontData == 192*8
    IFDEF RF_TEN_MASKS
tenRows:
    ; Первая и последняя строки группы строятся из тех же исходных глифов.
    INCBIN "fonts/ramfos-ten.bin"
    ENDIF
    ENDIF
    INCLUDE "encoding-map.inc"
encodingDel: DB 020h           ; Пробел в позиции DEL для KOI-7.
    ENDIF
    IFDEF RF_GROUP
; HL = четыре доступных байта или ASCIIZ. Сохранить HL/BC; CF=1, если
; нужен парсер (управление, NUL или старший текстовый алиас KOI-7).
rfKoiGroup:
    push hl
    push bc
    ld b,4
.next:
    ld a,(hl)
    cp 20h
    jp c,.done
    inc a
    cp 0E1h
    ccf
    jp c,.done
    inc hl
    dec b
    jp nz,.next
.done:
    pop bc
    pop hl
    ret
    ENDIF
kernelStart:
    IFNDEF FONT_SPLIT
    IFNDEF RF_PAGE_MODULE
    RELOCATE_START
    ENDIF
    ENDIF
; Вход C = прямой код, курсор BIOS (Y нижней строки тела, X в парах точек).
; Выход: десять строк обновлены, X увеличен на три. Все регистры рабочие.
scalar:
    IF RF_PRE
    ; Младший байт адреса равен коду, старший выбирает плоскость и строку.
    MACRO RF_POINTER glyph,plane
    ld a,(glyph)
    ld l,a
    IF (RF_PRE == 1 && plane == 0) || (RF_PRE == 2 && plane == 5)
    ld h,high rfRaster
    ELSE
    ld a,(rfLower+1)
    IF plane-RF_FIRST_LOWER
    add a,(plane-RF_FIRST_LOWER)*10
    ENDIF
    ld h,a
    ENDIF
    ENDM
    INCLUDE "ramfos-pre-scalar.inc"
    ELSE
    IFDEF RF_GROUP
    ld h,high rfRaster
    ld l,c
    ELSE
rfScalarMap:
    ld h,high glyphMap
    ld l,c
    ld l,(hl)
    ld h,0
    add hl,hl
    add hl,hl
    add hl,hl
rfScalarData:
    ld de,fontData
    add hl,de
    ENDIF
    push hl
    ld hl,(mon2_vars.cursorY)
    ld a,h
    cp 190
    call nc,biosEngineNewLine
    ld hl,(mon2_vars.cursorY)
    ld a,h
    add a,3
    ld (mon2_vars.cursorX),a
    ld a,l
    sub 8
    ld e,a
    ld a,h
    rrca
    rrca
    and 03Fh
    add a,090h
    ld d,a
    ld a,h
    and 3
    add a,a
    add a,a
    ld l,a
    ld h,0
    ld bc,phaseMasks
    add hl,bc
    ld a,(hl)
    ld (leftMask+1),a
    inc hl
    ld a,(hl)
    ld (rightMask+1),a
    inc hl
    ld c,(hl)
    inc hl
    ld b,(hl)
    ld h,b
    ld l,c
    ld (rotate+1),hl
    pop hl
    ld a,(mon2_vars.inverse)
    ld (ink+1),a
    IFDEF RF_TEN_MASKS
    ld a,h
    cp high fontData
    jp nz,flagRows
    ld a,l
    cp 8
    jp c,flagRows
    cp 64
    jp nc,flagRows
    sub 8
    ld c,a
    rrca
    rrca
    and 0Eh
    add a,c
    ld l,a
    ld h,0
    ld bc,tenRows
    add hl,bc
    ld b,10
    jp rows
    ENDIF
    IFDEF RF_GROUP
    ld b,10
    ELSE
flagRows:
    call margin
    ld b,8
    call rows
    dec hl
margin:
    ld a,(hl)
    or a
    jp m,putRow
    xor a
    jp putRow
    ENDIF
rows:
    ld a,(hl)
    call putRow
    IFDEF RF_GROUP
    inc h
    ELSE
    inc hl
    ENDIF
    dec b
    jp nz,rows
    ret

; На входе A — строка с шестью младшими битами. Сохранить B/HL, сдвинуть E.
putRow:
ink: xor 0
    and 03Fh
    add a,a
    add a,a
rotate: jp rotate0
rotate6: rrca
    rrca
rotate4: rrca
    rrca
rotate2: rrca
    rrca
rotate0:
    ld c,a
    ex de,hl
    xor (hl)
leftMask: and 0
    xor (hl)
    ld (hl),a
    inc h
rightMask: ld a,0
    ; Вторая маска нулевая в двух однобайтных фазах. Не трогаем соседний
    ; байт даже при нулевом растре или у правой границы экрана.
    or a
    jp z,rowEnd
    push bc
    ld b,a
    ld a,c
    xor (hl)
    and b
    xor (hl)
    ld (hl),a
    pop bc
rowEnd:
    dec h
    inc hl
    ex de,hl
    ret
phaseMasks:
    DB 0FCh,0
    DW rotate0
    DB 03Fh,0
    DW rotate2
    DB 00Fh,0C0h
    DW rotate4
    DB 003h,0F0h
    DW rotate6
    ENDIF
    IFDEF RF_GROUP
    INCLUDE "ramfos-quad.inc"
    ENDIF
    IFNDEF RF_GROUP
    INCLUDE "rf-read.inc"
    ENDIF
    IFDEF FONT_SPLIT
imageEnd:
    ELSE
    IFDEF RF_PAGE_MODULE
imageEnd:
    RELOCATE_END
IMAGE_BODY_SIZE    = imageEnd-rfImageStart
IMAGE_RELOC_KIND   = IMAGE_RELOC_HIGH8
IMAGE_ALIGN_LOG2   = 8
    RELOCATE_TABLE rfImageStart
    ELSE
    RELOCATE_END
imageEnd:
    ASSERT $ <= FONT_ENGINE_END
    IFDEF RF_EMIT_RELOCS
    RELOCATE_TABLE kernelStart
    ENDIF
    ENDIF

    ENDIF
