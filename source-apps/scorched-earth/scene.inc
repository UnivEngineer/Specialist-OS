; На ячейку 8×8 приходятся два независимых номера рисунков земли и неба.
; Вход: terrainMask заполнена, seed ненулевой. Выход: оформленная VRAM.
; Все регистры меняются. Тема и время суток выбираются для каждого раунда.
sceneMaterials:
.theme:
    call random
    and 7
    cp 5
    jp nc,.theme
    ld hl,sceneTheme
    cp (hl)
    jp z,.theme
    ld (hl),a
    add a,a
    add a,a
    ld e,a
    ld d,0
    ld hl,themes
    add hl,de
    ld (themeTable),hl
    ld a,(hl)
    call materialColor
    and 0F0h
    ld (surfaceInk),a
    ld a,12
    call setFlash
.weather:
    call random
    and 3
    cp 2
    jp z,.weather
    ld hl,weather
    cp (hl)
    jp z,.weather
    ld (hl),a
    ld e,a
    ld d,0
    ld hl,skyColors
    add hl,de
    ld a,(hl)
    ld (skyInk),a
    ld c,a
    ld a,e
    cp 3
    ld a,c
    jp nz,.panel
    ld a,8                     ; Серый фон приборов внутри тучи MX.
.panel:
    ld (panelBg),a
    ld a,e
    or a
    ld hl,skyDayPens
    jp nz,.pens
    ld hl,skyNightPens
.pens:
    ld (initTileInks.pens+1),hl
    ld a,(sceneTheme)
    add a,a
    add a,a
    add a,e
    ld l,a
    ld h,0
    add hl,hl
    ld de,playerPairs
    add hl,de
    ld a,(hl)
    ld (playerOneInk),a
    inc hl
    ld a,(hl)
    ld (playerTwoInk),a
    call initTileInks
    call random
    and 63
    ld (rockPhase),a
    IF HAS_COLOR_BG
    INCLUDE "strata.inc"
    ELSE
    ld hl,sceneTiles
    ld b,HIGH terrainMask
.column:
    push hl
    ld h,b
    ld l,HUD_END
.surface:
    ld a,(hl)
    or a
    jp nz,.height
    inc l
    jp nz,.surface
    dec l
.height:
    ld a,l
    rrca
    rrca
    rrca
    and 31
    ld c,a
    ld a,(rockPhase)
    inc a
    and 63
    ld (rockPhase),a
    ld e,a
    ld d,0
    ld hl,rockFaces
    add hl,de
    ld a,(hl)
    rrca
    rrca
    rrca
    rrca
    and 15
    add a,c
    inc a                      ; Оставить текстуру у поверхности перед переходом.
    ld (.skin+1),a
    add a,6
    ld (.subsoil+1),a
    ld hl,rockSpan
    add hl,de
    ld a,(hl)
    and 15
    ld (.rockEnd+1),a
    ld a,(hl)
    rrca
    rrca
    rrca
    rrca
    and 15
    ld (.rock+1),a
    pop hl
    ld c,0
.tile:
    ld a,c
    and 15
.rock: cp 0
    jp c,.layer
.rockEnd: cp 0
    jp nc,.layer
    ld e,3
    jp .material
.layer:
    ld a,c
.skin: cp 0
    ld e,0
    jp c,.material
.subsoil: cp 0
    inc e
    jp c,.material
    inc e
.material:
    push hl
    ld hl,(themeTable)
    add hl,de
    ld e,(hl)
    ld a,b
    xor c
    and 1
    or e
    pop hl
.store:
    ld (hl),a
    inc hl
    inc c
    ld a,c
    cp 32
    jp nz,.tile
    inc b
    ld a,b
    cp HIGH maskEnd
    jp c,.column

    ret

    ENDIF

; Вход: подготовлены тема, погода, маска и карта материалов.
; Выход: оформлена VRAM, меняются все регистры.
sceneSky:
    ld hl,terrainMask          ; Строки HUD не участвуют в физике. Здесь первые 24 тайла неба.
    ld b,SCREEN_COLUMNS
    xor a
.skyColumn:
    ld l,0
.skyRow:
    ld (hl),0
    inc l
    ld a,l
    cp HUD_END
    jp nz,.skyRow
    inc h
    dec b
    jp nz,.skyColumn
    ld hl,skyTail
    ld b,SCREEN_COLUMNS*(SKY_ROWS-HUD_END)
.tail:
    ld (hl),0
    inc hl
    dec b
    jp nz,.tail
    ld a,(weather)
    or a
    jp nz,.day
    ld b,100
.stars:
    push bc
.starX:
    call random
    and 63
    cp SCREEN_COLUMNS
    jp nc,.starX
    ld b,a
.starY:
    call random
    and 31
    cp 25
    jp nc,.starY
    add a,3
    ld c,a
    call random
    rlca
    rlca
    and 7
    ld e,a
    ld d,0
    ld hl,starTypes
    add hl,de
    ld a,(hl)
    push af
    call stampAddress
    pop af
    ld (hl),a
    pop bc
    dec b
    jp nz,.stars
    ld de,moonStamp
    jp .body
.day:
    cp 3
    jp z,.storm
    ld de,sunStamp
.body:
    call random
    and 31
    add a,6
    ld b,a
    call random
    and 1
    add a,3
    ld c,a
    call putStamp
    ld a,(weather)
    or a
    jp nz,.clouds
    call random
    and 1
    jp z,.paint
.clouds:
    call random
    and 15
    ld b,a
    call random
    and 1
    add a,7
    ld c,a
    ld de,cloudBank
    call putStamp
    call random
    and 15
    add a,25
    ld b,a
    call random
    and 3
    add a,6
    ld c,a
    ld de,cloudWisp
    call putStamp
    jp .paint
.storm:
    call random
    and 1
    add a,4
    ld c,a                     ; Общий уровень основания тучи.
    call random
    and 15
    ld (.phase+1),a
    ld b,0
.bank:
    push bc
    ld c,0
    call stampAddress
    pop bc
    ld d,c
    ld a,(storm0+2)
.fill:
    ld (hl),a
    inc hl
    dec d
    jp nz,.fill
    push hl
    ld a,b
.phase: add a,0
    and 15
    ld e,a
    ld d,0
    ld hl,stormLips
    add hl,de
    ld a,(hl)
    pop hl
    ld (hl),a
    inc b
    ld a,b
    cp SCREEN_COLUMNS
    jp c,.bank
.paint:
    ld a,1                    ; Невыровненная строка исключает совпадение старой ячейки.
    ld (selectTile.lastY+1),a
    ld (selectSky.lastY+1),a
    ld h,SCREEN_FIRST_PAGE
    ld d,SCREEN_END_PAGE-1
    ld b,0
    ld c,255
    jp paintRect

; B,C=координаты ячейки. Выход HL=адрес в карте рисунков, AF меняется.
stampAddress:
    ld a,c
    cp HUD_END
    jp nc,.tail
    ld a,b
    add a,HIGH terrainMask
    ld h,a
    ld l,c
    ret
.tail:
    sub HUD_END
    ld l,b
    ld h,0
    add hl,hl
    add hl,hl
    add a,l                    ; Четыре нижних тайла на полосу.
    ld l,a
    push de
    ld de,skyTail
    add hl,de
    pop de
    ret

; DE=штамп (ширина, высота, номера тайлов по строкам), B,C=ячейка начала.
; Штамп внутри экрана, нулевой номер прозрачен. Все регистры меняются.
putStamp:
    call stampAddress
    ld a,(de)
    ld (.width+1),a
    inc de
    ld a,(de)
    ld b,a
    inc de
.row:
    push hl
.width: ld c,0
.tile:
    ld a,(de)
    or a
    jp z,.skip
    ld (hl),a
.skip:
    inc de
    inc h                      ; Все многоклеточные штампы лежат выше строки тайлов 24.
    dec c
    jp nz,.tile
    pop hl
    inc hl
    dec b
    jp nz,.row
    ret

; A=номер рисунка грунта, выход A=палитра материала. HL/DE меняются.
materialColor:
    or a
    rra
    ld e,a
    ld d,0
    ld hl,materialInks
    add hl,de
    ld a,(hl)
    ret

; HL=адрес VRAM. Выход A=видимые биты, E=аппаратный цвет, HL сохранён.
; Полный байт земли использует оба цвета материала, смешанный байт на контуре
; отдаёт фон небу. Для пустого байта рисунок неба берётся из той же карты.
sceneSample:
    ld a,l
    cp HUD_END
    ld c,0
    jp c,.sample
    ld a,h
    add a,MASK_OFFSET
    ld h,a
    ld c,(hl)
    sub MASK_OFFSET
    ld h,a
.fromMask:
.source: jp .sample
.mapped:
    ld a,c
    or a
    jp z,.sample
    push hl
    call soilLookup
    call .sample
    pop hl
    ret
.sample:
    ld a,c
    or a
    jp z,.sky
    inc a
    jp z,.full
    push hl                    ; У контура видна маска, нужен только цвет грунта.
    call cellTile
    ld l,a
    ld h,HIGH tileInks
    ld a,(hl)
    IF HAS_COLOR_BG
    and 0F0h
    ld e,a
    ld a,(skyInk)
    or e
    ENDIF
    ld e,a
    pop hl
    ld a,c
    ret
.sky:
    call selectSky             ; Небо остаётся в своих экранных координатах.
.emptyInk: ld e,0
.skyBits: ld bc,blankTile
    jp .pattern
.full:
    call selectTile
.fullInk: ld e,0
    ld a,l
    and 1
    jp z,.ground
.oddInk: ld e,0
.ground:
.groundBits: ld bc,tileBits
.pattern:
    ld a,l
    and 7
    add a,c                    ; Каждый рисунок выровнен на восемь байтов.
    ld c,a
    ld a,(bc)
    ret

; Кэш текущей ячейки. Вход HL=VRAM, выход BC/HL сохранены, AF/DE меняются.
; При обходе полосы семь из восьми строк используют уже готовые рисунки и цвета.
selectTile:
    ld a,l
    and 0F8h
.lastY: cp 1
    jp nz,.miss
    ld a,h
.lastX: cp 0
    ret z
.miss:
    push hl
    ld a,l
    and 0F8h
    ld (.lastY+1),a
    ld a,h
    ld (.lastX+1),a
    call cellTile
    call .material
    pop hl
    ret
.material:
    push af
    ld l,a
    ld h,HIGH tileInks
    ld a,(hl)
    ld (sceneSample.fullInk+1),a
    pop af
    ld d,a
    cpl                        ; Нечётные палитры грунта идут от конца страницы.
    ld l,a
    ld h,HIGH tileInks
    ld a,(hl)
    ld (sceneSample.oddInk+1),a
    ld a,d
    IF HAS_COLOR_BG
    cp SOIL_JOIN
    jp c,.groundTile
    call strataGlyph
    jp .setBits
.groundTile:
    ENDIF
    cp SOLID_BASE
    ld hl,solidBits
    jp nc,.setBits
    cp FADE_BASE
    jp c,.textureBits
    sub FADE_BASE
    IF HAS_COLOR_BG
    call strataFade
    jp .setBits
    ELSE
    ld hl,fadeDown
    rra
    jp nc,.fade
    ld hl,fadeUp
.fade:
    push bc
    push hl
    add a,a
    ld de,tileBits
    call .bits
    pop de
    ld bc,fadeRaster
.fadeRow:
    ld a,(de)
    or (hl)
    ld (bc),a
    inc hl
    inc de
    inc c
    ld a,c
    and 7
    jp nz,.fadeRow
    pop bc
    ld hl,fadeRaster
    jp .setBits
    ENDIF
.textureBits:
    ld de,tileBits
    call .bits
.setBits:
    ld (sceneSample.groundBits+1),hl
    ret
.bits:
    ld l,a
    ld h,0
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,de
    ret

selectSky:
    ld a,l
    and 0F8h
.lastY: cp 1
    jp nz,.miss
    ld a,h
.lastX: cp 0
    ret z
.miss:
    push hl
    ld a,l
    and 0F8h
    ld (.lastY+1),a
    ld a,h
    ld (.lastX+1),a
    call skyCell
    or a
    jp nz,.stamp
    ld a,(skyInk)
    ld hl,blankTile
    jp .ready
.stamp:
    push af
    sub FIRST_SKY_TILE
    ld de,skyGlyphs
    call selectTile.bits
    pop af
    ld e,a
    ld d,HIGH tileInks
    ld a,(de)
.ready:
    ld (sceneSample.emptyInk+1),a
    ld (sceneSample.skyBits+1),hl
    pop hl
    ret

    ALIGN 8
blankTile: DS 8,0

; Подготовить палитры всех рисунков. Верхняя половина таблицы задаёт
; цвета нечётных строк. Вход: время суток выбрано. Все регистры меняются.
initTileInks:
    ld b,0
.next:
    ld a,b
    cp FIRST_SKY_TILE
    jp nc,.sky
    cp ROCK_EDGE
    jp nc,.edge
    cp SOIL_JOIN
    jp nc,.join
    cp SOLID_BASE
    jp c,.texture
    sub SOLID_BASE
    add a,a
    call materialColor
    jp .same
.texture:
    cp FADE_BASE
    jp c,.soil
    sub FADE_BASE
    jp .soil
.join:
    sub SOIL_JOIN
    ld e,a
    ld d,0
    ld hl,(themeTable)
    add hl,de
    ld a,(hl)
    inc hl
    push hl
    call materialColor
    ld c,a
    pop hl
    ld a,(hl)
    call materialColor
    IF HAS_COLOR_BG
    and 0F0h
    ld e,a
    ld a,c
    rrca
    rrca
    rrca
    rrca
    and 15
    or e
    jp .same
    ELSE
    ; Пары строк используют краски соседних слоёв на чёрном фоне.
    jp .store
    ENDIF
.edge:
    IF HAS_COLOR_BG
    sub ROCK_EDGE
    cp 3
    push af
    jp c,.rockUpper
    sub 3
.rockUpper:
    ld e,a
    ld d,0
    ld hl,(themeTable)
    add hl,de
    ld a,(hl)
    call materialColor
    and 0F0h
    ld c,a
    ld hl,(themeTable)
    ld de,3
    add hl,de
    ld a,(hl)
    call materialColor
    and 0F0h
    ld e,a
    pop af
    ld a,c
    jp c,.rockPair
    ld a,e
    ld e,c
.rockPair:
    rrca
    rrca
    rrca
    rrca
    or e
    jp .same
    ELSE
    ld a,(sceneTheme)
    ld e,a
    ld d,0
    ld hl,rockEdgeInks
    add hl,de
    ld a,(hl)
    jp .same
    ENDIF
.soil:
    call materialColor
    ld c,a
    ld hl,materialOddInks
    add hl,de                  ; materialColor оставляет в DE индекс материала.
    ld a,(hl)
    jp .store
.sky:
    sub FIRST_SKY_TILE
    ld e,a
    ld d,0
    ld hl,skyPens
    add hl,de
    ld e,(hl)
    IF HAS_COLOR_BG
    ld a,(weather)
    cp 3
    ld a,081h                  ; Серая туча на тёмно-синем небе.
    jp z,.same
    ENDIF
.pens: ld hl,skyDayPens
    add hl,de
    ld a,(skyInk)
    or (hl)
.same:
    ld c,a
.store:
    ld h,HIGH tileInks
    ld l,b
    ld (hl),c
    ld e,a
    ld a,b
    cp FIRST_SKY_TILE
    jp nc,.nextId
    cpl
    ld l,a
    ld (hl),e
.nextId:
    inc b
    ld a,b
    cp TILE_COUNT
    jp c,.next
    ret

; HL=VRAM, выход A=номер рисунка, HL=адрес ячейки. BC/DE сохранены.
cellTile:
    IF HAS_COLOR_BG
    ld a,l
    rrca
    rrca
    rrca
    and 31
    sub FIRST_SOIL_ROW
    jp nc,.mapped
    ld hl,(themeTable)
    ld a,(hl)
    ret
.mapped:
    push de
    ld e,a
    ld a,h
    sub SCREEN_FIRST_PAGE
    add a,a
    add a,a
    ld l,a
    ld h,0
    add hl,hl
    add hl,hl
    add a,e
    ld e,a
    ld d,0
    add hl,de
    ld de,sceneTiles
    add hl,de
    pop de
    ld a,(hl)
    ret
    ELSE
    ld a,h
    sub SCREEN_FIRST_PAGE
    rrca
    rrca
    rrca
    ld h,a
    ld a,l
    rrca
    rrca
    rrca
    xor h
    and 31
    xor h
    ld l,a
    ld a,h
    and 7
    add a,HIGH sceneTiles
    ld h,a
    ld a,(hl)
    ret
    ENDIF

skyCell:
    ld a,l
    cp 8*SKY_ROWS
    ld a,0
    ret nc
    push bc
    ld a,h
    sub SCREEN_FIRST_PAGE
    ld b,a
    ld a,l
    rrca
    rrca
    rrca
    and 31
    ld c,a
    call stampAddress
    pop bc
    ld a,(hl)
    ret

; HL=экран. Цвет основного материала или декора для видимого кольца.
; Атрибут берётся по тайлу напрямую. Меняются только AF.
ringTileInk:
    push hl
.source: jp .sample
.mapped:
    ; В пустом байте небо привязано к экрану.
    push hl
    ld a,h
    add a,MASK_OFFSET
    ld h,a
    ld a,(hl)
    or a
    pop hl
    call nz,soilLookup
.sample:
    IF !HAS_COLOR_BG
    ld a,l
    rrca
    and 080h
    push af
    ENDIF
    IF !HAS_COLOR_BG
    ; Декор в пустом байте сохраняет собственный цвет оставшихся точек.
    push hl
    ld a,h
    add a,MASK_OFFSET
    ld h,a
    ld a,(hl)
    or a
    pop hl
    jp nz,.soil
    push hl
    call skyCell
    or a
    jp nz,.skyIndex
    pop hl
    jp .soil
.skyIndex:
    pop hl
    jp .index
.soil:
    call cellTile
.index:
    ld l,a
    pop af
    or a
    ld a,l
    jp z,.ink
    cp FIRST_SKY_TILE
    jp nc,.ink
    cpl
    ELSE
    call cellTile
    ENDIF
.ink:
    ld l,a
    ld h,HIGH tileInks
    ld a,(hl)
    pop hl
    ret

; HL=VRAM, A=атрибут пейзажа, остальные регистры сохранены.
sceneAttr:
    push bc
    push de
    call sceneSample
    ld a,e
    pop de
    pop bc
    ret
sceneInk:
    call sceneAttr
    SET_INK
    ret

; paintMaskByte: HL=адрес маски, A=только что записанное значение.
; paintByte: HL=VRAM. Пересобрать видимый байт. BC/DE/HL сохранены, AF меняется.
paintMaskByte:
    push hl
    push bc
    push de
    ld c,a
    ld a,h
    sub MASK_OFFSET
    ld h,a
    call sceneSample.fromMask
    ld d,a
    ld a,e
    SET_INK
    ld (hl),d
    pop de
    pop bc
    pop hl
    ret
paintByte:
    push bc
    push de
    call sceneSample
    ld d,a
    ld a,e
    SET_INK
    ld (hl),d
    pop de
    pop bc
    ret

; H..D — полосы, B..C — строки включительно. Восстановить весь прямоугольник.
paintRect:
    ld l,b
.row:
    call paintByte
    ld a,l
    cp c
    jp z,.endCol
    inc l
    jp .row
.endCol:
    ld a,h
    cp d
    ret z
    inc h
    jp paintRect

themes:       DB MAT_GRASS,MAT_MOSS,MAT_LOAM,MAT_SHALE
              DB MAT_PINE,MAT_GRASS,MAT_MOSS,MAT_BASALT
              DB MAT_SAND,MAT_CHALK,MAT_CLAY,MAT_GRANITE
              DB MAT_CLAY,MAT_SAND,MAT_LOAM,MAT_SHALE
              DB MAT_SNOW,MAT_ICE,MAT_CHALK,MAT_GRANITE
starTypes:    DB STAR_ID0,STAR_ID1,STAR_ID0,STAR_ID1,STAR_ID2,STAR_ID2,STAR_ID3,STAR_ID4
themeTable:   DW themes
sceneTheme:   DB 255
weather:      DB 255
skyInk:       DB 0
panelBg:      DB 0

rockPhase: DB 0
