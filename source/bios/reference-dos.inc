; Псевдонимы совместной линковки исходников DOS с локальными исполнителями.
    DEFINE j_reboot3 reboot3
    DEFINE j_getch getch
    DEFINE j_printChar printChar
    DEFINE j_printString printStringZ
    DEFINE bios_printDecWord printDecWord
    DEFINE bios_blockIO blockIO
diskDriver        EQU systemDriverBase
NATIVE_RAMD_READ  = 0FFC0h
NATIVE_RAMD_WRITE = 0FFD0h
