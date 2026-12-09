; Служба подмены монитора в загрузочном секторе системного ПЗУ.
BOOT_MON_SIGNATURE = 0080h
BOOT_MON_ENTRY     = BOOT_MON_SIGNATURE+4
BOOT_MON_MAGIC_LO  = 0584Dh     ; "MX"
BOOT_MON_MAGIC_HI  = 00152h     ; "R", версия 1
BOOT_MON_MX2       = 080h       ; логический адрес двухстраничного MX2
BOOT_MON_RESUME    = 0E000h
BOOT_MON_COPY      = 0E0C0h
BOOT_MON_GAME_MAP  = 0E140h       ; Переход RUN после инициализации загруженного ядра.
BOOT_MON_STACK     = 0E1D0h
