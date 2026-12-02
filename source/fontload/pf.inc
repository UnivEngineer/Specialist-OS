    ld a,(packing)
    IFDEF BANKED_DOS_BUILD
    cp 10
    jp z,pfScalarRF
    or a
    jp nz,imageError
    ld hl,(body+37)
    ld de,0806h
    call cmp_hl_de
    jp nz,imageError
    ld hl,2048
    call checkRasterSize
    ret c
    ELSE
    cp 11
    jp z,pfSmall
    cp 10
    jp z,pfScalarRF
    cp 6
    jp nc,pfSeven
    cp 3
    jp nc,pfFour
    ld a,(body+38)
    ld h,a
    ld l,0
    call checkRasterSize
    ret c
    ld a,(body+38)
    cp 8
    jp z,pfEight
    cp 10
    jp nz,imageError
    ld a,(rfSource)
    ld (body+FONT_PRESET_RF_FLAG),a
    or a
    jp z,pfEight
    ; Раскрыть алиасы RAMFOS до 256 позиций. Рамки замещают только 80h..86h.
    ld hl,flat+128*8
    ld de,flat+192*8
    ld bc,64*8
    call moveBytesForward
    ld hl,flat+8
    ld de,flat+128*8
    ld bc,7*8
    call moveBytesForward
    ENDIF
pfEight:
    ld hl,(rasterTarget)
    ex de,hl
    ld a,(body+38)
    cp 10
    jp nz,.start
    inc d
.start:
    ld hl,flat
    ld a,(body+37)
    cp 8
    ld a,255
    jp z,.mask
    ld a,63
.mask:
    ld (pfMask+1),a
    xor a
    ld (pfCount+1),a
    ld b,8
.row:
    push bc
    push hl
    call pfRow
    pop hl
    inc hl
    pop bc
    dec b
    jp nz,.row
    IFDEF BANKED_DOS_BUILD
    jp finishImage
    ELSE
    ld a,(body+38)
    cp 10
    call z,pfMargins
    ld a,(packing)
    cp 1
    jp nz,finishImage
    ld hl,(rasterBytes)
    ld b,h
    ld c,l
    ld hl,(rasterTarget)
    jp packSix
    ENDIF
; HL — строка первого плоского глифа, DE — приёмник. pfCount задаёт 256 (0) или 128 глифов.
pfRow:
    ld a,e
pfCount: add a,0
    ld (pfRowEnd+1),a
    ld bc,8
pfRowLoop:
    ld a,(hl)
pfMask: and 63
    ld (de),a
    inc de
    add hl,bc
pfRowEnd: ld a,0
    cp e
    jp nz,pfRowLoop
    ret
    IFNDEF BANKED_DOS_BUILD
pfMargins:
    ld hl,(rasterTarget)
    ex de,hl
    ld hl,flat
    ld c,0
    call pfMargin
    ld hl,(rasterTarget)
    ld de,9*256
    add hl,de
    ex de,hl
    ld hl,flat+7
    ld c,0
    call pfMargin
    ld a,(rfSource)
    or a
    ret nz
    ; Прописная Ё: две точки, просвет и семь полных строк буквы Е.
    ld hl,(rasterTarget)
    ld de,0B3h
    add hl,de
    inc h
    ld a,(hl)
    ld (hl),0
    dec h
    ld (hl),a
    inc h
    inc h
    ex de,hl
    ld hl,(rasterTarget)
    ld bc,0100h+0E5h
    add hl,bc
    ld b,7
.yo:
    ld a,(hl)
    ld (de),a
    inc h
    inc d
    dec b
    jp nz,.yo
    ret
pfMargin:
    ld a,(rfSource)
    or a
    jp z,.standard
    ld a,(hl)
    or a
    jp m,.ink
    jp .blank
.standard:
    ld a,c
    cp 80h
    jp c,.blank
    cp 93h
    jp c,.ink
    cp 0A0h
    jp c,.blank
    cp 0BFh
    jp nc,.blank
    cp 0A3h
    jp z,.blank
    cp 0B3h
    jp z,.blank
.ink:
    ld a,(hl)
    and 63
    jp .store
.blank:
    xor a
.store:
    ld (de),a
    inc de
    push bc
    ld bc,8
    add hl,bc
    pop bc
    inc c
    jp nz,pfMargin
    ret
    ENDIF
pfScalarRF:
    ld hl,1792
    call checkRasterSize
    ret c
    ld a,(rfSource)
    or a
    jp z,imageError
    ld hl,(rasterTarget)
    ld c,0
.map:
    ld a,c
    cp 80h
    jp c,.store
    cp 87h
    jp c,.frame
    cp 0C0h
    jp c,.store
    sub 64
    jp .store
.frame:
    sub 07Fh
.store:
    ld (hl),a
    inc hl
    inc c
    jp nz,.map
    ex de,hl
    ld hl,flat
    ld bc,1536
    call moveBytesForward
    jp finishImage
checkRasterSize:
    ex de,hl
    ld hl,(rasterBytes)
    call cmp_hl_de
    ret z
    jp imageError
    IFNDEF BANKED_DOS_BUILD
pfFour:
    ld hl,2048
    cp 5
    jp nz,.check
    ld hl,1024
.check:
    call checkRasterSize
    ret c
    ld hl,(rasterTarget)
    ex de,hl
    ld a,(packing)
    cp 5
    jp z,pfFourCompact
    ; У Packed обе половины видеобайта одинаковы, у Fast хранится только старшая.
    ld hl,pfFourPacked
    cp 4
    jp nz,.ready
    ld hl,pfFourHigh
.ready:
    ld (pfFourRow+1),hl
    ld b,8
    ld hl,flat
pfFourNext:
    push bc
    push hl
    ld bc,8
pfFourRow: call pfFourPacked
    pop hl
    inc hl
    pop bc
    dec b
    jp nz,pfFourNext
    jp finishImage
    MACRO PF_FOUR_ROW name,packed
name:
    ld a,e
    ld (.end+1),a
.loop:
    DUP 8
    ld a,(hl)
    rlca
    rlca
    rlca
    rlca
    IF packed
    xor (hl)
    and 0F0h
    xor (hl)
    ELSE
    and 0F0h
    ENDIF
    ld (de),a
    inc de
    add hl,bc
    EDUP
.end: ld a,0
    cp e
    jp nz,.loop
    ret
    ENDM
    PF_FOUR_ROW pfFourPacked,1
    PF_FOUR_ROW pfFourHigh,0
pfFourCompact:
    ld hl,flat
    ld b,128
.glyph:
    ld c,8
.line:
    call pfPair
    inc hl
    dec c
    jp nz,.line
    push de
    ld de,8
    add hl,de
    pop de
    dec b
    jp nz,.glyph
    jp finishImage
pfPair:
    push bc
    push hl
    ld a,(hl)
    rlca
    rlca
    rlca
    rlca
    and 0F0h
    ld bc,8
    add hl,bc
    ld b,a
    ld a,(hl)
    and 0Fh
    or b
    ld (de),a
    inc de
    pop hl
    pop bc
    ret
pfSeven:
    cp 9
    ld hl,1024
    jp z,.check
    ld hl,2048
    cp 8
    jp z,.check
    ld hl,3072
.check:
    call checkRasterSize
    ret c
    ld hl,flat+0E0h*8
    ld de,flat+060h*8
    ld bc,31*8
    call moveBytesForward
    ld hl,flat+127*8
    ld b,8
.clear:
    ld (hl),0
    inc hl
    dec b
    jp nz,.clear
    ld a,128
    ld (pfCount+1),a
    ld a,63
    ld (pfMask+1),a
    ld hl,(rasterTarget)
    ex de,hl
    ld hl,flat
    ld b,4
.row:
    push bc
    push hl
    call pfRow
    pop hl
    push hl
    inc hl
    inc hl
    inc hl
    inc hl
    call pfRow
    pop hl
    inc hl
    pop bc
    dec b
    jp nz,.row
    ld a,(packing)
    cp 9
    jp z,finishImage
    ld hl,(rasterTarget)
    jp prepareSeven

;----------------------------------------------------------------------------
; MXOS
; Собрать компактный растр Small из плоского KOI8.
; вход: flat содержит 256 глифов, rasterTarget задаёт начало таблицы.
; выход: 162 глифа по 8 строк, CF=0. При неверном формате CF=1.
; AF, BC, DE, HL изменяются.
;----------------------------------------------------------------------------
pfSmall:
    ld a,(rfSource)
    or a
    jp nz,imageError
    ld hl,256+162*8+8
    call checkRasterSize
    ret c
    ld hl,(rasterTarget)
    ex de,hl
    ld hl,.map
    ld bc,256
    call moveBytesForward
    ld hl,flat+32*8
    ld bc,95*8
    call .copy
    ld hl,.rectangle
    ld bc,8
    call .copy
    ld hl,flat+192*8
    ld bc,64*8
    call .copy
    ld hl,flat+0A3h*8
    ld bc,8
    call .copy
    ld hl,flat+0B3h*8
    ld bc,8
    call .copy
    ld b,8
    xor a
.blank:
    ld (de),a
    inc de
    dec b
    jp nz,.blank
    ret
.map: INCBIN "fonts/compact-map.bin"
.copy:
    ld a,(hl)
    and 63
    ld (de),a
    inc hl
    inc de
    dec bc
    ld a,b
    or c
    jp nz,.copy
    ret
.rectangle: DB 63,33,33,33,33,33,63,0
    ENDIF
