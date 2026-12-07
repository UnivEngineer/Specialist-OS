; Запрос RUN к MonLoad в DOS. Открытые курсоры переносятся вместе с позицией.
    STRUCT MON_LOAD
kernel       DS FILE_HANDLE
game         DS FILE_HANDLE
load         DW 0
entry        DW 0
length       DW 0
checksum     DW 0
rks          DB 0
mode         DB 0
profile      DB 0
hardware     DB 0
args         DS 128
    ENDS

MON_ADAPTER_MAX = 01B80h
