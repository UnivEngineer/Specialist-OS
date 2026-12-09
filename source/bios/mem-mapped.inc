; Два интервала MAIN заменяют банковый локальный MOVE. Общие входы
; транспорта сохраняют адреса и передают работу низкому копировщику BIOS.
mainClientPatch:
    DISP bankLocalForward
    jp moveBytesForward
;----------------------------------------------------------------------------
; MXOS
; Напечатать данные непосредственно из физического окна или выполнить пачку.
; вход: MAIN выбран, HL = стек клиента, B = обратный селектор, C = длина 1..32,
; D = режим TEXT. Печатный движок сохраняет окно до возврата.
; выход: DE = стек клиента, C = число обработанных байтов, стек MAIN освобождён.
;----------------------------------------------------------------------------
biosMemPrintMain:
    ld a,d
    ex de,hl
    ld hl,(bankServiceSP)
    ld sp,hl
    push de
    push bc
    ld d,a
    ld b,0
    ld hl,BANK_WINDOW
    cp MEM_TEXT_BATCH
    jp z,memPrintBatch
    call bankText.printWindow
    pop af                     ; A = селектор из сохранённого B, C — число байтов.
    pop de
    jp MEM_TEXT_RETURN

; Пачка допускает банковый вызов из отдельной команды. На локальном стеке
; остаётся весь список, включая ещё не выполненные записи.
memPrintBatch:
    ld hl,-BANK_TEXT_BYTES
    add hl,sp
    ld sp,hl
    ex de,hl
    ld hl,BANK_WINDOW
    push bc
    call moveBytesForward
    pop bc
    ld hl,bankDepth
    inc (hl)
    call bankPublishSP
    call BIOS_BANK_GATE_ADDR+9
    ld hl,BANK_TEXT_BYTES
    add hl,sp
    ld sp,hl
    pop bc
    pop de
    ld hl,bankDepth
    dec (hl)
    call bankPublishSP
    ld a,b
    jp MEM_TEXT_RETURN
biosResetDosContext:
    DB 0
    DW biosEmptyDosContext
    DB 1
    DW bankOwner
    DW 5
biosEmptyDosContext:
    DB 0,0,0
    DW DOS_BANK_STACK_TOP
    ASSERT bankHome == bankOwner+1
    ASSERT bankDepth == bankOwner+2
    ASSERT bankServiceSP == bankOwner+3

; Вход после восстановления локальных контекстов. Выход: AF/BC/HL разрушены.
biosMemWarning:
    ld hl,biosMemWarningText
    call printString
    jp getch
    ASSERT $ <= MEM_FORWARD_RESTORE
    DS MEM_FORWARD_RESTORE-$,0
    ENT
mainClientPatchEnd:
mainTransportPatch:
    DISP bankMoveFullEntry
    jp moveCore
    DS bankMoveCountEntry-$,0
    jp biosMove.moveCoreCount
; MXOS. Вход фиксированного экранного вызова после выбора MAIN.
; HL содержит адрес BIOS-вектора, DE хранит исходный HL, SP ещё принадлежит клиенту.
; Результат и стек возвращает реплицированный хвост MEM в странице инициатора.
biosMemFixedMain:
    ex de,hl                    ; DE держит исходный HL до установки стека.
    ld (memFixedVector+1),hl
    ld hl,0
    add hl,sp
    ld (memFixedCallerSP+1),hl
    ld hl,(bankServiceSP)
    ld sp,hl
    ld hl,bankDepth
    inc (hl)
memFixedCallerSP:
    ld hl,0
    push hl
    ld hl,memFixedReturn
    push hl
    call bankPublishSP
    ex de,hl
memFixedVector:
    jp 0                        ; Операнд — выбранный вектор C8xxh.
; До входа в BIOS оба временных операнда уже использованы. При вложении
; каждый адрес возврата и каждый SP лежат в своём кадре стека MAIN.
    ASSERT $ <= bankNearForward
    DS bankNearForward-$,0
    jp biosMove.compact223Forward
memFixedReturn:
    ex de,hl
    ld hl,bankDepth
    dec (hl)
    ld a,b
    pop bc
    call bankPublishSP
    ld h,b
    ld l,c
    jp MEM_SCREEN_RETURN
biosMemWarningText:
    DB 0Ah,"STD I/O IN MX. KEY?",0Ah,0

    ASSERT $ <= bankTextCopy32
    DS bankTextCopy32-$,0
    ENT
mainTransportPatchEnd:
MAIN_CLIENT_PATCH_BYTES = mainClientPatchEnd-mainClientPatch
MAIN_MOVE_PATCH_BYTES   = mainTransportPatchEnd-mainTransportPatch
MAIN_PATCH_DOS          = DOS_MAIN_PROFILE_ADDR
MAIN_RAMFOS_ENTRY_DOS   = MAIN_PATCH_DOS+MAIN_CLIENT_PATCH_BYTES+MAIN_MOVE_PATCH_BYTES

; В MXOS и RAMFOS профиль копирует этот обработчик из защищённого банка DOS.
; EFD7h используется переходником RUN только при запуске в STD.
    INCLUDE "../run/adapter-exit.inc"
mainRamfosEntryPatch:
    DISP ramfosCompatEntry
    MON_GAME_C800 ramfosInit, mon2_init
    ASSERT $ <= 0F000h
    ENT
MAIN_RAMFOS_ENTRY_BYTES = $-mainRamfosEntryPatch
    ASSERT MAIN_CLIENT_PATCH_BYTES+MAIN_MOVE_PATCH_BYTES+MAIN_RAMFOS_ENTRY_BYTES == DOS_MAIN_PROFILE_SIZE
