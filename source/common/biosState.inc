; Эти данные нужны монитор-совместимым сервисам без обращения к данным DOS.
v_memTop: DW DOS_CODE_START-1
v_input_start: DW 0
v_input_end:   DW 0

; Физический BIOS хранит выбранный накопитель и его общий контекст.
v_drive:        DB RAM_DRIVE
; Bootstrap устанавливает C: до запуска DOS. Остальные физические службы
; обслуживаются в банках DOS и EXEC.
v_drives:       DW diskDriverDummy, diskDriverDummy     ; A:, B:
                DW systemDriverBase, diskDriverDummy    ; C:, D:
                DW diskDriverDummy, diskDriverDummy     ; E:, F:
                DW diskDriverDummy, diskDriverDummy     ; G:, H:

v_diskInfo      DISK_INFO = MAIN_RAW_INFO
