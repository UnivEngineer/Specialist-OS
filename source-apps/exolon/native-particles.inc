; Вывод частицы №2 на свободном фоне. Вход из native_small после сохранения
; регистров. Четыре процедуры в бывшей сетке комнаты повторяют маску из 027Fh.
particle_test:
    ld a,d
    cp 0D8h
    jp nc,.general
    ld a,e
    and 07Ch
    rrca
    rrca
    add a,098h
    cp 0B7h
    jp nc,.general
    ld h,a
    ld a,d
    rrca
    rrca
    rrca
    and 01Fh
    ld l,a
    ld a,d
    and 7
    jp z,.aligned
    ld a,(hl)
    inc l
    or (hl)
    inc h
    or (hl)
    dec l
    jp .check_color
.aligned:
    ld a,(hl)
    inc h
.check_color:
    or (hl)
    jp nz,.general
    ld a,(001A5h)
    or a
    jp m,.general
    dec h
    ld b,h
    add a,028h
    ld l,a
    ld h,080h
    ld a,(hl)
    ld (0FFF8h),a
    ld h,b
    ld a,d
    add a,020h
    ld l,a
    ld a,e
    and 3
    jp z,PARTICLE_CODE
    dec a
    jp z,PARTICLE_CODE+080h
    dec a
    jp z,PARTICLE_CODE+0100h
    jp PARTICLE_CODE+0180h
.general:
    ld a,2
    jp small_general

; По восемь строк в каждом столбце. Для нулевой маски нужен только INC L.
; Между столбцами прибавляем 00F8h, как в общем выводе. Стек остаётся игровым.
particle_generate:
    ld de,001FFh+2*64
    ld hl,PARTICLE_CODE
    ld b,4
.phase:
    push hl
    call .column
    ld (hl),011h               ; LD DE,00F8h / ADD HL,DE
    inc hl
    ld (hl),0F8h
    inc hl
    ld (hl),0
    inc hl
    ld (hl),019h
    inc hl
    call .column
    ld (hl),0C3h               ; Восстановление регистров и общий счётчик.
    inc hl
    ld (hl),0B9h
    inc hl
    ld (hl),074h
    pop hl
    ld a,l
    add a,080h
    ld l,a
    ld a,h
    adc a,0
    ld h,a
    dec b
    jp nz,.phase
    ret
.column:
    ld c,8
.row:
    ld a,(de)
    inc de
    or a
    jp z,.advance
    ld (hl),07Eh               ; LD A,(HL) / XOR маска / LD (HL),A
    inc hl
    ld (hl),0EEh
    inc hl
    ld (hl),a
    inc hl
    ld (hl),077h
    inc hl
.advance:
    ld (hl),02Ch               ; INC L
    inc hl
    dec c
    jp nz,.row
    ret
; В хвостах двух страниц указателей 8×8 храним три массива по размеру
; штатного пула. Индексы чтения/записи сразу содержат младший байт адреса X.
EXPLOSION_QUOTA       EQU 6
EXPLOSION_FIRST_QUOTA EQU 2
EXPLOSION_POOL        EQU 50
EXPLOSION_CAPACITY    EQU EXPLOSION_POOL
EXPLOSION_POOL_END    EQU 006F6h+EXPLOSION_POOL*6
EXPLOSION_FIRST    EQU SMALL_PHASES
EXPLOSION_LIMIT    EQU EXPLOSION_FIRST+EXPLOSION_CAPACITY
EXPLOSION_X        EQU SPRITE_PTR_LO+EXPLOSION_FIRST
EXPLOSION_Y        EQU EXPLOSION_X+0100h
EXPLOSION_COLOR    EQU EXPLOSION_X+EXPLOSION_CAPACITY
explosion_pending  EQU EXPLOSION_Y+EXPLOSION_CAPACITY
explosion_read     EQU explosion_pending+1
explosion_write    EQU explosion_read+1
explosion_new      EQU explosion_write+1
    ASSERT HIGH EXPLOSION_X == HIGH (EXPLOSION_COLOR+EXPLOSION_CAPACITY-1)
    ASSERT explosion_new < SPRITE_PTR_LO+0200h

;----------------------------------------------------------------------------
; Вход из 1DF1h: DE — координаты плитки, C — цвет. Сохраняет регистры
; и флаги. При заполненной очереди новые заявки пропускаются.
;----------------------------------------------------------------------------
explosion_enqueue:
    push af
    ld a,(explosion_pending)
    cp EXPLOSION_CAPACITY
    jp nc,.done
    inc a
    ld (explosion_pending),a
    ld (explosion_new),a
    push hl
    ld a,(explosion_write)
    ld l,a
    ld h,HIGH EXPLOSION_X
    ld (hl),e
    inc h
    ld (hl),d
    dec h
    add a,EXPLOSION_CAPACITY
    ld l,a
    ld (hl),c
    ld a,(explosion_write)
    call explosion_next
    ld (explosion_write),a
    pop hl
.done:
    pop af
    ret

explosion_next:
    inc a
    cp EXPLOSION_LIMIT
    ret nz
    ld a,EXPLOSION_FIRST
    ret

; Общий сброс осколков при загрузке комнаты или новой игре.
explosion_reset:
    xor a
    ld (explosion_pending),a
    ld (explosion_new),a
    ld a,EXPLOSION_FIRST
    ld (explosion_read),a
    ld (explosion_write),a
    jp 0094Fh

; Вход из 0637h: HL — свободная запись, BC=6. При следующем выделении
; в этой порции продолжаем от следующей записи. Выход в штатный конструктор.
explosion_claim:
    ld (hl),1
    push hl
    add hl,bc
    ld (00627h),hl
    pop hl
    inc hl
    jp 0063Ah

; Ветка 0630h встретила терминатор пула. Сохранённые в 061Fh регистры
; снимаются как в 0676h. CY сообщает очереди, что заявка ещё не выпущена.
explosion_full:
    pop bc
    pop hl
    pop de
    pop af
    scf
    ret
particle_end:
PARTICLE_CODE EQU 08E00h
    ASSERT particle_end <= PARTICLE_CODE
    ASSERT PARTICLE_CODE+4*080h == 09000h
