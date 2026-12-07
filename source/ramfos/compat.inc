;----------------------------------------------------------------------------
; Переход в RAMFOS и возврат к загрузке MXOS из системного ПЗУ.
; Вход: HL = адрес программы, DE = аргументы. Регистры и флаги разрушаются.
; Стек RAMFOS находится ниже D300h и не пересекается с системной программой.
;----------------------------------------------------------------------------
compatStart:
    di
    ld sp, STACK_TOP
    push hl
    push de
    call biosInit
    ld hl, RAM_TOP
    call setMemTop
    pop de
    pop hl
compatLaunch:
    call ramfosInstallGameExit
    ld bc, compatReturn
    push bc
    jp (hl)

;----------------------------------------------------------------------------
; MXOS
; Включить ПЗУ в нижней половине карты MX и запустить загрузчик банка 0.
; Вход: карта MX или STD, регистры и стек произвольные.
; Выход: начальный вход ROM, возврата нет.
;----------------------------------------------------------------------------
compatReturn:
    di
    xor a
    ld (IO_PAGE_RAM-0800h),a
    ld (IO_PAGE_ROM), a
    jp 0

    INCLUDE "../run/adapter-exit.inc"
ramfosGameInit:
    MON_GAME_C800 biosInit, compatReturn

; Первая стадия: собственная файловая система RAMFOS не получает доступ к FAT.
; Диалоги: Z=1 означает отмену, CF=0. Файловые операции: NZ=1 и CF=1.
; Значения A=1/C=FFh также дают определённый результат запрещённого чтения.
compatReadFailure:
    ld c, 0FFh
compatFailure:
    ld a, 1
    or a
    scf
    ret
compatCancel:
    xor a
    ret

; RUN *.MON: private panel I/O uses the private 256-byte MAIN buffer. Never
; expose DOS/FAT banks to the legacy filesystem, including private calls.
monitorStart:
    di
    ld sp,STACK_TOP
    call j_biosInit
    xor a
    ld (v_aramMaxPage),a
    ld (v_aramMaxPageI),a
    ld (0000h),a
    ld (0000h+1),a
    ld (0000h+2),a
    ld a,0FCh
    ld (disableARAM1+1),a
    ld (disableARAM2+1),a
    ; v_aramPageStart is 0000h in the freshly loaded image.
    ld hl,0100h
    ld (v_aramPageEnd),hl
    ld (v_aramPageEnd2),hl
    ld hl,RAM_TOP
    call j_setMemTop
    ld hl,a_12spaces+9
    call fileSetType
    ld b,0
    jp dlg_main
