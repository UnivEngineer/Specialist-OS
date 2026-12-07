; Monitor-2 с входом загрузчика MXOS после исторического тела.
    DEFINE MONITOR2_ADAPTED
    INCLUDE "Monitor2.asm"
    INCLUDE "hardware/spec_mx.inc"

MON2_START_SHELL = 0
MON2_KEEP_SCREEN = 2

MON2_MEM_LIMIT   = 08FABh
MON2_STATE       = 08FDFh
MON2_ERROR       = 08FE1h
MON2_CURSOR      = 08FFCh
MON2_STD_COLOR   = 0F7FAh
MON2_STD_PORT_C  = 0F802h
MON2_STD_PPI     = 0F803h
MON2_KEY_PPI     = 0FF03h

;----------------------------------------------------------------------------
; MXOS
;
; Настроить аппаратуру STD и передать управление Монитору-2 или игре.
;
; вход:
;   A = 0 (оболочка), 1 (игра с инициализацией) или 2 (игра с готовым
;   состоянием), HL = вход игры, DE = строка аргументов. Активна страница MAIN
;   в MX, SP указывает вне экрана и переменных монитора.
;
; выход:
;   Режим 0 инициализирует переменные, очищает экран и запускает оболочку.
;   Режим 1 инициализирует переменные, очищает экран и запускает игру.
;   Режим 2 сохраняет экран и нижнее ОЗУ. Для игры C000h и C800h ведут в MXOS2.
;   При входе игры сохранены HL, DE и SP, AF и BC разрушаются.
;   Во всех режимах прерывания запрещены, настроены цвет, ВИ53 и ВВ55.
;----------------------------------------------------------------------------

monitor2_mxosStart:
    di
    ld b,a
    ld a,0B6h
    ld (IO_PIT_CONTROL),a
    ld a,076h
    ld (IO_PIT_CONTROL),a
    ld a,036h
    ld (IO_PIT_CONTROL),a
    ld a,00Ah
    ld (IO_KEYB_MODE),a
    ld a,003h
    ld (IO_PAGE_STD),a
    ld (MON2_STD_COLOR),a
    ld a,082h
    ld (MON2_STD_PPI),a
    xor a
    ld (MON2_STD_PORT_C),a
    ld a,082h
    ld (MON2_KEY_PPI),a

    ld a,b
    cp MON2_KEEP_SCREEN
    jp z,monitor2_mxosGame
    push af
    push hl
    push de
    ld hl,loader_initialState
    ld de,loader_prompt
    ld bc,MON2_STATE
    call loader_copy
    ld hl,monitor2_vectors
    ld (MON2_ERROR),hl
    ld hl,07EFFh
    ld (MON2_MEM_LIMIT),hl
    call loader_clearScreen
    ld hl,00008h
    ld (MON2_CURSOR),hl
    pop de
    pop hl
    pop af
    cp MON2_START_SHELL
    jp z,monitor2_restart
monitor2_mxosGame:
    push hl
    ld a,0C3h
    ld (monitor2_start),a
    ld hl,monitor2_mxosReturn
    ld (monitor2_start+1),hl
    ld (monitor2_vectors+1),hl
    pop hl
    jp (hl)

;----------------------------------------------------------------------------
; MXOS
; Вернуть аппаратную карту MX из STD и запустить ROM с банка 0.
; Вход: регистры и стек произвольные, карта STD.
; Выход: начальный вход ROM, возврата нет.
;----------------------------------------------------------------------------
monitor2_mxosReturn:
    di
    xor a
    ld (IO_PAGE_RAM-0800h),a
    ld (IO_PAGE_ROM),a
    jp 0

; Заголовок расширения и вход находятся в последних восьми байтах файла.
    DB "MXM",1,1
    jp monitor2_mxosStart
    END
