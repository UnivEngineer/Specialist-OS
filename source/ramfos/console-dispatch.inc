printChar_int:	
    IF NO_PRINTER == 0
		; Если включен эхо режим на принтер
		ld a, (v_printerEcho)
		cp 0D2h
		call z, doPrinterEcho
    ENDIF
		; hl - положение курсора в пикселях		
		ld hl, (v_cursorPos)

		; Служебные символы
		ld a, c ; Символ		
		cp 1Fh
		jp z, RF_CLEAR_SCREEN
    IFDEF RF_CLEAR_STREAK
		; Любой другой символ прерывает последовательность двух очисток.
		ld a,0
		ld (v_dblClear),a
		ld a,c
    ENDIF

		; Если символ >0x1F, пропускаем проверки ниже
		jp nc, fast

		cp 18h
		jp z, cursorRight
		cp 8
		jp z, cursorLeft
		cp 19h
		jp z, cursorUp
		cp 1Ah
		jp z, cursorDown
		cp 0Ch
		jp z, loc_CE4B
		cp 0Ah
		jp z, cursorCrLf
		cp 1Bh
		jp z, printChar_esc
		cp 7
		jp z, keySound
		cp 0Dh
		jp z, saveCursorPosX0
				
