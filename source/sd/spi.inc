; Интерфейс PVV. Байт запускает только запись DATA. В режиме 250 кГц
; первый опрос после STA занимает ещё 13 тактов ВМ80 при штатных 2 МГц.
SD_SEL   = 1
SD_FAST  = 2
SD_READ  = 4
SD_WRITE = 8
SD_EMU   = 0
SD_BYTE  = 1
SD_BLOCK = 2

;----------------------------------------------------------------------------
; MXOS. Обменять байт по SPI либо прочитать байт с передачей FFh.
; вход: sdByte — A для передачи, sdReceive — без параметров. Банк DOS,
;   sdStack содержит SP возврата установщика или резидента.
; выход: A — принятый байт, BC/DE/HL сохранены, флаги рабочие. При потере
;   карты или тайм-ауте выход через sdFail сразу к вызывающему драйвер коду.
;----------------------------------------------------------------------------
sdReceive:
    ld a,0FFh
sdByte:
    ld (IO_SD_DATA),a
    ld a,(IO_SD_CTRL)
    add a,a
    jp c,sdMissing
    call p,sdWait
    ld a,(IO_SD_DATA)
    ret

;----------------------------------------------------------------------------
; MXOS. Дождаться READY после первого опроса с D7=D6=0.
; вход: передача запущена, sdStack задан. Регистровых параметров нет.
; выход: BC/DE/HL сохранены, AF рабочий. При снятии карты или после
;   256 безуспешных опросов выход из всего запроса через sdFail.
;----------------------------------------------------------------------------
sdWait:
    push bc
    ld b,0
sdWaitLoop:
    ld a,(IO_SD_CTRL)
    add a,a
    jp c,sdMissing
    jp m,sdWaitDone
    dec b
    jp nz,sdWaitLoop
    jp sdError
sdWaitDone:
    pop bc
    ret

;----------------------------------------------------------------------------
; MXOS. Послать команду выбранной карте, дождаться ответа R1.
; вход: A=номер команды, BCDE=аргумент от старшего байта, L=CRC с битом конца.
; выход: A=R1, BC/DE/HL и флаги рабочие. При тайм-ауте — sdError.
;----------------------------------------------------------------------------
sdCommand:
    or 040h
    ld h,a
    call sdReceive
    ld a,h
    call sdByte
    ld a,b
    call sdByte
    ld a,c
    call sdByte
    ld a,d
    call sdByte
    ld a,e
    call sdByte
    ld a,l
    call sdByte
    ld b,16
sdResponse:
    call sdReceive
    or a
    ret p
    dec b
    jp nz,sdResponse
    jp sdError

;----------------------------------------------------------------------------
; MXOS. Выдать команду без аргумента при отключённой проверке CRC.
; вход: A=номер команды, sdStack задан. Выход: A=R1, CDE=0, L=FFh,
;   B/H и флаги рабочие. Тайм-аут завершает запрос через sdError.
;----------------------------------------------------------------------------
sdZeroCommand:
    ld bc,0
    ld de,0
    ld l,0FFh
    jp sdCommand

;----------------------------------------------------------------------------
; MXOS. Начать чтение сектора либо выдать команду доступа к сектору.
; вход: sdReadStart — DE=абсолютный LBA, sdBlockCmd — ещё A=17/24.
;   sdMode определяет единицу адреса. Карта выбрана, банк DOS.
; выход: после sdReadStart принят FEh, после sdBlockCmd получен R1=0.
;   AF/BC/DE/HL рабочие. Отказ завершает текущий запрос через sdError.
;----------------------------------------------------------------------------
sdReadStart:
    ld a,17
    call sdBlockCmd
    ld bc,0
sdToken:
    call sdReceive
    cp 0FEh
    ret z
    cp 0FFh
    jp nz,sdError
    dec bc
    ld a,b
    or c
    jp nz,sdToken
    jp sdError
sdBlockCmd:
    ld h,a
    ld bc,0
    ld a,(sdMode)
    cp SD_BLOCK
    jp z,sdAddress
    ; BCDE = DE * 512. Старший бит не теряется при LBA >= 8000h.
    ld a,e
    add a,a
    ld e,0
    ld c,a
    ld a,d
    ld d,c
    rla
    ld c,a
    ld a,0
    rla
    ld b,a
sdAddress:
    ld a,h
    ld l,0FFh
    call sdCommand
    or a
    ret z
    jp sdError

;----------------------------------------------------------------------------
; MXOS. Запустить первый обмен перед серией, проверить запас по времени.
; вход: HL=буфер в DOS, A=FFh для приёма первого байта или FEh для начала
;   записи. Карта выбрана, режим 2 МГц, sdStack задан.
; выход: DE=буфер, HL=DATA, B=число групп, C=FFh. S=1 при READY через
;   13 тактов после записи, S=0 требует sdWait. AF рабочий. Снятие карты
;   завершает запрос через sdFail.
;----------------------------------------------------------------------------
SD_GROUP = 16
sdDataStart:
    ex de,hl
    ld hl,IO_SD_DATA
    ld bc,(512 / SD_GROUP) * 256 + 0FFh
    ld (hl),a
    ld a,(IO_SD_CTRL)
    add a,a
    jp c,sdMissing
    ret

;----------------------------------------------------------------------------
; MXOS. Проверить завершение серии и обменять один байт CRC.
; вход: DE за буфером. На чтении уже запущен первый CRC, на записи —
;   последний байт данных. Карта выбрана, sdStack задан.
; выход: HL за буфером, BC сохранён, AF/DE рабочие. Если к концу серии
;   READY не поднялся, предыдущие данные ненадёжны, выход через sdFail.
;----------------------------------------------------------------------------
sdDataEnd:
    ex de,hl
    ld a,(IO_SD_CTRL)
    add a,a
    jp c,sdMissing
    jp p,sdError
    jp sdReceive

;----------------------------------------------------------------------------
; MXOS. Принять сектор вместе с двумя байтами CRC без проверки CRC.
; вход: HL=буфер 512 байт в DOS, выравнивание любое. Карта выбрана,
;   токен FEh принят, sdStack задан.
; выход: HL за буфером, AF/BC/DE рабочие. При отказе буфер может быть
;   заполнен частично, выход через sdFail.
;----------------------------------------------------------------------------
sdReadData:
    ld a,0FFh
    call sdDataStart
    jp p,sdReadSlow
    ld a,(hl)
sdReadLoop:
    ; Пока идёт следующий байт, сохраняем предыдущий. От MOV M,C до
    ; конца MOV A,M проходит 19 тактов. Последним запускается первый CRC.
    DUP SD_GROUP
    ld (hl),c
    ld (de),a
    inc de
    ld a,(hl)
    EDUP
    dec b
    jp nz,sdReadLoop
    jp sdDataEnd
sdReadSlow:
    call sdWait
    ld a,(hl)
    ld bc,2
sdReadWait:
    ld (de),a
    inc de
    call sdReceive
    dec b
    jp nz,sdReadWait
    dec c
    jp nz,sdReadWait
    jp sdDataEnd

;----------------------------------------------------------------------------
; MXOS. Закончить обмен или аварийно снять выбор карты.
; вход: sdRelease — без параметров, sdFail — A=код DOS, sdMissing/sdError
;   задают NO_MEDIA/IO. На ошибке sdStack указывает на адрес возврата в DOS.
; выход: sdRelease сохраняет BC/DE/HL, AF рабочий. На ошибке CF=1, A=код,
;   BC/DE/HL рабочие, незавершённый запрос прерван.
;----------------------------------------------------------------------------
sdRelease:
    ld a,SD_FAST
    ld (IO_SD_CTRL),a
    jp sdReceive
sdMissing:
    ld a,DOS_ERR_NO_MEDIA
    jp sdFail
sdError:
    ld a,DOS_ERR_IO
sdFail:
    ld b,a
    xor a
    ld (IO_SD_CTRL),a
    ld hl,(sdStack)
    ld sp,hl
    ld a,b
    scf
    ret
sdStack: DW 0
