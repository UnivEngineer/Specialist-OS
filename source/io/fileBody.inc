; Загрузка тела без разбора формата контейнера, только из main.
; HL=FILE_BODY_IO с готовым дескриптором выбранного диска.
; Выход CF/A=ошибка DOS, actual=передано тело; BC/DE/HL/флаги разрушены.
; Заголовок должен помещаться в первый кластер. Хвост необязателен.
; Нереентерабельно: как FILEHANDLE; код, стек и запрос нельзя затирать.
fileBodyLoad:
    ld (fbRequest),hl
    ld de,FILE_BODY_IO.actual
    add hl,de
    xor a
    ld (hl),a
    inc hl
    ld (hl),a
    ld de,FILE_DESCRIPTOR.size-FILE_BODY_IO.actual-1
    add hl,de
    ld e,(hl)
    inc hl
    ld d,(hl)
    inc hl
    ld a,(hl)
    inc hl
    or (hl)
    jp nz,fbBad
    push de
    ASSERT FILE_BODY_IO.header == FILE_DESCRIPTOR.size+6
    inc hl
    inc hl
    inc hl
    ld c,(hl)
    ld b,0
    inc hl
    ld l,(hl)
    ld h,0
    add hl,bc
    ex de,hl
    pop hl
    call sub_hl_de
    jp c,fbBad
    ld b,h
    ld c,l
    ld de,FILE_BODY_IO.buffer
    call fbField
    ld e,(hl)
    inc hl
    ld d,(hl)
    ex de,hl
    call fbRange
    ret c
    push hl
    push bc
    ld hl,fbHandle
    ld b,FILE_HANDLE
    xor a
fbClearHandle:
    ld (hl),a
    inc hl
    dec b
    jp nz,fbClearHandle
    ld hl,(fbRequest)
    ld de,fbHandle
    ld b,FILE_DESCRIPTOR
fbCopyDescriptor:
    ld a,(hl)
    ld (de),a
    inc hl
    inc de
    dec b
    jp nz,fbCopyDescriptor
    ld de,0
    MXOS_CALL_REGS MXOS_DOS_FILE_GET_SET_DRIVE
    ld (fbHandle+FH_DRIVE),a
    ld a,FILE_MODE_READ
    ld (fbHandle+FH_MODE),a
    ld de,FILE_BODY_IO.parent
    call fbField
    ld e,(hl)
    inc hl
    ld d,(hl)
    ex de,hl
    ld (fbHandle+FH_SEEK),hl
    ld a,FILE_OP_OPEN_AT
    call fbCall
    jp c,fbOpenError
    ld de,FILE_BODY_IO.header
    call fbField
    ld l,(hl)
    ld h,0
    ld (fbHandle+FH_SEEK),hl
    ld a,FILE_OP_SEEK
    call fbCall
    jp c,fbSeekError
    pop bc
    pop hl
    call fbRead
    push af
    ld de,FILE_BODY_IO.actual
    call fbField
    ld (hl),c
    inc hl
    ld (hl),b
    pop af
    jp c,fbClose
    ld de,FILE_BODY_IO.tail
    call fbField
    ld c,(hl)
    ld b,0
    ld a,c
    or a
    jp z,fbClose
    inc hl
    ld e,(hl)
    inc hl
    ld d,(hl)
    ld a,d
    or e
    jp z,fbClose
    ex de,hl
    call fbRange
    jp c,fbClose
    call fbRead
fbClose:
    ; Если чтение или поиск уже вернули ошибку, сохраняем именно её.
    jp nc,fbCloseHandle
    push af
    call fbCloseHandle
    pop af
    ret
fbCloseHandle:
    ld a,FILE_OP_CLOSE
    jp fbCall
fbSeekError:
    call fbClose
fbOpenError:
    pop bc
    pop hl
    ret
;----------------------------------------------------------------------------
; MXOS
; Прочитать точное число байтов из открытого fbHandle.
; вход: HL = буфер MAIN, BC = запрошенный размер.
; выход: BC = считано, CF/A = результат. DE, HL и остальные флаги изменены.
;----------------------------------------------------------------------------
fbRead:
    ld (fbHandle+FH_BUFFER),hl
    ld h,b
    ld l,c
    ld (fbHandle+FH_COUNT),hl
    push bc
    ld a,FILE_OP_READ
    call fbCall
    ld hl,(fbHandle+FH_COUNT)
    ld b,h
    ld c,l
    pop de
    ret c
    call cmp_hl_de
    jp nz,fbShortRead
    xor a
    ret
fbShortRead:
    ld a,DOS_ERR_BAD_IMAGE
    scf
    ret
fbCall:
    ld hl,fbHandle
    MXOS_CALL_REGS MXOS_DOS_FILEHANDLE
    ret
fbHandle = BIOS_TEMP_BUFFER+128

;----------------------------------------------------------------------------
; MXOS
; Проверить допустимость буфера загрузки в MAIN.
; вход: HL = начало, BC = число байтов, fbRequest = адрес запроса.
; выход: CF=0, A=0 при допустимом буфере, иначе CF=1, A=DOS_ERR_ARGUMENT.
; HL и BC сохранены. DE и остальные флаги изменены.
;----------------------------------------------------------------------------
fbRange:
    push hl
    add hl,bc
    jp c,fbRangeBad
    ; Исключающий конец C000h или SYSTEM_PROGRAM_END допустим.
    ld de,0C001h
    call cmp_hl_de
    jp c,fbRangeCheckRequest
    ld de,SYSTEM_PROGRAM_END+1
    call cmp_hl_de
    jp nc,fbRangeBad
    ex (sp),hl
    ld a,h
    cp SYSTEM_PROGRAM_ADDR/256
    ex (sp),hl
    jp c,fbRangeBad
fbRangeCheckRequest:
    ex de,hl
    ld hl,(fbRequest)
    ex de,hl
    call cmp_hl_de
    jp c,fbRangeGood
    jp z,fbRangeGood
    ex (sp),hl
    push hl
    ld hl,FILE_BODY_IO
    add hl,de
    ex de,hl
    pop hl
    call cmp_hl_de
    pop de
    push hl
    jp c,fbRangeBad
fbRangeGood:
    pop hl
    xor a
    ret
fbRangeBad:
    pop hl
fbBad:
    ld a,DOS_ERR_ARGUMENT
    scf
    ret

;----------------------------------------------------------------------------
; MXOS
;
; Получить адрес поля текущего запроса файлового ввода-вывода.
;
; вход:
;   de = смещение внутри структуры, fbRequest содержит адрес её начала.
;
; выход:
;   hl = адрес поля. de, bc и a сохранены; cf определяется 16-битным сложением.
;----------------------------------------------------------------------------

fbField:
    ld hl,(fbRequest)
    add hl,de
    ret
fbRequest = io_vars.fbRequest

fileBodyEnd:
