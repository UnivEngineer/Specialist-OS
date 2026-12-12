; Цветная карта хранит точные высоты на стыках восьмипиксельных полос.
; Между соседними узлами проходит отрезок с шагом по X в один пиксель.
strataNew:
    ld c,0
.node:
    ld a,c
    cp SCREEN_COLUMNS
    ld h,a
    ld d,080h
    jp nz,.left
    dec h
    ld d,1                     ; Крайний правый узел берёт поверхность в X=383.
.left:
    ld a,h
    add a,HIGH terrainMask
    ld h,a
    ld l,HUD_END
.surface:
    ld a,(hl)
    and d
    jp nz,.height
    inc l
    jp nz,.surface
    dec l
.height:
    ld a,l
    sub 64
    jp nc,.relative
    xor a
.relative:
    ld b,a
    ld a,c
    or a
    ld a,b
    jp z,.filtered
.anchor: add a,0                ; Сглаженный склон задаёт только общий уклон слоёв.
    rra
.filtered:
    ld (.anchor+1),a
    ld b,a
    ld a,(rockPhase)
    add a,c
    inc a
    and 63
    ld e,a
    ld d,0
    ld hl,soilDepth
    add hl,de
    ld a,b
    add a,(hl)
    ld b,a
    push de
    ld e,c
    ld hl,soilNodes
    add hl,de
    ld (hl),b
    pop de
    push de
    ld a,e
    add a,23
    and 63
    ld e,a
    ld hl,soilDepth
    add hl,de
    ld a,(hl)
    or a
    rra
    add a,36
    add a,b
    jp nc,.lower
    ld a,255
.lower:
    ld e,c
    ld hl,subsoilNodes
    add hl,de
    ld (hl),a
    pop de
    ld hl,rockRoof
    add hl,de
    ld b,(hl)
    ld hl,rockFloor
    add hl,de
    ld a,(hl)
    ld e,c
    ld hl,roofNodes
    add hl,de
    ld (hl),b
    ld hl,floorNodes
    add hl,de
    ld (hl),a
    inc c
    ld a,c
    cp SCREEN_COLUMNS+1
    jp c,.node

    ld hl,sceneTiles
    ld b,0
.column:
    push hl
    ld e,b
    ld d,0
    ld hl,soilNodes
    call strataRange
    add a,8
    ld (.bounds),a
    ld a,c
    add a,8
    ld (.bounds+1),a
    ld hl,subsoilNodes
    call strataRange
    add a,8
    ld (.bounds+2),a
    ld a,c
    add a,8
    ld (.bounds+3),a
    ld hl,roofNodes
    call strataRange
    ld (.roof+1),a
    ld a,c
    ld (.roofEnd+1),a
    ld hl,floorNodes
    call strataRange
    ld (.floor+1),a
    ld a,c
    ld (.floorEnd+1),a
    ; Сошедшиеся кровля и подошва означают участок без камня.
    ld hl,roofNodes
    add hl,de
    ld c,(hl)
    ld hl,floorNodes
    add hl,de
    ld a,c
    cp (hl)
    jp nz,.ready
    inc hl
    ld c,(hl)
    ld hl,roofNodes+1
    add hl,de
    ld a,c
    cp (hl)
    jp nz,.ready
    ld a,32
    ld (.roof+1),a
.ready:
    pop hl
    ld c,FIRST_SOIL_ROW
.tile:
    push hl
    ld hl,.bounds
    ld de,0
.layer:
    ld a,c
    sub (hl)
    inc hl
    jp nc,.atSeam
    cp 253
    jp c,.texture
    jp .fade
.atSeam:
    ld a,c
    sub (hl)
    inc hl
    jp c,.join
    jp z,.join
    inc e
    cp 4
    jp c,.fade
    ld a,e
    cp 2
    jp z,.texture
    jp .layer
.join:
    ld a,SOIL_JOIN
    add a,e
    jp .pop
.fade:
    ld hl,(themeTable)
    add hl,de
    ld a,b
    xor c
    and 1
    or (hl)
    add a,FADE_BASE
    jp .pop
.texture:
    ld hl,(themeTable)
    add hl,de
    ld a,b
    xor c
    and 1
    or (hl)
.pop:
    pop hl
.rock:
    ld (hl),a
    ld a,c
    and 15
.roof: cp 0
    jp c,.nearRoof
.floorEnd: cp 0
    jp c,.inside
    jp nz,.nearFloor
.inside:
.roofEnd: cp 0
    jp c,.crest
    jp z,.crest
.floor: cp 0
    jp nc,.foot
    push hl
    ld hl,(themeTable)
    ld de,3
    add hl,de
    ld a,b
    xor c
    and 1
    or (hl)
    add a,FADE_BASE             ; Внутри линзы учитываем её кровлю и подошву.
    pop hl
    jp .stone
.crest:
    ld a,ROCK_EDGE
    jp .contact
.foot:
    ld a,ROCK_EDGE+3
.contact:
    add a,e
.stone:
    ld (hl),a
    jp .next
.nearRoof:
    ld a,(.roof+1)
    cp 32                       ; Линзы в этой полосе нет.
    jp z,.next
    ld d,a
    ld a,c
    and 15
    sub d
    cp 253
    jp c,.next
    jp .markFade
.nearFloor:
    ld a,(.floorEnd+1)
    ld d,a
    ld a,c
    and 15
    sub d
    cp 4
    jp nc,.next
.markFade:
    ld a,(hl)
    cp FADE_BASE
    jp nc,.next
    add a,FADE_BASE
    ld (hl),a
.next:
    inc hl
    inc c
    ld a,c
    cp 32
    jp c,.tile
    inc b
    ld a,b
    cp SCREEN_COLUMNS
    jp c,.column
    ret

.bounds: DS 4

; HL=таблица, DE=номер полосы. A/C — верхний и нижний тайлы её границы.
strataRange:
    add hl,de
    ld a,(hl)
    inc hl
    cp (hl)
    jp c,.sorted
    ld c,a
    ld a,(hl)
    jp .rows
.sorted:
    ld c,(hl)
.rows:
    push af
    ld a,c
    rrca
    rrca
    rrca
    and 31
    ld c,a
    pop af
    rrca
    rrca
    rrca
    and 31
    ret

; Подготовить восемь строк для selectTile. Биты снизу от линии — единицы.
; У каменной линзы учитываем обе границы даже в ячейке с её остриём.
strataGlyph:
    push bc
    ld c,a
    ld a,(selectTile.lastX+1)
    sub SCREEN_FIRST_PAGE
    ld e,a
    ld d,0
    ld a,c
    cp ROCK_EDGE
    jp nc,.rock
    ld hl,soilNodes
    cp SOIL_JOIN
    jp z,.soil
    ld hl,subsoilNodes
.soil:
    add hl,de
    ld a,(selectTile.lastY+1)
    sub 64
    ld de,seamRaster
    call strataLine
    jp .ready
.rock:
    push bc
    push de
    ld hl,roofNodes
    add hl,de
    ld a,(selectTile.lastY+1)
    and 127
    push af
    ld de,seamRaster
    call strataLine
    pop af
    pop de
    ld hl,floorNodes
    add hl,de
    ld de,rockRaster
    call strataLine
    pop bc
    ld a,c
    cp ROCK_EDGE+3
    sbc a,a
    cpl
    ld c,a                     ; У подошвы единицы принадлежат нижней почве.
    ld hl,seamRaster
    ld de,rockRaster
    ld b,8
.lens:
    ld a,(de)
    cpl
    and (hl)
    xor c
    ld (hl),a
    inc hl
    inc de
    dec b
    jp nz,.lens
.ready:
    ld hl,seamRaster
    pop bc
    ret

; A=верх строки 8×8, HL=два узла Y, DE=выровненный выход на восемь байтов.
; Находим Y для каждого X в Q8.8, затем заливаем маски сверху вниз.
strataLine:
    ld (.row+1),a
    ex de,hl
    ld (.raster+1),hl
    push hl
    ld b,8
    xor a
.clear:
    ld (hl),a
    inc l
    dec b
    jp nz,.clear
    ex de,hl
    ld b,(hl)
    inc hl
    ld a,(hl)
    sub b
    ld l,a
    add a,a
    sbc a,a
    ld h,a
    DUP 5
    add hl,hl
    EDUP
    ex de,hl
    ld h,b
    ld l,128
    ld b,080h
.point:
    ld a,h
.row: sub 0
    jp nc,.clip
    xor a
.clip:
    cp 8
    jp nc,.step
    push hl
.raster: ld hl,0
    add a,l
    ld l,a
    ld a,b
    or (hl)
    ld (hl),a
    pop hl
.step:
    add hl,de
    ld a,b
    rrca
    ld b,a
    jp nc,.point
    pop hl
    ld b,8
    xor a
.fill:
    or (hl)
    ld (hl),a
    inc l
    dec b
    jp nz,.fill
    ret

; Свести узор к цвету границы отдельно для каждого X. seamRaster временно
; хранит восемь вертикальных масок, старший бит соответствует верхней строке.
strataFade:
    push bc
    push af
    ld de,tileBits
    call selectTile.bits
    ld (.texture+1),hl
    ld hl,seamRaster
    xor a
    ld b,8
.clear:
    ld (hl),a
    inc l
    dec b
    jp nz,.clear
    ld a,(selectTile.lastX+1)
    sub SCREEN_FIRST_PAGE
    ld e,a
    ld d,0
    pop af
    and 0FEh
    ld hl,(themeTable)
    inc hl
    inc hl
    inc hl
    cp (hl)
    jp z,.rock
    ld a,(selectTile.lastY+1)
    sub 64
    ld hl,soilNodes
    call strataBand
    ld hl,subsoilNodes
    call strataBand
.rock:
    ld hl,roofNodes
    add hl,de
    ld b,(hl)
    inc hl
    ld c,(hl)
    ld hl,floorNodes
    add hl,de
    ld a,(hl)
    cp b
    jp nz,.lens
    inc hl
    ld a,(hl)
    cp c
    jp z,.transpose
.lens:
    ld a,(selectTile.lastY+1)
    and 127
    ld hl,roofNodes
    call strataBand
    ld hl,floorNodes
    call strataBand
.transpose:
.texture: ld de,0
    ld b,8
    ld hl,fadeRaster
.row:
    push hl
    ld hl,seamRaster
    xor a
    ld c,a
    DUP 8
    ld a,(hl)
    add a,a
    ld (hl),a
    ld a,c
    rla
    ld c,a
    inc l
    EDUP
    ld a,(de)
    or c
    pop hl
    ld (hl),a
    inc l
    inc de
    dec b
    jp nz,.row
    ld hl,fadeRaster
    pop bc
    ret

; A=верх тайла в системе координат узлов, DE=полоса. Оба сохраняются.
; Для дальних отрезков достаточно сравнить крайние высоты.
strataBand:
    add hl,de
    ld b,(hl)
    inc hl
    ld c,(hl)
    push af
    sub 16
    ld (.bias+1),a
    ld a,b
    sub c
    jp c,.ascending
    ld a,c
    ld c,b
    ld b,a
.ascending:
    pop af
    push af
    add a,23
    cp b
    jp c,.done
    sub 39
    jp c,.near
    cp c
    jp z,.near
    jp nc,.done
.near:
    push de
    ld a,(hl)
    dec hl
    ld b,(hl)
    sub b
    ld l,a
    add a,a
    sbc a,a
    ld h,a
    DUP 5
    add hl,hl
    EDUP
    ex de,hl
    ld h,b
    ld l,128
    ld c,0
.point:
    ld a,h
.bias: sub 0
    cp 40
    jp nc,.step
    push hl
    push de
    cp 13                      ; При смещениях −3..9 весь столбец одноцветный.
    jp c,.lookup
    sub 13
    cp 13
    jp c,.full
.lookup:
    add a,a
    add a,a
    ld e,a
    ld a,c
    and 3
    or e
    ld e,a
    ld d,0
    ld hl,strataHalo
    add hl,de
    ld a,(hl)
    jp .mask
.full:
    ld a,255
.mask:
    ld hl,seamRaster
    ld d,0
    ld e,c
    add hl,de
    or (hl)
    ld (hl),a
    pop de
    pop hl
.step:
    add hl,de
    inc c
    ld a,c
    cp 8
    jp c,.point
    pop de
.done:
    pop af
    ret
