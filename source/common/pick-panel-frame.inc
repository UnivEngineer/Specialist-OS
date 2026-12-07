;----------------------------------------------------------------------------
; MXOS. Построить две вложенные рамки и разделитель между колонками.
; Вход: frameTop, frameHeight, framePalette, frameScroll и frameThumb.
; Выход: рамка в VRAM. UI_GFX пишет столбцы прямо в MAIN, автономная
; форма передаёт их из DOS, повторно используя растр среднего столбца.
; AF/BC/DE/HL рабочие.
;----------------------------------------------------------------------------
pickPanelFrame:
    IFNDEF PICK_FRAME_MAIN
    ld a,(framePalette)
    ld (IO_COLOR),a
    ENDIF
    ld a,(frameScroll)
    or a
    jp m,pickPanelPatch
    ld a,(frameTop)
    ld l,a
    ld h,high FILEPICK_VIDEO
    ld (frameDestination),hl
    ld b,FILEPICK_WIDTH
.col:
    ld de,panelHeaderLeft
    ld a,b
    cp FILEPICK_WIDTH
    jp z,.build
    ld de,panelHeaderRight
    cp 1
    jp z,.build
    ld de,panelHeaderMiddle
    cp FILEPICK_WIDTH/2+1
    jp z,.build
    IFNDEF PICK_FRAME_MAIN
    cp FILEPICK_WIDTH-1
    jp z,.build
    cp FILEPICK_WIDTH/2
    jp nz,.copy
    ENDIF
.build:
    call .column
    ld c,FILEPICK_ROW_STEP
    xor a
    call .fill
    ld c,7
.header:
    ld a,(de)
    ld (hl),a
    inc hl
    inc de
    dec c
    jp nz,.header
    ld a,(frameHeight)
    sub 44
    ld c,a
    ld a,b
    cp FILEPICK_WIDTH/2+1
    ld a,(de)
    jp nz,.side
    inc a                       ; Один пиксель внутреннего разделителя.
.side:
    call .fill
    ld c,3
.bottom:
    dec de
    ld a,(de)
    ld (hl),a
    inc hl
    dec c
    jp nz,.bottom
    ld c,25-12                  ; Нижние 12 пикселей занимает ряд кнопок.
    xor a
    call .fill
    ld a,b
    cp 1
    jp nz,.copy
    ld a,(frameScroll)
    or a
    jp z,.copy
    call .column
    ld de,2*FILEPICK_ROW_STEP
    add hl,de
    ld a,(frameHeight)
    sub 50
    ld c,a
    ld a,02Ah
    call .fill
    ld a,(frameThumb)
    ld e,a
    ld d,0
    call .column
    add hl,de
    ld c,6
    ld a,03Eh
    call .fill
.copy:
    call .buttonColumn
    IFNDEF PICK_FRAME_MAIN
    ld hl,brush
    call mx_memcpyFar
    ENDIF
    ld hl,(frameDestination)
    inc h
    ld (frameDestination),hl
    dec b
    jp nz,.col
    ret
.fill:
    ld (hl),a
    inc hl
    dec c
    jp nz,.fill
    ret

.column:
    IFDEF PICK_FRAME_MAIN
    ld hl,(frameDestination)
    ELSE
    ld hl,column
    ENDIF
    ret

; Вход: B — число оставшихся столбцов, включая текущий. Добавить контур
; одной из трёх кнопок к столбцу рамки до его передачи в MAIN. BC сохранён.
.buttonColumn:
    call .column
    ld a,(frameHeight)
    sub 12
    ld e,a
    ld d,0
    add hl,de
    ld a,b
    ld de,.left
    cp 36
    jp z,.stripe
    cp 25
    jp z,.stripe
    cp 11
    jp z,.stripe
    ld de,.right
    cp 26
    jp z,.stripe
    cp 12
    jp z,.stripe
    cp 1
    jp z,.stripe
    ld de,.center
.stripe:
    push bc
    ld c,12
.pixel:
    ld a,(de)
    ld (hl),a
    inc de
    inc hl
    dec c
    jp nz,.pixel
    pop bc
    ret
.left:   DB 01Fh
         DS 10,010h
         DB 01Fh
.center: DB 0FFh
         DS 10,0
         DB 0FFh
.right:  DB 0F8h
         DS 10,008h
         DB 0F8h
    ASSERT FILEPICK_WIDTH == 11+14+11

; MXOS. Обновить повреждённые подписью линии рамки (бит 6) и дорожку (бит 5).
; вход: frameScroll, frameThumb и геометрия формы. Выход: AF/BC/DE/HL рабочие.
pickPanelPatch:
    and 040h
    jp z,.track
    ld a,(frameTop)
    add a,FILEPICK_ROW_STEP
    ld l,a
    ld h,high FILEPICK_VIDEO+1
    ld b,FILEPICK_WIDTH/2-2
    ld de,.header
    ld c,FILEPICK_ROW_STEP
    call .band
    ld b,1
    ld de,.middle
    call .band
    ld b,FILEPICK_WIDTH/2-1
    ld de,.header
    call .band
.track:
    ld a,(frameScroll)
    and 020h
    ret z
    ld a,(frameTop)
    add a,2*FILEPICK_ROW_STEP
    ld l,a
    ld h,high FILEPICK_VIDEO+FILEPICK_WIDTH-1
    push hl
    IFNDEF PICK_FRAME_MAIN
    ld hl,column
    ENDIF
    push hl
    ld a,(frameHeight)
    sub 50
    ld c,a
    ld a,(frameScroll)
    and 3
    ld a,00Ah
    jp z,.pattern
    ld a,02Ah
.pattern:
    call pickPanelFrame.fill
    pop hl
    ld a,(frameScroll)
    and 3
    jp z,.copy
    ld a,(frameThumb)
    sub 2*FILEPICK_ROW_STEP
    ld e,a
    ld d,0
    add hl,de
    ld c,6
    ld a,03Eh
    call pickPanelFrame.fill
.copy:
    pop hl
    IFNDEF PICK_FRAME_MAIN
    ld de,column
    ld a,(frameHeight)
    sub 50
    ld c,a
    jp .send
    ELSE
    ret
    ENDIF
.band:
    push de
    push hl
    push bc
    IFDEF PICK_FRAME_MAIN
.byte:
    ld a,(de)
    ld (hl),a
    inc de
    inc hl
    dec c
    jp nz,.byte
    ELSE
    call .send
    ENDIF
    pop bc
    pop hl
    pop de
    inc h
    dec b
    jp nz,.band
    ret
.header: DB 0,0,0,0,0FFh,0,0FFh,0,0
.middle: DB 0,0,0,0,0FFh,0,0FFh,1,1
    IFNDEF PICK_FRAME_MAIN
.send:
    ld (patchCopy+4),hl
    ex de,hl
    ld (patchCopy+1),hl
    ld a,c
    ld (patchCopy+6),a
    ld hl,patchCopy
    jp mx_memcpyFar
patchCopy: MEM_COPY_REQUEST 1,0,0,0,0
    ENDIF

    INCLUDE "panel-header.inc"
