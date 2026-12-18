; Блочный драйвер F: в странице DOS. Первую физическую страницу занимает DOS.
; Как прежде, два последних блока каждой страницы недоступны носителю.
; B=1/2, DE=логический блок, HL=буфер DOS, CF/A=ошибка. Без пула — No media.
; BC/DE/HL разрушены.
; Страница DOS логически равна 1; данные RAM-диска начинаются с FAR=2.
dosRamDriver:
    ; Последний допустимый 256-байтный буфер начинается с FE00h.
    ld a,h
    cp 0FEh
    jp c,dosRamBufferOK
    jp nz,dosRamBad
    ld a,l
    or a
    jp nz,dosRamBad
dosRamBufferOK:
    ld a,e
    cp RAMDISK_DATA_BLOCK_LIMIT
    jp nc,dosRamBad
    IFDEF BANKED_DOS_BUILD
    ld a,(memoryRamPages)
    ELSE
    ld a,(bankPageCount)
    dec a
    ENDIF
    or a
    jp z,dosRamNoMedia
    cp d
    jp c,dosRamBad
    jp z,dosRamBad
    ld a,b
    dec a
    cp 2
    jp nc,dosRamBad
    ld c,DOS_IO_PAGE
    ld a,1
    jp MEM_RAM_SPAN
dosRamBad:
    ld a,DOS_ERR_ARGUMENT
    scf
    ret

dosRamNoMedia:
    ld a,DOS_ERR_NO_MEDIA
    scf
    ret
