;----------------------------------------------------------------------------
; MXOS. Декодировать последний контакт в режиме QWERTY.
; вход: B = сырой код, D = КОИ-7, E = фиксаторы, keyMapIndex от сканера.
; выход: A и флаги как у keyDecode, B, E и HL сохранены, C и D рабочие.
;----------------------------------------------------------------------------
keyMapDecode:
    ld a,e
    rrca
    jp nc,keyMapLatin
    push hl
    ld h,high rfWork.keybMap
    ld a,0
keyMapIndex = $-1
    sub low v_keybTbl
    ld l,a
    ld a,(hl)
    pop hl
    cp 040h
    jp c,.original
    add a,020h                ; У RAMFOS исходный буквенный код в верхнем регистре.
.original:
    push bc
    ld b,a
    call keyHistorical
    pop bc
    ret
keyMapLatin:
    ld a,b
    cp 'a'
    jp nc,keyHistorical       ; Латинские буквы и регистр.
    call biosKeyRows
    and 2
    ld a,b
    jp nz,keyModifiers
    cp '['
    jp c,.ascii
    xor 020h                  ; Скобки и обратная косая черта.
    cp '@'                    ; Обратная кавычка и тильда.
    jp nz,keyModifiers
    ld a,'~'
    jp keyModifiers
.ascii:
    push hl
    ld hl,keyMapShift-027h
    add a,l
    ld l,a
    jp nc,.read
    inc h
.read:
    ld a,(hl)
    pop hl
    jp keyModifiers

; Индекс — ASCII от апострофа до знака равенства включительно.
keyMapShift: DB 022h,0,0,0,0,"<_>?" ; 27h–2Fh
             DB ")!@#$%^&*("       ; 30h–39h
             DB 0,':',0,'+'        ; 3Ah–3Dh
    ASSERT $-keyMapShift == 03Eh-027h
