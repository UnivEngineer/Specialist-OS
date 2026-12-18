; Точка входа на всех машинах. Стек игры уже установлен.
; Выход — ВВ55 в режиме 82h, настроены возврат, палитра и таймер.
; Все регистры меняются. Записи за пределами MAIN идут только в порты.
platformInit:
    ld a,082h
    ld (IO_KEYB_MODE),a
    ; На STD FF00h повторяет порт A. В MX там может быть код, только читаем.
    ld a,055h
    call .alias
    jp nz,.mx
    ld a,0AAh
    call .alias
    jp nz,.mx
    xor a
    ld (IO_KEYB_A),a
    jp switchColors
.alias:
    ld (IO_KEYB_A),a
    ld b,a
    ld a,(0FF00h)
    cp b
    ret
.mx:
    xor a
    ld (IO_KEYB_A),a
    ld a,1
    ld (hardwareMX),a
    ld hl,previewInk
    ld (ink8+1),hl
    ld a,0C3h
    ld (ink8),a
    ; Проверяем таблицу JMP клиента MEM до первого системного вызова.
    ld hl,mx_callPacket
    ld de,3
    ld b,17
.vector:
    ld a,(hl)
    cp 0C3h
    jp nz,.ramfos
    add hl,de
    dec b
    jp nz,.vector
    ld hl,toCaller
    ld (platformExit.return+1),hl
    ld a,TIMER_RAW
    MXOS_CALL_REGS MXOS_DOS_TIMER
    ret c
    ld a,1
    ld (pitOwned),a
    call pitTimerBindWrites
    ld hl,io_pitRead
    ld (counterRead+1),hl
    jp .probe
.ramfos:
    ld hl,bios_reboot
    ld (platformExit.return+1),hl
    ld hl,IO_PIT_CH0
    ld a,032h
    call pitTimerBindWrites.bind
.probe:
    ld a,036h
    call pitTimerWriteControl
    ld a,074h
    call pitTimerWriteControl
    ld a,200
    call pitTimerWriteCh1
    xor a
    call pitTimerWriteCh1
    call clockRestart
    call counterRead
    ld e,l
    ld b,0
.wait:
    call counterRead
    ld a,e
    sub l
    jp z,.again
    cp 32
    ret nc
    ld a,1
    ld (pitActive),a
    ret
.again:
    dec b
    jp nz,.wait
    ret

; Выбор палитры разрешён до первого раунда, пока свободны страницы взрывов.
; Таблица из build.py содержит старший байт адреса, число пар, затем пары
; (младший байт, XOR). Повторное применение восстанавливает исходную палитру.
; Входа нет. Выход — изменены палитра и адреса переходов, все регистры.
switchColors:
    ld a,(colors8)
    xor 1
    ld (colors8),a
    ld de,colorPatch
.page:
    ld a,(de)
    or a
    ret z
    ld h,a
    inc de
    ld a,(de)
    ld b,a
    inc de
.byte:
    ld a,(de)
    ld l,a
    inc de
    ld a,(de)
    xor (hl)
    ld (hl),a
    inc de
    dec b
    jp nz,.byte
    jp .page
colors8:    DB 0
hardwareMX: DB 0

; Вход A=цвет М-К. Выход — выставлен цвет, регистры и флаги сохранены.
; На MX отдельный переход переводит восемь красок в палитру на чёрном фоне.
ink8:
    ld (STD_KEYB_C),a
    ret
previewInk:
    push af
    push hl
    push de
    rrca
    rrca
    rrca
    rrca
    and 15
    ld e,a
    ld d,0
    ld hl,mkInks
    add hl,de
    ld a,(hl)
    ld (IO_COLOR),a
    pop de
    pop hl
    pop af
    ret
mkInks: DB 0F0h,0E0h,0F0h,0E0h,0D0h,0C0h,0D0h,0C0h
        DB 0B0h,0A0h,0B0h,0A0h,090h,000h,090h,000h
