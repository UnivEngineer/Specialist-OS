; Адреса резидентных движков именно той сборки MEM, с которой поставляется тест.
    MODULE installed
    INCLUDE "banked/transport-imports.inc"
    ENDMODULE

;----------------------------------------------------------------------------
; Измерить штатные копировщики на непересекающихся диапазонах по LENGTH байт.
; вход: MAIN, захвачен ВИ53, восстановлены системные хвосты. Буферы MAIN
;   EXPECTED и BACKUP свободны. Участки в банках допускают временную подмену.
; выход: каждый измеренный результат проверен и выведен, данные банков
;   восстановлены. Окно, параметры MEM и targetPage рабочие, AF/BC/DE/HL изменены.
;----------------------------------------------------------------------------
systemTests:
    ld hl,(MEM_RUNTIME_REVISION_ADDR)
    ld de,MEM_RUNTIME_REVISION
    call mon2_cmp_hl_de
    ld hl,systemVersionText
    jp nz,puts
    call byteMode
    ld a,(bios_upper.ramPageCount)
    ld (lastBank),a
    dec a
    jp z,systemCases
    ld (previousBank),a
    ; A — физический номер. Нулевая страница принадлежит DOS.
systemFindBank:
    ld b,a
    ld hl,MEM_EXEC_READY
    call COPYBEN_READ
    ld a,c
    or a
    ld hl,dataBank
    jp z,systemFoundBank
    cp MEM_EXEC_READY_VALUE
    ld hl,execBank
    jp nz,systemNextBank
systemFoundBank:
    ld a,b
    inc a
    ld (hl),a
systemNextBank:
    ld a,b
    dec a
    jp nz,systemFindBank
systemCases:
    call readROM
    ld a,(lastBank)
    ld (systemRomRequest+MEM_COPY_REQUEST.destinationBank),a
    ld hl,systemRows
systemNextCase:
    ; Строка: имя, два индекса в systemBanks и адрес процедуры замера.
    call getWord
    ld a,d
    or e
    ret z
    push hl
    ex de,hl
    call puts
    pop hl
    call systemPage
    ld (farRequest),a
    call systemPage
    ld (farRequest+3),a
    call getWord
    push hl
    ex de,hl
    ld (systemCall+1),hl
    ld a,(farRequest)
    ld hl,farRequest+3
    or (hl)
    cp 0FFh
    jp z,systemSkipCase
    call systemMeasure
    jp systemCaseDone
systemSkipCase:
    ld hl,systemSkipText
    call puts
systemCaseDone:
    pop hl
    jp systemNextCase

;----------------------------------------------------------------------------
; Раскрыть индекс роли в FAR-номер, найденный в действующей системе.
; вход: HL указывает на байтовый индекс в строке systemRows.
; выход: HL за индексом, A = FAR-номер либо FFh; BC сохранён, DE и флаги изменены.
;----------------------------------------------------------------------------
systemPage:
    ld e,(hl)
    inc hl
    ld d,0
    push hl
    ld hl,systemBanks
    add hl,de
    ld a,(hl)
    pop hl
    ret

;----------------------------------------------------------------------------
; Измерить один перенос, предварительно заполнив назначение инверсией источника.
; вход: FAR-банки в farRequest, systemCall настроен, код работает в MAIN.
; выход: содержимое банкового назначения восстановлено даже при ошибке ABI
;   или сравнения. systemErrors считает ошибки, systemCount — выполненные строки.
;   Результат и время выведены, AF/BC/DE/HL изменены.
;----------------------------------------------------------------------------
systemMeasure:
    ld hl,EXPECTED
    ld (farRequest+MEM_COPY_REQUEST.sourceOffset),hl
    ld hl,BACKUP
    ld (farRequest+MEM_COPY_REQUEST.destinationOffset),hl
    ld hl,LENGTH
    ld (farRequest+MEM_COPY_REQUEST.count),hl
    call byteMode
    call systemSwapSource
    ld a,(farRequest+3)
    or a
    jp z,systemPoison
    dec a
    ld (targetPage),a
    ld hl,BACKUP
    ld de,BACKUP
    ld bc,LENGTH
    call bankRead
systemPoison:
    call matrixPoison
    ; Для прямого локального вызова в ДОЗУ общий шлюз устанавливается до замера.
    ld hl,localGate
    ld de,COPYBEN_READ
    ld bc,localGateEnd-localGate
    call localCopy
    call reset_timing
    ld hl,farRequest
systemCall:
    call mx_memcpyFar
    ld (engineStatus),a
    call timer_sample
    call matrixCompare
    ld hl,engineStatus
    or (hl)
    ld (hl),a
    call systemSwapSource
    ld a,(farRequest+3)
    or a
    jp z,systemPrint
    ld hl,BACKUP
    ld de,BACKUP
    ld bc,LENGTH
    call bankWrite
systemPrint:
    ld hl,systemCount
    inc (hl)
    call enginePrintTime
    ld a,(engineStatus)
    or a
    ld hl,systemErrors
    jp z,result
    inc (hl)
    jp result

;----------------------------------------------------------------------------
; Обменять эталон MAIN с содержимым банкового источника по тому же адресу.
; вход: farRequest.sourceBank = FAR-код, установлен byteMode. При нуле эталон
;   уже в MAIN. Два вызова вокруг замера восстанавливают оба диапазона.
; выход: обменены LENGTH байт с EXPECTED, AF/BC/DE/HL изменены.
;----------------------------------------------------------------------------
systemSwapSource:
    ld a,(farRequest)
    or a
    ret z
    dec a
    ld d,a
    ld hl,EXPECTED
systemSwapByte:
    ld a,d
    call COPYBEN_READ
    ld b,(hl)
    ld (hl),c
    ld c,b
    call COPYBEN_WRITE
    inc hl
    ld a,h
    cp high (EXPECTED+LENGTH)
    jp nz,systemSwapByte
    ret
    ASSERT low (EXPECTED+LENGTH) == 0

;----------------------------------------------------------------------------
; Перенести эталон непосредственно из ROM через физический вход CPM32.
; вход: systemRomRequest содержит ROM-страницу 0, адрес 2000h, последнюю
;   FAR-страницу назначения, адрес BACKUP и длину LENGTH.
; выход: A/CF = статус MEM, выбран MAIN, SP сохранён, HL = адрес запроса.
;----------------------------------------------------------------------------
systemRomCopy:
    ld hl,systemRomRequest
    jp installed.bankCopyPhysical
systemRomRequest:
    MEM_COPY_REQUEST 080h,02000h,0,BACKUP,LENGTH

;----------------------------------------------------------------------------
; Запустить локальный memcpy в MAIN либо в установленном профиле ДОЗУ.
; вход: источник EXPECTED, назначение BACKUP, длина LENGTH в одной странице;
;   для systemBankCopy её FAR-номер в farRequest, localGate установлен в окно.
; выход: данные скопированы, A=0, CF=0, выбран MAIN, SP восстановлен.
;   BC/DE/HL рабочие. DATA требует кадр возврата на штатном стеке MOVE.
;----------------------------------------------------------------------------
systemMainCopy:
    ld hl,EXPECTED
    ld de,EXPECTED+LENGTH
    ld bc,BACKUP
    call mon2_memcpy_bc_hl
    xor a
    ret
systemBankCopy:
    ld hl,0
    add hl,sp
    ld (systemRestoreSP+1),hl
    ld hl,EXPECTED
    ld de,BACKUP
    ld bc,LENGTH
    ld a,(farRequest)
    dec a
    jp COPYBEN_READ
localGate:
    ld (IO_PAGE_RAMD),a
    ld sp,installed.bankCopyLocalParams+8
    call installed.bankMoveCountEntry
    ld (IO_PAGE_RAM),a
    jp systemRestoreSP
localGateEnd:
    ASSERT localGateEnd-localGate <= 32
systemRestoreSP:
    ld sp,0
    xor a
    ret

systemBanks:
mainBank:     DB 0
dosBank:      DB DOS_BANK_PAGE
execBank:     DB 0FFh
dataBank:     DB 0FFh
lastBank:     DB 0FFh
previousBank: DB 0FFh
systemErrors: DB 0
systemCount:  DB 0

    MACRO SYSTEM_ROW caption, src, dst, routine
    DW caption
    DB src-systemBanks,dst-systemBanks
    DW routine
    ENDM
systemRows:
    SYSTEM_ROW sysMainName,     mainBank, mainBank,     systemMainCopy
    SYSTEM_ROW sysDosName,      dosBank,  dosBank,      systemBankCopy
    SYSTEM_ROW sysExecName,     execBank, execBank,     systemBankCopy
    SYSTEM_ROW sysDataName,     dataBank, dataBank,     systemBankCopy
    SYSTEM_ROW sysCpmRomName,   mainBank, lastBank,     systemRomCopy
    SYSTEM_ROW sysCpmWriteName, mainBank, lastBank,     installed.bankCopyPhysical
    SYSTEM_ROW sysCpmReadName,  lastBank, mainBank,     installed.bankCopyPhysical
    SYSTEM_ROW sysCpmBankName,  lastBank, previousBank, installed.bankCopyPhysical
    SYSTEM_ROW sysFarWriteName, mainBank, lastBank,     mx_memcpyFar
    SYSTEM_ROW sysFarReadName,  lastBank, mainBank,     mx_memcpyFar
    SYSTEM_ROW sysFarBankName,  lastBank, previousBank, mx_memcpyFar
    DW 0
