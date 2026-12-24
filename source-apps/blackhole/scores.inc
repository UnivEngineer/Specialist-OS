; Десять записей. Первый байт равен числу очков плюс один,
; нулевой байт обозначает свободное место даже при результате 0.
NAME_LEN    = 12
ROW_LEN     = NAME_LEN+1
SCORE_BYTES = 4+10*ROW_LEN
; В игре свободны хвосты страниц индексов и указателей групп.
fileBuffer  = 3470h
board       = 3720h
rows        = board+4
remember    = 37B0h
scoreIO     = 37C0h
entry       = PREVIOUS
flHandle    = entry+16       ; Файл открыт только вне раунда.
    ASSERT BH_GROUP_Y+2*BH_K <= board && board+SCORE_BYTES <= remember
    ASSERT PREVIOUS+BH_N*4+64 <= STACK_TOP && STACK_TOP == glintBits
    ASSERT entry+ROW_LEN <= flHandle && flHandle+FILE_HANDLE <= STACK_TOP-96

; При старте в мониторе на место служб MXOS2 копируются шрифт и ввод.
mxOverlay:
; Точки вызова настраиваются один раз до заставки.
labelAt:      jp mxLabelAt
menuKey:      jp mxMenuKey
saveScores:   jp writeScores

    ; К моменту переноса кода монитора распознавание уже закончено.
    INCLUDE "../../sdk/asm/lib/game-platform.inc"
    DEFINE FILE_IO_EXTERNAL_HANDLE
    INCLUDE "../../sdk/asm/lib/file-io.inc"
    ASSERT BH_INDEX_X+2*(BH_N+1) <= fileBuffer && fileBuffer+SCORE_BYTES <= BH_INDEX_Y
    ASSERT remember+NAME_LEN <= scoreIO && scoreIO+FILE_PATH_IO <= PREVIOUS

scorePath: db "A:",5Ch,"BLKHOLE.HI",0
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
mxLabelAt:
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
mxMenuKey:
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

mxOverlayEnd:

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
; Выбор строки и ввод имени на одном экране.
; вход: раунд закончен, стек игры активен.
; выход: в MXOS2 таймер освобождён. Новый раунд через takeTimer или выход.
;        Меняются все регистры и флаги.
;----------------------------------------------------------------------------
roundOver:
    call gamePitStop
    call showScores
    call diskField
    call flowPixels
    call pairTables
    ld a,(score)
    call formatScore
    ld (hintScore),a
    ld (hintScore+1),hl
    ld a,(timeBonus)
    call formatScore
    ld (hintTime),hl
    ld a,(fullBonus)
    call formatScore
    ld (hintFull),hl
    ld hl,54*256+226
    ld de,chooseText
    call labelAt
slotHint:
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
    call slotState
    ld de,keepText
    jp c,drawHint
    ld de,overwriteText
    jp nz,drawHint
    call editName
    ld de,emptyText
drawHint:
    ld a,CYAN
    ld (INK_PORT),a
    ld hl,45*256+240
    call labelAt
slotKey:
    call menuKey
    cp 1Bh
    jp z,.escape
    cp 1Fh                     ; СТР отменяет ввод или выходит, как Esc.
    jp z,.escape
    cp 19h
    jp z,.up
    cp 1Ah
    jp z,.down
    cp 13
    jp z,.select
    cp ' '
    jp nz,.input
    ld a,(length)
    or a
    jp z,.skip
    ld a,' '
.input:
    push af
    call slotState
    ld a,(hl)
    or a
    jp nz,.ignore
    pop af
    cp 7Fh
    jp z,.back
    cp 18h
    jp z,.back
    cp 8
    jp z,.back
    cp 32
    jp c,slotKey
    ld b,a
    ld a,(length)
    cp NAME_LEN
    jp nc,slotKey
    inc a
    ld l,a
    ld h,high entry
    ld (hl),b
    jp .edit
.ignore:
    pop af
    jp slotKey
.back:
    ld a,(length)
    or a
    jp z,slotKey
    ld l,a
    ld h,high entry
    ld (hl),' '
    dec a
.edit:
    ld (length),a
    call editName
    jp slotKey
.escape:
    ld a,(length)
    or a
    jp z,gameReturn
    jp slotHint
.up:
    ld b,9
    jp .move
.down:
    ld b,1
.move:
    push bc
    call slotState
    ld a,(hl)
    or a
    call z,clearEntry
    pop bc
    ld a,(slot)
    add a,b
    cp 10
    jp c,.set
    sub 10
.set:
    ld (slot),a
    call drawCursor
    jp slotHint
.skip:
    call slotState
    ld a,(hl)
    or a
    call nz,rememberSlot
    jp resumeGame
.select:
    call slotState
    jp c,.protected
    jp nz,.overwrite
    ld a,(length)
    or a
    jp z,slotKey
    ; Снять только подчёркивание. Имена остаются на месте до начала полёта.
    call printEntry
    jp .save
.protected:
    call rememberSlot
    jp flyScores
.overwrite:
    inc hl
    ld de,entry+1
    ld bc,NAME_LEN
    call copyBytes
.save:
    call replaceSlot
    jp flyScores

;----------------------------------------------------------------------------
; вход: HL — занятая запись таблицы.
; выход: имя скопировано в remember до следующего выбора. Меняются AF, BC, DE, HL.
;----------------------------------------------------------------------------
rememberSlot:
    inc hl
    ld de,remember
    ld bc,NAME_LEN
    jp copyBytes

;----------------------------------------------------------------------------
; вход: slot — свободная строка, entry+1 — 12 символов и ноль, length 0..12.
; выход: editName ставит курсор после имени, printEntry печатает без него,
;        clearEntry возвращает точку. Меняются AF, DE, HL. BC сохранён.
;----------------------------------------------------------------------------
editName:
    ld a,(length)
    cp NAME_LEN
    jp z,printEntry
    inc a
    ld l,a
    ld h,high entry
    ld (hl),'_'
    push hl
    call printEntry
    pop hl
    ld (hl),' '
    ret
clearEntry:
    ld de,dot
    ld a,CYAN
    jp printEntry.label
printEntry:
    ld de,entry+1
    ld a,WHITE
.label:
    ld (INK_PORT),a
    call rowY
    ld l,a
    ld h,72
    jp labelAt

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
    jp saveScores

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
; вход: A — результат 0..254.
; выход: A, L, H — сотни, десятки и единицы в ASCII, включая ведущие нули.
;        Меняются флаги, BC и DE сохранены.
;----------------------------------------------------------------------------
formatScore:
    ld h,'0'-1
.hundreds:
    inc h
    sub 100
    jp nc,.hundreds
    add a,100
    ld l,'0'-1
.tens:
    inc l
    sub 10
    jp nc,.tens
    add a,'0'+10
    push de
    ld d,a
    ld a,h
    ld h,d
    pop de
    ret

;----------------------------------------------------------------------------
; вход: таблица в board. Выход: заголовок, десять строк и курсор на экране.
;        Цвет для подсказки выбран. Все регистры и флаги меняются.
;----------------------------------------------------------------------------
showScores:
    call clearScreen
    xor a
    ld (xorColumn.base+1),a
    ld (flash),a
    ld c,0
.heading:
    ld l,c
    ld h,0
    ld de,scoreTitle
    add hl,de
    ld a,(hl)
    ld de,SCORE_DOTS
    add hl,de
    ld l,(hl)
    call letterAddress
    call letterColor
    call xorDot
    inc c
    ld a,c
    cp SCORE_DOTS
    jp nz,.heading
    ld hl,rows
    ld bc,10*256+54
.loop:
    push hl
    ld a,(hl)
    or a
    jp z,.empty
    dec a
    call formatScore
    ld (points),a
    ld (points+1),hl
    ld a,YELLOW
    ld (INK_PORT),a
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
    ld a,WHITE
    jp .label
.empty:
    ld de,dot
    ld a,CYAN
.label:
    ld (INK_PORT),a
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
    ld a,CYAN
    ld (INK_PORT),a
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
dot:        db ".           ",0
playerName: defs NAME_LEN+1
points:     db "000",0
chooseText: db "Score "
hintScore:  db "000  Time +"
hintTime:   db "00  All +"
hintFull:   db "00",0

emptyText:     db "         Enter your name          ",0
overwriteText: db "    Press ENTER to overwrite.     ",0
keepText:      db " Record kept. ENTER to continue.  ",0
scoreTitle:
    INCBIN "../../bin/blackhole/scores.bin"
SCORE_DOTS  = ($-scoreTitle)/2
    ASSERT SCORE_DOTS < 256
    INCLUDE "fly.inc"
    INCLUDE "pairs.inc"
