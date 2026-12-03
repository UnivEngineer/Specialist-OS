;----------------------------------------------------------------------------
; Вход из 0967h или 16C8h после сохранения регистров. A — кадр, DE — новые
; координаты. На стеке новые DE, адрес истории, старые координаты и регистры.
; Выход через исходный RET. Экран и история получают одинаковую маску спрайта.
;----------------------------------------------------------------------------
native_sprite:
    cp SPRITE_COUNT
    jp nc,.stock
    ld l,a
    xor a
    ld (object_reverse),a
    ld h,a
    DUP 4
        add hl,hl
    EDUP
    ld bc,MED_ROWS
    add hl,bc
    ld (draw_rows),hl
    ld a,e
    and 3
    ld l,a
    add a,a
    add a,l
    add a,HIGH MED_PLANES
    ld l,a
    ld h,3
    ld a,16
    jp draw_setup
.stock:
    ld l,a
    ld h,0
    jp 016CBh

native_hero:
    cp 25
    jp nc,.stock
    ld c,a
    xor a
    ld (object_reverse),a
    ld l,c
    ld h,0
    DUP 5
        add hl,hl
    EDUP
    ld a,e
    and 3
    ld b,a
    ld a,(015CDh)
    or a
    jp z,.right
    ld a,c
    cp 24
    jp nz,.turn
    ld a,1
    ld (object_reverse),a
    jp .right
.turn:
    ld a,b
    cpl
    inc a
    and 3
    ld b,a
.right:
    ; Кадр объекта 24 не зеркалится при развороте героя.
    ld a,c
    cp 24
    ld a,0
    jp z,.face
    ld a,(015CDh)
.face:
    or a
    ld a,b
    jp z,.phase
    add a,4
.phase:
    add a,a
    add a,a
    ld (hero_pages_pos),a
    ld bc,HERO_ROWS
    add hl,bc
    ld (draw_rows),hl
    ld hl,0400h
    ld a,32
    jp draw_setup
.stock:
    ld l,a
    ld h,0
    jp 0096Ah

; H=ширина, L=первая страница среднего кадра, A=высота.
draw_setup:
    ld (draw_height),a
    ld a,l
    ld (medium_page),a
    ld a,h
    ld (draw_width),a
    cp 4
    ld a,0
    jp nz,.stride
    ld a,013h
.stride:
    ld (draw_setup.old_stride),a
    ld (new_stride),a
    ld hl,new_mask
    or a
    jp z,.straight
    ld a,(object_reverse)
    or a
    jp z,.straight
    ld hl,reverse_byte
.straight:
    ld (new_reverse+1),hl
    pop de
    pop hl
    ld (draw_history),hl
    pop bc
    push bc
    call 00199h
    ld (draw_new),hl
    ld a,e
    ld (draw_x),a
    call 00475h
    ld (draw_grid),hl
    ; Авторский быстрый тест всего прямоугольника. При ненулевом AND маска открыта.
    ld a,(draw_height)
    rrca
    rrca
    rrca
    ld b,a
    ld a,d
    and 7
    jp z,.grid
    inc b
.grid:
    ld a,0FFh
.grid_row:
    push hl
    ld c,a
    ld a,(draw_width)
    ld d,a
    ld a,c
.grid_col:
    and (hl)
    inc hl
    dec d
    jp nz,.grid_col
    pop hl
    push de
    ld de,32
    add hl,de
    pop de
    dec b
    jp nz,.grid_row
    ld (draw_open),a
    pop de
    call 00199h
    ld (draw_old),hl
    ld a,(draw_width)
    cp 4
    ld a,(001A5h)
    jp nz,.medium_ink
    add a,a
    add a,a
    ld a,0F0h
    jp nc,.ink
    ld hl,08021h
    inc (hl)
    ld a,0A0h
    ; В варианте 7D31h объект рисуется тремя столбцами, история содержит четыре.
    jp .ink
.medium_ink:
    or a
    jp p,.palette
    add a,a
    add a,a
    ld a,070h
    jp nc,.ink
    ld a,0C0h
    jp p,.ink
    ld a,0A0h
    jp .ink
.palette:
    add a,028h
    ld l,a
    ld h,080h
    ld a,(hl)
.ink:
    ld (draw_ink+1),a
    ld (07D2Ch),a
    ld (07E2Bh),a
    ld a,(draw_width)
    ld b,a
    ld hl,(draw_new)
    ld a,h
    add a,b
    cp 0B9h
    jp nc,.slow
    ld hl,(draw_old)
    ld a,h
    add a,b
    cp 0B9h
    jp nc,.slow
    ld a,b
    cp 3
    jp z,fast_medium
    ld a,(draw_x)
    cp 075h
    jp nc,.slow
    ld a,(object_reverse)
    or a
    jp nz,.slow
    ld a,(draw_ink+1)
    cp 0F0h
    jp z,fast_big
.slow:
    xor a
    ld (draw_col),a
.column:
    ld a,(draw_height)
    ld (band_left),a
    ld hl,(draw_old)
    call draw_visible
    jp nc,.old_done
    push hl
    ld hl,(draw_history)
    ex de,hl
    pop hl
.old_band:
    call draw_band
.old_row:
    ld a,(de)
    xor (hl)
    ld (hl),a
    inc l
    inc de
    inc de
    inc de
.old_stride:
    nop
    dec b
    jp nz,draw_setup.old_row
    ld a,(band_left)
    or a
    jp nz,draw_setup.old_band
.old_done:
    ld hl,(draw_grid)
    ld (band_grid),hl
    ld hl,(draw_rows)
    dec hl
    ld (band_rows),hl
    ld hl,(draw_new)
    call draw_visible
    ld a,077h
    jp c,.write
    xor a
.write:
    ld (new_write),a
    ld a,(draw_height)
    ld (band_left),a
    ld a,(draw_width)
    cp 4
    jp z,.hero_col
    ld a,(medium_page)
    ld b,a
    ld a,(draw_col)
    add a,b
    jp .page
.hero_col:
    ld a,(hero_pages_pos)
    ld b,a
    ld a,(draw_col)
    add a,b
    push hl
    ld l,a
    ld h,0
    ld bc,hero_pages
    add hl,bc
    ld a,(hl)
    pop hl
.page:
    ld (new_page+1),a
    ld (new_mask-1),a
    ld a,(draw_width)
    cp 4
    ld a,0
    jp nz,.clip
    ld a,(draw_col)
    ld c,a
    ld a,(draw_x)
    cp 07Ch
    jp nc,.one
    cp 078h
    jp nc,.two
    cp 075h
    jp nc,.three
    ld a,4
    jp .limit
.one:
    ld a,1
    jp .limit
.two:
    ld a,2
    jp .limit
.three:
    ld a,3
.limit:
    cp c
    ld a,0
    jp z,.hidden
    jp nc,.clip
.hidden:
    inc a
.clip:
    ld (column_hidden),a
    push hl
    ld hl,(draw_history)
    ex de,hl
    pop hl
.new_band:
    call draw_band
    push hl
    ld hl,(band_grid)
    ld a,(hl)
    ld bc,32
    add hl,bc
    ld (band_grid),hl
    inc a
    ld a,0FFh
    jp z,.mask
    ld a,(draw_open)
    or a
    ld a,0
    jp z,.mask
    dec a
.mask:
    ld c,a
    ld a,(column_hidden)
    or a
    ld a,0
    jp nz,.set_mask
    ld a,(new_page+1)
    or a
    ld a,0
    jp z,.set_mask
    ld a,c
.set_mask:
    ld (new_mask+1),a
    ld hl,0
    add hl,sp
    ld (new_stack+1),hl
    ld hl,(band_rows)
    ld sp,hl
    ld hl,(new_screen)
    ld a,(end_y)
    ld (new_limit+1),a
new_page:
    ld b,0
new_row:
    pop af
    dec sp
    ld c,a
    ld a,(bc)
new_reverse:
    jp new_mask
reverse_byte:
    ld c,a
    ld b,HIGH REVERSE_BITS
    ld a,(bc)
    ld b,0
new_mask:
    and 0FFh
    ld (de),a
    xor (hl)
new_write:
    ld (hl),a
    inc de
    inc de
    inc de
new_stride:
    nop
    inc l
    ld a,l
new_limit:
    cp 0
    jp nz,new_row
    ld (new_screen),hl
    ld hl,0
    add hl,sp
    ld (band_rows),hl
new_stack:
    ld sp,0
    pop hl
    ld hl,(new_screen)
    ld a,(band_left)
    or a
    jp nz,draw_setup.new_band
    ld hl,(draw_grid)
    inc hl
    ld (draw_grid),hl
    ld hl,(draw_history)
    inc hl
    ld (draw_history),hl
    ld hl,(draw_new)
    inc h
    ld (draw_new),hl
    ld hl,(draw_old)
    inc h
    ld (draw_old),hl
    ld a,(draw_col)
    inc a
    ld (draw_col),a
    ld c,a
    ld a,(draw_width)
    cp c
    jp nz,draw_setup.column
draw_return:
    pop hl
    pop de
    pop bc
    pop af
    ret

; CY=столбец попадает в игровое поле. У особого объекта старший байт цвета A0h.
draw_visible:
    ld a,(draw_width)
    cp 4
    jp nz,.edge
    ld a,(draw_ink+1)
    cp 0A0h
    jp nz,.edge
    ld a,(draw_col)
    cp 3
    ret
.edge:
    ld a,h
    cp 0B8h
    ret

; HL=экран, DE=история. B=число строк до границы плитки или конца изображения.
draw_band:
    ld (new_screen),hl
    ld a,l
    and 7
    ld b,a
    ld a,8
    sub b
    ld b,a
    ld a,(band_left)
    cp b
    jp nc,.enough
    ld b,a
.enough:
    sub b
    ld (band_left),a
    ld a,l
    add a,b
    ld (end_y),a
    push hl
    ld a,l
    sub 020h
    rrca
    rrca
    rrca
    and 01Fh
    ld l,a
    ld a,(hl)
    or a
    jp nz,band_apply_ink
draw_ink:
    ld a,0F0h
band_apply_ink:
    ld (0FFF8h),a
    pop hl
    ret

; Быстрый путь внутри поля. Снять целиком предыдущую маску, затем во время
; вывода писать новый байт и в экран, и в историю. SP читает номер строки.
fast_medium:
    ld hl,(draw_history)
    ex de,hl
    ld hl,(draw_old)
    call 07E30h
    ld a,(medium_page)
    ld (fast_col0+1),a
    inc a
    ld (fast_col1+1),a
    inc a
    ld (fast_col2+1),a
    ld hl,fast_reset
    ld (fast_last+1),hl
    jp fast_start
fast_big:
    ld hl,(draw_history)
    ex de,hl
    ld hl,(draw_old)
    call 07D31h
    call 07D59h
    ld a,(hero_pages_pos)
    ld l,a
    ld h,0
    ld bc,hero_pages
    add hl,bc
    ld a,(hl)
    ld (fast_col0+1),a
    inc hl
    ld a,(hl)
    ld (fast_col1+1),a
    inc hl
    ld a,(hl)
    ld (fast_col2+1),a
    inc hl
    ld a,(hl)
    ld (fast_col3+1),a
    ld hl,fast_col3
    ld (fast_last+1),hl
fast_start:
    ld hl,(draw_rows)
    dec hl
    ld (band_rows),hl
    ld a,(draw_height)
    ld (band_left),a
    ld hl,(draw_new)
    ld (new_screen),hl
    ld a,h
    ld (fast_reset+1),a
    ld hl,(draw_grid)
    ld (band_grid),hl
    ld hl,(draw_history)
    ex de,hl
fast_band:
    ld hl,(new_screen)
    ld a,l
    and 7
    ld b,a
    ld a,8
    sub b
    ld b,a
    ld a,(band_left)
    cp b
    jp nc,.full
    ld b,a
.full:
    sub b
    ld (band_left),a
    ld a,l
    add a,b
    ld (fast_limit+1),a
    ld a,l
    sub 020h
    rrca
    rrca
    rrca
    and 01Fh
    ld l,a
    push de
    ex de,hl
    ld hl,(band_grid)
    ex de,hl
    MACRO PATCH_COLUMN kernel
        ld a,(hl)
        or a
        jp nz,$+6
        ld a,(draw_ink+1)
        ld (kernel+3),a
        inc h
        ld a,(de)
        inc de
        inc a
        ld a,0FFh
        jp z,$+12
        ld a,(draw_open)
        or a
        jp z,$+5
        ld a,0FFh
        ld (kernel+9),a
    ENDM
    PATCH_COLUMN fast_col0
    PATCH_COLUMN fast_col1
    PATCH_COLUMN fast_col2
    ld a,(draw_width)
    cp 3
    jp z,.ready
    PATCH_COLUMN fast_col3
    ld a,(fast_col3+1)
    or a
    jp nz,.ready
    ld (fast_col3+9),a
.ready:
    pop de
    ld hl,(band_grid)
    ld bc,32
    add hl,bc
    ld (band_grid),hl
    ld hl,0
    add hl,sp
    ld (fast_stack+1),hl
    ld hl,(band_rows)
    ld sp,hl
    ld hl,(new_screen)
fast_row:
    pop af
    dec sp
    ld c,a
    MACRO DIRECT_COLUMN
        ld b,0
        ld a,0
        ld (0FFF8h),a
        ld a,(bc)
        and 0FFh
        ld (de),a
        inc de
        xor (hl)
        ld (hl),a
        inc h
    ENDM
fast_col0: DIRECT_COLUMN
fast_col1: DIRECT_COLUMN
fast_col2: DIRECT_COLUMN
fast_last:
    jp fast_reset
fast_col3: DIRECT_COLUMN
fast_reset:
    ld h,0
    inc l
    ld a,l
fast_limit:
    cp 0
    jp nz,fast_row
    ld (new_screen),hl
    ld hl,0
    add hl,sp
    ld (band_rows),hl
fast_stack:
    ld sp,0
    ld a,(band_left)
    or a
    jp nz,fast_band
    jp draw_return

; На развороте оригинал уже переключил 15CDh и сохранил регистры.
; Разворачиваем биты только в страницах 24×32. Порядок колонок и фаза
; выбираются таблицей hero_pages. Полный второй комплект в RAM не нужен.
flip_hero_pages:
    ld d,HIGH REVERSE_BITS
    ld h,HIGH HERO_FIRST
    call .page
    ld h,HIGH HERO_REST
    ld c,14
.all:
    call .page
    inc h
    dec c
    jp nz,.all
    jp 015C8h
.page:
    ld l,0
    ld b,59
.four:
    DUP 4
        ld e,(hl)
        ld a,(de)
        ld (hl),a
        inc l
    EDUP
    dec b
    jp nz,.four
    ret

hero_pages:
    db HIGH HERO_FIRST,0F1h,0F2h,0
    db 0F3h,0F4h,0F5h,0F6h
    db 0F7h,0F8h,0F9h,0FAh
    db 0FBh,0FCh,0FDh,0FEh
    db 0F2h,0F1h,HIGH HERO_FIRST,0
    db 0F6h,0F5h,0F4h,0F3h
    db 0FAh,0F9h,0F8h,0F7h
    db 0FEh,0FDh,0FCh,0FBh
object_reverse: db 0
hero_pages_pos: db 0
draw_rows:      dw 0
draw_history:   dw 0
draw_grid:      dw 0
draw_old:       dw 0
draw_new:       dw 0
draw_height:    db 0
draw_width:     db 0
medium_page:    db 0
draw_x:         db 0
draw_col:       db 0
draw_open:      db 0
column_hidden:  db 0
band_rows:      dw 0
band_grid:      dw 0
band_left:      db 0
new_screen:     dw 0
end_y:          db 0
HERO_ENABLED:   db 0
