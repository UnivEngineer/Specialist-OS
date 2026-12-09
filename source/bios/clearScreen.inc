;+---------------------------------------------------------------------------
; MXOS
; Очистить экран
;
; выход:
;  bc, de, hl - сохраняются
;
; 2013-12-12 Дизассемблировано vinxru
;----------------------------------------------------------------------------

clearScreen:
            ; bc, hl - сохраняем. de - не используется
            push  hl
            push  bc

            ; Сохранение sp
            ld    hl, 0
            add   hl,sp
            call  profile_storeOldSP
            ld    (clearScreenRestore+1), hl

            ; Байт (слово) для заполнения памяти
            call profile_inverseWord
            ld    sp, MX_SCREEN_END

            ; Помещаем в стек 3000h байт
            ld    bc, MX_SCREEN_BYTES / 16
clearScreen_0:
            push      hl
            push      hl
            push      hl
            push      hl
            push      hl
            push      hl
            push      hl
            push      hl
            dec bc
            ld  a, b
            or  c
            jp nz,  clearScreen_0

            ; Восстанавливаем sp
clearScreenRestore:
            ld    sp, 0

            ; bc, hl были сохранены. de - не используется
            pop   bc
            pop   hl
            ret

