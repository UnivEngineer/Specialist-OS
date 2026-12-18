glintBits       = 3900h
digitBits       = 3B00h
titleProjection = 3B50h
headerBits      = solarField+800
    ; Максимальный индекс живого тела равен (105−10)×97. Пустой индекс
    ; не служит целью. Даже от самой дальней клетки кольцо недостижимо.
    ASSERT BH_CENTER+83*97 < ringBits && ringBits+576 <= solarField
    ASSERT CLEAR_END >= ringBits && CLEAR_END <= solarField

;----------------------------------------------------------------------------
; Восстановление поля после обеих симуляций в HIGH SCORES и на заставке.
; вход: MAIN, DI, стек игры, параметров нет.
; выход: восстановлено поле от BH_FORCE до ringBits. SP сохранён, AF, BC, DE, HL меняются.
;----------------------------------------------------------------------------
gameField:
    ld a,low (compactRing+1)
    ld (setSize.last+1),a
    ld hl,0
    add hl,sp
    ld (.stack+1),hl
    ld sp,CLEAR_END
    ld hl,0
    ld b,0
.clear:
    DUP (CLEAR_END-BH_FORCE)/512
        push hl
    EDUP
    dec b
    jp nz,.clear
.stack:
    ld sp,0
    ld bc,quadrant
    ld hl,BH_CENTER
    ld de,96
    call half
    ld bc,quadrant
    ld hl,BH_CENTER
    ld de,-96
    jp half

;----------------------------------------------------------------------------
; вход: HL — исходная маска размера, DE — ringBits.
; выход: восемь сдвигов текущего кольца. Меняются AF, BC, DE, HL.
;----------------------------------------------------------------------------
ringStart:
    ld bc,54
    call copyBytes
    xor a
    ld b,18
.pad:
    ld (de),a
    inc de
    dec b
    jp nz,.pad
    ld h,d
    ld l,e
    ld bc,-72
    add hl,bc
    ld a,7
.shift:
    push af
    ld b,h
    ld c,l
    ld a,l
    add a,72
    ld (.last+1),a
    ld a,18
.left:
    push af
    ld a,(hl)
    or a
    rra
    ld (de),a
    inc hl
    inc de
    pop af
    dec a
    jp nz,.left
.right:
    ld a,(bc)
    rra
    ld a,(hl)
    rra
    ld (de),a
    inc bc
    inc hl
    inc de
    ld a,l
.last:
    cp 0
    jp nz,.right
    pop af
    dec a
    jp nz,.shift
    ret

;----------------------------------------------------------------------------
; вход: HL — центр, DE — шаг по Y, BC — модуль силы на четверти поля.
; выход: записаны 12 строк с отражением по X, меняются все регистры и флаги.
;----------------------------------------------------------------------------
half:
    ld a,12
.row:
    push af
    push de
    push hl
    ld d,h
    ld e,l
    dec de
    inc hl
.cell:
    ld a,(bc)
    ld (hl),a
    inc hl
    cpl
    inc a
    ld (de),a
    dec de
    inc bc
    ld a,l
    and 31
    cp 12
    jp nz,.cell
    pop hl
    pop de
    add hl,de
    pop af
    dec a
    jp nz,.row
    ret
quadrant:
    INCBIN "../../bin/blackhole/q.bin"
compactRing:
    INCBIN "../../bin/blackhole/compact-ring.bin"
    defs 18
    ASSERT $ <= BH_X

;----------------------------------------------------------------------------
; вход: MAIN, после заставки до prepare. Таймер свободен.
; выход: десять записей в board, пустые при первом старте. При недоступном
;        диске или чужом файле запись отключена. Регистры и флаги меняются.
;----------------------------------------------------------------------------
loadScores:
    xor a
    ld (remember),a
    ld hl,board
    ld b,SCORE_BYTES
    xor a
.zero:
    ld (hl),a
    inc hl
    dec b
    jp nz,.zero
    ld hl,signature
    ld de,board
    ld bc,4
    call copyBytes
    IF IS_MXOS
    ld c,MEM_RAMDISK_STATUS
    ld a,MEM_OP_RAMDISK
    MXOS_CALL_REGS MXOS_DOS_MEMORY
    ret c
    ld a,c
    cp 1
    ret nz
    ld a,e
    add a,'A'
    ld (scorePath),a
    ld hl,scorePath
    ld (scoreIO),hl
    ld hl,fileBuffer
    ld (scoreIO+2),hl
    ld hl,SCORE_BYTES
    ld (scoreIO+4),hl
    ld hl,scoreIO
    call fileReadAll
    jp nc,.read
    cp DOS_ERR_NOT_FOUND
    ret nz
    jp .enable
.read:
    ld hl,(scoreIO+6)
    ld a,h
    or a
    ret nz
    ld a,l
    cp SCORE_BYTES
    ret nz
    ld hl,fileBuffer
    ld de,board
    ld b,4
.check:
    ld a,(de)
    cp (hl)
    ret nz
    inc hl
    inc de
    dec b
    jp nz,.check
    IF 4*BH_N+TIME_MAX+PERFECT < 254
        ld bc,ROW_LEN
        ld d,10
.validate:
        ld a,(hl)
        cp 4*BH_N+TIME_MAX+PERFECT+2
        ret nc
        add hl,bc
        dec d
        jp nz,.validate
    ENDIF
    call importScores
.enable:
    ld a,1
    ld (writable),a
    ENDIF
    ret
signature: db "BH",1,BH_N

;----------------------------------------------------------------------------
; вход: MAIN, DI, стек игры после заставки.
; выход: поле игры и смещения строк готовы. Меняются AF, BC, DE, HL.
;----------------------------------------------------------------------------
prepare:
    call gameField
;----------------------------------------------------------------------------
; вход: MAIN после заставки или таблицы рекордов. Параметров нет.
; выход: на месте таблицы скоростей восстановлены индексы. Меняются AF, BC, DE, HL.
;----------------------------------------------------------------------------
prepareRows:
    ld hl,0
    ld (BH_ROWS),hl
    ; Смещения строк с учётом сдвига начала координат на (10,10).
    ld hl,96-970
    ld bc,BH_ROWS+2
    ld de,96
.rows:
    ld a,l
    ld (bc),a
    inc c
    ld a,h
    ld (bc),a
    inc c
    add hl,de
    ld a,c
    or a
    jp nz,.rows
    ret
