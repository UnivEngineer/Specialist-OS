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
.rate: ld b,18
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

; Вход A=номер оружия. Три цикла сирены NUKE. При наличии ВИ53
; возвращаемся сразу, без него воспроизводим сигнал через PC5.
; Выход PC5=0, все регистры меняются.
weaponSound:
    or a
    jp nz,boltSound
nukeAlarm:
    ld a,(gamePitActive)
    or a
    jp z,.software
    ld a,255
    ld (alarmLast),a
    xor a
    call alarmDivider
    jp toneStart
.software:
    call .pair
    call .pair
    jp .cycle
.pair:
    call .cycle
    ld b,53                    ; Около 102 мс тишины на PC5.
    ld c,0
.pause:
    dec c
    jp nz,.pause
    dec b
    jp nz,.pause
    ret
.cycle:
    ld hl,alarmPulses
    ld d,ALARM_STEPS
.step:
    ld e,(hl)
    inc hl
    ld c,(hl)
    inc hl
.period:
    call pulse
    dec c
    jp nz,.period
    dec d
    jp nz,.step
    ret

; Старший байт CH2 убывает каждые 25,6 мс. Пауза между циклами — 4 шага.
ALARM_STEPS  = 20
ALARM_PERIOD = ALARM_STEPS+4
    ASSERT alarmPulses-alarmDividers == ALARM_STEPS
    ASSERT tankHull-alarmPulses == ALARM_STEPS*2
; alarmPoll меняет AF/HL, alarmTick принимает HL=CH2 и меняет только AF.
alarmLast: DB 0
alarmPoll:
    ld a,(alarmLast)
    or a
    ret z
    call gamePitRead
alarmTick:
    ld a,(alarmLast)
    cp h
    ret c
    ret z
    ld a,h
    ld (alarmLast),a
    cpl
    cp 2*ALARM_PERIOD+ALARM_STEPS
    jp nc,toneStop
.phase:
    sub ALARM_PERIOD
    jp nc,.phase
    add a,ALARM_PERIOD
    cp ALARM_STEPS
    jp nc,toneStop.mute
    push hl
    call alarmDivider
    call toneStart.tune
    pop hl
    ret

; A=номер шага, HL=делитель CH0 в тактах 2 МГц. Меняются AF и HL.
alarmDivider:
    ld hl,alarmDividers
    add a,l
    ld l,a
    jp nc,.read
    inc h
.read:
    ld l,(hl)
    ld h,0
    DUP 5
    add hl,hl
    EDUP
    ret

; Два удара затвора. Входа нет. Выход PC5=0, изменены шум и все регистры.
boltSound:
    call toneStop
    ld c,52
    call noiseBurst
    ld b,19
.gap:
    ld c,0
.pause:
    dec c
    jp nz,.pause
    dec b
    jp nz,.gap
    ld de,3*256+16
    ld c,9
    call chirp
    ld c,29
    jp noiseBurst

; Окно открывается с повышением тона, закрывается с понижением.
; Входа нет. PC5 сброшен, AF/BC/DE меняются. ВИ53 продолжает отсчёт.
windowOpenSound:
    ld de,0FE00h+87           ; Шаг −2, последняя задержка 37.
    jp windowSweep
windowCloseSound:
    ld de,2*256+37
windowSweep:
    ld c,26
    jp chirp

; Щелчок только при смене строки. Сохраняет A и HL, меняет BC/DE.
cursorSound:
    push af
    ld de,3*256+34
    ld c,6
    call chirp
    pop af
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
    ; Старые 20 значений огибающей вычисляются до включения звука.
    ; Для n=40+i задержка точно равна floor((61538-n)/(6*n))-3.
    push af
    ld a,(powerPct)
    sub 10
    ld l,a
    ld h,0
    add hl,hl
    add hl,hl
    pop af
    ld de,21
    ld a,00Bh                  ; DEC BC: частота повышается, n растёт.
    jp nc,.direction
    ld de,59
    ld a,003h                  ; INC BC.
.direction:
    ld (.step),a
    add hl,de
    xor a
    sub l
    ld c,a
    ld a,0
    sbc a,h
    ld b,a
    ld hl,wideOctant
.sample:
    push hl
    ld h,b
    ld l,c
    add hl,hl
    add hl,bc
    add hl,hl
    ex de,hl
    ld hl,61538
    add hl,bc
    ld a,-4
.divide:
    inc a
    add hl,de
    jp c,.divide
    pop hl
    ld (hl),a
    inc l
.step: dec bc
    ld a,l
    cp 20
    jp nz,.sample
    ld l,0
    ld c,20
.period:
    ld e,(hl)
    call pulse
    inc l
    dec c
    jp nz,.period
    ret

; Рикошет от щита. Быстрый спад частоты от высокого свиста к низкому.
; Входа нет. PC5 сброшен, AF/BC/DE меняются.
reflectSound:
    ld de,2*256+18
    ld c,56
    jp chirp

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
    ld a,(weaponIndex)
    cp 1
    jp nz,.sample
    push hl
    call impactAttack          ; Первый шумовой импульс прежнего HEAVY.
    pop hl
    ld c,68                    ; Короткий треск пороха после первого импульса HEAVY.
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
    jp toneStop
shotNoise: DW 0ADEDh

; Более частые переключения PC5 дают шипение на поверхности горящей жидкости.
napalmHiss:
    ld a,5
    ld (noiseBurst.rate+1),a
    ld c,176
    call noiseBurst
    ld a,18
    ld (noiseBurst.rate+1),a
    jp frameWait
; Короткий удар при гибели танка. Вход: нет. Выход: PC5 сброшен, тон выключен.
; Атака также открывает выстрел SHELL. Регистры AF/BC/HL меняются.
impactAttack:
    call blastSound
    ld c,61                    ; Первый интервал старого HEAVY: 5×12 + (12−1)/8 отсчётов.
    jp noiseBurst
;---------------------------------------------------------------------------
; Короткий удар ROLLER и NAPALM о грунт. Вход: нет.
; Выход: PC5 сброшен, тон выключен, noiseState обновлён, AF/BC/DE/HL меняются.
;---------------------------------------------------------------------------
groundImpact:
    call impactAttack
    jp toneStop
impactSound:
    call impactAttack
    ld c,92
    call noiseBurst
    call toneStop
    ld a,29                    ; Ниже частота шума в затухающем хвосте тяжёлого удара.
    ld (noiseBurst.rate+1),a
    ld c,88
    call noiseBurst
    ld a,18
    ld (noiseBurst.rate+1),a
    ret
blastSound:
    ld hl,13500
    jp toneStart

; Звук луча «Бурана» (0342h..035Ch). Как в C170h Монитора-2,
; H задаёт число периодов, L — задержку в каждом полупериоде.
satelliteSound:
    ld hl,0101h
.down:
    ld a,h
    cp 16
    call z,beamAdvance
    call .note
    inc h
    inc l
    inc l
    ld a,l
    cp 60
    jp c,.down
.up:
    ld a,h
    cp 16
    call z,beamAdvance
    call .note
    dec h
    dec l
    dec l
    jp p,.up
    ret
.note:
    ld c,h
.period:
    ld a,PC5_HIGH
    ld (PC5_MODE),a
    call .delay
    ld a,PC5_LOW
    ld (PC5_MODE),a
    call .delay
    dec c
    jp nz,.period
    ret
.delay:
    ld b,l
.wait:
    dec b
    jp nz,.wait
    ret

; Во время ядерной вспышки растровые проходы задают темп динамика сами.
; Выходной уровень держится до следующего участка окружности или грунта.
; AF меняется, остальные регистры сохраняются.
nukePulse:
    ld a,(noiseState)
    rrca
    jp nc,.out
    xor 038h
.out:
    ld (noiseState),a
    and 1
    or PC5_LOW
    ld (PC5_MODE),a
    ret
