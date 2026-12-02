printChar_esc:	ld hl, printChar_esc1
		jp setEscMode
		
; ---------------------------------------------------------------------------

printChar_esc1:	 ; Обработка первого символа ESC-последовательности

		; Если символ Y, перейти к обработке второго символа
		ld a, c
		cp 'Y'
		ld hl, printChar_esc2
		jp z, setEscMode

		ld hl, (v_cursorPos)
		call	printChar_0

setEscMode0:	ld hl, printChar_int
setEscMode:	ld (printChar_pol+1), hl
		ret

; ---------------------------------------------------------------------------

printChar_esc2:	 ; Вычесть из буквы 20h
		ld a, c
		sub 20h
		ld (v_escRow), a
		ld hl, printChar_esc3
		jp setEscMode

; ---------------------------------------------------------------------------

printChar_esc3:	 ; Вычесть из буквы 20h
		ld a, c
		sub 20h
		ld l, a
		ld a, (v_escRow)
		ld h, a
		call	setCursorPos
		jp setEscMode0
		
