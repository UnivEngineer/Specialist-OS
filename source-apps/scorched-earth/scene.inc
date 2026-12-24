; На всю карту выбирается один цвет грунта. Декор неба хранится отдельно.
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
    ld e,a
    ld d,0
    ld hl,groundColors
    add hl,de
    ld a,(hl)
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
    ret
sceneSky:
    ld hl,terrainMask          ; Все 28 тайлов неба хранятся выше области столкновений.
    ld b,SCREEN_COLUMNS
    xor a
.skyColumn:
    ld l,0
.skyRow:
    ld (hl),0
    inc l
    ld a,l
    cp SKY_ROWS
    jp nz,.skyRow
    inc h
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
    cp SKY_ROWS-6
    jp nc,.starY
    add a,6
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
    add a,6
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
    add a,6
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

    ld (selectSky.lastY+1),a
    ld h,SCREEN_FIRST_PAGE
    ld d,SCREEN_END_PAGE-1
    ld b,0
    ld c,255
    jp paintRect

; B,C=координаты ячейки. Выход HL=адрес в карте рисунков, AF меняется.
stampAddress:
    ld a,b
    add a,HIGH terrainMask
    ld h,a
    ld l,c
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

;---------------------------------------------------------------------------
; Вход sceneSample: HL=адрес VRAM. Вход .fromMask: дополнительно C=маска
; грунта. Вход .sky: HL=адрес в небе, возвращает также BC=строка рисунка.
; Выход: A=биты грунта или неба, E=цвет. HL сохранён, AF/BC/DE меняются.
;---------------------------------------------------------------------------
sceneSample:
    ld a,l
    cp MASK_TOP
    ld c,0
    jp c,.sample
    ld a,h
    add a,MASK_OFFSET
    ld h,a
    ld c,(hl)
    sub MASK_OFFSET
    ld h,a
.sample:
.fromMask:
    ld a,c
    or a
    jp z,.sky
    ld a,(surfaceInk)
    ld e,a
    ld a,(skyInk)
    or e
    ld e,a
    ld a,c
    ret
.sky:
    call selectSky             ; Небо остаётся в своих экранных координатах.
.emptyInk: ld e,0
.skyBits: ld bc,blankTile
    ld a,l
    and 7
    add a,c                    ; Каждый рисунок выровнен на восемь байтов.
    ld c,a
    ld a,(bc)
    ret

; A=номер рисунка, DE=таблица. HL=адрес восьми строк. AF меняется.
skyAddress:
    ld l,a
    ld h,0
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,de
    ret

; Вход HL=VRAM. Сохраняет в sceneSample цвет и адрес текущей ячейки.
; Выход HL и BC сохранены, AF и DE меняются.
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
    call skyAddress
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

; Подготовить палитру декора неба. Вход: время суток выбрано. Все регистры меняются.
initTileInks:
    ld b,FIRST_SKY_TILE
.next:
    ld a,b
.sky:
    ; A — номер тайла. Ищем первую серию с правой границей выше A.
    ld hl,skyPenRuns
.run:
    cp (hl)
    inc hl
    ld e,(hl)
    inc hl
    jp nc,.run
    ld d,0
    SKIP8 .pens
    ld a,(weather)
    cp 3
    ld a,081h                  ; Серая туча на тёмно-синем небе.
    jp z,.store
.pens: ld hl,skyDayPens
    add hl,de
    ld a,(skyInk)
    or (hl)
.store:
    ld h,HIGH tileInks
    ld l,b
    ld (hl),a
    inc b
    ld a,b
    cp TILE_COUNT
    jp c,.next
    ret

; HL=VRAM, выход A=номер рисунка неба. BC/DE сохранены.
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

; Край диска перед землёй. На М-К сохраняем цвет видимого декора в небе.
ringTileInk:
    SKIP16 .surface
    push hl
    call groundBits
    jp nz,.soil
    call skyCell
    or a
    jp z,.soil
    ld l,a
    ld h,HIGH tileInks
    ld a,(hl)
    pop hl
    ret
.soil:
    pop hl
.surface:
    ld a,(surfaceInk)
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

;---------------------------------------------------------------------------
; Восстановить прямоугольник пейзажа из маски и рисунков неба.
; Вход: H..D — экранные полосы, B..C — строки 0..255 включительно.
; Выход: HL=последний байт, BC/DE сохранены, AF меняется. Адрес рисунка
; выбирается раз на ячейку, цвет выставляется только при смене атрибута.
;---------------------------------------------------------------------------
paintRect:
    ld a,c
    inc a                       ; После строки 255 младший байт адреса обнулится.
    ld (.groundEnd+1),a
    ld (.skyEnd+1),a
    ld a,255                    ; В палитре пейзажа нет белого по белому.
    ld (.ink+1),a
.column:
    push hl
    call alarmPoll             ; Восстановление поля после магазина и инвентаря.
    pop hl
    push bc
    push de
    ld l,b
    ld a,h
    add a,MASK_OFFSET
    ld d,a
.first:
    ld a,l
    cp MASK_TOP
    jp c,.sky
    ld e,l
    ld a,(de)
    or a
    jp z,.sky
.ground:
    ld a,(surfaceInk)
    ld b,a
    ld a,(skyInk)
    or b
    call .ink
    ld a,(de)
.groundRow:
    ld (hl),a
    inc l
    ld a,l
.groundEnd: cp 0
    jp z,.endCol
    ld e,l
    ld a,(de)
    or a
    jp nz,.groundRow
.sky:
    push de
    call sceneSample.sky
    ld a,e
    call .ink
    pop de
.skyRow:
    ld a,(bc)
    inc c                       ; Выровненный рисунок заканчивается до смены страницы.
    ld (hl),a
    inc l
    ld a,l
.skyEnd: cp 0
    jp z,.endCol
    and 7
    jp z,.first
    ld a,l
    cp MASK_TOP
    jp c,.skyRow
    ld e,l
    ld a,(de)
    or a
    jp z,.skyRow
    jp .ground
.endCol:
    pop de
    pop bc
    ld a,h
    cp d
    jp z,.done
    inc h
    jp .column
.done:
    ld l,c
    ret
.ink: cp 255
    ret z
    ld (.ink+1),a
    SET_INK
    ret

starTypes:    DB STAR_ID0,STAR_ID1,STAR_ID0,STAR_ID1,STAR_ID2,STAR_ID2,STAR_ID3,STAR_ID4
sceneTheme:   DB 255
weather:      DB 255
skyInk:       DB 0
panelBg:      DB 0


; Вход: HL — адрес VRAM. Выход: A — байт физики, Z для воздуха, BC/DE/HL сохранены.
groundBits:
    ld a,l
    cp MASK_TOP
    jp nc,.read
    xor a
    ret
.read:
    push hl
    ld a,h
    add a,MASK_OFFSET
    ld h,a
    ld a,(hl)
    pop hl
    or a
    ret
