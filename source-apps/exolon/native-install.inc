;----------------------------------------------------------------------------
; После выдачи верхней MAIN разместить сетки и кэш фаз 16×16.
; Вход: результат распаковщика. Выход: исходная проба ВИ53 с 0000h.
; Таблицы 8030h и кадровые буферы остаются по исходным адресам.
;----------------------------------------------------------------------------
native_install:
    ld hl,sprite_runtime_source
    ld de,native_keys
    ld bc,native_runtime_end-native_keys
    call copy_bytes
    ld hl,particle_source
    ld de,particle_test
    ld bc,particle_end-particle_test
    call copy_bytes
    call particle_generate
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
    ld hl,TILE_FLAGS
    ld (00488h),hl
    ld (03F83h),hl
    ld (07654h),hl
    ld hl,TILE_TYPES
    ld (004A1h),hl
    ld (03F93h),hl
    ld (042E8h),hl
    ld (04322h),hl
    ld (04454h),hl
    ld (04779h),hl
    ld (05880h),hl
    ld (0772Ch),hl
    ld a,HIGH TILE_TYPES
    ld (07657h),a
    ld a,HIGH (TILE_TYPES+0300h)
    ld (07660h),a
    ld hl,(TILE_FLAGS-08030h) & 0FFFFh
    ld (03B4Ch),hl
    ld (03C46h),hl
    ld (03CA6h),hl
    ld hl,(-TILE_TYPES) & 0FFFFh
    ld (05897h),hl
    ld a,0CDh
    ld (0798Dh),a
    ld hl,native_keys
    ld (0798Eh),hl
    ld a,0C3h
    ld (016C8h),a
    ld hl,native_sprite
    ld (016C9h),hl
    ld hl,SPRITE_PTR_LO
    ld de,001FFh
    ld bc,(SMALL_PHASES << 8)+16
    call .pointers
    ld a,0C3h
    ld (001A9h),a
    ld hl,native_small
    ld (001AAh),hl
    ld a,(HERO_ENABLED)
    or a
    jp z,.installed
    ld a,0C3h
    ld (015A9h),a
    ld hl,flip_hero_pages
    ld (015AAh),hl
    ld (00967h),a
    ld hl,native_hero
    ld (00968h),hl
.installed:
    IF EXOLON_PIT
        ld hl,music_source
        ld de,music_note
        ld bc,music_end-music_note
        call copy_bytes
        ld hl,music_wave_source
        ld de,music_wave
        ld bc,music_wave_end-music_wave
        call copy_bytes
        ld hl,07A40h
        ld (0741Ah),hl
        ld (0767Bh),hl
        ld hl,music_note
        ld (07A7Ah),hl
        ld hl,music_rest
        ld (07A64h),hl
        call zx_install
        ld a,(HERO_ENABLED)
        or a
        jp z,0
        ld hl,ear_hit
        ld de,ZX_HIT_CODE
        call zx_compile
        ld hl,ear_b60
        ld de,ZX_SHOT_CODE
        call zx_compile
        ld hl,ear_b40
        ld de,ZX_SCORE_CODE
        call zx_compile
        ld hl,ear_gun
        ld de,ZX_GUN_CODE
        call zx_compile
        ; Дорожка меню занимает место уже использованных кодов длительностей.
        ld hl,ear_b200
        ld de,08B00h
        ld bc,ear_hit-ear_b200
        call copy_bytes
        ld hl,08B00h
        ld de,ear_b40
        call zx_compile
        jp 0
    ELSE
        jp 0
    ENDIF
.pointers:
    ld (hl),e
    inc h
    ld (hl),d
    dec h
    inc l
    ld a,e
    add a,c
    ld e,a
    ld a,d
    adc a,0
    ld d,a
    dec b
    jp nz,.pointers
    ret
