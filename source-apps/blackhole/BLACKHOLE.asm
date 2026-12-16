; Black Hole. MXOS2, Специалист-MX, единственная страница ДОЗУ занята DOS.
    INCLUDE "../../sdk/asm/mxos.inc"
    INCLUDE "../../sdk/asm/hardware/spec_mx.inc"
    INCLUDE "../../bin/blackhole/config.inc"
IMAGE_FLAGS         = IMAGE_FLAG_MAIN
IMAGE_MEMORY_POLICY = IMAGE_POLICY_EXCLUSIVE
IMAGE_MEM_END       = 8A00h
IMAGE_COMPAT_MODE   = IMAGE_MODE_MXOS
PLAYER_X            = 3000h+2*BH_COUNT
PLAYER_Y            = 3100h+2*BH_COUNT
PREVIOUS            = 3800h
FIELD               = MX_SCREEN_BASE
FRAME_TICKS         = 20000/20        ; Шаг ВИ53 при частоте счётчика 20 кГц.

    ORG 0
;----------------------------------------------------------------------------
; вход: запуск MAIN, стек возврата загрузчика. Входных параметров нет.
; выход: RET с исходным стеком, ВИ53 освобождён, регистры и флаги меняются.
;----------------------------------------------------------------------------
gameStart:
    di
    ld hl,0
    add hl,sp
    ld (gameReturn+1),hl
    call mx_getMemTop
    ld (availableTop),hl
    ld de,IMAGE_MEM_END-1
    call mon2_cmp_hl_de
    ret c
    ld sp,IMAGE_MEM_END
    call splash
    call prepare
    call loadScores
takeTimer:
    ld a,TIMER_RAW
    MXOS_CALL_REGS MXOS_DOS_TIMER
    jp c,gameReturn
    ld hl,100
    call pitTimerInitDivisor
    jp c,gameRelease
    jp newGame

    INCLUDE "orbit.inc"
    INCLUDE "../../sdk/asm/lib/timing-pit.inc"
    ASSERT PLAYER_X == BH_X+2*BH_N && PLAYER_Y == BH_Y+2*BH_N

;----------------------------------------------------------------------------
; вход: ВИ53 захвачен, стек игры активен. Перезапуск сбрасывает облако и счёт.
; выход: переход к кадрам до пробела или Esc. Все регистры и флаги меняются.
;----------------------------------------------------------------------------
newGame:
    xor a
    ld (restartHeld),a
resetScene:
    ld hl,initial
    ld de,BH_X
    ld bc,0400h
    call copyBytes
    IF BH_N == 40
        call chooseCloud
    ENDIF
    ld hl,groupSeed
    ld de,BH_GROUP_X
    ld bc,16+2*BH_K
    call copyBytes
    xor a
    ld (flash),a
    ld (lost),a
    ld (score),a
    call setSize
    ld hl,0
    ld a,BH_N
    ld (remaining),a
    ld a,104
    ld (cameraX),a
    ld a,108
    ld (cameraY),a
    xor a
    ld (frames),hl
    ld (speedX),a
    ld (speedY),a
    call camera
    call drawHud
    call drawField
    call io_pitRead
    ld (clockBase),hl
frame:
    call controls
    call gravityStep
afterGravity:
    call collect
afterCollect:
    call camera
    call eraseField
    call drawField
    ld hl,(frames)
    inc hl
    ld (frames),hl
frameReady:
    ld a,(remaining)
    or a
    jp z,finalFrame
    ; Убывающий счётчик 20 кГц. Переносим фазу кадра через переполнение.
    ld hl,(clockBase)
    ld de,-FRAME_TICKS
    add hl,de
    ex de,hl
.wait:
    call io_pitRead
    ld a,e
    sub l
    ld a,d
    sbc a,h
    jp m,.wait
    ; После дорогого кадра не накапливать долг перед таймером.
    or a
    jp nz,.save
    ld a,e
    sub l
    cp 16
    jp nc,.save
    ex de,hl
.save:
    ld (clockBase),hl
    jp frame

;----------------------------------------------------------------------------
; Последний кадр уже на экране. Ждём 1,5 с с учётом переполнения ВИ53.
; вход: таймер игры на 20 кГц, стек игры, параметров нет.
; выход: переход к таблице рекордов. Меняются AF, HL и DE.
;----------------------------------------------------------------------------
finalFrame:
    call io_pitRead
    ld de,-30000
    add hl,de
    ex de,hl
.wait:
    call io_pitRead
    ld a,e
    sub l
    ld a,d
    sbc a,h
    jp m,.wait
    jp roundOver

;----------------------------------------------------------------------------
; вход: выход по Esc или ошибка запуска таймера. Активен стек игры.
; выход: ожидание отпускания Esc, восстановление цвета, ВИ53 и стека, RET.
;        Регистры и флаги не сохраняются.
;----------------------------------------------------------------------------
gameExit:
    ld a,(IO_KEYB_B)
    and 4
    jp z,gameExit
    xor a
    ld (IO_KEYB_A),a
    ld (IO_KEYB_C),a
    ld a,70h
    ld (IO_COLOR),a
gameRelease:
    ld a,TIMER_RELEASE
    MXOS_CALL_REGS MXOS_DOS_TIMER
gameReturn:
    ld sp,0
    ret

;----------------------------------------------------------------------------
; вход: HL — источник, DE — приёмник, BC — ненулевая длина.
; выход: HL и DE за блоками, BC = 0, A и флаги меняются.
;----------------------------------------------------------------------------
copyBytes:
    ld a,(hl)
    ld (de),a
    inc hl
    inc de
    dec bc
    ld a,b
    or c
    jp nz,copyBytes
    ret

; Ускорение в четвертях пикселя за кадр. На отпускании остаётся инерция.
    MACRO MOVE_HOLE speed, coordinate, lowBound, highBound
        ld a,(speed)
        ld b,a
        ld a,c
        or a
        jp nz,.thrust
        ld a,b
        or a
        jp z,.move
        jp m,.inc
        dec a
        jp .move
.inc:
        inc a
        jp .move
.thrust:
        add a,b
        cp 25
        jp c,.move
        cp 0E8h
        jp nc,.move
        or a
        ld a,24
        jp p,.move
        ld a,-24
.move:
        ld (speed),a
        ld l,a
        add a,a
        sbc a,a
        ld h,a
        DUP 4
            add hl,hl
        EDUP
        ex de,hl
        ld hl,(coordinate)
        add hl,de
        ld a,h
        cp lowBound
        jp c,.low
        cp highBound
        jp c,.store
        ld hl,highBound*256-1
        jp .brake
.low:
        ld hl,lowBound*256
.brake:
        xor a
        ld (speed),a
.store:
        ld (coordinate),hl
    ENDM

;----------------------------------------------------------------------------
; вход: стек игрового цикла. PB2 активен низким уровнем, читаем оси независимо.
; выход: изменены скорости и позиция дыры. Esc выходит, пробел начинает заново.
;        Все регистры и флаги меняются. Линии A/C возвращаются в 0.
;----------------------------------------------------------------------------
controls:
    ld a,82h
    ld (IO_KEYB_MODE),a
    ld a,0Fh
    ld (IO_KEYB_C),a
    ld a,0BFh
    ld (IO_KEYB_A),a
    ld a,(IO_KEYB_B)
    and 4
    jp z,gameExit
    ld a,0DFh
    ld (IO_KEYB_A),a
    ld a,(IO_KEYB_B)
    cpl
    and 4
    ld b,a
    ld a,(restartHeld)
    xor b
    and b
    ld a,b
    ld (restartHeld),a
    jp z,.play
    ld sp,IMAGE_MEM_END
    xor a
    ld (IO_KEYB_A),a
    ld (IO_KEYB_C),a
    call io_pitRead
    xor h
    ld (phaseSeed),a
    jp resetScene
.play:
    ld a,0FBh
    ld (IO_KEYB_A),a
    ld a,(IO_KEYB_B)
    and 4
    ld b,a
    ld a,0EFh
    ld (IO_KEYB_A),a
    ld a,(IO_KEYB_B)
    and 4
    sub b
    ld c,a
    MOVE_HOLE speedX, PLAYER_X, 44, 212
    ld a,0FFh
    ld (IO_KEYB_A),a
    ld a,0Eh
    ld (IO_KEYB_C),a
    ld a,(IO_KEYB_B)
    and 4
    ld b,a
    ld a,0Dh
    ld (IO_KEYB_C),a
    ld a,(IO_KEYB_B)
    and 4
    sub b
    ld c,a
    MOVE_HOLE speedY, PLAYER_Y, 44, 212
    xor a
    ld (IO_KEYB_A),a
    ld (IO_KEYB_C),a
    ret

    INCLUDE "cloud.inc"
    INCLUDE "video.inc"
    INCLUDE "scores.inc"

availableTop: dw 0
clockBase:    dw 0
score:        db 0
remaining:    db 0
lost:         db 0
frames:       dw 0
speedX:       db 0
speedY:       db 0
cameraX:      db 0
cameraY:      db 0
screenX:      dw 0
screenY:      dw 0
flash:        db 0
restartHeld:  db 0
oldRing:      dw 0
groupSeed:
    DUP 2, axis
        DUP BH_K, g
            dw BH_INDEX_X+axis*256+2*((BH_K-g) % BH_K)*BH_M
        EDUP
        IF axis == 0
            defs 16-2*BH_K
        ENDIF
    EDUP
    INCLUDE "phases.inc"
    INCLUDE "splash.inc"
    INCLUDE "startup.inc"
    INCLUDE "title.inc"
imageEnd:
    ASSERT imageEnd <= squares
IMAGE_BSS_SIZE = 8800h-imageEnd
