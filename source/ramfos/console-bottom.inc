clearBottomLine:
    IF COLOR_SUPPORT
		; Цвет по умолчанию
		ld a, INIT_SCREEN_COLOR
		call	setColor
    ENDIF	
		; Очистить нижнюю строку (строка d=250, высота e=10)
		ld de, 0FA0Ah
		call	clearLine

		; Положение курсора
		ld hl, 248
		ld (v_cursorPos), hl

		; Размер экрана (230-240)
		ld hl, 0E6F0h

setScreenHeight:	ld (v_screenHeight), hl

		xor a
setBottomLineId:	ld (v_bottomLineId), a
		ret

;----------------------------------------------------------------------------
; RAMFOS
; Отключение нижней строки, строка при этом не стирается сама
; Вызывается при выводе 1Fh, 1Fh (функцией clearScreen)
;
; 2013-11-01 Дизассемблировано vinxru
;----------------------------------------------------------------------------

bottomLineHide:	ld hl, 0A00h
		ld (v_topLineHeight), hl
		
		; Размер экрана (240-250)
		ld hl, 0F0FAh
		jp setScreenHeight
