; Установка только после успешной авторской пробы ВИ53.
after_unpack:
    ld hl,install_audio
    ld (00041h),hl
    jp 0

    MACRO COPY_AUDIO src_addr, begin_addr, end_addr
        ld hl,src_addr
        ld de,begin_addr
        ld bc,end_addr-begin_addr
        call copy_bytes
    ENDM
install_audio:
    COPY_AUDIO clock_source, audio_frame, clock_end
    COPY_AUDIO events_source, audio_music, events_end
    COPY_AUDIO poll_source, audio_poll, poll_end
    COPY_AUDIO noise_source, audio_start, noise_end
    COPY_AUDIO pickup_source, audio_pickup, pickup_end
    COPY_AUDIO death_source, audio_death, death_end
    COPY_AUDIO sweep_source, pickup_next, sweep_end
    COPY_AUDIO table_source, pickup_steps, table_end
    COPY_AUDIO dispatch_source, effect_expired, dispatch_end
    COPY_AUDIO begin_source, noise_begin, begin_end
    COPY_AUDIO setup_source, pickup_begin, setup_end
    ld hl,audio_free
.clear:
    ld (hl),0
    inc hl
    ld a,l
    cp LOW audio_free_end
    jp nz,.clear
    ld hl,audio_start
    ld (01E30h),hl
    ld hl,audio_particle
    ld (006E0h),hl
    ld hl,audio_frame
    ld (079FFh),hl
    ld a,0CDh
    ld (079FEh),a
    ld a,0C3h
    ld (07A01h),a              ; Вместо перезагрузки старого таймера.
    ld hl,06F74h
    ld (07A02h),hl
    ld (07557h),a
    ld hl,audio_wait
    ld (07558h),hl
    ld hl,audio_music
    ld (0741Ah),hl
    ld (0767Bh),hl
    ld hl,audio_death
    ld (04195h),hl
    ld hl,audio_grenade
    ld (0567Ah),hl
    ld a,0CDh
    ld (05679h),a
    ld hl,end_flight
    ld (0570Eh),hl
    ld hl,audio_score
    ld (03E8Dh),hl
    ld (06B5Bh),hl
    ld hl,turret_noise
    ld (043A7h),hl
    ld hl,hit_noise
    ld (0497Ch),hl
    ld hl,audio_pop
    ld (047F7h),hl
    ld a,1
    ld (04977h),a
    ld (043A2h),a
    ld (055CBh),a
    ld (0561Eh),a
    ld hl,audio_sprite
    ld (006C0h),hl              ; Один опрос на обломок, до первой из двух отрисовок.
    ld hl,menu_poll
    ld (076B7h),hl
    ld hl,audio_poll
    ld (03B2Ch),hl
    ld (03B7Fh),hl
    ld a,0CDh
    ld (03B2Bh),a              ; Между цифрами HUD, включая 80 прибавлений очков.
    ld (03B7Eh),a
    ld a,020h                  ; Канал 0: режим 0, только старший байт.
    ld (0FFEFh),a
    ld a,0FFh
    ld (0FFECh),a              ; Опрос работает уже в первом меню.
    call audio_stop
    jp 0762Dh

clock_source:
    ENT
    DISP 00004h
;----------------------------------------------------------------------------
; Начало кадра. Канал 0 засчитывает 402 интервала по 256 тактов с округлением
; при продлении, воспроизводя исходный период около 51,3 мс.
; OUT0 остаётся низким при перезагрузке до конца счёта. AF/HL изменены.
;----------------------------------------------------------------------------
audio_frame:
    ld a,0FFh
    ld (0FFECh),a
    ld (sample_previous),a
    ld a,3
    ld (clock_chunks),a
    ld a,(05683h)
    or a
    jp nz,audio_flight
    ld hl,flight_stage
    ld a,(hl)
    or a
    ret z
    jp p,audio_stop
    inc (hl)                   ; Отрицательное значение: два кадра звука смерти.
    ret nz
    jp audio_stop

; Вход из 7557h с обычным SP. Выход через штатный конец ожидания в 7560h.
audio_wait:
    call audio_poll
    ld a,(clock_chunks)
    or a
    jp m,07560h
    jp nz,audio_wait
    ld a,(0FFECh)
    cp 0EEh
    jp nc,audio_wait
    jp 07560h

; Вход с текущим старшим байтом CH0 в A. Продлить счёт на 16,384 мс.
; Отрицательное clock_chunks фиксирует истёкший срок до начала следующего кадра.
clock_extend:
    add a,080h
    ld (0FFECh),a
    ld a,(clock_chunks)
    or a
    ret m
    dec a
    ld (clock_chunks),a
    ret
clock_chunks:     db 0           ; Сколько интервалов по 16,384 мс ещё отсчитать.
sample_previous: db 0
effect_ticks:    db 0           ; Остаток короткого эффекта по 128 мкс.
noise_seed:      db 0A7h
flight_stage:    db 0           ; 1..4 — ШИМ ракеты, FEh/FFh — кадры тона смерти.
; DE=место столкновения. Погасить ракету и передать координаты игре.
end_flight:
    call stop_flight
    jp 05730h
clock_end:
    ASSERT clock_end <= 00059h
    ENT

events_source EQU clock_source+clock_end-audio_frame
    DISP 07335h
; HL=партитура. Разрешить PC5 и передать управление биперной музыке.
audio_music:
    call audio_stop
    jp 07A40h

; Нет аргументов. OUT2=1 без загрузки периода, PC5=0. Меняется только AF.
audio_stop:
    xor a
    ld (effect_ticks),a
    ld (effect_mode),a
    ld (flight_stage),a
    ld a,092h                  ; Режим 1 без запуска: OUT2=1 до следующего события.
    ld (0FFEFh),a
    call noise_clock
    ld a,00Ah
    ld (0FFE3h),a
    ret

; A=фаза полёта (32..1). Две ступени одного делителя меняются синхронно.
; Ширина импульса задаётся каналом 1, период равен произведению делителей.
flight_update:
    dec a
    rrca
    rrca
    rrca
    and 3
    inc a
    ld hl,flight_stage
    cp (hl)
    ret z
    ld (hl),a
    push de
    ld e,a
    ld d,0
    ld hl,pwm_width-1
    add hl,de
    ld a,054h                  ; Канал 1, режим 2, младший байт.
    ld (0FFEFh),a
    ld a,(hl)
    ld (0FFEDh),a
    ld hl,pwm_period-1
    add hl,de
    ld a,094h                  ; Канал 2, режим 2: низкий уровень ровно один CLK2.
    ld (0FFEFh),a
    ld a,(hl)
    ld (0FFEEh),a
    xor a
    ld (effect_ticks),a
    pop de
    ret
pwm_width:  db 32, 50, 65, 90
pwm_period: db 94, 59, 45, 32

; Пуск ракеты. Сохранить BC/DE/HL, вернуть количество ракет для DEC и HUD.
audio_grenade:
    push hl
    ld a,32
    call audio_flight
    pop hl
    ld a,(03EDDh)
    ret

; Сохранившаяся частица. Исходный бит фазы определяет, выдать ли короткий импульс.
audio_particle:
    and 1
    ret z
    ld a,(flight_stage)
    or a
    ret nz
    ld a,(effect_ticks)
    or a
    ret nz
    ld a,4
    jp noise_pulse

; Начисление очков, оба пути. Один короткий пик на обновление цифр.
audio_score:
    ld a,b
    cp 40
    jp nz,audio_start          ; B=60 в серии бонусов.
    ld b,1
    ld a,35                    ; Разовое начисление: 4,44 мс в оригинале.
    jp noise_begin
short_tone:
    push af
    xor a
    ld (flight_stage),a
    ld a,054h
    ld (0FFEFh),a
    ld a,128
    ld (0FFEDh),a
    ld a,096h
    ld (0FFEFh),a
    pop af
    ld (0FFEEh),a
    xor a
    ld (effect_mode),a
    ld a,(0FFECh)
    ld (sample_previous),a
    ret
; Полином x⁸+x⁴+x³+x²+1. Старший бит оставляет промежуток, младшие задают ширину.
noise_step:
    ret m
    ld a,(noise_seed)
    add a,a
    jp nc,.width
    xor 01Dh
.width:
    ld (noise_seed),a
    or a
    ret m
    and 01Fh
    inc a
    jp noise_pulse
; Эталонные 48K-посылки: десять шумов пушки / двадцать при ударе пули.
turret_noise:
    ld b,10
    ld a,28
    jp noise_begin
; 47EBh стирает шар №7. Заменить только вызов появления облачка.
; Сохранить регистры для 2575h и начисления очков за уничтожение.
audio_pop:
    push af
    push bc
    ld b,36
    call audio_start
    ld a,(effect_mode)
    or a
    jp m,.cloud
    ld a,48                    ; Начальный хлопок 384 мкс, затем короткая пачка.
    call noise_pulse
.cloud:
    pop bc
    pop af
    jp 02575h
events_end:
audio_free     EQU events_end
audio_free_end EQU 07413h
    ASSERT events_end < audio_free_end
    ENT

poll_source EQU events_source+events_end-audio_music
    DISP 00147h
; Общий исторический CALL 0147h. Один шаг автомата между работами игры.
; AF/BC/DE/HL и флаги сохраняются. Нет ожидания таймера или следующего импульса.
audio_poll:
    push af
    ld a,(0FFECh)
    or a
    call p,clock_extend
    ld a,(effect_ticks)
    or a
    jp z,.done
    push bc
    ld b,a
    ld a,(0FFECh)
    ld c,a
    ld a,(sample_previous)
    sub c
    and 07Fh                  ; Продление CH0 добавляет ровно 80h.
    jp z,.restore
    cpl
    inc a
    add a,b
    jp z,.stop
    jp nc,.stop
    ld (effect_ticks),a
    ld b,a
    ld a,c
    ld (sample_previous),a
    ld a,(effect_mode)
    or a
    call nz,noise_step
    jp .restore
.stop:
    call effect_expired
.restore:
    pop bc
.done:
    pop af
    ret
poll_end:
    ASSERT poll_end <= 00187h
    ENT

noise_source EQU poll_source+poll_end-audio_poll
    DISP 07A04h
; B=длина эффекта. Пачка нерегулярных коротких импульсов. Выход B=0,
; C/DE/HL сохранены. Генератор меняется только при обслуживании игры.
audio_start:
    ld a,b
    cp 200
    jp z,menu_noise
    cp 60
    jp nz,.short
    ld a,84                    ; 10,75 мс у штатного выстрела.
    jp .once
.short:
    or a
    rra
    inc a
.once:
    ld b,1
    jp noise_begin
; A=ширина в интервалах по 8 мкс. OUT2 возвращается в единицу аппаратно.
noise_pulse:
    push af
    ld a,090h
    ld (0FFEFh),a
    pop af
    ld (0FFEEh),a
    ret
; Подготовить один раз общую базу для пачки или последующих частиц.
noise_clock:
    ld a,054h
    ld (0FFEFh),a
    ld a,16
    ld (0FFEDh),a
    ret
effect_mode: db 0              ; 0 — ровный тон, 1..127 — число пачек, 80h — подбор.
menu_poll:
    call audio_poll
    jp 07980h
noise_end:
    ASSERT noise_end <= 07A40h
    ENT

pickup_source EQU noise_source+noise_end-audio_start
    DISP 04C8Eh
; Общий вход двух видов боезапаса, регистровые пары сохранены.
audio_pickup:
    jp pickup_begin
; Входы с обычным стеком, сохранены аргументы исторических обработчиков.
audio_sprite:
    call audio_poll
    jp 001A9h
audio_flight:
    push af
    ld a,(effect_mode)
    or a
    jp m,.busy
    pop af
    jp flight_update
.busy:
    pop af
    ret
pickup_end:
    ASSERT pickup_end <= 04CABh
    ENT

death_source EQU pickup_source+pickup_end-audio_pickup
    DISP 01E32h
; Смерть. Сохранить AF/DE для отрисовки и прежний тон около 295 Гц на два кадра.
audio_death:
    push af
    xor a
    ld (effect_ticks),a
    ld a,53
    call short_tone
    ld a,0FEh
    ld (flight_stage),a
    pop af
    jp 01FA4h
death_end:
    ASSERT death_end <= 01E46h
    ENT

; Пустой хвост старой процедуры вывода 16×16 после JP 7DE0h.
table_source EQU death_source+death_end-audio_death
    DISP 017B8h
; Для каждой группы из пяти периодов: старшие биты задают длину в тиках
; минус 14, младшие — поправку к утроенной длине для делителя 125 кГц.
pickup_steps:
    db 012h,013h,085h,0A4h,0A5h,0A7h,042h,033h,034h,064h,0D5h,0D6h,0D8h,073h,053h,055h
    db 052h,094h,095h,097h,074h,031h,025h,033h,096h,0D3h,0C7h,0C6h,051h,045h,053h,0E5h
    db 086h,094h,095h,032h,016h,031h,036h,0C3h,0C5h,0C6h,087h,043h,051h,056h,0F4h,0F7h
    db 093h,054h,014h,022h,016h,082h,0B5h,0B6h,0C5h,053h,042h,036h,092h,0E6h,0E7h,0F5h
    db 012h,013h,014h,032h,0A5h,0A7h,0B5h,0A3h,034h,034h,042h,0B5h,0D7h,0E6h,0C3h,054h
    db 0
stop_flight:
    ld a,(flight_stage)
    or a
    ret z
    jp audio_stop
menu_noise:
    ld b,8
    ld a,117                   ; Около 119,5 мс в 48K.
    jp noise_begin
hit_noise:
    ld b,20
    ld a,14
    jp noise_begin
table_end:
    ASSERT table_end <= 01820h
    ENT

; После аппаратной пробы программная задержка 7563h уже обойдена.
sweep_source EQU table_source+table_end-pickup_steps
    DISP 07563h
; B=опоздание (0 или отрицательное число тиков). Пропустить полностью
; истёкшие ступени, остаток учесть в новой. Сохранить HL/DE.
pickup_next:
    push hl
.step:
    ld hl,pickup_steps
pickup_cursor EQU $-2
    ld a,(hl)
    or a
    jp z,.end
    inc hl
    ld (pickup_cursor),hl
    ld c,a
    rrca
    rrca
    rrca
    rrca
    and 15
    add a,14
    ld h,a
    add a,a
    add a,h
    ld l,a
    ld a,c
    and 15
    add a,l
    ld c,a
    ld a,h
    add a,b
    ld b,a
    jp m,pickup_next.step
    jp z,pickup_next.step
    ld (effect_ticks),a
    ld a,c
    ld (0FFEEh),a
    pop hl
    ret
.end:
    pop hl
    jp audio_stop
sweep_end:
    ASSERT sweep_end <= 07599h
    ENT

dispatch_source EQU sweep_source+sweep_end-pickup_next
    DISP 001CCh
; C=время опроса, A=остаток минус прошедшие тики. BC временно сохранены
; вызывающим автоматом. Время между опросами учитывается и на границах пачек.
effect_expired:
    ld b,a
    ld a,c
    ld (sample_previous),a
    ld a,(effect_mode)
    or a
    jp m,pickup_next
    jp z,audio_stop
.repeat:
    dec a
    jp z,audio_stop
    ld (effect_mode),a
    ld c,a
    ld a,0
repeat_ticks EQU $-1
    add a,b
    ld b,a
    ld a,c
    jp m,effect_expired.repeat
    jp z,effect_expired.repeat
    ld a,b
    ld (effect_ticks),a
    jp noise_step
dispatch_end:
    ASSERT dispatch_end <= 001FEh
    ENT

begin_source EQU dispatch_source+dispatch_end-effect_expired
    DISP 07008h
; B=число пачек, A=длительность одной в тиках по 128 мкс.
noise_begin:
    push af
    ld a,(effect_mode)
    or a
    jp m,.busy
    xor a
    ld (flight_stage),a
    ld a,b
    ld (effect_mode),a
    pop af
    ld (effect_ticks),a
    ld (repeat_ticks),a
    ld a,(0FFECh)
    ld (sample_previous),a
    ld b,0
    call noise_clock
    ld a,10
    jp noise_pulse
.busy:
    pop af
    ld b,0
    ret
begin_end:
    ASSERT begin_end <= 07033h
    ENT

setup_source EQU begin_source+begin_end-noise_begin
    DISP 07C57h
; Начать последовательность из пяти проходов бипера 48K. Пары сохранены.
pickup_begin:
    push hl
    push bc
    call audio_stop
    ld hl,pickup_steps
    ld (pickup_cursor),hl
    ld a,096h
    ld (0FFEFh),a
    ld a,080h
    ld (effect_mode),a
    ld a,(0FFECh)
    ld (sample_previous),a
    ld b,0
    call pickup_next
    pop bc
    pop hl
    ret
setup_end:
    ASSERT setup_end <= 07C80h
    ENT
