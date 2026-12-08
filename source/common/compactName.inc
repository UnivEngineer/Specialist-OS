;----------------------------------------------------------------------------
; MXOS. Собрать имя 8.3 из записи каталога NC или FilePick.
;
; вход:
;   hl - откуда
;   de - куда
; Выход: ASCIIZ без пробелов и управляющих хвостов; DE указывает на NUL.
;
; сохраняемые регистры:
;   hl, bc
;
; 2013-12-18 Дизассемблировано vinxru
;----------------------------------------------------------------------------

compactName:
            ; Сохраняем регистры
            push    hl
            push    bc

            ; Копируем до пробела, но не более FILE_NAME_LENGTH букв
            ld      bc, FILE_NAME_LENGTH
            call    compactNamePart

compactName_2:
            ; Пропущенные символы исходной строки
            add     hl, bc

            ; Точка
            ld      a, '.'
            ld      (de),a
            inc     de

            ; Копируем до пробела, но не более 3 букв
            ld      c, 3
            call    compactNamePart

compactName_4:
            ex      de, hl
            push    af

            ; Если последний символ '.', то удаляем его
            dec     hl
            ld      a, (hl)
            cp      '.'
            jp z,   compactName_5
            inc     hl

compactName_5:
            ; Обычная строка для текстового рендерера и редактора.
            ld      (hl), 0

            ; Результат в de
            ex    de, hl

            ; Восстаналиваем регистры и выходим
            pop   af
            pop   bc
            pop   hl
            ret

; C=длина поля, HL=источник, DE=назначение. B сохраняется для ADD HL,BC.
; Выход HL/DE продвинуты, C=остаток; AF и флаги разрушаются.
compactNamePart:
            ld      a, (hl)
            cp      ' '
            ret z
            ld      (de), a
            inc     hl
            inc     de
            dec     c
            jp nz,  compactNamePart
            ret
