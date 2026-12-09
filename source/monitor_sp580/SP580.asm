    INCLUDE "../../sdk/asm/hardware/spec_mx.inc"
    INCLUDE "../run/adapter-exit.inc"

SP580_HIGH        = 0F800h
SP580_HIGH_SIZE   = 007E0h
SP580_VARS        = 08FDFh
SP580_VARS_SIZE   = 00021h

    ORG 0C000h

    INCLUDE "core.inc"
    INCLUDE "debugger.inc"
    ASSERT $ == 0CFF0h
sp580HighImage:
    DISP SP580_HIGH
    INCLUDE "shell.inc"
    ASSERT $ == SP580_HIGH+SP580_HIGH_SIZE
    ENT

;----------------------------------------------------------------------------
; MXOS
; Установить верхнюю часть монитора SP-580 для режима MX. Запустить командный
; цикл или передать управление уже загруженной программе.
; вход:
;   A = 0 (командный цикл), 1 (игра с очисткой), 2 (игра с сохранением экрана
;   и переменных); HL = вход игры, DE = аргументы, SP = стек MAIN вне 8FC4h..8FFFh.
;   Образ установлен в C000h. Включена страница MAIN в режиме MX.
; выход:
;   Переход на F874h для оболочки или на HL с исходными HL, DE и SP для игры.
;   В игре C000h и переход на C800h возвращают в MXOS2.
;   AF и BC разрушаются. Переключение страницы не требуется.
;----------------------------------------------------------------------------
sp580Enter:
    di
    push hl
    push de
    push af
    ld hl,sp580HighImage
    ld de,SP580_HIGH
    ld bc,SP580_HIGH_SIZE
    call sp580Copy

    ; Последовательность ВИ53 из F83Bh архивного монитора.
    ld hl,IO_PIT_CONTROL
    ld (hl),036h
    ld (hl),076h
    ld (hl),090h
    dec hl
    ld (hl),001h
    dec hl
    ld (hl),050h
    ld (hl),0C3h
    dec hl
    ld (hl),010h
    ld (hl),015h
    ld a,082h
    ld (IO_KEYB_MODE),a
    ld a,0F0h
    ld (IO_COLOR),a

    pop af
    cp 2
    jp z,sp580Game
    push af
    ld hl,sp580InitialState
    ld de,SP580_VARS
    ld bc,SP580_VARS_SIZE
    call sp580Copy
    call sp580ClearScreen
    pop af
    or a
    jp z,sp580CommandLoop
sp580Game:
    ld hl,sp580GameReturn
    ld (sp580ColdEntry+1),hl
    ld hl,sp580GameDebugger
    ld (sp580Debugger+1),hl
    pop de
    pop hl
    jp (hl)

sp580GameDebugger:
    MON_GAME_C800 LC84B, sp580GameReturn

;----------------------------------------------------------------------------
; MXOS
; Запустить ROM с банка 0. Вход: карта MX или STD, регистры и стек произвольные.
; Выход: начальный вход ROM, возврата нет.
;----------------------------------------------------------------------------
sp580GameReturn:
    di
    xor a
    ld (IO_PAGE_RAM-0800h),a
    ld (IO_PAGE_ROM),a
    jp 0

; HL — источник, DE — назначение, BC — ненулевая длина.
; AF, BC, DE и HL разрушаются. Источник и назначение не перекрываются.
sp580Copy:
    ld a,(hl)
    ld (de),a
    inc hl
    inc de
    dec bc
    ld a,b
    or c
    jp nz,sp580Copy
    ret

    DB "MXM",1,3
    jp sp580Enter
