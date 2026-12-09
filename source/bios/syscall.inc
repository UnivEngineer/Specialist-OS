; Универсальный вход main: B=группа, C=функция, DE=параметр.
; Группа BDOS пока не поддерживается. Родные группы BIOS/DOS получают
; DE -> MX_REGS (HL, DE, BC, AF), все слова little-endian, пакет изменяемый.
; Результаты исполнителя записываются в пакет и возвращаются в регистрах.
; На неверной группе/номере: CF=1, A=DOS_ERR_UNSUPPORTED, пакет не трогаем.
; Контекст вызова хранится на стеке; сам диспетчер допускает вложенность.
; Реентерабельность файловой системы этим не обеспечивается.
; Пакет, регистры, BIOS по номеру и внутренний загрузчик регистров очереди.
sysCall:
    jp sysPacketReady
    jp sysRegsEntry
    jp sysBiosRegs
    jp sysBiosBatch
sysRegsEntry:
    ld a,b
    cp MXOS_GROUP_BIOS
    jp z,sysBiosRegs
    ; Keep the prepared local RAW route and DOS adapters.
    jp sysPacketReady
; Очередь передаёт C=команду, DE=MX_REGS текущей записи.
sysBiosBatch:
sysBiosRegs:
    call sysBios
    ret c
    push hl
    jp sysLoadRegs
sysPacketReady:
    ; Для BIOS банкового маршрута нет; не вызываем отдельную проверку.
    ld a,b
    cp MXOS_GROUP_DOS
    jp nz,sysLocalCall
    ld a,(v_dosBanked)
    or a
    jp nz,sysBankCall
sysLocalCall:
    call sysFindTarget
    ret c
    push de
    ld bc,sysReturned
    push bc
    push hl
    jp sysLoadRegs
sysFindTarget:
    ld a,b
    cp MXOS_GROUP_BIOS
    jp z,sysBios
    cp MXOS_GROUP_DOS
    jp nz,sysUnsupported
    ld a,(v_dosModuleReady)
    or a
    jp z,sysUnsupported
    ld hl,sysDOSTable
    ld a,sysDOSCount-1
    jp sysSelect
sysBios:
    ld hl,sysBIOSTable
    ld a,sysBIOSCount-1
sysSelect:
    cp c                        ; A — последний допустимый индекс таблицы.
    jp c,sysUnsupported
    ld b,0
    add hl,bc
    add hl,bc
    ld c,(hl)
    inc hl
    ld h,(hl)
    ld l,c
    ld a,h
    or a
    ret nz
    jp sysUnsupported
sysLoadRegs:
    ; На стеке: адрес исполнителя, продолжение, адрес пакета.
    ld hl,6
    add hl,de
    ld c,(hl)
    inc hl
    ld b,(hl)
    push bc
    dec hl
    dec hl
    ld b,(hl)
    dec hl
    ld c,(hl)
    dec hl
    ld d,(hl)
    dec hl
    ld e,(hl)
    dec hl
    ld a,(hl)
    dec hl
    ld l,(hl)
    ld h,a
    pop af
    ret
sysReturned:
    ; На вершине стека адрес MX_REGS, под ним адрес возврата.
    ; Пишем DE и BC прямо из регистров, результат HL пока лежит в стеке.
    ex (sp),hl
    push hl
    inc hl
    inc hl
    ld (hl),e
    inc hl
    ld (hl),d
    inc hl
    ld (hl),c
    inc hl
    ld (hl),b
    inc hl
    push bc
    push af
    pop bc
    ld (hl),c
    inc hl
    ld (hl),b
    pop bc
    ex de,hl
    pop de                      ; DE = начало пакета, HL = результат DE.
    ex (sp),hl                  ; HL = результат HL, в стеке остался DE.
    push af
    ld a,l
    ld (de),a
    inc de
    ld a,h
    ld (de),a
    pop af
    pop de
    ret
sysUnsupported:
    ld a,DOS_ERR_UNSUPPORTED
    scf
    ret
sysBadPacket:
    ld a,DOS_ERR_ARGUMENT
    scf
    ret

    INCLUDE "syscall-banked.inc"
