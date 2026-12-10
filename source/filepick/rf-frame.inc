;----------------------------------------------------------------------------
; MXOS. Очистить прямоугольник списка RAMFOS перед возвратом вызывающему.
; Вход: IO_COLOR уже содержит исходную палитру, буфер column находится в DOS.
; Выход: CF/A от FAR при ошибке, иначе CF=0. AF/BC/DE/HL рабочие.
;----------------------------------------------------------------------------
rfClearFrame:
    ld hl,column
    ld c,PICK_HEIGHT
    xor a
    call pickFillTrack
    ld hl,PICK_VIDEO
    ld (brush+MEM_COPY_REQUEST.destinationOffset),hl
    ld b,PICK_BYTES
.column:
    ld hl,brush
    call mx_memcpyFar
    ret c
    ld hl,brush+MEM_COPY_REQUEST.destinationOffset+1
    inc (hl)
    dec b
    jp nz,.column
    xor a
    ret

;----------------------------------------------------------------------------
; MXOS. Компактная форма переходника RAMFOS. Каждая вертикальная полоса
; собирается в batch и передаётся в MAIN целиком до вывода текста.
; вход: framePalette уже установлен, fontStep=2..4. Выход: AF/BC/DE/HL рабочие.
;----------------------------------------------------------------------------
RF_PATH_TOP    = PICK_HEIGHT-PICK_PATH_END-8
RF_PATH_HEIGHT = 10
rfDrawFrame:
    ld a,(framePalette)
    DUP 4
        rlca
    EDUP
    ld (rfPathPalette),a
    ld hl,09000h+PICK_LEFT/8*256+PICK_Y
    ld (brush+4),hl
    ld b,PICK_BYTES
.col:
    ld hl,column
    ld c,PICK_HEIGHT
    xor a
    call pickFillTrack
    ld a,b
    ld de,.left
    cp PICK_BYTES
    jp z,.window
    ld de,.right
    cp 1
    jp z,.window
    ld de,.middle
.window:
    ld hl,column+2
    call .three
    ld a,(de)
    ld c,PICK_HEIGHT-10
    call pickFillTrack
    inc de
    call .three
    ld a,b
    cp PICK_BYTES
    ld a,00Fh
    jp z,.lines
    ld a,b
    cp 1
    ld a,0F0h
    jp z,.lines
    ld a,0FFh
.lines:
    ld hl,column+PICK_TABLE_Y-2
    or (hl)
    ld (hl),a
    ld (column+PICK_TABLE_Y+PICK_TABLE_HEIGHT),a
    ld (column+PICK_HEIGHT-23),a
    ld a,(fontStep)
    cp 4
    ld a,b
    jp z,.twoColumns
    cp PICK_BYTES*2/FILEPICK_RF_COLUMNS+1
    jp z,.divider
    cp PICK_BYTES/FILEPICK_RF_COLUMNS+1
    jp .grid
.twoColumns:
    cp PICK_BYTES/2+1
.grid:
    jp nz,.button
.divider:
    ld hl,column+PICK_TABLE_Y-1
    ld c,PICK_TABLE_HEIGHT+1
    ld a,1
    call pickFillTrack
.button:
    ld a,PICK_BYTES
    sub b
    add a,a
    ld e,a
    ld d,0
    ld hl,rfButtonMasks
    ld a,(fontStep)
    cp 4
    jp nz,.edge
    ld hl,rfButtonMasks8
.edge:
    add hl,de
    ld a,(hl)
    inc hl
    ld e,(hl)
    ld hl,column+PICK_BUTTON_Y-PICK_Y
    or (hl)
    ld (hl),a
    ld (column+PICK_BUTTON_Y-PICK_Y+13),a
    inc hl
    ld c,12
    ld a,e
    or (hl)
    call pickFillTrack
    ld hl,brush
    call mx_memcpyFar
    ; Полоса пути получает обратную палитру целиком, включая поля глифов.
    ld a,b
    cp PICK_BYTES
    jp z,.next
    cp 1
    jp z,.next
    ld hl,(brush+MEM_COPY_REQUEST.destinationOffset)
    ld a,l
    add a,RF_PATH_TOP
    ld l,a
    ld (rfPathBand+MEM_COPY_REQUEST.destinationOffset),hl
    ld a,(rfPathPalette)
    ld (IO_COLOR),a
    ld hl,rfPathBand
    call mx_memcpyFar
    call pickBorderColor
    ld (IO_COLOR),a
.next:
    ld hl,brush+5
    inc (hl)
    dec b
    jp nz,.col
    ld hl,.labels
    ld a,(fontStep)
    sub 2
    ld e,a
    add a,a
    add a,e
    ld e,a
    ld d,0
    add hl,de
    ld a,(fontStep)
    cp 4
    jp z,.shortLabels
    ld de,sortLabel
    call .label
    ld de,cancelLabel
    call .label
    ld de,openLabel
    ld a,(manual)
    cp FILEPICK_RF_SAVE
    jp nz,.label
    ld de,saveLabel
    jp .label
.shortLabels:
    ld de,sortLabel8
    call .label
    ld de,cancelLabel8
    call .label
    ld de,openLabel8
    ld a,(manual)
    cp FILEPICK_RF_SAVE
    jp nz,.label
    ld de,saveLabel8
.label:
    ld a,(hl)
    inc hl
    push hl
    add a,PICK_LEFT/2
    ld h,a
    ld l,PICK_BUTTON_Y+11
    ld a,071h
    call textAt
    pop hl
    ret
.three:
    ld c,3
.byte:
    ld a,(de)
    ld (hl),a
    inc hl
    inc de
    dec c
    jp nz,.byte
    ret
.left:   DB 07Fh,040h,05Fh,050h,05Fh,040h,07Fh
.middle: DB 0FFh,0,0FFh,0,0FFh,0,0FFh
.right:  DB 0FEh,2,0FAh,00Ah,0FAh,2,0FEh
.labels: DB 15,56,104,10,50,98,24,60,104
rfPathPalette: DB 0
rfPathBand:    MEM_COPY_REQUEST 1,column+RF_PATH_TOP,0,0,RF_PATH_HEIGHT
; Для каждого экранного байта — маски горизонтальной кромки и боков кнопок.
    MACRO RF_BUTTON_MASKS first,width1,second,width2,third,width3
    DUP PICK_BYTES,col
edgeMask DEFL 0
sideMask DEFL 0
        DUP 8,bit
px DEFL col*8+bit
        IF (px >= first && px < first+width1) || (px >= second && px < second+width2) || (px >= third && px < third+width3)
edgeMask DEFL edgeMask | (080h >> bit)
        ENDIF
        IF px == first || px == first+width1-1 || px == second || px == second+width2-1 || px == third || px == third+width3-1
sideMask DEFL sideMask | (080h >> bit)
        ENDIF
        EDUP
        DB edgeMask,sideMask
    EDUP
    ENDM
rfButtonMasks:  RF_BUTTON_MASKS 16,64,96,80,192,80
rfButtonMasks8: RF_BUTTON_MASKS  4,76,82,100,184,100
