LC0D4:
    IFDEF CTRL_MON2
    call profile_cursorWord
    ELSE
    ld hl,(08FFCh)                             ; C0D4h
    ENDIF
    cp 020h                                    ; C0D7h
    jp z,LC107                                 ; C0D9h
    cp 00Ah                                    ; C0DCh
    jp z,LC113                                 ; C0DEh
    cp 00Dh                                    ; C0E1h
    jp z,LC128                                 ; C0E3h
    cp 018h                                    ; C0E6h
    jp z,LC107                                 ; C0E8h
    cp 008h                                    ; C0EBh
    jp z,LC12D                                 ; C0EDh
    cp 019h                                    ; C0F0h
    jp z,LC13B                                 ; C0F2h
    cp 01Ah                                    ; C0F5h
    jp z,LC147                                 ; C0F7h
    cp 00Ch                                    ; C0FAh
    jp z,LC15A                                 ; C0FCh
    cp 01Fh                                    ; C0FFh
    jp z,LC157                                 ; C101h
    jp LC15D                                   ; C104h
LC107:
    ld a,h                                     ; C107h
    cp 0BEh                                    ; C108h
    jp nc,LC113                                ; C10Ah
    add a,003h                                 ; C10Dh
    ld h,a                                     ; C10Fh
    jp LC15D                                   ; C110h
LC113:
    ld h,000h                                  ; C113h
    ld a,l                                     ; C115h
    cp 0F5h                                    ; C116h
    jp nc,LC121                                ; C118h
    add a,00Ah                                 ; C11Bh
    ld l,a                                     ; C11Dh
    jp LC15D                                   ; C11Eh
LC121:
    call LC22D                                 ; C121h
    nop                                        ; C124h
    jp LC157                                   ; C125h
LC128:
    ld h,000h                                  ; C128h
    jp LC15D                                   ; C12Ah
LC12D:
    ld a,h                                     ; C12Dh
    cp 002h                                    ; C12Eh
    jp c,LC139                                 ; C130h
    sub 003h                                   ; C133h
    ld h,a                                     ; C135h
    jp LC15D                                   ; C136h
LC139:
    ld h,0BDh                                  ; C139h
LC13B:
    ld a,l                                     ; C13Bh
    cp 011h                                    ; C13Ch
    jp c,LC15D                                 ; C13Eh
    sub 00Ah                                   ; C141h
    ld l,a                                     ; C143h
    jp LC15D                                   ; C144h
LC147:
    ld a,l                                     ; C147h
    cp 0F5h                                    ; C148h
    jp nc,LC15D                                ; C14Ah
    add a,00Ah                                 ; C14Dh
    ld l,a                                     ; C14Fh
    jp LC15D                                   ; C150h
    nop                                        ; C153h
    nop                                        ; C154h
    nop                                        ; C155h
    nop                                        ; C156h
LC157:
    call loader_clearScreen                    ; C157h
LC15A:
    ld hl,00008h                               ; C15Ah
LC15D:
    IFDEF CTRL_MON2
    call profile_storeCursor
    ELSE
    ld (08FFCh),hl                             ; C15Dh
    ENDIF
    jp LC09E                                   ; C160h
