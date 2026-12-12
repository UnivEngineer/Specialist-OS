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
    call soilReset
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
    ld b,HIGH maskEnd-1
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

; Отметить танк, если корпус или ствол попадают в полосы кратера и осыпания.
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
    ret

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
    call paintByte             ; Повторный проход ствола начинается с того же фона.
    ld a,b
    pop bc
    xor (hl)
    ld (hl),a
    ret

; Открыть область изменения грунта. HL и DE — левый и правый X видимой
; области (0..SCREEN_WIDTH-1), B и C — верхний и нижний Y (HUD_END..255).
; Обе границы входят. Отмечает танки для проверки опоры. Все регистры меняются.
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
; Завершить обычное осыпание шагами по одному пикселю. Вход: область terrainOpen, танки
; отмечены needsSeat. Выход: грунт и танки на опоре. Активный игрок сохранён.
; Сначала движется только грунт, затем танки без опоры. Все регистры меняются.
;---------------------------------------------------------------------------
terrainClose:
    call findFallTops
    ld a,SOIL_SLOTS
    ld (soilSlots),a
.fall:
    call pollExit
    call fallStep
    or a
    jp z,.rest
.moving:
    call redrawAffected
    jp .fall
.rest:
    call soilCacheEnd
    ld a,PC5_LOW
    ld (PC5_MODE),a
    jp tanksFall

; После последней осыпи танки падают одновременно, каждый до своей опоры.
tanksFall:
    call redrawAffected
.frame:
    call frameBegin
    xor a
    ld (tankMoved),a
    ld hl,fallTankFrame
    call forLiftedTanks
    ld a,(tankMoved)
    or a
    jp z,animateTankBursts
    call frameWait
    jp .frame

redrawAffected:
    ld hl,drawTank
    ; Переход к обходу обеих записей.

; HL=действие над корпусом, ожидающим проверки опоры. Выход: обе записи на прежних местах.
; После посадки needsSeat снимает корпус с этого обхода. Меняются AF/BC/DE/HL.
forLiftedTanks:
    ld a,(needsSeat)
    ld b,a
    ld a,(otherTank+needsSeat-tankPage)
    or b
    ret z
    ld a,(otherTank+needsSeat-tankPage)
    or a
    jp z,.invoke               ; При одной активной записи танки не переставляем.
    push hl
    ld a,b
    or a
    call nz,.invoke
    call swapTanks
    pop hl
    call .invoke
    jp swapTanks
.invoke:
    jp (hl)

; Опустить танк на одну строку, если под корпусом пусто. На дне
; действует тот же упор, что в seatTank. Рисует новое положение на этот кадр.
fallTankFrame:
    ld a,(tankY)
    cp 250
    jp nc,.landed
    add a,5
    ld l,a
    ld a,(tankPage)
    add a,MASK_OFFSET
    ld h,a
    ld a,(hl)
    or a
    jp nz,.landed
    call eraseTank
    ld a,2
    ld (needsSeat),a
    ld hl,tankY
    inc (hl)
    ld a,1
    ld (tankMoved),a
    jp drawTank
.landed:
    ld a,(playerNumber)
    ld hl,deadMask
    and (hl)
    jp nz,.destroy
    ld a,(needsSeat)
    cp 2
    jp nz,.rest
    ld a,(tankChute)
    or a
    jp z,.fatalFall
    xor a
    ld (tankChute),a
.rest:
    xor a
    ld (needsSeat),a
    ret
.fatalFall:
    call markTankHit
.destroy:
    xor a
    ld (needsSeat),a
    jp eraseTank               ; Обе вспышки далее привязаны к этому положению.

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
    ld a,NUKE_SOIL_SLOTS
    ld (soilSlots),a
    ld a,16
    ld (fallMultiStep.stride+1),a
.frame:
    call pollExit
    call fallMultiStep
    push af
    call redrawAffected
    pop af
    jp nz,.frame
    call soilCacheEnd
    ld a,PC5_LOW
    ld (PC5_MODE),a
    jp tanksFall

; Один укрупнённый шаг. Пока очередная точка помещается выше заполненной
; части, она проходит не более заданного числа строк. Вход — fallTops и lastRow.
fallMultiStep:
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
    ld (.originalTop+1),a
    ld (.clearTop+1),a
    ld (.bulkTop+1),a
    ld (.emitTop+1),a
    push hl
    ld a,l
    call soilOpen
    pop hl
    ld a,l
    add a,MASK_OFFSET
    ld h,a
    ld a,(lastRow)
    ld l,a
.originalTop: ld c,0
.floor:
    ld a,l
    cp c
    jp z,.rest
    ld a,(hl)
    inc a
    jp nz,.bottom
    dec l
    jp .floor
.rest:
    ld a,h
    sub MASK_OFFSET
    ld l,a
    ld h,HIGH fallTops
    ld (hl),0
    jp .nextPage
.bottom:
    ld a,l
    ld (.bottomBit+1),a
    ld (.bottomEmit+1),a
    ld e,a
    ld a,(.stride+1)
    ld b,a
    xor a
    ld (.bulk+1),a
.free:
    ld a,(hl)
    or a
    jp nz,.up
    dec b
    jp nz,.up
    ld a,l
    cp c
    jp z,.clearStart
    ld (.top+1),a              ; Пласт выше накопленного числа пустых байтов падает целиком.
    ld (.bulk+1),a
    jp .clearStart
.up:
    ld a,l
    dec l
    cp c
    jp nz,.free
.clearStart:
    ld c,e
    ld d,HIGH circlePages
    ld e,c
.clear:
    xor a
    ld (de),a
    ld a,e
    dec e
.clearTop: cp HUD_END
    jp nz,.clear
    ld b,128
.bit:
.bottomBit: ld a,0
    ld c,a                     ; Следующее свободное место снизу.
    ld l,a
.scan:
    ld a,(hl)
    and b
    jp z,.above
    ld a,l
.stride: add a,16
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
    or a
    jp nz,.merge
    inc d                      ; Первая занятая точка слева выбирает общий материал.
    ld a,l
    ld (de),a
    dec d
    xor a
.merge:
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
.bulk: ld a,0
    or a
    jp z,.bottomEmit
    ld l,a
    dec l
    ld a,(.stride+1)
    add a,l
    ld e,a
    ld b,0
.copy:
    ld a,(hl)
    ld (de),a
    or b
    ld b,a
    inc d
    ld a,l
    ld (de),a
    dec d
    dec e
    dec l
.bulkTop: cp 0
    jp nz,.copy
    ld a,b
    or a
    jp z,.bottomEmit
    ld a,1
    ld (anyFall),a
.bottomEmit: ld a,0
    ld l,a
    ld e,a
    ld c,255                   ; Верхняя строка материала не пересекает нижнюю.
    ld b,0                     ; Изменилось ли оформление полосы.
.emit:
    ld a,l
    cp SOIL_TOP
    jp c,.geometry
    push hl
.material: ld h,HIGH soilRows
    ld a,(de)
    or a
    ld a,(hl)
    jp z,.bound
    inc d
    ld a,(de)
    dec d
    cp SOIL_TOP
    jp nc,.source
    ld a,SOIL_TOP
.source:
    ld l,a
    ld a,(hl)
    ld l,e
.bound:
    cp c
    jp c,.ordered
    ld a,c
.ordered:
    ld c,a
    cp (hl)
    jp z,.unchanged
    ld (hl),a
    ld b,1
    pop hl
    ld a,(de)
    jp .paint
.unchanged:
    pop hl
.geometry:
    ld a,(de)
    cp (hl)
    jp z,.same
.paint:
    ld (hl),a
    call paintMaskByte
    call nukePulse
.same:
.emitTop: ld a,0
    cp l
    jp z,.complete
    dec e
    dec l
    jp .emit
.complete:
    ld a,b
    or a
    jp z,.emitted
    push hl
    call soilSave
    pop hl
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
    ret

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
    ld a,h
    add a,MASK_OFFSET
    ld h,a
.floor:
    ld a,l
    cp b
    jp z,.topReady
    ld a,(hl)
    inc a
    jp nz,.bottom
    dec l
    jp .floor
.bottom:
    ld a,l
    sub b
    ld d,a
    ld c,(hl)                  ; Ниже первого неполного байта вся полоса неподвижна.
    ld b,c                     ; Исходный байт до этого кадра.
.row:
    dec l
    ld a,c
    cpl
    and (hl)
    jp z,.noTransfer
    push af
    ld a,e
    or a
    jp nz,.opened
    push bc
    push de
    push hl
    ld a,h
    sub MASK_OFFSET
    call soilOpen
    pop hl
    pop de
    pop bc
    ld e,1
.opened:
    pop af
    cp 255
    jp nz,.mixed
    ld a,l
    cp SOIL_TOP
    jp c,.fullSlow
    push de
    ld d,h
.fullPage: ld h,HIGH soilRows
    ld b,l
    ld a,(hl)
    inc l
    ld (hl),a
    rrca
    rrca
    rrca
    and 63
    add a,32
    ld l,a
.palette: ld h,HIGH wideOctant
    ld a,(hl)
    SET_INK
    ld a,d
    sub MASK_OFFSET
    ld h,a
    ld l,b
    ld a,(hl)                  ; Весь байт падает вместе с узором без растеризации.
    inc l
    ld (hl),a
    ld h,d
    ld (hl),255
    dec l
    pop de
    ld b,255
    xor a
    ld c,a
    dec d
    jp nz,.row
    jp .paintTop
.fullSlow:
    ld a,255
.mixed:
    push af
    cp c                       ; При общей палитре решает крайняя левая точка.
    jp c,.transfer
    ld a,l
    cp SOIL_TOP
    jp c,.transfer
    push hl
.material: ld h,HIGH soilRows
    ld a,(hl)
    inc l
    cp (hl)
    ld (hl),a
    pop hl
    jp z,.transfer
    pop af
    push af
    or c
    jp .paint
.transfer:
    pop af
.noTransfer:
    push af                    ; Перенос в нижнюю строку.
    or c
    cp b
    jp z,.same
.paint:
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
.paintTop:
    ld (hl),a
    call paintMaskByte
.topReady:
    ld b,(hl)
    ld a,h
    sub MASK_OFFSET
    ld h,a
    ld a,e
    or a
    jp z,.retire
    ld a,b
    or a
    jp nz,.save
    push hl
    ld l,h
    ld h,HIGH fallTops
    inc (hl)                   ; За один проход верхняя точка опустилась на строку.
    pop hl
.save:
    push hl
    call soilSave
    call nukePulse
    pop hl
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
