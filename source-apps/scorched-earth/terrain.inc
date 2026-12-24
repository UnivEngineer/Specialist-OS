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

;---------------------------------------------------------------------------
; Очистить маску рельефа. Входа нет, выход: 48 полос по 256 нулей.
; Меняются AF/BC/HL, DE сохранён.
;---------------------------------------------------------------------------
clearTerrain:
    ld hl,terrainMask
    ld bc,12
    xor a
.loop:
    DUP SCREEN_COLUMNS/12
    ld (hl),a
    inc hl
    EDUP
    dec b
    jp nz,.loop
    dec c
    jp nz,.loop
    ret

; Новая карта. Случайное изменение наклона раз в восемь пикселей, высота Q8.3.
; Вход: ненулевой seed. Выход: целый склон в маске и VRAM, выбраны полосы танков.
; Все регистры меняются.
terrainNew:
    call clearTerrain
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
    jp sceneSky

;---------------------------------------------------------------------------
; swapTanks меняет местами записи tankPage и otherTank без параметров.
; swapBytes принимает HL и DE — два непересекающихся блока, B=длина 1..255.
; Выход: содержимое обменяно, HL и DE за блоками, B=0, AF и C меняются.
;---------------------------------------------------------------------------
swapTanks:
    ld hl,tankPage
    ld de,otherTank
    ld b,TANK_SIZE
swapBytes:
    ld a,(de)
    ld c,(hl)
    ld (hl),a
    ld a,c
    ld (de),a
    inc hl
    inc de
    dec b
    jp nz,swapBytes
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
    SKIP8 .panelReady
    and 0F0h
    push hl
    ld hl,panelBg
    or (hl)
    pop hl
.panelReady:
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

; После вывода карты вырезать площадку в полосе активного танка.
; Обновляем только непустые строки над первой полной опорой. Вход — tankPage.
; Выход — маска и экран согласованы, танк установлен. Все регистры меняются.
placeTank:
    xor a
    ld (needsSeat),a
    ld a,(tankPage)
    add a,MASK_OFFSET
    ld h,a
    ld l,MASK_TOP
.scan:
    ld a,(hl)
    cp 255
    jp z,.found
    or a
    jp z,.next
    xor a
    ld (hl),a
    call paintMaskByte
.next:
    inc l
    jp nz,.scan
    dec l
.found:
    ld a,l
    sub 5
    ld (tankY),a
    jp drawTank

; Вход — активный танк. Выход HL=X центра, AF меняется.
tankCenterX:
    call tankLeftX
    inc l
    inc l
    inc l
    ret

; Левый X активного танка или экранной полосы A. Выход HL=X, меняется AF.
tankLeftX:
    ld a,(tankPage)
pageLeftX:
    sub SCREEN_FIRST_PAGE
    ld l,a
    ld h,0
    add hl,hl
    add hl,hl
    add hl,hl
    ret

; Вход A=индекс угла 0..54. Выход HL=штамп ствола, меняются AF/BC.
barrelPointer:
    ld hl,barrelTable
    ld c,a
    ld b,0
    add hl,bc
    ld c,(hl)
    add hl,bc
    ld bc,barrel0-barrelTable
    add hl,bc
    ret

;---------------------------------------------------------------------------
; Нарисовать щит, корпус и ствол. Вход: активная запись размещённого танка.
; Выход: экран обновлён, в muzzleX/Y записан срез. Все регистры и флаги меняются.
;---------------------------------------------------------------------------
drawTank:
    ld hl,shield
    ld a,(hl)
    or a
    call nz,shieldUpdate
    call tankCenterX
    ld (pivotX),hl
    ld a,(tankPage)
    ld h,a
    ld a,(tankY)
    ld l,a
    ld de,tankHull
    ld b,4
    call tankInk
.hull:
    inc l
    ld a,(de)
    ld (hl),a
    inc de
    dec b
    jp nz,.hull
    ld a,(angleIndex)
    add a,9
    ; Перед каждым уникальным штампом хранятся смещения среза X и Y.
    call barrelPointer
    dec hl
    ld a,(tankY)
    sub (hl)
    ld (muzzleY),a
    dec hl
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

;---------------------------------------------------------------------------
; Вход eraseTank: активный танк до смены координат или угла. Вход barrelStamp:
; HL=обработчик экранного байта ствола. Выход: восстановлен пейзаж под танком
; или обработаны байты ствола. Все регистры и флаги меняются.
;---------------------------------------------------------------------------
eraseTank:
    ld a,(shield)
    or a
    call nz,eraseShield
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
    call barrelPointer
    ex de,hl
    ld hl,tankPage
.stamp:
    ld a,(hl)
    dec a
    ld b,a
    inc hl
    ld c,(hl)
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

;---------------------------------------------------------------------------
; Обновить дугу после отскока либо при рисовании танка. Вход shieldUpdate:
; HL указывает на shield любой из двух записей, нуль снимает дугу.
; eraseShield снимает дугу активного танка. Выход: изменены экран и цвет,
; все регистры и флаги меняются. Запоминаем границу каждой половины,
; чтобы после изменения рельефа снять только ранее нарисованные пиксели.
;---------------------------------------------------------------------------
eraseShield:
    ld hl,shield
    jp shieldUpdate.clear
shieldUpdate:
    ld a,(hl)
    or a
    jp z,.clear
    call shieldColor
    ld (shieldByte.ink+1),a
    ld a,1
    jp .stamp
.clear:
    xor a
.stamp:
    ld (.draw+1),a
    push hl
    ld de,tankPage-shield
    add hl,de
    ld d,(hl)
    inc hl
    ld a,(hl)
    sub 6
    ld l,a
    ld h,d
    ld a,(.draw+1)
    or a
    ld a,255
    jp z,.restore
    call shieldByte
    jp .sides
.restore:
    call paintByte
.sides:
    ex de,hl
    pop hl
    ld bc,shieldLeft-shield
    add hl,bc
    ex de,hl
    push hl
    push de
    dec h
    scf
    call .side
    pop de
    pop hl
    inc de
    inc h
    or a
.side:
    ld a,(de)
    ld b,a
    push de
    ld de,shieldWest
    jp c,.west
    ld de,shieldEast
.west:
    ld c,0
.draw: ld a,0
    or a
    jp z,.end
.next:
    inc l
    jp z,.end
    call groundBits
    ex de,hl
    and (hl)
    ex de,hl
    jp nz,.blocked
    ld a,(de)
    call shieldByte
    inc de
    inc c
    ld a,c
    cp shieldEast-shieldWest
    jp nz,.next
    jp .end
.blocked:
    dec l
.end:
    pop de
    ld a,c
    ld (de),a
    sub b
    ret nc
    ld b,a
.erase:
    inc l
    ret z
    call paintByte
    inc b
    jp nz,.erase
    ret

; Вход: HL указывает на тип щита, A=1/2. Выход: A=атрибут дуги,
; HL сохранён, AF/BC меняются. Пороги округлены вверх в шкале 0..250.
shieldColor:
    dec a
    ld b,SPARK_WHITE
    jp z,.level
    IF HAS_COLOR_BG
    ld b,0B0h
    ELSE
    ld b,080h
    ENDIF
.level:
    inc hl
    ld a,(hl)
    dec hl
    SKIP8 .level8
    cp 188
    jp nc,.ready
    ld b,SPARK_YELLOW
    cp 125
    jp nc,.ready
    ld b,SPARK_RED
    cp 63
    jp nc,.ready
    ld b,040h
    jp .ready
.level8:
    cp 165
    jp nc,.ready
    ld b,SPARK_YELLOW
    cp 83
    jp nc,.ready
    ld b,SPARK_RED
.ready:
    ld a,(skyInk)
    or b
    ret

; Вход: HL=адрес экрана, A=маска дуги. На склоне сохраняется цвет грунта.
; Выход: байт экрана обновлён, AF меняется, BC/DE/HL сохранены.
shieldByte:
    push af
    ld a,l
    cp MASK_TOP
    jp c,.ink
    ld a,h
    add a,MASK_OFFSET
    ld h,a
    ld a,(hl)
    or a
    jp nz,drawBarrelByte.ground
    ld a,h
    sub MASK_OFFSET
    ld h,a
.ink: ld a,0
    SET_INK
    pop af
    ld (hl),a
    ret

; Задать цвет игрока на фоне однородного неба. Вход: активная запись танка.
; Выход: изменён цвет записи, AF меняется, остальные регистры сохранены.
tankInk:
    SKIP8 playerColor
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
    ; На соседней полосе срез ствола может делить байт с дугой.
    ld a,(shield)
    or a
    jp z,.single
    ld a,h
    sub b
    dec a
    jp z,.single
    call tankInk
    pop af
    or (hl)
    ld (hl),a
    ret
.single:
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
.fall:
    call pollExit
    call fallStep
    or a
    jp z,.rest
.moving:
    call redrawAffected
    jp .fall
.rest:
    ld a,PC5_LOW
    ld (PC5_MODE),a
    jp tanksFall

; После последней осыпи танки падают одновременно, каждый до своей опоры.
tanksFall:
    call drawRewards
    call redrawAffected
.frame:
    call frameBegin
    xor a
    ld (tankMoved),a
    ld hl,fallTankFrame
    call forLiftedTanks
    ld a,(tankMoved)
    or a
    ret z
    call frameWait
    jp .frame

; Во время роста и стирания вспышек корпус закрыт эффектом. Возвращаем
; уцелевшие танки только при осыпании грунта и перед проверкой опоры.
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

;---------------------------------------------------------------------------
; Вход: текущий танк с needsSeat после осыпи. Выход: при падении на одну
; строку tankMoved=1, на опоре учтены защита и урон. Купол снимается
; целиком только при посадке. AF/BC/DE/HL меняются.
;---------------------------------------------------------------------------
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
    call clearFallEdges
    ld a,2
    ld (needsSeat),a
    ld hl,tankY
    inc (hl)
    ld hl,fallDistance
    inc (hl)
    ld a,1
    ld (tankMoved),a
    call drawTank
    ld hl,shieldByte
    jp tankCanopy
.landed:
    ld a,(fallDistance)
    or a
    ld hl,paintByte
    call nz,tankCanopy
    ld a,(playerNumber)
    ld hl,deadMask
    and (hl)
    jp nz,.destroy
    ld a,(needsSeat)
    cp 2
    jp nz,.rest
    ld a,(protectedFall)
    or a
    jp nz,.rest
    ld a,(tankChute)
    or a
    jp z,.impact
.rest:
    xor a
    ld (protectedFall),a
    ld (fallDistance),a
    ld (needsSeat),a
    ret
.impact:
    ld a,(tankY)
    ld (rewardTop),a
    ld a,(fallDistance)
    cp 50
    jp c,.short
    ld a,50
.short:
    add a,a
    call damageTank
    ld a,(health)
    or a
    jp nz,.rest
.destroy:
    xor a
    ld (needsSeat),a
    jp eraseTank

; При сдвиге вниз на строку корпус и непрерывные участки рисунка
; перезаписываются следующим кадром. Восстанавливаем только верх каждого
; участка и штамп ствола. Вход — старая позиция. Все регистры меняются.
clearFallEdges:
    ld a,(shield)
    or a
    jp z,.chute
    ld hl,(tankPage)           ; L=полоса, H=строка.
    ld a,h
    ld h,l
    sub 6
    ld l,a
    call paintByte
    inc l
    dec h
    ld de,shieldLeft
    call .side
    inc h
    inc h
    inc de
    call .side
.chute:
    ld a,(fallDistance)
    or a
    ld hl,0
    call nz,tankCanopy
    ld hl,paintByte
    jp barrelStamp
.side:
    ld a,(de)
    or a
    ret z
    dec a                      ; Остаток прежней дуги начинается на строку ниже.
    ld (de),a
    jp paintByte

;---------------------------------------------------------------------------
; Вход: HL=shieldByte для показа купола, paintByte для снятия целиком,
; ноль для очистки верхних кромок. Выход: купол виден при падении с парашютом.
; Защищённое падение его не раскрывает. AF/BC/DE/HL меняются.
;---------------------------------------------------------------------------
tankCanopy:
    ld a,(protectedFall)
    or a
    ret nz
    ld a,(tankChute)
    or a
    ret z
    ld de,tankSilk
    ld a,h
    or a
    jp nz,.stamp
    ld hl,paintByte
    ld de,silkEdges
.stamp:
    ld (barrelStamp.action+1),hl
    ld a,(skyInk)
    or SPARK_WHITE
    ld (shieldByte.ink+1),a
    ld a,(tankPage)
    dec a
    ld b,a
    ld a,(tankY)
    sub 10
    ld c,a
    call barrelStamp.barrel
    ; Без дуги продолжаем стропы до башни. Повторный XOR возвращает ствол.
    ld a,(shield)
    or a
    ret nz
    ld h,b
    inc h
    ld a,c
    add a,4
    ld l,a
    call tankInk
    ld b,7
.cords:
    ld a,042h
    xor (hl)
    ld (hl),a
    inc l
    dec b
    jp nz,.cords
    ret

; Верхние байты четырёх непрерывных участков tankSilk для сдвига вниз.
silkEdges: DB 004h,0,024h,0,016h,0,01Eh,0,0FFh
; Купол шириной 16 точек и стропы до верхней границы щита.
tankSilk:
    DB 016h,07Eh,015h,0FFh,004h,003h,014h,0DBh,024h,0C0h
    DB 003h,007h,013h,0DBh,023h,0E0h,002h,00Fh,012h,0FFh,022h,0F0h
    DB 001h,004h,021h,020h,000h,002h,020h,040h,00Fh,001h,02Fh,080h
    DB 01Eh,081h,01Dh,042h,0FFh

tankMoved: DB 0

; Установить танки на готовой карте, сохранив порядок записей. Все регистры меняются.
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
    ld l,MASK_TOP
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

; За кадр пиксель падает максимум на 8 строк и останавливается на опоре.
; Физика идёт по вертикалям, экран обновляется по строкам снизу вверх.
settleNuke:
    call findFallTops
    ld a,8
    ld (fallMultiStep.stride+1),a
.frame:
    call pollExit
    call fallMultiStep
    push af
    call redrawAffected
    pop af
    jp nz,.frame
    ld a,PC5_LOW
    ld (PC5_MODE),a
    jp tanksFall

; Один укрупнённый шаг. Пока очередная точка помещается выше заполненной
; части, она проходит не более заданного числа строк. Вход — fallTops и lastRow.
fallMultiStep:
    ; После стирания сферы страницы кромок свободны. Ноль означает чистую строку.
    ld hl,rimLeft+MASK_TOP
    xor a
.reset:
    ld (hl),a
    inc l
    jp nz,.reset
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
    ; Если нижние восемь строк пусты, весь пласт сдвигается целиком.
    ; Очищаем лишь освободившуюся верхушку, не разбирая байты на биты.
    ld a,e
    sub l
    inc a
    ld b,a
    ld a,(.stride+1)
    cp b
    jp nz,.clearStart
    ld d,HIGH circlePages
    ld e,c
    xor a
.blank:
    ld (de),a
    inc e
    dec b
    jp nz,.blank
    jp .bulk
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
.stride: add a,8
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
    ld a,l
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
.emit:
    ld a,(de)
    cp (hl)
    jp z,.same
.paint:
    ld (hl),a
    ; Полосы идут слева направо. Запоминаем первую и последнюю для каждой строки.
    ld d,HIGH rimLeft
    ld a,(de)
    or a
    ld a,h
    jp nz,.right
    ld (de),a
.right:
    inc d
    ld (de),a
    ld d,HIGH circlePages
.same:
.emitTop: ld a,0
    cp l
    jp z,.complete
    dec e
    dec l
    jp .emit
.complete:
    ld a,h
    sub MASK_OFFSET
    ld l,a
.nextPage:
    ld a,(lastPage)
    cp l
    jp z,.flush
    ld a,l
    inc a
    jp .page
.flush:
    ld a,(lastRow)
    cp MASK_TOP
    jp c,.frameDone
    ld l,a
.row:
    ld h,HIGH rimLeft
    ld a,(hl)
    or a
    jp z,.aboveRow
    inc h
    ld b,(hl)
    ld h,a
.span:
    ld a,(hl)
    call paintMaskByte
    call nukePulse
    ld a,h
    inc h
    cp b
    jp nz,.span
.aboveRow:
    dec l
    ld a,l
    cp MASK_TOP
    jp nc,.row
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
    ld e,1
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
