; Исходная строка грунта для восьми экранных столбцов с общим атрибутом.
; В каждой полосе исходные Y не убывают. Бит 1 увеличивает исходный Y,
; бит 0 выдаёт его очередной экранной строке. На 160 строк хватает 320 бит.
; Для обычного кратера быстрее пары «длина участка, начальный Y». Старший бит
; длины отмечает постоянный Y, без него Y растёт на единицу с каждой строкой.
SOIL_TOP        = 96
SOIL_RECORD     = (256-SOIL_TOP)/4

soilReset:
    ld hl,sceneSample.sample
    ld (sceneSample.source+1),hl
    ld hl,ringTileInk.sample
    ld (ringTileInk.source+1),hl
    xor a
    ld (soilOpen.cached+1),a
    ld (soilSlots),a
    ld hl,soilTouched
    ld b,SCREEN_COLUMNS
.clear:
    ld (hl),a
    inc l
    dec b
    jp nz,.clear
    ret

; A=экранная страница, выход HL=запись полосы. Меняются AF/DE.
soilRecord:
    sub SCREEN_FIRST_PAGE
    ld l,a
    ld h,0
    ld d,h
    ld e,l
    add hl,hl
    add hl,hl
    add hl,de
    DUP 3
    add hl,hl
    EDUP
    ld de,soilStreams
    add hl,de
    ret

; A=экранная страница. Развернуть рабочую полосу для осыпания.
soilOpen:
.cached: cp 0
    ret z
    ld (.cached+1),a
    ld hl,sceneSample.mapped
    ld (sceneSample.source+1),hl
    ld hl,ringTileInk.mapped
    ld (ringTileInk.source+1),hl
    sub SCREEN_FIRST_PAGE
    ld l,a
    ld h,HIGH soilTouched
    ld c,(hl)
    ld a,c
    cp 3
    jp nc,.select
    ld a,(soilSlots)
    or a
    jp z,.temporary
    ld a,(soilSlots)
    dec a
    ld (soilSlots),a
    ld e,a
    ld d,0
    push hl
    ld hl,soilSlotPages
    add hl,de
    ld a,(hl)
    pop hl
    ld (hl),a
    call soilPalette
    jp .decode
.temporary:
    ld a,HIGH wideOctant        ; После стирания круга здесь свободны строки палитры.
    call soilPalette
    ld a,HIGH soilRows
.decode:
    call .select
    ld a,c
    or a
    jp nz,.unpack
.identityPage: ld hl,soilRows+SOIL_TOP
.identity:
    ld (hl),l
    inc l
    jp nz,.identity
    ret
.select:
    ld (.identityPage+2),a
    ld (.unpackPage+2),a
    ld (fallStep.material+1),a
    ld (fallMultiStep.material+1),a
    ld (fallStep.fullPage+1),a
    ld (soilLookup.current+1),a
    cp HIGH soilRows
    jp nz,.palette
    ld a,HIGH wideOctant
.palette:
    ld (fallStep.palette+1),a
    ret
.unpack:
    ld a,(.cached+1)
    call soilRecord
.unpackPage: ld de,soilRows+SOIL_TOP
    dec c
    jp nz,.bits
.run:
    ld a,(hl)
    inc hl
    ld b,a
    and 127
    ld c,a
    ld a,b
    add a,a
    ld a,(hl)
    inc hl
    jp c,.flat
.rise:
    ld (de),a
    inc a
    inc e
    dec c
    jp nz,.rise
    jp .more
.flat:
    ld (de),a
    inc e
    dec c
    jp nz,.flat
.more:
    ld a,e
    or a
    jp nz,.run
    ret
.bits:
    ld c,e
    ld b,080h
.next:
    call soilNext
    ld a,c
    ld (de),a
    inc e
    jp nz,.next
    ret

; HL=битовый поток, B=сдвиговый регистр с маркером конца, C=исходный Y.
soilNext:
    call soilBit
    ret nc
    inc c
    jp soilNext
soilBit:
    ld a,b
    add a,a
    jp nz,.ready
    ld a,(hl)
    inc hl
    rla
.ready:
    ld b,a
    ret

; Сжать рабочую полосу. Если пары не поместились, битовая запись
; в том же месте вмещает любое неубывающее отображение строк.
soilSave:
    ld a,(soilOpen.cached+1)
    sub SCREEN_FIRST_PAGE
    ld l,a
    ld h,HIGH soilTouched
    ld a,(hl)
    cp 3
    ret nc
    ld a,HIGH soilRows
.pack:
    ld (.runPage+2),a
    ld (.bitPage+2),a
    ld a,(soilOpen.cached+1)
    call soilRecord
    ex de,hl
.runPage: ld hl,soilRows+SOIL_TOP
    ld b,SOIL_RECORD/2
.run:
    push hl
    ld a,(hl)
    inc l
    jp z,.riseEnd
    cp (hl)
    jp z,.flat
.rise:
    inc a
    cp (hl)
    jp nz,.riseEnd
    inc l
    jp nz,.rise
.riseEnd:
    ld c,0
    jp .length
.flat:
    inc l
    jp z,.flatEnd
    cp (hl)
    jp z,.flat
.flatEnd:
    ld c,128
.length:
    ld a,l
    pop hl
    sub l
    cp 128
    jp c,.fits
    ld a,127
.fits:
    or c
    ld (de),a
    inc de
    and 127
    ld c,(hl)
    add a,l
    ld l,a
    ld a,c
    ld (de),a
    inc de
    ld a,l
    or a
    ld a,1
    jp z,.mode
    dec b
    jp nz,.run
    ld a,(soilOpen.cached+1)
    call soilRecord
    ex de,hl
.bitPage: ld hl,soilRows+SOIL_TOP
    ld c,l
    ld b,1
.advances:
    ld a,c
    cp (hl)
    jp nc,.rowBit
    inc c
    scf
    call .bit
    jp .advances
.rowBit:
    or a
    call .bit
    inc l
    jp nz,.advances
.pad:
    ld a,b
    cp 1
    ld a,2
    jp z,.mode
    ld a,b
    or a
    call .bit
    jp .pad
.mode:
    ld c,a
    ld a,(soilOpen.cached+1)
    sub SCREEN_FIRST_PAGE
    ld l,a
    ld h,HIGH soilTouched
    ld (hl),c
    ret
.bit:
    ld a,b
    rla
    ld b,a
    ret nc
    ld (de),a
    inc de
    ld b,1
    ret

; HL=VRAM. Подставить в L исходный Y, сохранить H/BC/DE.
soilLookup:
    ld a,l
    cp SOIL_TOP
    ret c
    ld a,(soilOpen.cached+1)
    cp h
    jp nz,.other
    ld a,h
.current: ld h,HIGH soilRows
    ld l,(hl)
    ld h,a
    ret
.other:
    push hl
    ld a,h
    sub SCREEN_FIRST_PAGE
    ld l,a
    ld h,HIGH soilTouched
    ld a,(hl)
    or a
    pop hl
    ret z
    cp 3
    jp c,.packed
    push hl
    ld h,a
    ld a,(hl)
    pop hl
    ld l,a
    ret
.packed:
    push bc
    push de
    push hl
    cp 1
    ld a,h
    jp nz,.dense
    ld c,l
    call soilRecord
    ld a,c
    sub SOIL_TOP
    ld c,a
.run:
    ld a,(hl)
    inc hl
    ld b,a
    and 127
    ld e,a
    ld a,c
    sub e
    jp c,.found
    ld c,a
    inc hl
    jp .run
.found:
    ld a,b
    add a,a
    ld a,(hl)
    jp c,.ready
    add a,c
    jp .ready
.dense:
    ld c,l                     ; Произвольное чтение не занимает рабочую полосу осыпи.
    call soilRecord
    ld a,c
    sub SOIL_TOP-1
    ld d,a
    ld c,SOIL_TOP
    ld b,080h
.next:
    call soilNext
    dec d
    jp nz,.next
    ld a,c
.ready:
    pop hl
    ld l,a
    pop de
    pop bc
    ret

; После стирания колец страницы их полуширин и границ свободны до следующего эффекта.
; Полосы обычного кратера хранят развёрнутые строки между кадрами.
soilSlots: DB 0
soilSlotPages: DB HIGH rimLeft,HIGH rimRight,HIGH wideWidths
NUKE_SOIL_SLOTS = $-soilSlotPages
    DB HIGH circlePages,HIGH circleMasks ; В ядерном режиме здесь строится укрупнённый шаг.
SOIL_SLOTS      = $-soilSlotPages
soilCacheEnd:
    xor a
    ld (soilSlots),a
    ld a,(firstPage)
.next:
    push af
    ld (soilOpen.cached+1),a
    sub SCREEN_FIRST_PAGE
    ld l,a
    ld h,HIGH soilTouched
    ld a,(hl)
    cp 3
    call nc,soilSave.pack
    pop af
    ld hl,lastPage
    cp (hl)
    inc a
    jp c,.next
    xor a
    ld (soilOpen.cached+1),a
    ret

; Младшая часть рабочей страницы хранит цвета полных байтов для исходных
; чётных и нечётных строк. Старшие биты после трёх RRCA дают индекс палитры.
soilPalette:
    push af
    push bc
    ld d,a
    ld a,(soilOpen.cached+1)
    ld h,a
    ld l,SOIL_TOP
    call cellTile
    ld b,HIGH tileInks
    ld e,32+SOIL_TOP/8           ; Первые 35 байтов circleMasks хранят записи залпа.
.tile:
    ld c,(hl)
    ld a,(bc)
    ld (de),a
    ld a,c
    cpl
    ld c,a
    ld a,e
    add a,32
    ld e,a
    ld a,(bc)
    ld (de),a
    ld a,e
    sub 31
    ld e,a
    inc hl
    cp 64
    jp c,.tile
    pop bc
    pop af
    ret
