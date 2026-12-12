;---------------------------------------------------------------------------
; ГПСЧ Галуа с полиномом B400h. Восемь сдвигов за выборку сохраняют период 65535.
; Входа нет. Выход A=смешанные байты состояния, HL=состояние. BC/DE сохранены.
;---------------------------------------------------------------------------
random:
    ld hl,(seed)
    push bc
    ld b,8
.step:
    ld a,h
    or a
    rra
    ld h,a
    ld a,l
    rra
    ld l,a
    jp nc,.store
    ld a,h
    xor 0B4h
    ld h,a
.store:
    dec b
    jp nz,.step
    pop bc
    ld (seed),hl
    ld a,h
    xor l
    ret

; Очистить 48 байтовых столбцов с текущим цветом. Все регистры меняются.
clearScreen:
    ld hl,SCREEN_BASE
.at:
    ld b,0
    xor a
.loop:
    DUP SCREEN_COLUMNS
    ld (hl),a
    inc hl
    EDUP
    dec b
    jp nz,.loop
    ret

; Новая карта. Случайное изменение наклона раз в восемь пикселей, высота Q8.3.
; Вход: ненулевой seed, активен первый игрок. Выход: маска, VRAM и полосы танков.
; Все регистры меняются.
terrainNew:
    ld hl,terrainMask
    call clearScreen.at
    call random
    and 15
    add a,SCREEN_FIRST_PAGE+1
    ld (tankPage),a
    call random                ; Между площадками остаётся не меньше 15 полос.
    and 15
    add a,SCREEN_END_PAGE-17
    ld (otherTank),a
    call random
    and 63
    add a,128
    ld l,a
    ld h,0
    add hl,hl
    add hl,hl
    add hl,hl
    ld (ridge),hl
    xor a
    ld (slope),a
    call random
    and 1
    ld b,HIGH terrainMask
    ld c,080h
    ld d,00Fh                  ; RRCA обходит точки от левого края.
    ld e,1
    or a
    jp z,.order
    ld b,HIGH workEnd-1
    ld c,1
    ld d,007h                  ; RLCA обходит точки от правого края.
    ld e,255
    ld a,(SCREEN_FIRST_PAGE+SCREEN_END_PAGE-1) & 255
    ld hl,otherTank
    sub (hl)
    ld c,a
    ld a,(SCREEN_FIRST_PAGE+SCREEN_END_PAGE-1) & 255
    ld hl,tankPage
    sub (hl)
    ld (hl),c
    ld (otherTank),a
    ld c,1
.order:
    ld a,c
    ld (.firstBit+1),a
    ld a,d
    ld (.shift),a
    ld a,e
    ld (.stride+1),a
.column:
    call random
    and 7
    cp 7
    jp nz,.jitter
    ld a,3
.jitter:
    sub 3
    ld c,a
    ld a,(slope)
    add a,c
    cp 80h
    jp c,.positive
    cp -16 & 255
    jp nc,.speedOk
    ld a,-16 & 255
    jp .speedOk
.positive:
    cp 17
    jp c,.speedOk
    ld a,16
.speedOk:
    ld (slope),a
.firstBit: ld c,080h
.pixel:
    ld hl,(ridge)
    ld a,(slope)
    ld e,a
    add a,a
    sbc a,a
    ld d,a
    add hl,de
    ld a,h
    cp 3                       ; 96 и 224 пикселя по Y.
    jp nc,.lowerBound
    ld hl,96*8
    ld a,8
    ld (slope),a
.lowerBound:
    ld a,h
    cp 7
    jp c,.save
    ld hl,224*8-1
    ld a,-8 & 255
    ld (slope),a
.save:
    ld (ridge),hl
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl                  ; H = высота в целых пикселях.
    ld l,h
    ld h,b
    ld a,c
    or (hl)
    ld (hl),a
    ld a,c
.shift: rrca
    ld c,a
    jp nc,.pixel
    ld h,b
    ld l,0
    ld e,32
    xor a
.fill:
    DUP 8
    or (hl)
    ld (hl),a
    inc l
    EDUP
    dec e
    jp nz,.fill
    ld a,b
.stride: add a,1
    ld b,a
    sub HIGH terrainMask
    cp SCREEN_COLUMNS
    jp c,.column
    call sceneMaterials
    ld a,(playerNumber)
    or a
    jp z,sceneSky
    ld a,(tankPage)
    call cutPad
    ld a,(otherTank)
    call cutPad
    jp sceneSky

;---------------------------------------------------------------------------
; Вход: A — экранная полоса танка на новой карте. Срезать склон до нижней
; точки под обеими гусеницами. Выход: обновлена маска, AF/HL меняются.
cutPad:
    add a,MASK_OFFSET
    ld h,a
    ld l,HUD_END
.cut:
    ld a,(hl)
    cp 255
    ret z
    ld (hl),0
    inc l
    jp nz,.cut
    ret

; Поменять местами две записи танков, включая срез ствола и личный прицел.
; Вход: заполненные tankPage и otherTank. Выход: AF/BC/DE/HL меняются.
swapTanks:
    ld hl,tankPage
    ld de,otherTank
    ld b,TANK_SIZE
.next:
    ld a,(de)
    ld c,(hl)
    ld (hl),a
    ld a,c
    ld (de),a
    inc hl
    inc de
    dec b
    jp nz,.next
    ret

;---------------------------------------------------------------------------
; Выбрать цвет игрока на фоне текущего неба.
; Вход: playerColor берёт номер из playerNumber, colorForPlayer принимает A=1/2.
; Выход: изменён регистр цвета, меняются только AF.
;---------------------------------------------------------------------------
playerColor:
    ld a,(playerNumber)
colorForPlayer:
    cp 2
    ld a,(playerOneInk)
    jp nz,setPanelInk
    ld a,(playerTwoInk)
setPanelInk:
    IF HAS_COLOR_BG
    and 0F0h
    push hl
    ld hl,panelBg
    or (hl)
    pop hl
    ENDIF
    SET_INK
    ret

; Снять танк, если корпус или ствол попадают в полосы кратера и осыпания.
; Вход: firstPage/lastPage, активная запись видимого танка. Выход: needsSeat=1, если
; требуется пересадка после осыпания. Удалённый танк остаётся видимым.
; AF/BC/DE/HL меняются. Корпус занимает одну полосу, ствол заходит в соседнюю.
liftTank:
    ld a,(playerNumber)
    ld hl,deadMask
    and (hl)
    ret nz
    ld a,(tankPage)
    inc a
    ld b,a
    ld a,(firstPage)
    ld c,a
    ld a,b
    cp c
    ret c
    dec a
    dec a
    ld b,a
    ld a,(lastPage)
    cp b
    ret c
    ld a,1
    ld (needsSeat),a
    jp eraseTank

; Поставить снятый или новый танк на опору. Вход: его активная запись.
; Выход: needsSeat=0, срез ствола обновлён при отрисовке. AF/BC/DE/HL меняются.
placeTank:
    ld a,(playerNumber)
    ld hl,deadMask
    and (hl)
    ret nz
    ld a,(needsSeat)
    or a
    ret z
    xor a
    ld (needsSeat),a
    call seatTank
    jp drawTank

; Найти верхнюю опору под 8-пиксельным корпусом. Даже на пустом столбце
; дно экрана служит упором. Выход tankY=Y шарнира, AF/HL меняются.
seatTank:
    ld a,(tankPage)
    add a,MASK_OFFSET
    ld h,a
    ld l,HUD_END
.scan:
    ld a,(hl)
    or a
    jp nz,.found
    inc l
    jp nz,.scan
    dec l
.found:
    ld a,l
    sub 5
    ld (tankY),a
    ret

; Нарисовать корпус поверх пейзажа и ствол под текущим углом.
; Вход tankPage, tankY, angleIndex. Выход muzzleX/Y. Все регистры меняются.
drawTank:
    ld a,(tankPage)
    sub SCREEN_FIRST_PAGE
    ld l,a
    ld h,0
    add hl,hl
    add hl,hl
    add hl,hl
    ld de,3
    add hl,de
    ld (pivotX),hl
    ld a,(tankPage)
    ld h,a
    ld a,(tankY)
    ld l,a
    ld de,tankHull
    ld b,4
.hull:
    inc l
    call tankInk
    ld a,(de)
    ld (hl),a
    inc de
    dec b
    jp nz,.hull
    ld a,(angleIndex)
    add a,9
    ld e,a
    ld d,0
    ld hl,barrelY
    add hl,de
    ld a,(tankY)
    sub (hl)
    ld (muzzleY),a
    ld hl,barrelX
    add hl,de
    ld e,(hl)
    ld a,e
    add a,a
    sbc a,a
    ld d,a
    ld hl,(pivotX)
    add hl,de
    ld (muzzleX),hl

    ld hl,drawBarrelByte
    jp barrelStamp

tankHull: DB 03Ch,0FFh,0FFh,07Eh

; Снять корпус и ствол, восстановив под каждым затронутым байтом пейзаж.
eraseTank:
    ld a,(tankPage)
    ld d,a
    ld h,a
    ld a,(tankY)
    inc a
    ld b,a
    add a,3
    ld c,a
    call paintRect
    ld hl,paintByte
barrelStamp:
    ld (.action+1),hl
    ld a,(angleIndex)
    add a,9
    add a,a
    ld e,a
    ld d,0
    ld hl,barrelTable
    add hl,de
    ld e,(hl)
    inc hl
    ld d,(hl)
    ld a,(tankPage)
    dec a
    ld b,a
    ld a,(tankY)
    ld c,a
.barrel:
    ld a,(de)
    cp 255
    ret z
    ld h,a
    and 15
    xor 8
    sub 8
    ld l,a
    ld a,c
    sub l
    ld l,a
    ld a,h
    rrca
    rrca
    rrca
    rrca
    and 3
    add a,b
    ld h,a
    inc de
    ld a,(de)
.action: call drawBarrelByte
    inc de
    jp .barrel

; Задать цвет игрока на фоне однородного неба. Вход: активная запись танка.
; Выход: изменён цвет записи, AF меняется, остальные регистры сохранены.
tankInk:
    IF HAS_COLOR_BG
    push de
    ld a,(skyInk)
    ld e,a
    ld a,(playerNumber)
    cp 2
    ld a,(playerOneInk)
    jp nz,.ink
    ld a,(playerTwoInk)
.ink:
    or e
    SET_INK
    pop de
    ret
    ELSE
    jp playerColor
    ENDIF

; A=маска ствола, HL=экран. В пустом небе ствол имеет цвет игрока. На склоне сохраняется вторая краска грунта. BC/DE/HL сохранены.
drawBarrelByte:
    push af
    call sceneInk
    ld a,h
    add a,MASK_OFFSET
    ld h,a
    ld a,(hl)
    or a
    ld a,h
    jp nz,.ground
    sub MASK_OFFSET
    ld h,a
    call tankInk
    pop af
    ld (hl),a
    ret
.ground:
    pop af
    push bc
    ld b,a
    ld a,(hl)
    cpl
    and b                      ; Ствол виден только в свободной части байта.
    ld b,a
    ld a,h
    sub MASK_OFFSET
    ld h,a
    ld a,b
    pop bc
    xor (hl)
    ld (hl),a
    ret

; Открыть область изменения грунта. HL и DE — левый и правый X видимой
; области (0..SCREEN_WIDTH-1), B и C — верхний и нижний Y (HUD_END..255).
; Обе границы входят. Снимает затронутые танки. Все регистры меняются.
terrainOpen:
    ld a,b
    ld (topRow),a
    ld a,c
    ld (lastRow),a
    push de
    call pixelAddress
    ld a,h
    ld (firstPage),a
    pop hl
    call pixelAddress
    ld a,h
    ld (lastPage),a
    call liftTank
    call swapTanks
    call liftTank
    jp swapTanks

;---------------------------------------------------------------------------
; Завершить изменение грунта. Вход: область terrainOpen, живые снятые танки
; отмечены needsSeat. Выход: грунт и танки на опоре. Активный игрок сохранён.
; На время расчёта грунта временные спрайты сняты. Все регистры меняются.
;---------------------------------------------------------------------------
terrainClose:
    call findFallTops
.fall:
    call frameBegin
    call fallStep
    push af
    xor a
    ld (tankMoved),a
    ld hl,fallTankFrame
    call forLiftedTanks
    pop af
    or a
    jp nz,.gravel
    ld a,(tankMoved)
    or a
    jp z,.landed
    xor a                      ; Танк ещё падает над уже осевшим грунтом.
.gravel:
    cp 20
    jp c,.wait
    ld a,20
.wait:
    add a,a
    add a,a
    add a,a
    call frameNoiseWait
    ld hl,eraseTank
    call forLiftedTanks
    jp .fall
.landed:
    xor a
    ld (needsSeat),a
    ld (otherTank+needsSeat-tankPage),a
    ret

; HL=действие над снятым живым танком. Выход: обе записи на прежних местах.
; Удалённые и погибшие танки пропускаются. Меняются AF/BC/DE/HL.
forLiftedTanks:
    ld a,(needsSeat)
    ld b,a
    ld a,(otherTank+needsSeat-tankPage)
    or b
    ret z
    push hl
    ld a,b
    or a
    call nz,.invoke
    call swapTanks
    pop hl
    ld a,(needsSeat)
    or a
    call nz,.invoke
    jp swapTanks
.invoke:
    jp (hl)

; Опустить снятый танк на одну строку, если под корпусом пусто. На дне
; действует тот же упор, что в seatTank. Рисует новое положение на этот кадр.
fallTankFrame:
    ld a,(tankY)
    cp 250
    jp nc,drawTank
    add a,5
    ld l,a
    ld a,(tankPage)
    add a,MASK_OFFSET
    ld h,a
    ld a,(hl)
    or a
    jp nz,drawTank
    ld hl,tankY
    inc (hl)
    ld a,1
    ld (tankMoved),a
    jp drawTank

tankMoved: DB 0

; Расставить снятые танки, оставив активную запись на месте. Вход — needsSeat
; каждого танка и устойчивый грунт. Все регистры меняются.
placeBoth:
    call placeTank
    call swapTanks
    call placeTank
    jp swapTanks

; Найти верхний занятый пиксель восьми столбцов, выше него всегда пусто.
; После удаления опоры грунт движется только вниз. Ноль исключает всю полосу.
; Вход firstPage/lastPage/lastRow; выход fallTops. AF/BC/DE/HL меняются.
findFallTops:
    ld a,(lastRow)
    ld d,a
    ld a,(firstPage)
    ld h,a
.page:
    ld a,h
    add a,MASK_OFFSET
    ld h,a
    ld l,HUD_END
.top:
    ld a,l
    cp d
    jp nc,.empty
    ld a,(hl)
    or a
    jp nz,.occupied
    inc l
    jp .top
.occupied:
    ld a,l
    jp .store
.empty:
    xor a
.store:
    ld e,a
    ld a,h
    sub MASK_OFFSET
    ld l,a
    ld a,e
    ld h,HIGH fallTops
    ld (hl),a
    ld h,l
    ld a,(lastPage)
    cp h
    ret z
    inc h
    jp .page

; За кадр пиксель падает максимум на 16 строк и останавливается на опоре.
; Полоса собирается в свободной странице и выводится только по изменениям.
settleNuke:
    call findFallTops
.frame:
    xor a
    ld (anyFall),a
    ld a,(firstPage)
.page:
    ld l,a
    ld h,HIGH fallTops
    ld a,(hl)
    or a
    jp z,.nextPage
    ld (.top+1),a
    ld a,l
    add a,MASK_OFFSET
    ld h,a
    ld a,(lastRow)
    ld c,a
    ld d,HIGH circlePages
    ld e,c
.clear:
    xor a
    ld (de),a
    ld a,e
    dec e
    cp HUD_END
    jp nz,.clear
    ld b,128
.bit:
    ld a,(lastRow)
    ld c,a                     ; Следующее свободное место снизу.
    ld l,a
.scan:
    ld a,(hl)
    and b
    jp z,.above
    ld a,l
    add a,16
    jp c,.land
    cp c
    jp nc,.land
    ld e,a
    ld a,1
    ld (anyFall),a
    jp .store
.land:
    ld e,c
.store:
    ld a,(de)
    or b
    ld (de),a
    ld c,e
    dec c
.above:
    ld a,l
    dec l
.top: cp 0
    jp nz,.scan
    ld a,b
    rrca
    ld b,a
    jp nc,.bit
    inc l
    ld e,l
.emit:
    ld a,(de)
    cp (hl)
    jp z,.same
    ld (hl),a
    call paintMaskByte
    call nukePulse
.same:
    ld a,(lastRow)
    cp l
    jp z,.emitted
    inc e
    inc l
    jp .emit
.emitted:
    ld a,h
    sub MASK_OFFSET
    ld l,a
.nextPage:
    ld a,(lastPage)
    cp l
    jp z,.frameDone
    ld a,l
    inc a
    jp .page
.frameDone:
    ld a,(anyFall)
    or a
    jp nz,.frame
    ld a,PC5_LOW
    ld (PC5_MODE),a
    jp placeBoth

; Один кадр осыпания. У каждой единицы без опоры сдвиг строго на строку;
; обход снизу вверх. Восемь независимых проверок на байт, запись только
; окончательных байтов маски и их рисунка. Вход: границы terrainOpen. Выход A=число движущихся полос,
; Z=грунт в равновесии.
; AF/BC/DE/HL меняются. Временные спрайты снимаются перед перерисовкой.
fallStep:
    xor a
    ld (anyFall),a
    ld a,(firstPage)
    ld h,a
.column:
    ld l,h
    ld h,HIGH fallTops
    ld b,(hl)
    ld h,l
    ld a,b
    or a
    jp z,.next
    ld e,0
    ld a,(lastRow)
    ld l,a
    sub b
    ld d,a
    ld a,h
    add a,MASK_OFFSET
    ld h,a
    ld c,(hl)                  ; Нижний байт после отдачи точек вниз.
    ld b,c                     ; Исходный байт до этого кадра.
.row:
    dec l
    ld a,c
    cpl
    and (hl)
    jp z,.noTransfer
    ld e,1
.noTransfer:
    push af                    ; Перенос в нижнюю строку.
    or c
    cp b
    jp z,.same
    inc l
    ld (hl),a
    call paintMaskByte
    dec l
.same:
    pop af
    ld b,(hl)
    xor b
    ld c,a
    dec d
    jp nz,.row
    cp b
    jp z,.topReady
    ld (hl),a
    call paintMaskByte
.topReady:
    ld a,h
    sub MASK_OFFSET
    ld h,a
    ld a,e
    or a
    jp z,.retire
    ld a,(anyFall)
    inc a
    ld (anyFall),a
    jp .next
.retire:
    ld l,h
    ld h,HIGH fallTops
    ld (hl),a
    ld h,l
.next:
    ld a,(lastPage)
    cp h
    jp z,.done
    inc h
    jp .column
.done:
    ld a,(anyFall)
    or a
    ret

playerOneInk: DB P1_COLOR
playerTwoInk: DB P2_COLOR
