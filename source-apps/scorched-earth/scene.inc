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
    ld (rockPhase),a
    ld hl,sceneTiles
    ld b,HIGH terrainMask
.column:
    push hl
    ld a,(rockPhase)
    inc a
    and 63
    ld (rockPhase),a
    ld e,a
    ld d,0
    ld hl,rockFaces
    add hl,de
    ld a,(hl)
    and 15
    add a,ROCK_EDGE
    ld (.foot+1),a
    ld a,(hl)
    rrca
    rrca
    rrca
    rrca
    and 15
    add a,ROCK_EDGE
    ld (.crest+1),a
    ld hl,rockSpan
    add hl,de
    ld a,(hl)
    and 15
    ld (.end+1),a
    dec a
    ld (.last+1),a
    ld a,(hl)
    rrca
    rrca
    rrca
    rrca
    and 15
    ld (.top+1),a
    pop hl
    ld d,0
    ld c,0
.tile:
    ld a,c
    and 15
.top: cp 0
    jp c,.layer
.end: cp 0
    jp nc,.layer
    ld e,a
    ld a,(.top+1)
    cp e
.crest: ld a,0
    jp z,.store
    ld a,e
.last: cp 0
.foot: ld a,0
    jp z,.store
    ld a,(.last+1)
    sub e
    cp 1
    ld a,FADE_BASE+1
    jp z,.rockFade
    ld a,(.top+1)
    inc a
    cp e
    ld a,FADE_BASE
    jp z,.rockFade
    ld e,3
    jp .material
.rockFade:
    ld e,3
    jp .fade
.layer:
    ; По обе стороны скола оставляем чистую краску грунта.
    ld a,(.top+1)
    ld e,a
    ld a,(.end+1)
    cp e
    jp z,.depth
    ld a,c
    and 15
    ld e,a
    ld a,(.top+1)
    dec a
    cp e
    jp z,.contactSoil
    ld a,(.end+1)
    cp e
    jp nz,.depth
.contactSoil:
    ld e,0
    ld a,c
    cp 22
    jp c,.solid
    inc e
    cp 29
    jp c,.solid
    inc e
    jp .solid
.depth:
    ld e,0
    ld a,c
    cp 22
    jp c,.upper
    jp z,.join
    inc e
    cp 29
    jp c,.middle
    jp z,.join
    inc e
    cp 30
    jp z,.fadeIn
    jp .material
.upper:
    cp 16
    jp c,.solid
    jp z,.fadeIn
    cp 19
    jp c,.material
    jp z,.fadeOut
    jp .solid
.middle:
    cp 25
    jp c,.solid
    jp z,.fadeIn
    cp 27
    jp c,.material
    jp z,.fadeOut
.solid:
    push hl
    ld hl,(themeTable)
    add hl,de
    ld a,(hl)
    rrca
    add a,SOLID_BASE
    jp .restore
.join:
    ld a,e
    add a,SOIL_JOIN
    jp .store
.fadeIn:
    ld a,FADE_BASE
    jp .fade
.fadeOut:
    ld a,FADE_BASE+1
.fade:
    push hl
    ld hl,(themeTable)
    add hl,de
    add a,(hl)
    jp .restore
.material:
    push hl
    ld hl,(themeTable)
    add hl,de
    ld e,(hl)
    ld a,b
    xor c
    and 1
    or e
.restore:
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
    cp HIGH workEnd
    jp c,.column

    ret

; Вход: подготовлены тема, погода, маска и карта материалов.
; Выход: оформлена VRAM, меняются все регистры.
sceneSky:
    ld hl,skyTiles
    ld b,SCREEN_COLUMNS
    xor a
.skyColumn:
    ld c,32
.skyRow:
    ld (hl),a
    inc hl
    dec c
    jp nz,.skyRow
    dec b
    jp nz,.skyColumn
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
    ld b,0
    ld c,4                     ; Высота подошвы в ячейках, 3..7.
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
    call random
    and 3
    ld e,a
    pop hl
    jp nz,.rise
    ld a,c
    cp 7
    jp nc,.flat
    inc c
    ld a,(storm1+2)
    jp .lip
.rise:
    dec e
    jp nz,.flat
    ld a,c
    cp 3
    jp z,.flat
    dec c
    dec hl
    ld a,(storm2+2)
    jp .lip
.flat:
    ld a,e
    and 1
    ld a,(storm3+2)
    jp z,.lip
    ld a,(storm4+2)
.lip:
    ld (hl),a
    inc b
    ld a,b
    cp SCREEN_COLUMNS
    jp c,.bank
.paint:
    ld a,1                    ; Невыровненная строка исключает совпадение старой ячейки.
    ld (selectTile.lastY+1),a
    ld h,SCREEN_FIRST_PAGE
    ld d,SCREEN_END_PAGE-1
    ld b,0
    ld c,255
    jp paintRect

; B,C=координаты ячейки. Выход HL=адрес в карте рисунков, AF меняется.
stampAddress:
    ld l,b
    ld h,0
    DUP 5
    add hl,hl
    EDUP
    ld a,c
    or l
    ld l,a
    ld a,h
    add a,HIGH skyTiles
    ld h,a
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
    ld a,l
    add a,32
    ld l,a
    jp nc,.next
    inc h
.next:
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
    ld a,h
    add a,MASK_OFFSET
    ld h,a
    ld c,(hl)
    sub MASK_OFFSET
    ld h,a
.fromMask:
    call selectTile            ; C содержит уже прочитанный байт физики.
    ld a,c
    or a
    jp z,.sky
    inc a
    jp z,.full
.edgeInk: ld e,0
    ld a,c
    ret
.sky:
.emptyInk: ld e,0
.skyBits: ld bc,blankTile
    jp .pattern
.full:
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
    push hl
    call .material
    pop hl
    ld a,h
    add a,HIGH skyTiles-HIGH sceneTiles
    ld h,a
    ld a,(hl)
    or a
    jp z,.ready
    push af
    call .bits
    ld (sceneSample.skyBits+1),hl
    pop af
    ld l,a
    ld h,HIGH tileInks
    ld a,(hl)
    ld (sceneSample.emptyInk+1),a
.ready:
    pop hl
    ret
.material:
    push af
    ld l,a
    ld h,HIGH tileInks
    ld a,(hl)
    IF HAS_COLOR_BG
    ld e,a
    ld a,l
    cp ROCK_EDGE
    jp c,.normalInk
    cp FIRST_SKY_TILE
    jp nc,.normalInk
    ; Для кровли серая краска общая, цвет почвы зависит от глубины контакта.
    ld a,(.lastY+1)
    ld l,0
    cp 22*8
    jp c,.contact
    inc l
    cp 29*8
    jp c,.contact
    inc l
.contact:
    ld h,0
    push de
    ex de,hl
    ld hl,(themeTable)
    add hl,de
    ld a,(hl)
    call materialColor
    pop de
    rrca
    rrca
    rrca
    rrca
    and 15
    ld d,a
    ld a,e
    and 0F0h
    or d
    ld e,a
.normalInk:
    ld a,e
    ENDIF
    ld (sceneSample.fullInk+1),a
    IF HAS_COLOR_BG
    and 0F0h
    ld e,a
    ld a,(skyInk)
    or e
    ENDIF
    ld (sceneSample.edgeInk+1),a
    ld a,(skyInk)
    ld (sceneSample.emptyInk+1),a
    ld hl,blankTile
    ld (sceneSample.skyBits+1),hl
    pop af
    ld d,a
    cpl                        ; Нечётные палитры грунта идут от конца страницы.
    ld l,a
    ld h,HIGH tileInks
    ld a,(hl)
    IF HAS_COLOR_BG
    ld e,a
    ld a,d
    cp ROCK_EDGE
    jp c,.oddReady
    cp FIRST_SKY_TILE
    jp nc,.oddReady
    ld a,(sceneSample.fullInk+1)
    ld e,a
.oddReady:
    ld a,e
    ENDIF
    ld (sceneSample.oddInk+1),a
    ld a,d
    call .bits
    ld (sceneSample.groundBits+1),hl
    ret
.bits:
    ld l,a
    ld h,0
    add hl,hl
    add hl,hl
    add hl,hl
    ld de,tileBits
    add hl,de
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
    ld a,(sceneTheme)
    ld e,a
    ld d,0
    ld hl,rockEdgeInks
    add hl,de
    ld a,(hl)
    jp .same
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

; HL=экран. Цвет основного материала или декора для видимого кольца.
; Атрибут берётся по тайлу напрямую. Меняются только AF.
ringTileInk:
    push hl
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
    call cellTile
    ld a,h
    add a,HIGH skyTiles-HIGH sceneTiles
    ld h,a
    ld a,(hl)
    or a
    jp nz,.index
    ld a,h
    sub HIGH skyTiles-HIGH sceneTiles
    ld h,a
    jp .index
.soil:
    call cellTile
.index:
    pop af
    or a
    ld a,(hl)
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
