;----------------------------------------------------------------------------
; MXOS NC.COM
; Вывод инверсной строки
;
; 2013-12-18 Дизассемблировано vinxru
;----------------------------------------------------------------------------

printStringInv:   ld    a, 0FFh
            ld    (mx_vars.inverse),a
            ld    (mx_vars.inverse+1),a
            call  FONT_ENGINE_RAWZ
            xor   a
            ld    (mx_vars.inverse),a
            ld    (mx_vars.inverse+1),a
            ret

