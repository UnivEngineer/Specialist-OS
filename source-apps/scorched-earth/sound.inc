;---------------------------------------------------------------------------
; Шум однобитного динамика. Вход: C=1..160 отсчётов. Отдельный ненулевой
; восьмибитный регистр Галуа даёт период 255, игровой ГПСЧ сохраняется.
; Выход: PC5 сброшен, обновлён noiseState. DE сохраняется, AF/BC/HL меняются.
; Один отсчёт занимает 353 такта 8080 и одну запись BSR без изменения цвета.
;---------------------------------------------------------------------------
noiseBurst:
    ld a,(noiseState)
    ld l,a
.bit:
    ld a,l
    rrca
    ld l,a
    sbc a,a
    and 038h                   ; RRCA уже перенёс выходной бит в разряд 7.
    xor l
    ld l,a
    and 1
    or PC5_LOW
.write:
    ld (PC5_MODE),a
    ld b,18
.hold:
    dec b
    jp nz,.hold
    dec c
    jp nz,.bit
    ld a,l
    ld (noiseState),a
    ld a,PC5_LOW
    ld (PC5_MODE),a
    ret

; Короткий двойной щелчок храповика. Входа нет. AF/BC/DE меняются.
ratchet:
    ld e,12
    ld d,6
    ld c,3
    call chirp
    ld b,195
.gap:
    dec b
    jp nz,.gap
    ld e,10
    ld c,1
    jp chirp

; Звук шага мощности. Вход: CF=1 при уменьшении, 0 при увеличении.
; Выход: PC5 сброшен, AF/BC/DE меняются. Частота меняется за 20 периодов.
powerBeep:
    push af
    ld a,(powerIndex)
    add a,a
    ld e,a
    ld d,0
    ld hl,powerPitch
    add hl,de
    ld e,(hl)
    inc hl
    ld d,(hl)
    ex de,hl
    pop af
    ld de,-19
    ld a,023h                  ; INC HL, частота растёт.
    jp nc,.start
    ld de,19
    ld a,02Bh                  ; DEC HL, частота падает.
.start:
    ld (.step),a
    add hl,de
    ld c,20
.period:
    ld e,(hl)
    call pulse
.step: inc hl
    dec c
    jp nz,.period
    ret

; Тон с меняющимся периодом. Вход: C=число периодов, E=полупериод,
; D=приращение E после каждого периода. Выход: PC5 сброшен, AF/BC/E меняются.
chirp:
    call pulse
    ld a,e
    add a,d
    ld e,a
    dec c
    jp nz,chirp
    ret

pulse:
    ld a,PC5_HIGH
    ld (PC5_MODE),a
    ld b,e
.high:
    dec b
    jp nz,.high
    ld a,PC5_LOW
    ld (PC5_MODE),a
    ld b,e
.low:
    dec b
    jp nz,.low
    ret

; Атака снаряда и начало взрыва. Входа нет, все регистры меняются.
shotSound:
    call toneStop
    ; Треск пороха: длинный шумовой импульс с нерегулярной длительностью
    ; битов. 16-битный регистр не повторяет короткую последовательность.
    ld hl,(shotNoise)
    ld c,230
.sample:
    ld a,h
    or a
    rra
    ld h,a
    ld a,l
    rra
    ld l,a
    jp nc,.out
    ld a,h
    xor 0B4h
    ld h,a
.out:
    ld a,l
    and 1
    or PC5_LOW
.write:
    ld (PC5_MODE),a
    ld a,h
    and 63
    add a,5
    ld b,a
.hold:
    dec b
    jp nz,.hold
    dec c
    jp nz,.sample
    ld (shotNoise),hl
    ld a,PC5_LOW
    ld (PC5_MODE),a
    ret
shotNoise: DW 0ADEDh
blastSound:
    ld hl,13500
    jp toneStart
