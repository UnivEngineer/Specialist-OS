;----------------------------------------------------------------------------
; MXOS. Прочитать начальную сортировку панели. Резидентный NC возвращает
; разобранное значение. В автономном профиле читаем NC.CFG порциями,
; используя ещё пустую страницу списка для FILE_HANDLE и 256 байт данных.
; вход: ncHandle, drive. выход: A = 0..2; по умолчанию 2. Регистры рабочие.
;----------------------------------------------------------------------------
pickDefaultSort:
    ld hl,(ncHandle)
    ld a,h
    or l
    jp z,.file
    ld a,NC_PICK_DEFAULT
    ld (ncRegs+7),a
    ld de,ncRegs
    MXOS_CALL_REGS MXOS_DOS_MODULE_CALL
    jp c,.file
    ld a,(ncRegs+7)
    cp 3
    ret c
.file:
    ld a,2
    ld (cfgSort),a
    xor a
    ld hl,pageRows
    ld b,FILE_HANDLE
.clear:
    ld (hl),a
    inc hl
    dec b
    jp nz,.clear
    ld hl,cfgPath
    ld (pageRows+FH_BUFFER),hl
    ld a,FILE_MODE_READ
    ld (pageRows+FH_MODE),a
    ld a,FILE_OP_OPEN_PATH
    call cfgCall
    jp c,.restore
    ld hl,(pageRows+FILE_DESCRIPTOR.size+2)
    ld a,h
    or l
    jp nz,.close
    ld hl,(pageRows+FILE_DESCRIPTOR.size)
    ld a,h
    cp 8                         ; Как NC, принимаем файлы до 2047 байт.
    jp nc,.close
    xor a
    ld (cfgLeft),a
.line:
    call cfgToken
    jp c,.eol
    ld hl,cfgTokenText
    ld de,cfgKey
.match:
    ld a,(de)
    cp (hl)
    jp nz,.skip
    or a
    jp z,.value
    inc hl
    inc de
    jp .match
.value:
    ld a,(cfgChar)
    or a
    jp z,.close
    cp 10
    jp z,.line
    cp 13
    jp z,.line
    call cfgToken
    jp c,.eol
    ld hl,cfgTokenText+1
    ld a,(hl)
    or a
    jp nz,.skip
    dec hl
    ld a,(hl)
    sub '0'
    cp 3
    jp nc,.skip
    ld (cfgSort),a
.skip:
    ld a,(cfgChar)
    or a
    jp z,.close
    cp 13
    jp z,.line
    cp 10
    jp z,.line
    call cfgNext
    jp .skip
.eol:
    ld a,(cfgChar)
    or a
    jp nz,.skip
.close:
    ld a,FILE_OP_CLOSE
    call cfgCall
.restore:
    ld a,(drive)
    call selectDrive
    ld a,(cfgSort)
    ret

cfgCall:
    ld hl,pageRows
    MXOS_CALL_REGS MXOS_DOS_FILEHANDLE
    ret

; Сохранить только короткие токены. Длинные не могут совпасть с ключом.
cfgToken:
    call cfgNext
    cp ' '
    jp z,cfgToken
    cp 9
    jp z,cfgToken
    ld de,cfgTokenText
    ld b,17
    ld c,0
    cp '#'
    jp z,.endLine
    cp '"'
    jp nz,.char
    inc c
.next:
    call cfgNext
.char:
    or a
    jp z,.line
    cp 13
    jp z,.line
    cp 10
    jp z,.line
    push af
    ld a,c
    or a
    jp z,.word
    pop af
    cp '"'
    jp z,.end
    jp .save
.word:
    pop af
    cp ' '
    jp z,.end
    cp 9
    jp z,.end
.save:
    call ncStrings.upperCase
    ld (de),a
    dec b
    jp z,.saturated
    inc de
    jp .next
.saturated:
    inc b
    jp .next
.line:
    ld a,c
    or a
    jp nz,.endLine
    ld a,b
    cp 17
    jp z,.endLine
    ; Конец строки уже прочитан, оставляем его для разбора значения/пропуска.
.end:
    xor a
    ld (de),a
    ret
.endLine:
    scf
    ret
cfgNext:
    push hl
    ld a,(cfgLeft)
    or a
    jp nz,.byte
    push de
    push bc
    ld hl,pageRows+FILE_HANDLE
    ld (pageRows+FH_BUFFER),hl
    ld (cfgPtr),hl
    ld hl,256
    ld (pageRows+FH_COUNT),hl
    ld a,FILE_OP_READ
    call cfgCall
    ld hl,(pageRows+FH_COUNT)
    pop bc
    pop de
    jp c,.eof
    ld a,h
    or l
    jp z,.eof
    ld a,l
.byte:
    dec a
    ld (cfgLeft),a
    ld hl,(cfgPtr)
    ld a,(hl)
    inc hl
    ld (cfgPtr),hl
    jp .done
.eof:
    xor a
.done:
    ld (cfgChar),a
    pop hl
    ret
cfgPath: DB BOOT_VOLUME_LETTER,":/DOS/NC.CFG",0
cfgKey:  DB "DEFAULTSORTMODE",0
cfgSort: DB 2
cfgLeft: DB 0
cfgChar: DB 0
cfgPtr:  DW 0
    ASSERT pageRows+FILE_HANDLE+256 <= cfgTokenText
