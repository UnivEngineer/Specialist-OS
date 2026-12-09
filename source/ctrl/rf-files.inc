; Пакет размещён в отработавшем продолжении RUN. По возврате в редактор
; восстанавливаются его стек, активный диск DOS и общее банковое окно.
ctrlFileRegs = ctrlRunWorkspace
ctrlFileWindow = ctrlFileRegs+MX_REGS
ctrlFileOpen:
    xor a
    jp ctrlFileDialog
ctrlFileSave:
    ld a,1
ctrlFileDialog:
    ld (ctrlFileRegs+MX_REGS.af+1),a
    ld a,(v_color)
    ld (ctrlFileWindow+32),a
    ld (ctrlFileRegs+MX_REGS.hl),hl
    ex de,hl
    ld (ctrlFileRegs+MX_REGS.de),hl
    ld hl,0
    add hl,sp
    ld (rfReturnStack+1),hl
    ex de,hl
    call 0F830h
    ; Нижний стек клиента также ограничивает запись. DOS вызывается с верхним стеком.
    call bios_cmp_hl_de
    jp c,.top
    ex de,hl
    dec hl
.top:
    ld (ctrlFileRegs+MX_REGS.bc),hl
    ld a,d
    cp high APP_MEMORY_END
    jp nc,.stack
    ld sp,ctrlSystemStack
.stack:
    ld hl,ctrlBankWindow
    ld de,ctrlFileWindow
    ld bc,32
    call ctrlMove
    ld e,0
    MXOS_CALL_REGS MXOS_DOS_FILE_GET_SET_DRIVE
    push af
    ld hl,rfDllName
    ld a,MODULE_TARGET_DOS
    MXOS_CALL_REGS MXOS_DOS_MODULE_LOAD
    jp c,.failed
    pop af
    push af
    push hl
    ld e,1
    MXOS_CALL_REGS MXOS_DOS_FILE_GET_SET_DRIVE
    ld de,ctrlFileRegs
    call nc,rfCallModule
    pop hl
    push af
    xor a
    MXOS_CALL_REGS MXOS_DOS_MODULE_UNLOAD
    pop af
    jp nc,.finish
.failed:
    xor a
    ld (ctrlFileRegs+MX_REGS.af+1),a
.finish:
    pop af
    ld e,1
    MXOS_CALL_REGS MXOS_DOS_FILE_GET_SET_DRIVE
    ld a,(ctrlPageState)
    or a
    ld hl,ctrlFileWindow
    ld de,ctrlBankWindow
    ld bc,32
    call nz,ctrlMove
    ld hl,(ctrlFileRegs+MX_REGS.de)
    ex de,hl
    ld hl,(ctrlFileRegs+MX_REGS.hl)
    ld a,(ctrlFileRegs+MX_REGS.af+1)
    or a
rfReturnStack:
    ld sp,0
    ret
rfCallModule:
    MXOS_CALL_REGS MXOS_DOS_MODULE_CALL
    ret
rfDllName: DB BOOT_VOLUME_LETTER,":/DOS/RFFILE.DLL",0

ctrlFileType:
    push af
    push bc
    push de
    push hl
    ld de,v_header2_name+9
    ld bc,3
    call ctrlMove
    pop hl
    pop de
    pop bc
    pop af
    ret

