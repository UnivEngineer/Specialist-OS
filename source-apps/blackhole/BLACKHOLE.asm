; Black Hole для MXOS2, Монитора-2 и RAMFOS.
    INCLUDE "../../sdk/asm/mxos.inc"
    INCLUDE "../../sdk/asm/hardware/spec_mx.inc"
    INCLUDE "../../bin/blackhole/config.inc"
    INCLUDE "platform.inc"
PLAYER_X            = 3000h+2*BH_COUNT
PLAYER_Y            = 3100h+2*BH_COUNT
PREVIOUS            = 3800h
FIELD               = MX_SCREEN_BASE
FRAME_TICKS         = 20000/20        ; Шаг ВИ53 при частоте счётчика 20 кГц.
BONUS_TICKS         = 2*20000         ; Одно очко за каждые две сэкономленные секунды.
TIME_MAX            = 50
PERFECT             = 40

    ORG APP_ORIGIN
;----------------------------------------------------------------------------
; вход: запуск в MAIN, стек загрузчика, параметров нет.
; выход: в MXOS2 возврат со старым SP и свободным ВИ53, в остальных
;        средах переход в монитор. Меняются регистры и флаги.
;----------------------------------------------------------------------------
gameStart:
    di
    ld hl,0
    add hl,sp
    ld (restoreSP+1),hl
    IF IS_MXOS
    call mx_getMemTop
    ld (availableTop),hl
    ld de,IMAGE_MEM_END-1
    call mon2_cmp_hl_de
    ret c
    ENDIF
    ld sp,STACK_TOP
    call splash
    call loadScores
    call prepare
takeTimer:
    IF IS_MXOS
    ld a,TIMER_RAW
    MXOS_CALL_REGS MXOS_DOS_TIMER
    jp c,gameReturn
    ld hl,100
    call pitTimerInitDivisor
    jp c,gameRelease
    ELSEIF IS_RF
    call startClock
    ENDIF
    jp newGame

    INCLUDE "orbit.inc"
    INCLUDE "solar.inc"
    INCLUDE "solo.inc"
    IF IS_MXOS
    INCLUDE "../../sdk/asm/lib/timing-pit.inc"
    ENDIF
    ASSERT PLAYER_X == BH_X+2*BH_N && PLAYER_Y == BH_Y+2*BH_N

;----------------------------------------------------------------------------
; вход: часы настроены, стек игры активен. newGame сбрасывает защёлку
;       пробела. resetScene сохраняет её при ручном перезапуске.
; выход: новая карта и нулевой счёт, переход к кадрам до пробела, Esc или СТР.
;        На 40 телах карты чередуются. Все регистры и флаги меняются.
;----------------------------------------------------------------------------
newGame:
    xor a
    ld (restartHeld),a
resetScene:
    IF BH_N == 40
        ld a,(mapIndex)
        inc a
        cp MAP_COUNT
        jp c,.map
        xor a
.map:
        ld (mapIndex),a
        call chooseCloud
    ELSE
        ld hl,initial
        DUP 4, axis
            ld de,BH_X+256*axis
            ld bc,2*BH_N+2
            call copyBytes
        EDUP
    ENDIF
    ld hl,groupSeed
    ld de,BH_GROUP_X
    ld bc,16+2*BH_K
    call copyBytes
    ld hl,CLOUD_MASS
    ld b,BH_K
    IF BH_N == 40
        ld a,(starBytes)
        or a
        jp z,.mass
        ld hl,STAR_MASS
        ld b,SOLAR_SCALE
.mass:
    ENDIF
    ld (holeMass),hl
    ld a,b
    ld (massUnit),a
    xor a
    ld (massRest),a
    ld hl,0
    ld (solarRest),hl
    ld (fineCount),a
    ld (flash),a
    ld (lost),a
    ld (eaten),a
    ld (score),a
    ld (fullBonus),a
    call captureSize
    ld a,TIME_MAX
    ld (timeBonus),a
    ld hl,0
    ld (elapsed),hl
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
startFrameClock:
    IF !IS_STD
    call readClock
    ld (clockBase),hl
    ENDIF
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
    IF !IS_MXOS
    IF IS_RF
    ld a,(clockActive)
    or a
    jp nz,.timer
    ENDIF
    call softwareFrame
    jp frame
    ENDIF
    IF !IS_STD
.timer:
    ; Убывающий счётчик 20 кГц. Переносим фазу кадра через переполнение.
    ld hl,(clockBase)
    ld de,-FRAME_TICKS
    add hl,de
    ex de,hl
.wait:
    call readClock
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
    call trackTime
    ld (clockBase),hl
    jp frame

;----------------------------------------------------------------------------
; вход: HL — новый отсчёт убывающего таймера. clockBase — предыдущий.
; выход: обновлены остаток тиков и бонус. HL сохранён, AF, BC, DE меняются.
;----------------------------------------------------------------------------
trackTime:
    ld a,(timeBonus)
    or a
    ret z
    push hl
    ex de,hl
    ld hl,(clockBase)
    ld a,l
    sub e
    ld e,a
    ld a,h
    sbc a,d
    ld d,a
    ld hl,(elapsed)
    add hl,de
    ld bc,-BONUS_TICKS
    jp c,.wrap
    add hl,bc
    jp c,.tick
    ld bc,BONUS_TICKS
    add hl,bc
    jp .save
.wrap:
    add hl,bc
.tick:
    ld a,(timeBonus)
    dec a
    ld (timeBonus),a
.save:
    ld (elapsed),hl
    pop hl
    ret
    ENDIF

;----------------------------------------------------------------------------
; Последний кадр уже на экране. Ждём 1,5 с по ВИ53 или программно.
; вход: часы игры настроены, стек игры, параметров нет.
; выход: переход к таблице рекордов. Меняются AF, HL и DE.
;----------------------------------------------------------------------------
finalFrame:
    IF !IS_MXOS
    IF IS_RF
    ld a,(clockActive)
    or a
    jp nz,.timer
    ENDIF
    ld b,30
.hold:
    push bc
    ld a,250
    call pauseSlices
    pop bc
    dec b
    jp nz,.hold
    jp roundOver
    ENDIF
    IF !IS_STD
.timer:
    call readClock
    ld de,-30000
    add hl,de
    ex de,hl
.wait:
    call readClock
    ld a,e
    sub l
    ld a,d
    sbc a,h
    jp m,.wait
    jp roundOver
    ENDIF

;----------------------------------------------------------------------------
; вход: gameExit по Esc или СТР, выбрана колонка нажатой клавиши.
;       gameRelease при отказе таймера MXOS2, gameReturn из меню или после
;       освобождения таймера. Стек игры в MAIN.
; выход: gameExit ждёт отпускания клавиши. В MXOS2 освобождён ВИ53 и выполнен RET.
;        В остальных средах очищен экран и выполнен переход в монитор.
;        Меняются AF, BC, DE, HL.
;----------------------------------------------------------------------------
gameExit:
    IF IS_MXOS
    ld a,(KEY_B)
    cpl
    and 84h                    ; PB7 — СТР, PB2 — Esc.
    jp nz,gameExit
    xor a
    ld (KEY_A),a
    ld (KEY_C),a
    ld a,DEFAULT_INK
    ld (INK_PORT),a
gameRelease:
    ld a,TIMER_RELEASE
    MXOS_CALL_REGS MXOS_DOS_TIMER
gameReturn:
restoreSP:
    ld sp,0
    ret
    ELSE
gameReturn:
    ld a,82h
    ld (KEY_MODE),a
    call titleRelease
    call clearScreen
restoreSP:
    ld sp,0
    IF IS_STD
    jp mon2_reboot
    ELSE
    jp bios_reboot
    ENDIF
    ENDIF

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
; вход: стек игрового цикла. PB2 и PB7 активны низким уровнем, оси независимы.
; выход: изменены скорости и позиция дыры. Esc и СТР завершают игру,
;        пробел меняет карту.
;        Все регистры и флаги меняются. Линии A/C возвращаются в 0.
;----------------------------------------------------------------------------
controls:
    ld a,82h
    ld (KEY_MODE),a
    ; СТР — PA0 × PB7. На STD и RAMFOS также выбираем верхний Esc (PC3).
    IF IS_MXOS
    ld a,0Fh
    ELSE
    ld a,7
    ENDIF
    ld (KEY_C),a
    ld a,0FEh
    ld (KEY_A),a
    ld a,(KEY_B)
    or a
    jp p,gameExit
    IF !IS_MXOS
    ld a,0Fh
    ld (KEY_C),a
    ENDIF
    ld a,0BFh
    ld (KEY_A),a
    ld a,(KEY_B)
    and 4
    jp z,gameExit
    ld a,0DFh
    ld (KEY_A),a
    ld a,(KEY_B)
    cpl
    and 4
    ld b,a
    ld a,(restartHeld)
    xor b
    and b
    ld a,b
    ld (restartHeld),a
    jp z,.play
    ld sp,STACK_TOP
    xor a
    ld (KEY_A),a
    ld (KEY_C),a
    IF !IS_MXOS
    ld a,(phaseSeed)
    ld hl,frames
    xor (hl)
    ELSE
    call readClock
    xor h
    ENDIF
    ld (phaseSeed),a
    jp resetScene
.play:
    ld a,0FBh
    ld (KEY_A),a
    ld a,(KEY_B)
    and 4
    ld b,a
    ld a,0EFh
    ld (KEY_A),a
    ld a,(KEY_B)
    and 4
    sub b
    ld c,a
    MOVE_HOLE speedX, PLAYER_X, 44, 212
    ld a,0FFh
    ld (KEY_A),a
    ld a,0Eh
    ld (KEY_C),a
    ld a,(KEY_B)
    and 4
    ld b,a
    ld a,0Dh
    ld (KEY_C),a
    ld a,(KEY_B)
    and 4
    sub b
    ld c,a
    MOVE_HOLE speedY, PLAYER_Y, 44, 212
    xor a
    ld (KEY_A),a
    ld (KEY_C),a
    ret

    INCLUDE "cloud.inc"
    INCLUDE "video.inc"
    INCLUDE "scores.inc"

availableTop: dw 0
clockBase:    dw 0
elapsed:      dw 0
timeBonus:    db 0
fullBonus:    db 0
eaten:        db 0
remaining:    db 0
lost:         db 0
score:        db 0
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
    INCLUDE "probes.inc"
    INCLUDE "startup.inc"
    IF !IS_MXOS
    INCLUDE "clock.inc"
    ENDIF
    ASSERT $ <= BH_X
    defs BH_X-$
titleVelocity:
    DUP 4, page
        INCBIN "../../bin/blackhole/velocity.bin", page*TITLE_COUNT, TITLE_COUNT
        defs 256-TITLE_COUNT
    EDUP
titlePoints:
    INCBIN "../../bin/blackhole/title.bin"
titleEnd:
startPrompt:
    INCBIN "../../bin/blackhole/start.bin"
    ASSERT $-startPrompt == PROMPT_COLS*7
    ; После заставки этот код уступает место рабочим данным раунда.
    INCLUDE "title.inc"
    ASSERT $ <= glintBits
    defs glintBits-$
    INCBIN "../../bin/blackhole/glints.bin"
    ASSERT $-glintBits == 6*8*10
    defs digitBits-$
    INCBIN "../../bin/blackhole/digits.bin"
    ASSERT $ == titleProjection
    INCBIN "../../bin/blackhole/projection.bin"
diskRates:
    INCBIN "../../bin/blackhole/rates.bin"
    ; До развёртки поля эти данные переносятся выше кэша кольца.
    ; В файле не приходится хранить пустую область.
extraImages:
    INCBIN "../../bin/blackhole/solar.bin"
    ASSERT $-extraImages == headerBits-solarField
    INCBIN "../../bin/blackhole/header.bin"
imageEnd:
    ASSERT imageEnd-extraImages == 800+(MAP_COUNT*12+35)*7
    ASSERT solarField+imageEnd-extraImages <= IMAGE_MEM_END
    IF IS_MXOS
IMAGE_BSS_SIZE = CLEAR_END-imageEnd
    ENDIF
