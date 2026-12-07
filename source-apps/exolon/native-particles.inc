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
    INCLUDE "explosion-queue.inc"
particle_end:
PARTICLE_CODE EQU 08E00h
    ASSERT particle_end <= PARTICLE_CODE
    ASSERT PARTICLE_CODE+4*080h == 09000h
