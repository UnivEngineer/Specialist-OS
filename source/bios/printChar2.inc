;+---------------------------------------------------------------------------
; MXOS
; Вывод символа на экран (или принтер)
;
; вход:
;  с - символ
;
; выход:
;  регистры не сохраняются
;
; 2013-12-12 Дизассемблировано vinxru
;----------------------------------------------------------------------------

printChar2:

printCharBody:
            ; Помещаем в hl координаты курсора
            ld  hl, (mon2_vars.cursorY)

            ; Продолжаем, если не включен режим обработки ESC последовательности (bios_upper.escMode==0FFh)
            ld  a, (bios_upper.escMode)
            inc a
            jp  nz,  printChar_esc

            ; Тут bios_upper.escMode==0FFh

            ; Если это печатные символы (>=20h), переходим к печати
            ld  a, c
            cp  ' '
            jp  nc, printChar_real

            ; Это табуляция
            cp  9
            jp  z, printChar_c9

            ; Любой символ кроме ESC
            cp  1Bh
            jp  nz, printChar3

            ; Далее ESC. Включаем режим обработки ESC последовательности (bios_upper.escMode=0)
            xor a
            ld  (bios_upper.escMode), a
            ret

; ---------------------------------------------------------------------------
; Для обычного вывода в KOI-7 старшие коды E0h–FEh остаются
; псевдонимами кириллицы 60h–7Eh, как в RAMFOS. FFh уже содержит Ъ.

printChar_real:
            ld a,(bios_upper.koi7)
            and c
            inc a
            cp 0E1h
            jp c,printChar_real2
            add a,7Fh
            ld  c, a

; Шрифт уже находится в выбранной раскладке. На глиф нет проверки KOI.
; RawHelper принимает C, все 256 кодов допустимы.
printCharRawHelper:
printChar_real2:  
            ld hl,(bios_upper.charGen)
fontScalarCall: call FONT_ENGINE_SCALAR
            ld hl,(mon2_vars.cursorY)
            ld a,h
            cp 192
            ret c
            jp printChar_c0A

; ---------------------------------------------------------------------------
; Обработка режима ESC+F

printChar_esc80:; Если символ с кодом 0, выключаем режим обработки ESC
            ld    a, c
            or    a
            jp z, printChar_esc80_exit

            ; Обработка кодов < 20h
            cp    20h
            jp c, printChar3

            ; Если код >= 80h, выйти
            cp    80h
            ret nc      

            ; Если c >= 40h, вывести на экран c+40h
            cp    40h
            jp nc,  printChar_esc80_2

            ; Иначе вывести c - 20h
            sub   20h ; ' '
            ld    c, a
            jp    printChar_real2

; ---------------------------------------------------------------------------

printChar_esc80_2:
            ; Если c >= 40h, вывести на экран c+40h
            add   a,40h
            ld    c, a
            jp    printChar_real2

; ---------------------------------------------------------------------------

printChar_esc80_exit:
            dec   a
            ld    (bios_upper.escMode),a
            ret

; ---------------------------------------------------------------------------
; Печать символа в ESC-режиме

printChar_esc:    ; A = bios_upper.escMode+1 со входа printCharBody.
            dec   a
            cp    80h
            jp z, printChar_esc80

            ; Выключить режим обработки ESC последовательности
            push  af
            ld    a, 0FFh
            ld    (bios_upper.escMode),a
            pop   af

            ; Перейти если bios_upper.escMode==0
            or    a
            jp z, printChar_esc0

            ; Перейти если обработка ESC+Y (bios_upper.escMode==1)
            dec   a
            jp z, printChar_esc1

            ; Перейти если bios_upper.escMode==2
            dec   a
            jp z, printChar_esc2

            ; Перейти если bios_upper.escMode==3
            dec   a
            jp z, printChar_esc3

            ; Выйти
            ret

; ---------------------------------------------------------------------------
; Обработка ESC+Y

printChar_esc1:   ; Если код меньше 20h или больше 20h + 24, то пропускаем установку Y
            ld    a, c
            cp    20h + 25
            jp nc,  loc_C693
            sub   20h
            jp c, loc_C693

            ; cursorY = 8 + a*10
            add   a, a
            ld    c, a
            add   a, c
            add   a, c
            add   a, c
            add   a, c
            add   a,8
            ld    (mon2_vars.cursorY),a

loc_C693:   ; Следующий символ будет обработан в printChar_esc2
            ld    a, 2
            ld    (bios_upper.escMode),a
            ret

; ---------------------------------------------------------------------------
; Обработка ESC+Y

printChar_esc2:
            ld a,c
            sub 20h
            ret c
            ld b,a
            ld a,(FONT_ENGINE_HEADER+5)
            rrca
            ld c,a ; 2/3/4 half-pixels per cell, outside pixel loops.
            xor a
            inc b
escColumnLoop:
            dec b
            jp z,escColumnReady
            add a,c
            cp 192
            ret nc
            jp escColumnLoop
escColumnReady:
            ld (mon2_vars.cursorX),a
            ret

; ---------------------------------------------------------------------------
; Обработка первого символа ESC последовательности

printChar_esc0:
            ld    a,c
            sub   'A'
            cp    5
            jp    nc,printCharEscOther
            ld    hl,printCharEscControls
            ld    e,a
            ld    d,0
            add   hl,de
            ld    c,(hl)
            jp    printChar2

printCharEscOther:
            cp    'F'-'A'
            jp    z,printChar_eF
            cp    'H'-'A'
            jp    z,printChar0C
            cp    'I'-'A'
            jp    z,printChar_eI
            cp    'P'-'A'
            jp    z,printChar_eP
            cp    'Y'-'A'
            jp    z,setEscMode_eY
            jp    printChar2

printCharEscControls:
            DB 19h,1Ah,18h,8,1Fh

setEscMode_eY:    ; Следующий символ будет обработан в printChar_esc1 
            ld    a, 1
            ld    (bios_upper.escMode),a
            ret

; ---------------------------------------------------------------------------

printChar0C:
            ld    c, 0Ch
            jp    printChar2

; ---------------------------------------------------------------------------
; Обработка ESP+P. Вклчюение режима эхопечати на принтере

printChar_eP:
            ld    a, 3
            ld    (bios_upper.escMode),a
            ret

; ---------------------------------------------------------------------------

printChar_esc3:
            ; Выходим, из режима, если код нулевой
            ld    a, c
            or    a
            ret z 

            ; Печать на принтере
            call  printer

            ; Печать на экране
            call  printChar2

            ; Находимся в этом режиме до кода 0 или ESC
            ld    a, 3
            ld    (bios_upper.escMode),a
            ret

; ---------------------------------------------------------------------------
; Продолжение обработки ESC+I. Перемещение курсора вверх с прокруткой экрана

printChar_eI_2:
            ; Если cursorY > 18, перемещаем курсор вверх и выходим
            cp    19
            jp nc,  printChar2

            ; Устанаваливаем mon2_vars.cursorY=8
            ld    a, 8
            ld    (mon2_vars.cursorY),a
            ret

; ---------------------------------------------------------------------------
; Обработка ESC+I. Перемещение курсора вверх с прокруткой экрана

printChar_eI:
            ; Используется дальше функцией printChar2
            ld    c, 19h

            ; Прокручиваем экран вних, только если mon2_vars.cursorY == 8.
            ; иначе переходим на printChar_eI_2
            ld    a, (mon2_vars.cursorY)
            cp    8
            jp nz,  printChar_eI_2

