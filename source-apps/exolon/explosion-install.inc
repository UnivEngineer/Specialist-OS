; Подключить очередь к разрушению плиток, конструктору, сбросу комнаты и концу кадра.
    ld hl,explosion_enqueue
    ld (01DFAh),hl
    ld a,0C9h
    ld (03C57h),a             ; Плитка разрушенного объекта: один осколок.
    xor a
    ld (04AC7h),a             ; Второй CALL в обработчике вертикального объекта.
    ld (04AC8h),a
    ld (04AC9h),a
    ld hl,EXPLOSION_POOL*6
    ld (00955h),hl
    ld a,0FFh
    ld (EXPLOSION_POOL_END),a
    ld hl,explosion_reset
    ld (05976h),hl
    ld hl,explosion_frame
    ld (07006h),hl
    ld a,0C3h
    ld (00637h),a
    ld hl,explosion_claim
    ld (00638h),hl
    ld hl,explosion_full
    ld (00631h),hl
