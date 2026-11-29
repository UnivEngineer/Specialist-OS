;----------------------------------------------------------------------------
; Проверка пяти файловых векторов самостоятельного RAMFOS на частном томе.
; Вход: запуск EXE из панели, MAIN. Выход: остановка в done или failed.
; Создаёт EXPHASE.DAT, меняет его адрес загрузки и сравнивает 257 байт.
;----------------------------------------------------------------------------
    ORG 06000h
    ld sp,08000h
    ld hl,name
    call 0F848h
    ld hl,source_bytes
    ld de,source_end-1
    call 0F83Fh
saved:
    ld hl,name
    call 0F848h
    call 0F84Bh
found:
    jp nz,failed
    ld hl,06800h
    call 0F842h
    call 0F84Bh
refound:
    jp nz,failed
    ld hl,07000h
    call 0F84Eh
loaded:
    jp nz,failed
    ld hl,source_bytes
    ld de,07000h
    ld bc,source_end-source_bytes
compare:
    ld a,(de)
    cp (hl)
    jp nz,failed
    inc de
    inc hl
    dec bc
    ld a,b
    or c
    jp nz,compare
done:
    jp done
failed:
    jp failed
name:
    db "EXPHASE  DAT"
source_bytes:
    DUP 257,i
        db (i*37+11) & 0FFh
    EDUP
source_end:
