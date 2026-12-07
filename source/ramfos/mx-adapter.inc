;----------------------------------------------------------------------------
; MXOS
; Установить верхнюю часть компактного RAMFOS и запустить оболочку или игру.
; Вход: MAIN в режиме MX, файл загружен подряд с C000h.
;       A = 0 (оболочка), 1 (игра с очисткой экрана) или 2 (игра с
;       сохранением экрана и нижнего ОЗУ).
;       Для игры HL = точка входа, DE = строка аргументов.
; Выход: переход в оболочку или на HL с DE и стеком RAMFOS. RET и переходы
;        игры на C000h/C800h возвращают в MXOS2 через ПЗУ. Остальные регистры
;        и флаги разрушаются.
;----------------------------------------------------------------------------
RAMFOS_HIGH_SIZE = $-0F800h
    ORG ramfosHighStage+RAMFOS_HIGH_SIZE ; fileorg-ok
ramfosMxAdapter:
    di
    ld sp,STACK_TOP
    push af
    push hl
    push de
    ld hl,ramfosHighStage
    ld de,0F800h
    ld bc,RAMFOS_HIGH_SIZE
.copy:
    ld a,(hl)
    ld (de),a
    inc hl
    inc de
    dec bc
    ld a,b
    or c
    jp nz,.copy
    pop de
    pop hl
    pop af

    or a
    jp z,monitorStart
    dec a
    jp z,compatStart

    ; Параметры текстового вывода из исходного образа и геометрия без
    ; служебных строк. Установка геометрии не обращается к экрану.
    push hl
    call bottomLineHide
    ld hl,8
    ld (v_cursorPos),hl
    ld hl,RAM_TOP
    call setMemTop
    ld a,INIT_SCREEN_COLOR
    call setColor
    call keyMode82
    INIT_TIMER
    pop hl
    jp compatLaunch

    DB "MXM",1,2
    jp ramfosMxAdapter
