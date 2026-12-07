EXPLOSION_QUOTA       EQU 6
EXPLOSION_FIRST_QUOTA EQU 2
EXPLOSION_POOL        EQU 50
EXPLOSION_CAPACITY    EQU EXPLOSION_POOL
EXPLOSION_POOL_END    EQU 006F6h+EXPLOSION_POOL*6
    IFDEF EXOLON_NATIVE
; Свободные хвосты двух страниц указателей на фазы спрайтов.
EXPLOSION_X        EQU SPRITE_PTR_LO+SMALL_PHASES
EXPLOSION_Y        EQU EXPLOSION_X+0100h
EXPLOSION_COLOR    EQU EXPLOSION_X+EXPLOSION_CAPACITY
explosion_pending  EQU EXPLOSION_Y+EXPLOSION_CAPACITY
    ASSERT explosion_pending+3 < SPRITE_PTR_LO+0200h
    ELSE
; Три последовательных массива в хвосте исходного пула частиц.
EXPLOSION_X        EQU EXPLOSION_POOL_END+1
EXPLOSION_Y        EQU EXPLOSION_X+EXPLOSION_CAPACITY
EXPLOSION_COLOR    EQU EXPLOSION_Y+EXPLOSION_CAPACITY
explosion_pending  EQU EXPLOSION_COLOR+EXPLOSION_CAPACITY
    ENDIF
EXPLOSION_FIRST    EQU LOW EXPLOSION_X
EXPLOSION_LIMIT    EQU EXPLOSION_FIRST+EXPLOSION_CAPACITY
explosion_read     EQU explosion_pending+1
explosion_write    EQU explosion_read+1
explosion_new      EQU explosion_write+1
    ASSERT HIGH EXPLOSION_X == HIGH (EXPLOSION_COLOR+EXPLOSION_CAPACITY-1)

; На входе A=L — младший байт адреса X, HL указывает на X.
    MACRO SELECT_EXPLOSION_Y
        IFDEF EXOLON_NATIVE
            inc h
        ELSE
            add a,EXPLOSION_CAPACITY
            ld l,a
        ENDIF
    ENDM
    MACRO SELECT_EXPLOSION_COLOR
        IFDEF EXOLON_NATIVE
            dec h
        ENDIF
        add a,EXPLOSION_CAPACITY
        ld l,a
    ENDM

;----------------------------------------------------------------------------
; Вход из 1DF1h: DE — координаты плитки, C — цвет. Сохраняет регистры
; и флаги. При заполненной очереди новые заявки пропускаются.
;----------------------------------------------------------------------------
explosion_enqueue:
    push af
    ld a,(explosion_pending)
    cp EXPLOSION_CAPACITY
    jp nc,.done
    inc a
    ld (explosion_pending),a
    ld (explosion_new),a
    push hl
    ld a,(explosion_write)
    ld l,a
    ld h,HIGH EXPLOSION_X
    ld (hl),e
    SELECT_EXPLOSION_Y
    ld (hl),d
    SELECT_EXPLOSION_COLOR
    ld (hl),c
    ld a,(explosion_write)
    call explosion_next
    ld (explosion_write),a
    pop hl
.done:
    pop af
    ret

    IF EXOLON_LOW_QUEUE
; За входом 1DF1h до начала звука 1E2Fh помещается только постановка в очередь.
        ASSERT $ <= 01E2Fh
        ENT
explosion_tail_source EQU STREAM_BASE+$-stream
        DISP explosion_new+1
    ENDIF
explosion_next:
    inc a
    cp EXPLOSION_LIMIT
    ret nz
    ld a,EXPLOSION_FIRST
    ret

; Общий сброс осколков при загрузке комнаты или новой игре.
explosion_reset:
    xor a
    ld (explosion_pending),a
    ld (explosion_new),a
    ld a,EXPLOSION_FIRST
    ld (explosion_read),a
    ld (explosion_write),a
    jp 0094Fh

; Вход из 0637h: HL — свободная запись, BC=6. При следующем выделении
; в этой порции продолжаем от следующей записи. Выход в штатный конструктор.
explosion_claim:
    ld (hl),1
    push hl
    add hl,bc
    ld (00627h),hl
    pop hl
    inc hl
    jp 0063Ah

; Ветка 0630h встретила терминатор пула. Сохранённые в 061Fh регистры
; снимаются как в 0676h. CY сообщает очереди, что заявка ещё не выпущена.
explosion_full:
    pop bc
    pop hl
    pop de
    pop af
    scf
    ret
