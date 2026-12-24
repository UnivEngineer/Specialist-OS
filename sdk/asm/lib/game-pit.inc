; ВИ53 для игр с общим кодом MXOS2, RAMFOS и STD.
    INCLUDE "../mxos.inc"
    INCLUDE "../hardware/spec_mx.inc"
    DEFINE TIMING_PIT_WRITES_ONLY
    INCLUDE "timing-pit.inc"
    UNDEFINE TIMING_PIT_WRITES_ONLY

GAME_PIT_ONESHOT = 0B0h     ; Канал 2 в режиме 0, OUT2 опущен до конца отсчёта.
GAME_PIT_RATE    = 0B4h     ; Канал 2 в режиме 2, периодический счётчик.

gamePitActive: DB 0
gamePitOwned:  DB 0

;----------------------------------------------------------------------------
; вход: A — результат gameDetectPlatform, HL — делитель CLK1 (8..4096
;       при 2 МГц), B — GAME_PIT_RATE или GAME_PIT_ONESHOT. Код в ОЗУ,
;       предыдущий сеанс закрыт. На MX нужны OUT1 -> CLK2 и GATE1=GATE2=1.
; выход: CY=0, gamePitActive=1 — канал 0 заглушён, канал 1 делит CLK1,
;        канал 2 считает от 65536. gamePitOwned=1 только при захвате MXOS2.
;        CY=1 — STD, отказ захвата или нет счёта. Оба флага в памяти равны 0.
;        В RAMFOS настройка регистров остаётся и при неудачной пробе.
;        Меняются AF, BC, DE, HL. На STD нет обращений к ВИ53.
;----------------------------------------------------------------------------
gamePitStart:
    cp IMAGE_MODE_RF
    jp z,.ramfos
    cp IMAGE_MODE_MXOS
    jp nz,.failed
    push hl
    push bc
    ld a,TIMER_RAW
    MXOS_CALL_REGS MXOS_DOS_TIMER
    pop bc
    pop hl
    ret c
    ld a,1
    ld (gamePitOwned),a
    push hl
    push bc
    call pitTimerBindWrites
    ld hl,io_pitRead
    jp .bound
.ramfos:
    push hl
    push bc
    ld hl,IO_PIT_CH0
    call pitTimerBindMemory
    ld hl,gamePitReadDirect
.bound:
    ld (gamePitRead+1),hl
    pop bc
    pop hl
    ld a,b
    ld (gamePitRestart+1),a
    ld a,36h
    call pitTimerWriteControl
    ld a,74h
    call pitTimerWriteControl
    ld a,l
    call pitTimerWriteCh1
    ld a,h
    call pitTimerWriteCh1
    call gamePitRestart
    ; Начальная загрузка может изменить показание один раз даже без счёта.
    ; Дождаться двух малых убываний с учётом перехода 0000h -> FFFFh.
    ld bc,0200h
    call gamePitRead
    ld e,l
.wait:
    call gamePitRead
    ld a,e
    sub l
    jp z,.next
    cp 32
    jp nc,.invalid
    ld e,l
    dec b
    jp z,.ready
.next:
    dec c
    jp nz,.wait
.invalid:
    call gamePitStop
.failed:
    scf
    ret
.ready:
    ld a,1
    ld (gamePitActive),a
    or a
    ret

;----------------------------------------------------------------------------
; вход: открытый сеанс, параметров нет. При настройке вызывается до пробы.
; выход: канал 2 заново загружен нулём (65536) в выбранном режиме.
;        Прежние отметки времени недействительны. Меняется AF.
;----------------------------------------------------------------------------
gamePitRestart:
    ld a,GAME_PIT_RATE
    call pitTimerWriteControl
    xor a
    call pitTimerWriteCh2
    jp pitTimerWriteCh2

;----------------------------------------------------------------------------
; вход: открытый сеанс, параметров нет. При настройке используется в пробе.
; выход: HL — защёлкнутый отсчёт канала 2, A=L. BC, DE и флаги сохранены.
;----------------------------------------------------------------------------
gamePitRead:
    jp gamePitReadDirect
gamePitReadDirect:
    ld a,80h
    ld (IO_PIT_CONTROL),a
    ld a,(IO_PIT_CH2)
    ld l,a
    ld a,(IO_PIT_CH2)
    ld h,a
    ld a,l
    ret

;----------------------------------------------------------------------------
; вход: параметров нет. Звук игры уже остановлен. Повторный вызов допустим.
; выход: gamePitActive и gamePitOwned сброшены. В MXOS2 после TIMER_RAW
;        вызван TIMER_RELEASE, в RAMFOS регистры не восстанавливаются.
;        Меняются AF, BC, DE, HL, флаги результата не определены.
;----------------------------------------------------------------------------
gamePitStop:
    xor a
    ld (gamePitActive),a
    ld a,(gamePitOwned)
    or a
    ret z
    xor a
    ld (gamePitOwned),a
    ld a,TIMER_RELEASE
    MXOS_CALL_REGS MXOS_DOS_TIMER
    ret
