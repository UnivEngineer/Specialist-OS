;----------------------------------------------------------------------------
; MXOS
; Опознать адаптер и проверить завершающий JP до подмены BIOS.
; вход: runHandle в MAIN открыт на чтение с начала файла. Аргументов нет.
; выход: A=0 для старого образа, 1..3 для Monitor-2/RAMFOS/SP-580,
;   FFh при ошибке чтения или неверном хвосте MXM. После успешного чтения
;   курсор возвращён к началу. При ошибке DOS позиция не определена.
;   adapterFooter рабочий, BC, DE, HL и флаги не сохраняются.
;----------------------------------------------------------------------------
adapterProfile:
    ld hl,(runHandle+FILE_DESCRIPTOR.size+2)
    ld a,h
    or l
    jp nz,.error
    ld hl,(runHandle+FILE_DESCRIPTOR.size)
    ld de,MON_ADAPTER_MAX
    call mon2_cmp_hl_de
    jp c,.size
    jp nz,.raw
.size:
    ld de,8
    call runMath.sub_hl_de
    jp c,.raw
    call mxBootSeek
    jp c,.error
    ld hl,adapterFooter
    ld bc,8
    call mxBootRead
    jp c,.error
    ld hl,0
    call mxBootSeek
    jp c,.error
    ld hl,adapterFooter
    ld de,adapterMagic
    ld b,4
.match:
    ld a,(de)
    cp (hl)
    jp nz,.raw
    inc hl
    inc de
    dec b
    jp nz,.match
    ; Адрес перехода должен лежать в теле до восьми байт хвоста MXM.
    ld a,(adapterFooter+5)
    cp 0C3h
    jp nz,.error
    ld a,(adapterFooter+7)
    cp 0C0h
    jp c,.error
    ld hl,(runHandle+FILE_DESCRIPTOR.size)
    ld de,0C000h-8
    add hl,de
    ex de,hl
    ld hl,(adapterFooter+6)
    call mon2_cmp_hl_de
    jp nc,.error
    ld a,(adapterFooter+4)
    dec a
    cp 3
    jp nc,.error
    inc a
    ret
.raw:
    xor a
    ret
.error:
    ld a,0FFh
    ret

tryAdapterGame:
    ld a,(mode)
    cp 3
    jp nz,.save
    ld a,(appLoad+1)
    cp 0D3h
    jp c,.save
    ld a,(gameHardware)
    cp IMAGE_OPTION_HW_STD
    jp z,badImage
    jp legacyRange
.save:
    ld hl,runHandle
    ld de,adapterRequest+MON_LOAD.game
    ld bc,FILE_HANDLE
    call copyBytes
    ld a,1
    ld (adapterGameOpen),a
    call runOpenCore
    jp c,notFound
    call adapterProfile
    or a
    jp nz,.adapted
    ld a,(explicitExclusive)
    or a
    jp nz,badImage
    call runFileClose
    jp c,badImage
    ld hl,adapterRequest+MON_LOAD.game
    ld de,runHandle
    ld bc,FILE_HANDLE
    call copyBytes
    xor a
    ld (adapterGameOpen),a
    jp legacyRange
.adapted:
    cp 4
    jp nc,badImage
    ld (adapterRequest+MON_LOAD.profile),a
    ld a,(gameHardware)
    ld (adapterRequest+MON_LOAD.hardware),a
    ld hl,(appMemoryEnd)
    ld de,0C000h
    call mon2_cmp_hl_de
    jp c,.range
    jp nz,badImage
.range:
    ld hl,(appLoad)
    ld (adapterRequest+MON_LOAD.load),hl
    ld hl,(appEntry)
    ld (adapterRequest+MON_LOAD.entry),hl
    ld hl,(appSize)
    ld (adapterRequest+MON_LOAD.length),hl
    ld hl,(rksHeader+12)
    ld (adapterRequest+MON_LOAD.checksum),hl
    ld a,(adapterRequest+MON_LOAD.game+FILE_DESCRIPTOR.ext)
    and 0DFh
    cp 'R'
    ld a,0
    jp nz,.format
    inc a
.format:
    ld (adapterRequest+MON_LOAD.rks),a
    ld hl,(appMemoryEnd)
    ld de,RAMFOS_CONTEXT_END
    call mon2_cmp_hl_de
    jp c,.ordinary
    jp nz,.preserve
.ordinary:
    ld a,(adapterRequest+MON_LOAD.rks)
    or a
    jp nz,.option
    ld a,(rksHeader+5)
    cp IMAGE_FLAG_MAIN
    jp nz,.option
    ld a,(rksHeader+IMAGE_POLICY)
    cp IMAGE_POLICY_EXCLUSIVE
    jp z,.preserve
.option:
    ld a,(explicitExclusive)
    or a
    ld a,1
    jp z,.mode
.preserve:
    ld a,2
.mode:
    ld (adapterRequest+MON_LOAD.mode),a
    jp adapterLaunch
adapterShell:
    cp 4
    jp nc,badImage
    ld (adapterRequest+MON_LOAD.profile),a
    xor a
    ld (adapterRequest+MON_LOAD.mode),a
adapterLaunch:
    ld a,MEM_OP_BOOT_TAKEOVER
    MXOS_CALL_REGS MXOS_DOS_MEMORY
    jp c,badImage
    ld hl,runHandle
    ld de,adapterRequest+MON_LOAD.kernel
    ld bc,FILE_HANDLE
    call copyBytes
    ld hl,appArgs
    ld de,adapterRequest+MON_LOAD.args
    ld bc,128
    call copyBytes
    ld hl,adapterWorker
    ld a,MODULE_TARGET_DOS
    MXOS_CALL_REGS MXOS_DOS_MODULE_LOAD
    ld de,txtNoWorker
    jp nc,.installed
    ex de,hl
    jp error
.installed:
    ld (adapterHandle),hl
    ld de,adapterRegs
    MXOS_CALL_REGS MXOS_DOS_MODULE_CALL
    ld hl,(adapterHandle)
    MXOS_CALL_REGS MXOS_DOS_MODULE_UNLOAD
    jp badImage

adapterWorker:      DB BOOT_VOLUME_LETTER,":/DOS/MONLOAD.DLL",0
adapterMagic:       DB "MXM",1
txtNoWorker:        DB "Cannot load ^:/DOS/MONLOAD.DLL",0
keyExclusive:       DB "EXCLUSIVE"
adapterRegs:        DW adapterRequest,0,0,0
adapterHandle:      DW 0
explicitExclusive:  DB 0
adapterGameOpen:    DB 0
adapterFooter:      DS 8,0
adapterRequest:     DS MON_LOAD,0
