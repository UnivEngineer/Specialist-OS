;----------------------------------------------------------------------------
; MXOS
; Определить число физических банков, учитывая зеркала отсутствующих страниц.
; Основа — алгоритм RAMFOS (vinxru, 2013), доработка SpaceEngineer, 2022.
; вход: стек в MAIN, прерывания выключены. Регистровых параметров нет.
; выход: A — число банков, 0 означает 256. CF при отсутствии ДОЗУ. AF/BC/DE/HL изменены.
; Пробные байты восстановлены. В общем окне остаются входы чтения и записи.
;----------------------------------------------------------------------------
checkBootRam:
    ld hl,bootByteImage
    ld de,bootByteEnd
    ld bc,BOOT_WINDOW
    call moveCore
    ld hl,BOOT_RAM_PROBE
    ASSERT BOOT_MAX_PAGES == 256
    ; Временная копия ниже стека. MEM установит локальный код позже.
    ASSERT (STACK_ADDR & 255) == 0
    ld de,STACK_ADDR-101h
.mark:
    ld a,e
    call BOOT_BYTE_READ
    ld a,c
    ld (de),a
    ld a,e
    ld c,a
    call BOOT_BYTE_WRITE
    dec e
    ld a,e
    inc a
    jp nz,.mark
.count:
    call BOOT_BYTE_READ
    cp c
    jp nz,.missing
    ; Открытая шина может случайно совпасть с номером. Проверяем инверсию
    ; и сразу возвращаем метку, иначе зеркало исказит результат подсчёта.
    cpl
    ld c,a
    cpl
    call BOOT_BYTE_WRITE
    call BOOT_BYTE_READ
    ld b,c
    ld c,a
    call BOOT_BYTE_WRITE
    cpl
    cp b
    cpl
    jp nz,.missing
    inc a
    jp nz,.count
    or a
    jp .save
.missing:
    ; При первом несовпадении A равно количеству банков. CF только для нуля.
    cp 1
.save:
    push af
    ld e,0
.restore:
    ld a,(de)
    ld c,a
    ld a,e
    call BOOT_BYTE_WRITE
    inc e
    jp nz,.restore
    pop af
    ret

;----------------------------------------------------------------------------
; MXOS
; Прочитать или записать байт ДОЗУ до установки MEM.
; вход: образ скопирован по BOOT_WINDOW, стек в MAIN. A — физический банк,
; HL — адрес, C — значение для BOOT_BYTE_WRITE.
; выход: выбран MAIN. BOOT_BYTE_READ меняет только C, BOOT_BYTE_WRITE
; меняет только байт в банке. Флаги и SP сохранены.
;----------------------------------------------------------------------------
bootByteImage:
    ld (0FFFDh),a
    ld c,(hl)
    ld (0FFFCh),a
    ret
bootByteWriteImage:
    ld (0FFFDh),a
    ld (hl),c
    ld (0FFFCh),a
    ret
bootByteEnd:
BOOT_BYTE_READ  = BOOT_WINDOW
BOOT_BYTE_WRITE = BOOT_WINDOW+bootByteWriteImage-bootByteImage
    ASSERT bootByteEnd-bootByteImage <= 32
