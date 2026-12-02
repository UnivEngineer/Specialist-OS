clearTopLine:	
    IF COLOR_SUPPORT
		; Цвет по умолчанию
		ld a, INIT_SCREEN_COLOR
		call	setColor
    ENDIF

		; Реальная очистка верхней строки
		call	clearTopLine2

		; Устанавливаем курсор в верхнюю строку
		ld hl, 8
		ld (v_cursorPos), hl

		; ?
		ld hl, 140Ah
		ld (v_topLineHeight), hl

