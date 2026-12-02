; Восстановлено из assets/programs/SP-580.COM. Адреса и байты сохранены.


; Таблица входов отладчика SP-580.
sp580Debugger:
    jp LC84B                                    ; C800h
LC803:
    jp LC873                                    ; C803h
LC806:
    jp LC87D                                    ; C806h
LC809:
    jp LC916                                    ; C809h
LC80C:
    ld a,(08FD8h)                               ; C80Ch
    or a                                        ; C80Fh
    ret z                                       ; C810h
    ld hl,sp580CommandLoop                      ; C811h
    ex (sp),hl                                  ; C814h
    ld c,03Ah                                   ; C815h
    call LF809                                  ; C817h
    ld c,020h                                   ; C81Ah
    call LF809                                  ; C81Ch
    ld hl,(08FABh)                              ; C81Fh
    call LC843                                  ; C822h
    ld c,02Ch                                   ; C825h
    call LF809                                  ; C827h
    ld hl,(08FADh)                              ; C82Ah
    call LC843                                  ; C82Dh
    ld c,03Dh                                   ; C830h
    call LF809                                  ; C832h
    ld hl,(08FAFh)                              ; C835h
    call LC843                                  ; C838h
    ld c,00Eh                                   ; C83Bh
    call LF809                                  ; C83Dh
    ld hl,(08FB1h)                              ; C840h
LC843:
    ld a,h                                      ; C843h
    call LF815                                  ; C844h
    ld a,l                                      ; C847h
    jp LF815                                    ; C848h
LC84B:
    ld hl,sp580Help                             ; C84Bh
    call LF818                                  ; C84Eh
LC851:
    call LF803                                  ; C851h
    cp 01Fh                                     ; C854h
    ret z                                       ; C856h
    cp 01Ah                                     ; C857h
    jp nz,LC851                                 ; C859h
    ld hl,LCD1B                                 ; C85Ch
    call LF818                                  ; C85Fh
LC862:
    call LF803                                  ; C862h
    cp 01Fh                                     ; C865h
    ret z                                       ; C867h
    cp 019h                                     ; C868h
    jp z,LC84B                                  ; C86Ah
    cp 01Ah                                     ; C86Dh
    jp nz,LC862                                 ; C86Fh
    ret                                         ; C872h
LC873:
    call LC80C                                  ; C873h
    ld hl,(08FADh)                              ; C876h
    ex de,hl                                    ; C879h
    ld hl,(08FABh)                              ; C87Ah
LC87D:
    push hl                                     ; C87Dh
    ld hl,sp580DebuggerMessages                 ; C87Eh
    call LF818                                  ; C881h
    pop hl                                      ; C884h
    ld b,000h                                   ; C885h
LC887:
    call LC895                                  ; C887h
    call LFCC3                                  ; C88Ah
    jp c,LC887                                  ; C88Dh
LC890:
    ld c,00Ah                                   ; C890h
    jp LF809                                    ; C892h
LC895:
    call LC8B8                                  ; C895h
    ret nz                                      ; C898h
    call LC8C3                                  ; C899h
    ret nz                                      ; C89Ch
    ld a,(hl)                                   ; C89Dh
    and 003h                                    ; C89Eh
    add a,c                                     ; C8A0h
    ld (hl),a                                   ; C8A1h
    inc hl                                      ; C8A2h
    ld a,0FFh                                   ; C8A3h
    ld (hl),a                                   ; C8A5h
    inc hl                                      ; C8A6h
    ld a,b                                      ; C8A7h
    inc a                                       ; C8A8h
    or a                                        ; C8A9h
    daa                                         ; C8AAh
    ld b,a                                      ; C8ABh
    call LF815                                  ; C8ACh
    push hl                                     ; C8AFh
    ld hl,LC979                                 ; C8B0h
    call LF818                                  ; C8B3h
    pop hl                                      ; C8B6h
    ret                                         ; C8B7h
LC8B8:
    ld a,(hl)                                   ; C8B8h
    inc hl                                      ; C8B9h
    cp 032h                                     ; C8BAh
    ret z                                       ; C8BCh
    cp 03Ah                                     ; C8BDh
    ret z                                       ; C8BFh
    cp 021h                                     ; C8C0h
    ret                                         ; C8C2h
LC8C3:
    inc hl                                      ; C8C3h
    ld a,(hl)                                   ; C8C4h
    push hl                                     ; C8C5h
    ld hl,(sp580DebuggerPorts)                  ; C8C6h
    ld c,0ECh                                   ; C8C9h
    cp h                                        ; C8CBh
    jp z,LC8E3                                  ; C8CCh
    ld hl,(LC967)                               ; C8CFh
    ld c,0E4h                                   ; C8D2h
    cp h                                        ; C8D4h
    jp z,LC8E3                                  ; C8D5h
    ld hl,(LC969)                               ; C8D8h
    ld c,0E0h                                   ; C8DBh
    cp h                                        ; C8DDh
    jp z,LC8E3                                  ; C8DEh
    pop hl                                      ; C8E1h
    ret                                         ; C8E2h
LC8E3:
    ex (sp),hl                                  ; C8E3h
    dec hl                                      ; C8E4h
    ld a,(hl)                                   ; C8E5h
    ex (sp),hl                                  ; C8E6h
    and 0FCh                                    ; C8E7h
    cp l                                        ; C8E9h
    pop hl                                      ; C8EAh
    ret                                         ; C8EBh
LC8EC:
    call LC843                                  ; C8ECh
    ld c,020h                                   ; C8EFh
    call LF809                                  ; C8F1h
    ld a,l                                      ; C8F4h
    or 003h                                     ; C8F5h
    ld l,a                                      ; C8F7h
    call LC843                                  ; C8F8h
    ld c,03Eh                                   ; C8FBh
    call LF809                                  ; C8FDh
    ld hl,08FC9h                                ; C900h
    call LF904                                  ; C903h
    cp 02Dh                                     ; C906h
    ret z                                       ; C908h
    ld a,b                                      ; C909h
    rla                                         ; C90Ah
    ret nc                                      ; C90Bh
    push af                                     ; C90Ch
    call sp580ReadCommandArgs                   ; C90Dh
    ld a,l                                      ; C910h
    and 0FCh                                    ; C911h
    ld l,a                                      ; C913h
    pop af                                      ; C914h
    ret                                         ; C915h
LC916:
    call LC890                                  ; C916h
LC919:
    ld hl,LC97C                                 ; C919h
    call LF818                                  ; C91Ch
    ld hl,(LC969)                               ; C91Fh
    call LC8EC                                  ; C922h
    jp z,LC916                                  ; C925h
    jp nc,LC931                                 ; C928h
    ld (LC969),hl                               ; C92Bh
    jp LC919                                    ; C92Eh
LC931:
    call LC890                                  ; C931h
LC934:
    ld hl,LC992                                 ; C934h
    call LF818                                  ; C937h
    ld hl,(sp580DebuggerPorts)                  ; C93Ah
    call LC8EC                                  ; C93Dh
    jp z,LC916                                  ; C940h
    jp nc,LC94C                                 ; C943h
    ld (sp580DebuggerPorts),hl                  ; C946h
    jp LC934                                    ; C949h
LC94C:
    call LC890                                  ; C94Ch
LC94F:
    ld hl,LC9A8                                 ; C94Fh
    call LF818                                  ; C952h
    ld hl,(LC967)                               ; C955h
    call LC8EC                                  ; C958h
    jp z,LC931                                  ; C95Bh
    ret nc                                      ; C95Eh
    ld (LC967),hl                               ; C95Fh
    jp LC94F                                    ; C962h

; Три адреса, редактируемые командами отладчика.
sp580DebuggerPorts:
    DB 000h,0E0h                                ; C965h
LC967:
    DB 000h,0E8h                                ; C967h
LC969:
    DB 000h,0F0h                                ; C969h

; Строки подсказок отладчика в исходных кодах.
sp580DebuggerMessages:
    DB 00Ah,020h,06Bh,06Fh,072h,072h,065h,06Bh  ; C96Bh
    DB 063h,069h,06Ah,03Ah,030h,030h            ; C973h
LC979:
    DB 008h,008h,000h                           ; C979h
LC97C:
    DB 00Dh,020h,070h,06Fh,072h,074h,020h,020h  ; C97Ch
    DB 020h,020h,06Bh,06Ch,061h,077h,069h,061h  ; C984h
    DB 074h,075h,072h,079h,03Ah,000h            ; C98Ch
LC992:
    DB 00Dh,020h,070h,06Fh,072h,074h,020h,020h  ; C992h
    DB 020h,020h,020h,020h,020h,074h,061h,06Ah  ; C99Ah
    DB 06Dh,065h,072h,061h,03Ah,000h            ; C9A2h
LC9A8:
    DB 00Dh,020h,070h,06Fh,072h,074h,020h,070h  ; C9A8h
    DB 072h,06Fh,067h,072h,061h,06Dh,06Dh,061h  ; C9B0h
    DB 074h,06Fh,072h,061h,03Ah,000h            ; C9B8h

; Справка монитора.
sp580Help:
    DB 01Fh,00Ah,020h,020h,020h,020h,020h,020h  ; C9BEh
    DB 064h,069h,072h,065h,06Bh,074h,069h,077h  ; C9C6h
    DB 079h,020h,08Bh,020h,06Dh,06Fh,06Eh,069h  ; C9CEh
    DB 074h,06Fh,072h,061h,05Fh,062h,032h,020h  ; C9D6h
    DB 08Ch,028h,044h,044h,054h,02Eh,053h,050h  ; C9DEh
    DB 035h,038h,030h,029h,00Ah,00Ah,020h,020h  ; C9E6h
    DB 03Ch,042h,03Eh,02Dh,077h,079h,07Ah,06Fh  ; C9EEh
    DB 077h,020h,062h,069h,062h,06Ch,069h,06Fh  ; C9F6h
    DB 074h,065h,06Bh,069h,020h,064h,069h,072h  ; C9FEh
    DB 065h,06Bh,074h,069h,077h,00Ah,020h,020h  ; CA06h
    DB 03Ch,047h,03Eh,03Ch,041h,044h,052h,03Eh  ; CA0Eh
    DB 02Dh,070h,075h,073h,06Bh,020h,070h,072h  ; CA16h
    DB 06Fh,067h,072h,061h,06Dh,06Dh,079h,03Bh  ; CA1Eh
    DB 020h,077h,06Fh,07Ah,06Dh,06Fh,076h,065h  ; CA26h
    DB 06Eh,020h,077h,06Fh,07Ah,077h,072h,061h  ; CA2Eh
    DB 074h,020h,070h,06Fh,020h,052h,045h,054h  ; CA36h
    DB 00Ah,020h,020h,03Ch,044h,03Eh,03Ch,041h  ; CA3Eh
    DB 044h,04Eh,03Eh,02Ch,03Ch,041h,044h,04Bh  ; CA46h
    DB 03Eh,02Dh,077h,079h,077h,06Fh,064h,020h  ; CA4Eh
    DB 064h,061h,06Dh,070h,061h,00Ah,020h,020h  ; CA56h
    DB 03Ch,04Ch,03Eh,03Ch,041h,044h,04Eh,03Eh  ; CA5Eh
    DB 02Ch,03Ch,041h,044h,04Bh,03Eh,02Dh,077h  ; CA66h
    DB 079h,077h,06Fh,064h,020h,064h,061h,06Dh  ; CA6Eh
    DB 070h,061h,020h,077h,020h,06Bh,06Fh,069h  ; CA76h
    DB 02Dh,037h,00Ah,020h,020h,03Ch,04Dh,03Eh  ; CA7Eh
    DB 03Ch,041h,044h,052h,03Eh,02Dh,072h,065h  ; CA86h
    DB 064h,061h,06Bh,074h,069h,072h,06Fh,077h  ; CA8Eh
    DB 061h,06Eh,069h,065h,020h,070h,061h,06Dh  ; CA96h
    DB 071h,074h,069h,03Bh,020h,06Fh,074h,06Bh  ; CA9Eh
    DB 061h,07Ah,020h,02Dh,03Ch,042h,04Bh,03Eh  ; CAA6h
    DB 00Ah,020h,020h,020h,020h,020h,020h,077h  ; CAAEh
    DB 079h,068h,06Fh,064h,020h,02Dh,03Ch,02Eh  ; CAB6h
    DB 03Eh,03Bh,020h,077h,06Fh,07Ah,077h,072h  ; CABEh
    DB 061h,074h,020h,02Dh,03Ch,02Dh,03Eh,02Eh  ; CAC6h
    DB 00Ah,020h,020h,03Ch,046h,03Eh,03Ch,041h  ; CACEh
    DB 044h,04Eh,03Eh,02Ch,03Ch,041h,044h,04Bh  ; CAD6h
    DB 03Eh,02Ch,03Ch,058h,059h,03Eh,02Dh,07Ah  ; CADEh
    DB 061h,070h,06Fh,06Ch,06Eh,065h,06Eh,069h  ; CAE6h
    DB 065h,020h,070h,061h,06Dh,071h,074h,069h  ; CAEEh
    DB 020h,06Bh,06Fh,064h,06Fh,06Dh,02Dh,058h  ; CAF6h
    DB 059h,00Ah,020h,020h,03Ch,043h,03Eh,03Ch  ; CAFEh
    DB 041h,044h,04Eh,03Eh,02Ch,03Ch,041h,044h  ; CB06h
    DB 04Bh,03Eh,02Ch,03Ch,041h,044h,053h,03Eh  ; CB0Eh
    DB 02Dh,073h,072h,061h,077h,06Eh,065h,06Eh  ; CB16h
    DB 069h,065h,020h,041h,044h,04Eh,02Eh,02Eh  ; CB1Eh
    DB 02Eh,041h,044h,04Bh,020h,073h,020h,041h  ; CB26h
    DB 044h,053h,02Eh,02Eh,02Eh,00Ah,020h,020h  ; CB2Eh
    DB 03Ch,054h,03Eh,03Ch,041h,044h,04Eh,03Eh  ; CB36h
    DB 02Ch,03Ch,041h,044h,04Bh,03Eh,02Ch,03Ch  ; CB3Eh
    DB 041h,044h,050h,03Eh,02Dh,070h,065h,072h  ; CB46h
    DB 065h,06Eh,06Fh,073h,020h,041h,044h,04Eh  ; CB4Eh
    DB 02Eh,02Eh,02Eh,041h,044h,04Bh,020h,077h  ; CB56h
    DB 020h,041h,044h,050h,02Eh,02Eh,02Eh,00Ah  ; CB5Eh
    DB 020h,020h,03Ch,053h,03Eh,03Ch,041h,044h  ; CB66h
    DB 04Eh,03Eh,02Ch,03Ch,041h,044h,04Bh,03Eh  ; CB6Eh
    DB 02Dh,070h,06Fh,064h,073h,07Eh,065h,074h  ; CB76h
    DB 020h,06Bh,06Fh,06Eh,074h,072h,06Fh,06Ch  ; CB7Eh
    DB 078h,06Eh,06Fh,06Ah,020h,073h,075h,06Dh  ; CB86h
    DB 06Dh,079h,00Ah,020h,020h,03Ch,045h,03Eh  ; CB8Eh
    DB 03Ch,04Eh,03Eh,02Ch,03Ch,041h,044h,04Eh  ; CB96h
    DB 03Eh,02Ch,03Ch,041h,044h,04Bh,03Eh,03Ch  ; CB9Eh
    DB 042h,04Bh,03Eh,00Ah,020h,020h,020h,020h  ; CBA6h
    DB 044h,041h,054h,045h,020h,03Ch,044h,042h  ; CBAEh
    DB 031h,03Eh,02Ch,03Ch,044h,042h,032h,03Eh  ; CBB6h
    DB 02Ch,03Ch,02Eh,02Eh,02Eh,044h,042h,04Eh  ; CBBEh
    DB 03Eh,02Dh,070h,06Fh,069h,073h,06Bh,00Ah  ; CBC6h
    DB 020h,020h,03Ch,04Fh,03Eh,03Ch,041h,044h  ; CBCEh
    DB 04Eh,03Eh,02Ch,03Ch,041h,044h,04Bh,03Eh  ; CBD6h
    DB 02Ch,03Ch,041h,044h,05Ah,03Eh,03Ch,042h  ; CBDEh
    DB 04Bh,03Eh,00Ah,020h,020h,020h,020h,04Eh  ; CBE6h
    DB 041h,04Dh,045h,020h,03Ch,069h,06Dh,071h  ; CBEEh
    DB 03Eh,02Dh,07Ah,061h,070h,069h,073h,078h  ; CBF6h
    DB 020h,06Eh,061h,020h,06Ch,065h,06Eh,074h  ; CBFEh
    DB 075h,03Bh,00Ah,020h,020h,020h,020h,020h  ; CC06h
    DB 020h,041h,044h,05Ah,02Dh,020h,061h,064h  ; CC0Eh
    DB 072h,065h,073h,020h,070h,06Fh,020h,06Bh  ; CC16h
    DB 06Fh,074h,06Fh,072h,06Fh,06Dh,075h,020h  ; CC1Eh
    DB 070h,072h,06Fh,069h,07Ah,06Fh,06Ah,064h  ; CC26h
    DB 065h,074h,00Ah,020h,020h,020h,020h,020h  ; CC2Eh
    DB 020h,070h,065h,072h,065h,064h,061h,07Eh  ; CC36h
    DB 061h,020h,075h,070h,072h,061h,077h,06Ch  ; CC3Eh
    DB 065h,06Eh,069h,071h,020h,070h,06Fh,073h  ; CC46h
    DB 06Ch,065h,020h,07Eh,074h,065h,06Eh,069h  ; CC4Eh
    DB 071h,00Ah,020h,020h,020h,020h,020h,020h  ; CC56h
    DB 069h,06Dh,071h,03Ah,03Dh,03Ch,039h,020h  ; CC5Eh
    DB 073h,069h,06Dh,077h,06Fh,06Ch,06Fh,077h  ; CC66h
    DB 02Ch,06Bh,072h,06Fh,06Dh,065h,020h,03Ch  ; CC6Eh
    DB 02Dh,03Eh,02Ch,03Ch,02Eh,03Eh,00Ah,020h  ; CC76h
    DB 020h,03Ch,049h,03Eh,02Dh,077h,077h,06Fh  ; CC7Eh
    DB 064h,020h,073h,020h,06Ch,065h,06Eh,074h  ; CC86h
    DB 079h,020h,073h,020h,061h,077h,074h,06Fh  ; CC8Eh
    DB 07Ah,061h,070h,075h,073h,06Bh,06Fh,06Dh  ; CC96h
    DB 00Ah,020h,020h,03Ch,049h,041h,03Eh,02Dh  ; CC9Eh
    DB 077h,077h,06Fh,064h,020h,073h,020h,06Ch  ; CCA6h
    DB 065h,06Eh,074h,079h,020h,062h,065h,07Ah  ; CCAEh
    DB 020h,061h,077h,074h,06Fh,07Ah,061h,070h  ; CCB6h
    DB 075h,073h,06Bh,061h,00Ah,020h,020h,020h  ; CCBEh
    DB 020h,020h,020h,070h,072h,065h,072h,077h  ; CCC6h
    DB 061h,074h,078h,020h,06Bh,06Fh,06Dh,061h  ; CCCEh
    DB 06Eh,064h,075h,020h,06Dh,06Fh,076h,06Eh  ; CCD6h
    DB 06Fh,02Ch,020h,06Eh,061h,076h,061h,077h  ; CCDEh
    DB 00Ah,020h,020h,020h,020h,020h,020h,03Ch  ; CCE6h
    DB 06Eh,072h,03Eh,02Dh,064h,077h,075h,068h  ; CCEEh
    DB 07Eh,061h,073h,074h,06Fh,074h,06Eh,06Fh  ; CCF6h
    DB 065h,020h,06Bh,06Fh,064h,069h,072h,06Fh  ; CCFEh
    DB 077h,061h,06Eh,069h,065h,00Ah,020h,020h  ; CD06h
    DB 020h,020h,020h,08Bh,020h,00Fh,02Ch,073h  ; CD0Eh
    DB 074h,072h,020h,08Ch,000h                 ; CD16h
LCD1B:
    DB 01Fh,00Ah,020h,020h,020h,020h,020h,020h  ; CD1Bh
    DB 03Ch,073h,074h,072h,03Eh,02Dh,066h,061h  ; CD23h
    DB 07Ah,06Fh,077h,06Fh,065h,020h,06Bh,06Fh  ; CD2Bh
    DB 064h,069h,072h,06Fh,077h,061h,06Eh,069h  ; CD33h
    DB 065h,00Ah,020h,020h,03Ch,040h,03Eh,02Dh  ; CD3Bh
    DB 077h,06Bh,06Ch,060h,07Eh,065h,06Eh,069h  ; CD43h
    DB 065h,020h,072h,065h,076h,069h,06Dh,061h  ; CD4Bh
    DB 020h,07Eh,074h,065h,06Eh,069h,071h,020h  ; CD53h
    DB 070h,072h,06Fh,067h,072h,061h,06Dh,06Dh  ; CD5Bh
    DB 020h,073h,020h,066h,061h,07Ah,06Fh,077h  ; CD63h
    DB 079h,06Dh,00Ah,020h,020h,020h,020h,020h  ; CD6Bh
    DB 020h,06Bh,06Fh,064h,069h,072h,06Fh,077h  ; CD73h
    DB 061h,06Eh,069h,065h,06Dh,020h,028h,052h  ; CD7Bh
    DB 04Bh,02Dh,038h,036h,02Ch,020h,073h,070h  ; CD83h
    DB 065h,063h,069h,061h,06Ch,069h,073h,074h  ; CD8Bh
    DB 05Fh,04Dh,04Bh,029h,00Ah,020h,020h,03Ch  ; CD93h
    DB 052h,03Eh,03Ch,041h,044h,04Eh,03Eh,02Ch  ; CD9Bh
    DB 03Ch,04Fh,062h,070h,03Eh,02Dh,07Eh,074h  ; CDA3h
    DB 065h,06Eh,069h,065h,020h,070h,07Ah,075h  ; CDABh
    DB 03Bh,020h,041h,044h,04Eh,02Dh,06Eh,061h  ; CDB3h
    DB 07Eh,02Eh,061h,064h,072h,02Eh,06Fh,07Ah  ; CDBBh
    DB 075h,00Ah,020h,020h,020h,020h,020h,020h  ; CDC3h
    DB 04Fh,062h,070h,02Dh,06Fh,062h,078h,065h  ; CDCBh
    DB 06Dh,020h,070h,07Ah,075h,020h,05Bh,037h  ; CDD3h
    DB 046h,046h,02Dh,072h,066h,032h,028h,035h  ; CDDBh
    DB 029h,02Ch,031h,046h,046h,046h,02Dh,072h  ; CDE3h
    DB 066h,034h,05Dh,00Ah,020h,020h,03Ch,057h  ; CDEBh
    DB 03Eh,03Ch,04Fh,062h,070h,03Eh,02Dh,07Ah  ; CDF3h
    DB 061h,070h,069h,073h,078h,020h,077h,020h  ; CDFBh
    DB 070h,07Ah,075h,03Ah,020h,06Eh,061h,07Eh  ; CE03h
    DB 061h,06Ch,06Fh,020h,06Fh,07Ah,075h,03Dh  ; CE0Bh
    DB 030h,030h,030h,030h,048h,00Ah,020h,020h  ; CE13h
    DB 020h,020h,020h,020h,04Fh,062h,070h,02Dh  ; CE1Bh
    DB 06Fh,062h,078h,065h,06Dh,020h,070h,07Ah  ; CE23h
    DB 075h,03Ah,020h,037h,046h,046h,02Dh,072h  ; CE2Bh
    DB 066h,032h,028h,035h,029h,02Ch,031h,046h  ; CE33h
    DB 046h,046h,02Dh,072h,066h,034h,00Ah,020h  ; CE3Bh
    DB 020h,03Ch,051h,03Eh,03Ch,041h,044h,04Eh  ; CE43h
    DB 03Eh,02Ch,03Ch,041h,044h,04Bh,03Eh,02Dh  ; CE4Bh
    DB 061h,064h,061h,070h,074h,061h,063h,069h  ; CE53h
    DB 071h,020h,070h,072h,06Fh,067h,072h,061h  ; CE5Bh
    DB 06Dh,06Dh,020h,053h,050h,035h,038h,030h  ; CE63h
    DB 00Ah,020h,020h,03Ch,050h,03Eh,02Dh,077h  ; CE6Bh
    DB 077h,06Fh,064h,020h,061h,064h,061h,070h  ; CE73h
    DB 074h,069h,072h,075h,065h,06Dh,079h,068h  ; CE7Bh
    DB 020h,061h,064h,072h,065h,073h,06Fh,077h  ; CE83h
    DB 00Ah,00Ah,020h,020h,08Bh,020h,06Fh,06Bh  ; CE8Bh
    DB 06Eh,06Fh,020h,08Ch,020h,04Dh,06Fh,06Eh  ; CE93h
    DB 069h,074h,06Fh,072h,061h,020h,073h,06Fh  ; CE9Bh
    DB 06Fh,074h,077h,065h,074h,073h,074h,077h  ; CEA3h
    DB 075h,065h,074h,020h,08Bh,020h,072h,06Bh  ; CEABh
    DB 02Dh,038h,036h,020h,08Ch,020h,02Ch,020h  ; CEB3h
    DB 06Bh,072h,06Fh,06Dh,065h,03Ah,00Ah,020h  ; CEBBh
    DB 020h,046h,038h,030h,046h,048h,03Ah,020h  ; CEC3h
    DB 043h,02Dh,073h,069h,06Dh,077h,06Fh,06Ch  ; CECBh
    DB 020h,06Eh,061h,020h,070h,072h,069h,06Eh  ; CED3h
    DB 074h,065h,072h,00Ah,020h,020h,046h,038h  ; CEDBh
    DB 032h,031h,048h,03Ah,020h,048h,04Ch,02Fh  ; CEE3h
    DB 044h,045h,02Dh,07Ah,061h,070h,069h,073h  ; CEEBh
    DB 078h,020h,062h,06Ch,06Fh,06Bh,061h,020h  ; CEF3h
    DB 06Eh,061h,020h,06Ch,065h,06Eh,074h,075h  ; CEFBh
    DB 00Ah,020h,020h,046h,038h,032h,044h,048h  ; CF03h
    DB 03Ah,020h,070h,070h,020h,07Ah,077h,075h  ; CF0Bh
    DB 06Bh,061h,020h,028h,038h,046h,046h,031h  ; CF13h
    DB 048h,02Ch,038h,046h,046h,032h,048h,029h  ; CF1Bh
    DB 00Ah,00Ah,020h,020h,08Bh,020h,077h,06Eh  ; CF23h
    DB 069h,06Dh,061h,06Eh,069h,065h,020h,021h  ; CF2Bh
    DB 021h,021h,020h,08Ch,020h,06Bh,06Ch,061h  ; CF33h
    DB 077h,069h,07Bh,065h,06Ah,020h,03Ch,054h  ; CF3Bh
    DB 041h,042h,03Eh,020h,077h,079h,020h,06Dh  ; CF43h
    DB 06Fh,076h,065h,074h,065h,020h,070h,072h  ; CF4Bh
    DB 069h,06Fh,073h,074h,061h,06Eh,06Fh,077h  ; CF53h
    DB 069h,074h,078h,00Ah,020h,020h,077h,079h  ; CF5Bh
    DB 077h,06Fh,064h,020h,069h,06Eh,066h,06Fh  ; CF63h
    DB 072h,06Dh,061h,063h,069h,069h,020h,06Eh  ; CF6Bh
    DB 061h,020h,07Ch,06Bh,072h,061h,06Eh,03Bh  ; CF73h
    DB 020h,070h,072h,069h,020h,06Eh,061h,062h  ; CF7Bh
    DB 06Fh,072h,065h,020h,06Bh,06Fh,06Dh,061h  ; CF83h
    DB 06Eh,064h,00Ah,020h,020h,073h,069h,06Dh  ; CF8Bh
    DB 077h,06Fh,06Ch,020h,03Ch,02Ch,03Eh,020h  ; CF93h
    DB 06Dh,06Fh,076h,06Eh,06Fh,020h,07Ah,061h  ; CF9Bh
    DB 06Dh,065h,06Eh,071h,074h,078h,020h,070h  ; CFA3h
    DB 072h,06Fh,062h,065h,06Ch,06Fh,06Dh,03Bh  ; CFABh
    DB 020h,070h,06Fh,077h,074h,06Fh,072h,00Ah  ; CFB3h
    DB 020h,020h,070h,072h,065h,064h,079h,064h  ; CFBBh
    DB 075h,07Dh,065h,06Ah,020h,06Bh,06Fh,06Dh  ; CFC3h
    DB 061h,06Eh,064h,079h,020h,06Bh,06Ch,061h  ; CFCBh
    DB 077h,069h,07Bh,065h,06Ah,020h,03Ch,00Eh  ; CFD3h
    DB 03Eh,02Eh,00Ah,020h,020h,020h,020h,020h  ; CFDBh
    DB 08Bh,020h,00Bh,02Ch,073h,074h,072h,020h  ; CFE3h
    DB 08Ch,000h,010h,022h,002h                 ; CFEBh
