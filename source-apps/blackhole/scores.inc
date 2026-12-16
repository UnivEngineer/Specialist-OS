; Десять записей. Первый байт равен числу поглощений плюс один,
; нулевой байт обозначает свободное место даже при результате 0.
NAME_LEN    = 12
ROW_LEN     = NAME_LEN+1
SCORE_BYTES = 4+10*ROW_LEN
; В игре свободны хвосты страниц индексов и указателей групп.
fileBuffer  = 3470h
scorePath   = 3580h
board       = 3720h
rows        = board+4
remember    = 37B0h
scoreIO     = 37C0h
entry       = PREVIOUS
flHandle    = 38C0h
    DEFINE FILE_IO_EXTERNAL_HANDLE
    INCLUDE "../../sdk/asm/lib/file-io.inc"
    ASSERT BH_INDEX_X+2*(BH_N+1) <= fileBuffer && fileBuffer+SCORE_BYTES <= BH_INDEX_Y
    ASSERT BH_INDEX_Y+2*(BH_N+1) <= scorePath && scorePath+MAX_PATH <= BH_ROWS
    ASSERT BH_GROUP_Y+2*BH_K <= board && board+SCORE_BYTES <= remember
    ASSERT remember+NAME_LEN <= scoreIO && scoreIO+FILE_PATH_IO <= PREVIOUS
    ASSERT entry+ROW_LEN+1 <= squares && flHandle+FILE_HANDLE <= initial

;----------------------------------------------------------------------------
; вход: MAIN, prepare завершена. Таймер свободен.
; выход: десять записей в board, пустые при первом старте. При недоступном
;        диске или чужом файле запись отключена. Регистры и флаги меняются.
;----------------------------------------------------------------------------
loadScores:
    ld hl,board
    ld b,SCORE_BYTES
    xor a
.zero:
    ld (hl),a
    inc hl
    dec b
    jp nz,.zero
    ld hl,signature
    ld de,board
    ld bc,4
    call copyBytes
    ld c,MEM_RAMDISK_STATUS
    ld a,MEM_OP_RAMDISK
    MXOS_CALL_REGS MXOS_DOS_MEMORY
    ret c
    ld a,c
    cp 1
    ret nz
    ld a,e
    add a,'A'
    ld (scorePath),a
    ld hl,pathTail
    ld de,scorePath+1
    ld bc,pathEnd-pathTail
    call copyBytes
    ld hl,scorePath
    ld (scoreIO),hl
    ld hl,fileBuffer
    ld (scoreIO+2),hl
    ld hl,SCORE_BYTES
    ld (scoreIO+4),hl
    ld hl,scoreIO
    call fileReadAll
    jp nc,.read
    cp DOS_ERR_NOT_FOUND
    ret nz
    jp .enable
.read:
    ld hl,(scoreIO+6)
    ld a,h
    or a
    ret nz
    ld a,l
    cp SCORE_BYTES
    ret nz
    ld hl,fileBuffer
    ld de,board
    ld b,4
.check:
    ld a,(de)
    cp (hl)
    ret nz
    inc hl
    inc de
    dec b
    jp nz,.check
    push hl
    ld bc,ROW_LEN
    ld d,10
.validate:
    ld a,(hl)
    cp BH_N+2
    jp nc,.invalid
    add hl,bc
    dec d
    jp nz,.validate
    pop hl
    call importScores
.enable:
    ld a,1
    ld (writable),a
    ret
.invalid:
    pop hl
    ret
signature: db "BH",1,BH_N
pathTail:  db ":",5Ch,"BLKHOLE.HI",0
pathEnd:
writable:  db 0

;----------------------------------------------------------------------------
; вход: проверенный файл в fileBuffer, пустая таблица в ОЗУ.
; выход: записи по убыванию, пустые места в конце. Обход с конца сохраняет
;        порядок равных результатов при чтении. Меняются AF, BC, DE, HL.
;----------------------------------------------------------------------------
importScores:
    ld hl,fileBuffer+4+9*ROW_LEN
    ld b,10
.loop:
    ld a,(hl)
    or a
    jp z,.next
    push bc
    push hl
    ld de,entry
    ld bc,ROW_LEN
    call copyBytes
    call insertScore
    pop hl
    pop bc
.next:
    ld de,-ROW_LEN
    add hl,de
    dec b
    jp nz,.loop
    ret

;----------------------------------------------------------------------------
; вход: entry — очки+1 и 12 символов, таблица упорядочена по убыванию.
; выход: новая запись выше равных, лишняя вытеснена. Меняются AF, BC, DE, HL.
;----------------------------------------------------------------------------
insertScore:
    ld hl,rows
    ld de,ROW_LEN
    ld b,10
    ld a,(entry)
.find:
    cp (hl)
    jp nc,.found
    add hl,de
    dec b
    jp nz,.find
    ret
.found:
    ld de,entry
    ld c,ROW_LEN
.swap:
    ld a,(de)
    push af
    ld a,(hl)
    ld (de),a
    pop af
    ld (hl),a
    inc hl
    inc de
    dec c
    jp nz,.swap
    dec b
    jp nz,.found
    ret

;----------------------------------------------------------------------------
; вход: board — таблица после вставки. Таймер свободен.
; выход: при отказе записи таблица остаётся в ОЗУ до выхода.
;        Меняются AF, BC, DE, HL.
;----------------------------------------------------------------------------
writeScores:
    ld a,(writable)
    or a
    ret z
    ld hl,board
    ld (scoreIO+2),hl
    ld hl,scoreIO
    call fileWriteAll
    ret nc
    xor a
    ld (writable),a
    ret

;----------------------------------------------------------------------------
; вход: HL — X/2, Y, DE — строка с нулём. Таймер освобождён.
; выход: строка напечатана, DE на конце. AF и HL меняются, BC сохранён.
;----------------------------------------------------------------------------
labelAt:
    push bc
    push de
    call mx_setCursorPos
    pop de
.next:
    ld a,(de)
    or a
    jp z,.end
    push de
    call mx_printCharRaw
    pop de
    inc de
    jp .next
.end:
    pop bc
    ret

;----------------------------------------------------------------------------
; Ввод без курсора BIOS. Во время ввода имени игра сама рисует подчёркивание.
; вход: MAIN, таймер свободен, параметров нет.
; выход: A и флаги как у mon2_getchOld, настройки курсора восстановлены.
;        BC, DE и HL не сохраняются.
;----------------------------------------------------------------------------
menuKey:
    ld a,(bios_upper.cursorCfg)
    push af
    xor a
    ld (bios_upper.cursorCfg),a
    call mon2_getchOld
    push af
    pop bc
    pop af
    ld (bios_upper.cursorCfg),a
    push bc
    pop af
    ret

;----------------------------------------------------------------------------
; Выбор строки и ввод имени на одном экране.
; вход: раунд закончен, ВИ53 занят игрой.
; выход: таймер освобождён. Новый раунд через takeTimer или выход в NC.
;        Меняются все регистры и флаги.
;----------------------------------------------------------------------------
roundOver:
    ld a,TIMER_RELEASE
    MXOS_CALL_REGS MXOS_DOS_TIMER
chooseSlot:
    call showScores
    ld a,(score)
    call formatScore
    ld (hintScore),hl
    ld hl,51*256+226
    ld de,chooseText
    call labelAt
slotHint:
    call slotState
    ld de,keepText
    jp c,drawHint
    ld de,emptyText
    jp z,drawHint
    ld de,overwriteText
drawHint:
    ld a,0B0h
    ld (IO_COLOR),a
    ld hl,45*256+240
    call labelAt
slotKey:
    call menuKey
    cp 1Bh
    jp z,gameReturn
    cp 13
    jp z,.select
    cp ' '
    jp z,.skip
    ld hl,slot
    cp 19h
    jp z,.up
    cp 1Ah
    jp nz,slotKey
    inc (hl)
    ld a,(hl)
    cp 10
    jp c,.move
    ld (hl),0
    jp .move
.up:
    dec (hl)
    jp p,.move
    ld (hl),9
.move:
    call drawCursor
    jp slotHint
.skip:
    call slotState
    ld a,(hl)
    or a
    jp z,flyScores
    inc hl
    ld de,remember
    ld bc,NAME_LEN
    call copyBytes
    jp flyScores
.select:
    call slotState
    jp c,slotKey
    jp z,editName
    inc hl
    ld de,entry+1
    ld bc,NAME_LEN
    call copyBytes
    jp saveSlot
editName:
    ld de,editText
    ld hl,45*256+240
    call labelAt
    ld a,0F0h
    ld (IO_COLOR),a
    xor a
    ld (length),a
    ld hl,entry+1
    ld b,NAME_LEN
.clear:
    ld (hl),' '
    inc hl
    dec b
    jp nz,.clear
    ld (hl),0
.edit:
    ld a,(length)
    cp NAME_LEN
    jp nz,.cursor
    call .full
    jp nameKey
.cursor:
    add a,low entry+1
    ld l,a
    ld h,high entry
    ld (hl),'_'
    push hl
    call .full
    pop hl
    ld (hl),' '
    jp nameKey
.full:
    call rowY
    ld l,a
    ld h,72
    ld de,entry+1
    jp labelAt
nameKey:
    call menuKey
    cp 1Bh
    jp z,chooseSlot
    cp 13
    jp z,.accept
    cp 7Fh
    jp z,.back
    cp 18h
    jp z,.back
    cp 8
    jp z,.back
    cp 32
    jp c,nameKey
    jp nz,.type
    ld a,(length)
    or a
    jp z,nameKey
    ld a,32
.type:
    ld b,a
    ld a,(length)
    cp NAME_LEN
    jp nc,nameKey
    inc a
    ld (length),a
    ld l,a
    ld h,high entry
    ld (hl),b
    jp editName.edit
.back:
    ld a,(length)
    or a
    jp z,nameKey
    ld l,a
    ld h,high entry
    ld (hl),' '
    dec a
    ld (length),a
    jp editName.edit
.accept:
    ld a,(length)
    or a
    jp z,nameKey
saveSlot:
    call replaceSlot
    call showScores
    ld hl,30*256+232
    ld de,againText
    call labelAt
scoreKey:
    call menuKey
    cp 1Bh
    jp z,gameReturn
    cp 13
    jp nz,scoreKey
    jp flyScores

;----------------------------------------------------------------------------
; вход: выбранная строка slot, имя в entry+1, очки в score.
; выход: пустая строка или улучшенный результат записаны по убыванию.
;        При равном или меньшем счёте таблица и имя не меняются.
;        Меняются AF, BC, DE, HL.
;----------------------------------------------------------------------------
replaceSlot:
    call slotState
    ret c
    push hl
    ld hl,entry+1
    ld de,remember
    ld bc,NAME_LEN
    call copyBytes
    pop hl
    ld d,h
    ld e,l
    ld bc,ROW_LEN
    add hl,bc
.shift:
    ld a,l
    cp low (rows+10*ROW_LEN)
    jp z,.last
    ld a,(hl)
    ld (de),a
    inc hl
    inc de
    jp .shift
.last:
    xor a
    ld (de),a
    ld a,(score)
    inc a
    ld (entry),a
    call insertScore
    jp writeScores

;----------------------------------------------------------------------------
; вход: slot от 0 до 9, score — результат раунда.
; выход: HL — запись, CY при защищённом рекорде. При CY=0 флаг Z отмечает
;        пустую строку. Меняются AF, DE. Хранимый результат уже увеличен на 1.
;----------------------------------------------------------------------------
slotState:
    ld hl,rows
    ld de,ROW_LEN
    ld a,(slot)
.loop:
    or a
    jp z,.compare
    add hl,de
    dec a
    jp .loop
.compare:
    ld a,(score)
    cp (hl)
    ret c
    ld a,(hl)
    or a
    ret

;----------------------------------------------------------------------------
; вход: remember — имя из прошлого раунда, дополненное пробелами.
; выход: slot указывает на имя либо первую строку. Меняются AF, BC, DE, HL.
;----------------------------------------------------------------------------
findPlayer:
    ld hl,rows
    ld b,0
.loop:
    ld a,(hl)
    or a
    jp z,.first
    push hl
    inc hl
    ld de,remember
    ld c,NAME_LEN
.test:
    ld a,(de)
    cp (hl)
    jp nz,.next
    inc hl
    inc de
    dec c
    jp nz,.test
    pop hl
    ld a,b
    jp .set
.next:
    pop hl
    ld de,ROW_LEN
    add hl,de
    inc b
    ld a,b
    cp 10
    jp c,.loop
.first:
    xor a
.set:
    ld (slot),a
    ret

;----------------------------------------------------------------------------
; вход: A — результат. Выход: L — десятки или пробел, H — единицы. AF меняется.
;----------------------------------------------------------------------------
formatScore:
    add a,low decimal
    ld l,a
    ld h,high decimal
    ld a,(hl)
    and 15
    add a,'0'
    push af
    ld a,(hl)
    rrca
    rrca
    rrca
    rrca
    and 15
    jp z,.space
    add a,'0'
    jp .put
.space:
    ld a,' '
.put:
    ld l,a
    pop af
    ld h,a
    ret

;----------------------------------------------------------------------------
; вход: таблица в board. Выход: заголовок, десять строк и курсор на экране.
;        Цвет для подсказки выбран. Все регистры и флаги меняются.
;----------------------------------------------------------------------------
showScores:
    call clearScreen
    xor a
    ld (flash),a
    ld (titlePlot.x+1),a
    ld (titlePlot.y+1),a
    ld a,98h
    ld (titlePlot.column+1),a
    ld a,SCORE_DOTS
    ld (titlePlot.count+1),a
    ld hl,scoreTitle
    ld de,TITLE_X+256
    ld bc,SCORE_DOTS
    call copyBytes
    ld de,TITLE_Y+256
    ld bc,SCORE_DOTS
    call copyBytes
    call titlePlot
    ld hl,rows
    ld bc,10*256+54
.loop:
    push hl
    ld a,(hl)
    or a
    jp z,.empty
    dec a
    call formatScore
    ld (points),hl
    ld a,0E0h
    ld (IO_COLOR),a
    ld h,112
    ld l,c
    ld de,points
    call labelAt
    pop hl
    push hl
    inc hl
    push bc
    ld de,playerName
    ld bc,NAME_LEN
    call copyBytes
    pop bc
    ld de,playerName
    ld a,0F0h
    jp .label
.empty:
    ld de,dot
    ld a,0B0h
.label:
    ld (IO_COLOR),a
    ld h,72
    ld l,c
    call labelAt
    pop hl
    ld de,ROW_LEN
    add hl,de
    ld a,c
    add a,16
    ld c,a
    dec b
    jp nz,.loop
    call findPlayer
    ld a,7
    call setSize
    ld hl,115*128
    ld (screenX),hl
    call positionCursor
    call drawRing
    ld a,0B0h
    ld (IO_COLOR),a
    ret

;----------------------------------------------------------------------------
; вход: slot — номер строки. Выход: A — нижняя строка шрифта, флаги изменены.
;----------------------------------------------------------------------------
rowY:
    ld a,(slot)
    DUP 4
        add a,a
    EDUP
    add a,54
    ret

;----------------------------------------------------------------------------
; вход: выбран номер строки. Выход: курсор перемещён, старые пиксели
;        очищены. Меняются регистры и флаги.
;----------------------------------------------------------------------------
drawCursor:
    call positionCursor
    call ringPosition
    call trimRing
    jp drawRing
;----------------------------------------------------------------------------
; вход: slot от 0 до 9. Выход: координаты курсора в cursorY и screenY.
;       Меняются AF и HL.
;----------------------------------------------------------------------------
positionCursor:
    call rowY
    sub 3
    ld (cursorY),a
    or a
    rra
    ld h,a
    ld a,0
    rra
    ld l,a
    ld (screenY),hl
    ret

length:     db 0
slot:       db 0
cursorY:    db 0
dot:        db ".",0
playerName: defs NAME_LEN+1
points:     db "00",0
chooseText: db "Your score: "
hintScore:  db "00. Choose a slot.",0
; Все подсказки занимают 34 символа, чтобы стирать предыдущую целиком.
emptyText:     db " Press ENTER to enter your name.  ",0
overwriteText: db "    Press ENTER to overwrite.     ",0
keepText:      db "Record kept. SPACE to play again. ",0
editText:      db "   Type a name and press ENTER.   ",0
againText:  db "Press ENTER to play again. Press ESC to exit.",0
scoreTitle:
    INCBIN "../../bin/blackhole/scores.bin"
SCORE_DOTS  = ($-scoreTitle)/2
    ASSERT SCORE_DOTS < 256
    INCLUDE "fly.inc"
