; Восстановлено из assets/programs/SP-580.COM. Адреса и байты сохранены.


; Таблица переходов исторического монитора.
sp580Vectors:
    jp sp580Init                                ; F800h
LF803:
    jp sp580ReadKey                             ; F803h
    jp sp580TapeRead                            ; F806h
LF809:
    jp sp580PrintChar                           ; F809h
    jp LFD9A                                    ; F80Ch
    jp LFECC                                    ; F80Fh
    jp LFCD9                                    ; F812h
LF815:
    jp sp580PrintHex                            ; F815h
LF818:
    jp sp580PrintString                         ; F818h
    jp sp580KeyScan                             ; F81Bh
    jp LC3FC                                    ; F81Eh
    jp LFD24                                    ; F821h
    jp LFD49                                    ; F824h
    jp LFD31                                    ; F827h
    jp sp580ComputeChecksum                     ; F82Ah
    jp LC0EB                                    ; F82Dh
    jp LC3D1                                    ; F830h
    jp LC3D5                                    ; F833h
    nop                                         ; F836h
    nop                                         ; F837h
    nop                                         ; F838h
    nop                                         ; F839h
    nop                                         ; F83Ah

; Инициализация ВИ53, переменных и выбор отладчика.
sp580Init:
    ld hl,0FFEFh                                ; F83Bh
    ld (hl),036h                                ; F83Eh
    ld (hl),076h                                ; F840h
    ld (hl),090h                                ; F842h
    dec hl                                      ; F844h
    ld (hl),001h                                ; F845h
    dec hl                                      ; F847h
    ld (hl),050h                                ; F848h
    ld (hl),0C3h                                ; F84Ah
    dec hl                                      ; F84Ch
    ld (hl),010h                                ; F84Dh
    ld (hl),015h                                ; F84Fh
    ld hl,08FDFh                                ; F851h
    ld de,sp580InitialState                     ; F854h
    ld c,021h                                   ; F857h
LF859:
    ld a,(de)                                   ; F859h
    ld (hl),a                                   ; F85Ah
    inc hl                                      ; F85Bh
    inc de                                      ; F85Ch
    dec c                                       ; F85Dh
    jp nz,LF859                                 ; F85Eh
    ld hl,LFF5A                                 ; F861h
    call sp580PrintString                       ; F864h
LF867:
    call LFCD9                                  ; F867h
    or a                                        ; F86Ah
    jp z,LF867                                  ; F86Bh
    call sp580Debugger                          ; F86Eh
    call sp580ClearScreen                       ; F871h

; Приглашение, ввод и диспетчеризация команды.
sp580CommandLoop:
    ld a,05Fh                                   ; F874h
    ld (08FF0h),a                               ; F876h
    ld sp,08F9Fh                                ; F879h
    ld hl,sp580Prompt                           ; F87Ch
    call sp580PrintString                       ; F87Fh
    call sp580ReadCommand                       ; F882h
    ld hl,sp580CommandLoop                      ; F885h
    push hl                                     ; F888h
    call sp580ReadCommandArgs                   ; F889h
    ld hl,(08FDCh)                              ; F88Ch
    ld c,l                                      ; F88Fh
    ld b,h                                      ; F890h
    ld hl,(08FDAh)                              ; F891h
    ex de,hl                                    ; F894h
    ld hl,(08FD8h)                              ; F895h
    ld a,(08FC8h)                               ; F898h
    cp 044h                                     ; F89Bh
    jp z,LF98F                                  ; F89Dh
    cp 043h                                     ; F8A0h
    jp z,LF9A1                                  ; F8A2h
    cp 046h                                     ; F8A5h
    jp z,LF9B7                                  ; F8A7h
    cp 053h                                     ; F8AAh
    jp z,LC117                                  ; F8ACh
    cp 054h                                     ; F8AFh
    jp z,LF9BE                                  ; F8B1h
    cp 04Dh                                     ; F8B4h
    jp z,LFA14                                  ; F8B6h
    cp 049h                                     ; F8B9h
    jp z,LFB21                                  ; F8BBh
    cp 04Fh                                     ; F8BEh
    jp z,LFAC6                                  ; F8C0h
    cp 04Ch                                     ; F8C3h
    jp z,LF9F3                                  ; F8C5h
    cp 045h                                     ; F8C8h
    jp z,LFBC3                                  ; F8CAh
    cp 057h                                     ; F8CDh
    jp z,LFA49                                  ; F8CFh
    cp 052h                                     ; F8D2h
    jp z,LFAB3                                  ; F8D4h
    cp 040h                                     ; F8D7h
    jp z,LFB1A                                  ; F8D9h
    jp LFEFA                                    ; F8DCh
    nop                                         ; F8DFh
    nop                                         ; F8E0h

; Сообщить об ошибке и продолжить с приглашения.
sp580CommandError:
    ld c,03Fh                                   ; F8E1h
    call sp580PrintChar                         ; F8E3h
    ld hl,02020h                                ; F8E6h
    ld (08FF1h),hl                              ; F8E9h
    jp sp580CommandLoop                         ; F8ECh
LF8EF:
    ld a,0C8h                                   ; F8EFh
    cp l                                        ; F8F1h
    jp z,LF904                                  ; F8F2h
    push hl                                     ; F8F5h
    ld hl,LFF56                                 ; F8F6h
    call sp580PrintString                       ; F8F9h
    pop hl                                      ; F8FCh
    dec hl                                      ; F8FDh
    jp LF906                                    ; F8FEh

; Прочитать командную строку.
sp580ReadCommand:
    ld hl,08FC8h                                ; F901h
LF904:
    ld b,000h                                   ; F904h
LF906:
    call sp580ReadKey                           ; F906h
    cp 02Dh                                     ; F909h
    ret z                                       ; F90Bh
    cp 008h                                     ; F90Ch
    jp z,LF8EF                                  ; F90Eh
    cp 018h                                     ; F911h
    jp nz,LF918                                 ; F913h
    ld a,(hl)                                   ; F916h
    or a                                        ; F917h
LF918:
    call nz,LC04E                               ; F918h
    ld (hl),a                                   ; F91Bh
    cp 00Dh                                     ; F91Ch
    ret z                                       ; F91Eh
    cp 02Eh                                     ; F91Fh
    jp z,sp580CommandLoop                       ; F921h
    ld b,0FFh                                   ; F924h
    ld a,0D8h                                   ; F926h
    cp l                                        ; F928h
    jp z,sp580CommandError                      ; F929h
    inc hl                                      ; F92Ch
    jp LF906                                    ; F92Dh

; Разобрать до трёх шестнадцатеричных аргументов.
sp580ReadCommandArgs:
    ld hl,08FD8h                                ; F930h
    ld de,08FDDh                                ; F933h
    ld c,000h                                   ; F936h
    call LF9B7                                  ; F938h
    ld de,08FC9h                                ; F93Bh
    call LF959                                  ; F93Eh
    ld (08FD8h),hl                              ; F941h
    ld (08FDAh),hl                              ; F944h
    ret c                                       ; F947h
    call LF959                                  ; F948h
    ld (08FDAh),hl                              ; F94Bh
    ret c                                       ; F94Eh
    call LF959                                  ; F94Fh
    ld (08FDCh),hl                              ; F952h
    ret c                                       ; F955h
    jp sp580CommandError                        ; F956h
LF959:
    ld b,000h                                   ; F959h
    ld hl,00000h                                ; F95Bh
LF95E:
    ld a,(de)                                   ; F95Eh
    inc de                                      ; F95Fh
    cp 00Dh                                     ; F960h
    jp z,LF98D                                  ; F962h
    cp 02Ch                                     ; F965h
    ret z                                       ; F967h
    cp 020h                                     ; F968h
    ret z                                       ; F96Ah
    sub 030h                                    ; F96Bh
    jp m,sp580CommandError                      ; F96Dh
    cp 00Ah                                     ; F970h
    jp m,LF981                                  ; F972h
    cp 011h                                     ; F975h
    jp m,sp580CommandError                      ; F977h
    cp 017h                                     ; F97Ah
    jp p,sp580CommandError                      ; F97Ch
    sub 007h                                    ; F97Fh
LF981:
    ld c,a                                      ; F981h
    add hl,hl                                   ; F982h
    add hl,hl                                   ; F983h
    add hl,hl                                   ; F984h
    add hl,hl                                   ; F985h
    jp c,sp580CommandError                      ; F986h
    add hl,bc                                   ; F989h
    jp LF95E                                    ; F98Ah
LF98D:
    scf                                         ; F98Dh
    ret                                         ; F98Eh
LF98F:
    call LFBB5                                  ; F98Fh
LF992:
    call LFCB7                                  ; F992h
    call LC2DC                                  ; F995h
    ld a,l                                      ; F998h
    and 00Fh                                    ; F999h
    jp z,LF98F                                  ; F99Bh
    jp LF992                                    ; F99Eh
LF9A1:
    ld a,(bc)                                   ; F9A1h
    cp (hl)                                     ; F9A2h
    jp z,LF9B0                                  ; F9A3h
    call LFBB5                                  ; F9A6h
    call LFCB7                                  ; F9A9h
    ld a,(bc)                                   ; F9ACh
    call LFCB8                                  ; F9ADh
LF9B0:
    inc bc                                      ; F9B0h
    call LC2DC                                  ; F9B1h
    jp LF9A1                                    ; F9B4h
LF9B7:
    ld (hl),c                                   ; F9B7h
    call LC2DF                                  ; F9B8h
    jp LF9B7                                    ; F9BBh
LF9BE:
    ld a,l                                      ; F9BEh
    sub c                                       ; F9BFh
    ld a,h                                      ; F9C0h
    sbc a,b                                     ; F9C1h
    jp c,LF9CE                                  ; F9C2h
LF9C5:
    ld a,(hl)                                   ; F9C5h
    ld (bc),a                                   ; F9C6h
    call LC2DF                                  ; F9C7h
    inc bc                                      ; F9CAh
    jp LF9C5                                    ; F9CBh
LF9CE:
    call LF9DE                                  ; F9CEh
LF9D1:
    ld a,(de)                                   ; F9D1h
    ld (bc),a                                   ; F9D2h
    call LFCC3                                  ; F9D3h
    jp z,sp580CommandLoop                       ; F9D6h
    dec de                                      ; F9D9h
    dec bc                                      ; F9DAh
    jp LF9D1                                    ; F9DBh
LF9DE:
    push hl                                     ; F9DEh
    push bc                                     ; F9DFh
    or a                                        ; F9E0h
    ld a,e                                      ; F9E1h
    sbc a,l                                     ; F9E2h
    ld c,a                                      ; F9E3h
    ld a,d                                      ; F9E4h
    sbc a,h                                     ; F9E5h
    jp c,LF9F0                                  ; F9E6h
    ld b,a                                      ; F9E9h
    pop hl                                      ; F9EAh
    add hl,bc                                   ; F9EBh
    push hl                                     ; F9ECh
    pop bc                                      ; F9EDh
    pop hl                                      ; F9EEh
    ret                                         ; F9EFh
LF9F0:
    pop bc                                      ; F9F0h
    pop hl                                      ; F9F1h
    ret                                         ; F9F2h
LF9F3:
    call LFBB5                                  ; F9F3h
LF9F6:
    call LFA05                                  ; F9F6h
    call LC2DC                                  ; F9F9h
    ld a,l                                      ; F9FCh
    and 00Fh                                    ; F9FDh
    jp z,LF9F3                                  ; F9FFh
    jp LF9F6                                    ; FA02h
LFA05:
    ld a,(hl)                                   ; FA05h
    or a                                        ; FA06h
    jp m,LFA0F                                  ; FA07h
    cp 020h                                     ; FA0Ah
    jp nc,LC04E                                 ; FA0Ch
LFA0F:
    ld a,02Eh                                   ; FA0Fh
    jp LC04E                                    ; FA11h
LFA14:
    ld a,014h                                   ; FA14h
    ld (08FF0h),a                               ; FA16h
LFA19:
    call LFBB5                                  ; FA19h
    call LFA05                                  ; FA1Ch
    ld a,020h                                   ; FA1Fh
    call LC04E                                  ; FA21h
    call LFCB7                                  ; FA24h
    push hl                                     ; FA27h
    call sp580ReadCommand                       ; FA28h
    pop hl                                      ; FA2Bh
    cp 02Dh                                     ; FA2Ch
    jp z,LFA44                                  ; FA2Eh
    ld a,b                                      ; FA31h
    or a                                        ; FA32h
    jp z,LFA40                                  ; FA33h
    push hl                                     ; FA36h
    ld de,08FC8h                                ; FA37h
    call LF959                                  ; FA3Ah
    ld a,l                                      ; FA3Dh
    pop hl                                      ; FA3Eh
    ld (hl),a                                   ; FA3Fh
LFA40:
    inc hl                                      ; FA40h
    jp LFA19                                    ; FA41h
LFA44:
    dec hl                                      ; FA44h
    jp LFA19                                    ; FA45h
LFA48:
    jp (hl)                                     ; FA48h
LFA49:
    ex de,hl                                    ; FA49h
    inc de                                      ; FA4Ah
    ld hl,00000h                                ; FA4Bh
LFA4E:
    ld c,001h                                   ; FA4Eh
LFA50:
    call LFA77                                  ; FA50h
    call LFAA0                                  ; FA53h
    cp (hl)                                     ; FA56h
    jp z,LFA64                                  ; FA57h
    inc c                                       ; FA5Ah
    ld a,c                                      ; FA5Bh
    cp 032h                                     ; FA5Ch
    jp nz,LFA50                                 ; FA5Eh
    jp sp580CommandError                        ; FA61h
LFA64:
    ld a,c                                      ; FA64h
    add a,c                                     ; FA65h
    add a,c                                     ; FA66h
    ld c,a                                      ; FA67h
LFA68:
    call LFA77                                  ; FA68h
    dec c                                       ; FA6Bh
    jp nz,LFA68                                 ; FA6Ch
    inc hl                                      ; FA6Fh
    dec de                                      ; FA70h
    ld a,d                                      ; FA71h
    or e                                        ; FA72h
    jp nz,LFA4E                                 ; FA73h
    ret                                         ; FA76h
LFA77:
    ld a,080h                                   ; FA77h
    ld (0FFE7h),a                               ; FA79h
    ld a,l                                      ; FA7Ch
    ld (0FFE5h),a                               ; FA7Dh
    ld a,h                                      ; FA80h
    and 01Fh                                    ; FA81h
    or 020h                                     ; FA83h
    ld (0FFE6h),a                               ; FA85h
    ld a,(hl)                                   ; FA88h
    ld (0FFE4h),a                               ; FA89h
    ld a,h                                      ; FA8Ch
    and 01Fh                                    ; FA8Dh
    or 0C0h                                     ; FA8Fh
    ld (0FFE6h),a                               ; FA91h
    call LFCC9                                  ; FA94h
    ld a,h                                      ; FA97h
    and 01Fh                                    ; FA98h
    or 020h                                     ; FA9Ah
    ld (0FFE6h),a                               ; FA9Ch
    ret                                         ; FA9Fh
LFAA0:
    ld a,090h                                   ; FAA0h
    ld (0FFE7h),a                               ; FAA2h
    ld a,l                                      ; FAA5h
    ld (0FFE5h),a                               ; FAA6h
    ld a,h                                      ; FAA9h
    and 01Fh                                    ; FAAAh
    ld (0FFE6h),a                               ; FAACh
    ld a,(0FFE4h)                               ; FAAFh
    ret                                         ; FAB2h
LFAB3:
    inc de                                      ; FAB3h
    ld b,h                                      ; FAB4h
    ld c,l                                      ; FAB5h
    ld hl,00000h                                ; FAB6h
LFAB9:
    call LFAA0                                  ; FAB9h
    ld (bc),a                                   ; FABCh
    inc bc                                      ; FABDh
    inc hl                                      ; FABEh
    dec de                                      ; FABFh
    ld a,d                                      ; FAC0h
    or e                                        ; FAC1h
    jp nz,LFAB9                                 ; FAC2h
    ret                                         ; FAC5h
LFAC6:
    push bc                                     ; FAC6h
    push hl                                     ; FAC7h
    push de                                     ; FAC8h
    ld hl,LFF77                                 ; FAC9h
    call sp580PrintString                       ; FACCh
    ld a,01Dh                                   ; FACFh
    ld (08FF0h),a                               ; FAD1h
    call sp580ReadCommand                       ; FAD4h
    ld (hl),000h                                ; FAD7h
    pop de                                      ; FAD9h
    pop hl                                      ; FADAh
    push hl                                     ; FADBh
    call sp580ComputeChecksum                   ; FADCh
    pop hl                                      ; FADFh
    call LFD31                                  ; FAE0h
    push bc                                     ; FAE3h
    ld c,000h                                   ; FAE4h
    call LFD9A                                  ; FAE6h
    pop bc                                      ; FAE9h
    call LFB0F                                  ; FAEAh
    ex de,hl                                    ; FAEDh
    call LFB0F                                  ; FAEEh
    ex (sp),hl                                  ; FAF1h
    ex de,hl                                    ; FAF2h
    push hl                                     ; FAF3h
    ld l,c                                      ; FAF4h
    ld h,b                                      ; FAF5h
    call LFB0F                                  ; FAF6h
    ex de,hl                                    ; FAF9h
    call LFB0F                                  ; FAFAh
    ld hl,08FC8h                                ; FAFDh
LFB00:
    ld c,(hl)                                   ; FB00h
    call LFD9A                                  ; FB01h
    ld a,(hl)                                   ; FB04h
    inc hl                                      ; FB05h
    or a                                        ; FB06h
    jp nz,LFB00                                 ; FB07h
    pop hl                                      ; FB0Ah
    pop de                                      ; FB0Bh
    jp LFD24                                    ; FB0Ch
LFB0F:
    push bc                                     ; FB0Fh
    ld c,l                                      ; FB10h
    call LFD9A                                  ; FB11h
    ld c,h                                      ; FB14h
    call LFD9A                                  ; FB15h
    pop bc                                      ; FB18h
    ret                                         ; FB19h
LFB1A:
    ld hl,LFE95                                 ; FB1Ah
    ld (08FF6h),hl                              ; FB1Dh
    ret                                         ; FB20h
LFB21:
    push hl                                     ; FB21h
    ld hl,(08FF6h)                              ; FB22h
    jp (hl)                                     ; FB25h
    pop hl                                      ; FB26h
    xor a                                       ; FB27h
    or l                                        ; FB28h
    or h                                        ; FB29h
    or e                                        ; FB2Ah
    or d                                        ; FB2Bh
    jp LFB43                                    ; FB2Ch
    push hl                                     ; FB2Fh
    push de                                     ; FB30h
    call LFD49                                  ; FB31h
    pop de                                      ; FB34h
    pop hl                                      ; FB35h
LFB36:
    call sp580TapeRead                          ; FB36h
    jp c,sp580CommandError                      ; FB39h
    ld (hl),a                                   ; FB3Ch
    call LC2DF                                  ; FB3Dh
    jp LFB36                                    ; FB40h
LFB43:
    ld hl,LFB43                                 ; FB43h
    push hl                                     ; FB46h
LFB47:
    call LFD49                                  ; FB47h
    jp c,sp580CommandError                      ; FB4Ah
    call sp580TapeRead                          ; FB4Dh
    or a                                        ; FB50h
    jp nz,LFB47                                 ; FB51h
    ld hl,(08FE3h)                              ; FB54h
    ld c,008h                                   ; FB57h
LFB59:
    call sp580TapeRead                          ; FB59h
    jp c,sp580CommandError                      ; FB5Ch
    ld (hl),a                                   ; FB5Fh
    inc hl                                      ; FB60h
    dec c                                       ; FB61h
    jp nz,LFB59                                 ; FB62h
    push hl                                     ; FB65h
LFB66:
    call sp580TapeRead                          ; FB66h
    jp c,sp580CommandError                      ; FB69h
    ld (hl),a                                   ; FB6Ch
    inc hl                                      ; FB6Dh
    or a                                        ; FB6Eh
    jp nz,LFB66                                 ; FB6Fh
    pop hl                                      ; FB72h
    call sp580PrintString                       ; FB73h
    call LFD49                                  ; FB76h
    jp c,sp580CommandError                      ; FB79h
    ld hl,(08FE3h)                              ; FB7Ch
    ld e,(hl)                                   ; FB7Fh
    inc hl                                      ; FB80h
    ld d,(hl)                                   ; FB81h
    inc hl                                      ; FB82h
    ld a,(hl)                                   ; FB83h
    inc hl                                      ; FB84h
    ld h,(hl)                                   ; FB85h
    ld l,a                                      ; FB86h
    ex de,hl                                    ; FB87h
    push hl                                     ; FB88h
LFB89:
    call sp580TapeRead                          ; FB89h
    jp c,sp580CommandError                      ; FB8Ch
    ld (hl),a                                   ; FB8Fh
    call LFCC3                                  ; FB90h
    inc hl                                      ; FB93h
    jp nz,LFB89                                 ; FB94h
    pop hl                                      ; FB97h
    call sp580ComputeChecksum                   ; FB98h
    ld hl,(08FE3h)                              ; FB9Bh
    inc hl                                      ; FB9Eh
    inc hl                                      ; FB9Fh
    inc hl                                      ; FBA0h
    inc hl                                      ; FBA1h
    ld e,(hl)                                   ; FBA2h
    inc hl                                      ; FBA3h
    ld d,(hl)                                   ; FBA4h
    inc hl                                      ; FBA5h
    push hl                                     ; FBA6h
    ld l,c                                      ; FBA7h
    ld h,b                                      ; FBA8h
    call LFCC3                                  ; FBA9h
    jp nz,sp580CommandError                     ; FBACh
    pop hl                                      ; FBAFh
    ld a,(hl)                                   ; FBB0h
    inc hl                                      ; FBB1h
    jp LFF41                                    ; FBB2h
LFBB5:
    push bc                                     ; FBB5h
    call LC363                                  ; FBB6h
    ld a,h                                      ; FBB9h
    call sp580PrintHex                          ; FBBAh
    ld a,l                                      ; FBBDh
    call LFCB8                                  ; FBBEh
    pop bc                                      ; FBC1h
    ret                                         ; FBC2h
LFBC3:
    push hl                                     ; FBC3h
    push de                                     ; FBC4h
    push bc                                     ; FBC5h
    ld b,h                                      ; FBC6h
    ld hl,LFF6E                                 ; FBC7h
    call sp580PrintString                       ; FBCAh
    ld a,00Bh                                   ; FBCDh
    ld (08FF0h),a                               ; FBCFh
    call LFC11                                  ; FBD2h
    call LC363                                  ; FBD5h
    pop de                                      ; FBD8h
    pop hl                                      ; FBD9h
    pop bc                                      ; FBDAh
LFBDB:
    push de                                     ; FBDBh
    push hl                                     ; FBDCh
    ld de,08FC8h                                ; FBDDh
    ld b,c                                      ; FBE0h
LFBE1:
    ld a,(de)                                   ; FBE1h
    cp (hl)                                     ; FBE2h
    jp nz,LFBF3                                 ; FBE3h
    inc de                                      ; FBE6h
    inc hl                                      ; FBE7h
    dec b                                       ; FBE8h
    jp nz,LFBE1                                 ; FBE9h
    pop hl                                      ; FBECh
    call LFBFB                                  ; FBEDh
    jp LFBF4                                    ; FBF0h
LFBF3:
    pop hl                                      ; FBF3h
LFBF4:
    pop de                                      ; FBF4h
    call LC2DF                                  ; FBF5h
    jp LFBDB                                    ; FBF8h
LFBFB:
    push bc                                     ; FBFBh
    ld a,h                                      ; FBFCh
    call sp580PrintHex                          ; FBFDh
    ld a,l                                      ; FC00h
    call LFCB8                                  ; FC01h
    ld a,(08FFDh)                               ; FC04h
    cp 09Dh                                     ; FC07h
    jp c,LFC0F                                  ; FC09h
    call LC363                                  ; FC0Ch
LFC0F:
    pop bc                                      ; FC0Fh
    ret                                         ; FC10h
LFC11:
    ld de,08FC8h                                ; FC11h
    push bc                                     ; FC14h
    call sp580ReadCommand                       ; FC15h
    pop bc                                      ; FC18h
    ld a,b                                      ; FC19h
    and a                                       ; FC1Ah
    ret nz                                      ; FC1Bh
    push de                                     ; FC1Ch
LFC1D:
    call LF959                                  ; FC1Dh
    ld a,l                                      ; FC20h
    pop bc                                      ; FC21h
    ld (bc),a                                   ; FC22h
    ret c                                       ; FC23h
    inc bc                                      ; FC24h
    push bc                                     ; FC25h
    ld b,000h                                   ; FC26h
    jp LFC1D                                    ; FC28h

; Опрос матрицы клавиатуры.
sp580KeyScan:
    xor a                                       ; FC2Bh
    ld (0FFE0h),a                               ; FC2Ch
    ld (0FFE2h),a                               ; FC2Fh
    ld a,(08FECh)                               ; FC32h
    or a                                        ; FC35h
    push hl                                     ; FC36h
    ld hl,00212h                                ; FC37h
    jp nz,LFC40                                 ; FC3Ah
    ld hl,0020Eh                                ; FC3Dh
LFC40:
    ld (08FF1h),hl                              ; FC40h
    pop hl                                      ; FC43h
    and 001h                                    ; FC44h
    or 00Ch                                     ; FC46h
    ld (0FFE3h),a                               ; FC48h
    ld a,(0FFE1h)                               ; FC4Bh
    or 003h                                     ; FC4Eh
    inc a                                       ; FC50h
    jp nz,LFC56                                 ; FC51h
    dec a                                       ; FC54h
    ret                                         ; FC55h
LFC56:
    push bc                                     ; FC56h
    push hl                                     ; FC57h
    ld b,00Ch                                   ; FC58h
    ld hl,0FFFEh                                ; FC5Ah
LFC5D:
    ld a,l                                      ; FC5Dh
    ld (0FFE0h),a                               ; FC5Eh
    ld a,h                                      ; FC61h
    and 00Fh                                    ; FC62h
    ld (0FFE2h),a                               ; FC64h
    ld a,(0FFE1h)                               ; FC67h
    or 003h                                     ; FC6Ah
    cp 0FFh                                     ; FC6Ch
    jp nz,LC2EA                                 ; FC6Eh
    add hl,hl                                   ; FC71h
    ld a,l                                      ; FC72h
    or 001h                                     ; FC73h
    ld l,a                                      ; FC75h
    dec b                                       ; FC76h
    jp nz,LFC5D                                 ; FC77h
LFC7A:
    pop hl                                      ; FC7Ah
    pop bc                                      ; FC7Bh
    ret                                         ; FC7Ch
LFC7D:
    cp 021h                                     ; FC7Dh
    jp c,LFC7A                                  ; FC7Fh
    cp 040h                                     ; FC82h
    jp c,LFCA1                                  ; FC84h
    ld l,a                                      ; FC87h
    ld a,(08FECh)                               ; FC88h
    or a                                        ; FC8Bh
    ld a,l                                      ; FC8Ch
    jp z,LFC93                                  ; FC8Dh
    add a,020h                                  ; FC90h
    ld l,a                                      ; FC92h
LFC93:
    ld a,(0FFE1h)                               ; FC93h
    and 002h                                    ; FC96h
    ld a,l                                      ; FC98h
    jp nz,LFC7A                                 ; FC99h
    sub 040h                                    ; FC9Ch
    jp LFC7A                                    ; FC9Eh
LFCA1:
    ld l,a                                      ; FCA1h
    ld a,(0FFE1h)                               ; FCA2h
    and 002h                                    ; FCA5h
    ld a,l                                      ; FCA7h
    jp nz,LFC7A                                 ; FCA8h
    sub 010h                                    ; FCABh
    cp 020h                                     ; FCADh
    jp nc,LFC7A                                 ; FCAFh
    add a,020h                                  ; FCB2h
    jp LFC7A                                    ; FCB4h
LFCB7:
    ld a,(hl)                                   ; FCB7h
LFCB8:
    push bc                                     ; FCB8h
    call sp580PrintHex                          ; FCB9h
    ld a,020h                                   ; FCBCh
    call LC04E                                  ; FCBEh
    pop bc                                      ; FCC1h
    ret                                         ; FCC2h
LFCC3:
    ld a,h                                      ; FCC3h
    cp d                                        ; FCC4h
    ret nz                                      ; FCC5h
    ld a,l                                      ; FCC6h
    cp e                                        ; FCC7h
    ret                                         ; FCC8h
LFCC9:
    xor a                                       ; FCC9h
LFCCA:
    dec a                                       ; FCCAh
    jp nz,LFCCA                                 ; FCCBh
    ret                                         ; FCCEh

; Вывести ASCIIZ по HL.
sp580PrintString:
    ld a,(hl)                                   ; FCCFh
    and a                                       ; FCD0h
    ret z                                       ; FCD1h
    call LC04E                                  ; FCD2h
    inc hl                                      ; FCD5h
    jp sp580PrintString                         ; FCD6h
LFCD9:
    ld a,(0FFE1h)                               ; FCD9h
    and 002h                                    ; FCDCh
    jp z,LFCE6                                  ; FCDEh
    ld a,(08FC1h)                               ; FCE1h
    or a                                        ; FCE4h
    ret nz                                      ; FCE5h
LFCE6:
    push hl                                     ; FCE6h
    ld hl,(08FC2h)                              ; FCE7h
    call sp580KeyScan                           ; FCEAh
    cp l                                        ; FCEDh
    ld l,a                                      ; FCEEh
    jp z,LFD02                                  ; FCEFh
LFCF2:
    ld a,001h                                   ; FCF2h
    ld (08FDEh),a                               ; FCF4h
    ld h,015h                                   ; FCF7h
LFCF9:
    xor a                                       ; FCF9h
LFCFA:
    ld (08FC2h),hl                              ; FCFAh
    pop hl                                      ; FCFDh
    ld (08FC1h),a                               ; FCFEh
    ret                                         ; FD01h
LFD02:
    dec h                                       ; FD02h
    jp nz,LFCF9                                 ; FD03h
    inc a                                       ; FD06h
    jp z,LFCFA                                  ; FD07h
    inc a                                       ; FD0Ah
    jp z,LC36C                                  ; FD0Bh
    call LC0EB                                  ; FD0Eh
    ld a,(08FDEh)                               ; FD11h
    ld h,0FFh                                   ; FD14h
    dec a                                       ; FD16h
    ld (08FDEh),a                               ; FD17h
    jp z,LFD1F                                  ; FD1Ah
    ld h,010h                                   ; FD1Dh
LFD1F:
    ld a,0FFh                                   ; FD1Fh
    jp LFCFA                                    ; FD21h
LFD24:
    call LFD31                                  ; FD24h
LFD27:
    ld c,(hl)                                   ; FD27h
    call LFD9A                                  ; FD28h
    call LC2DF                                  ; FD2Bh
    jp LFD27                                    ; FD2Eh
LFD31:
    push af                                     ; FD31h
    push bc                                     ; FD32h
    push hl                                     ; FD33h
    push de                                     ; FD34h
    ld bc,02FFFh                                ; FD35h
LFD38:
    call LFDD1                                  ; FD38h
    call LFD48                                  ; FD3Bh
    dec bc                                      ; FD3Eh
    ld a,b                                      ; FD3Fh
    or c                                        ; FD40h
    jp nz,LFD38                                 ; FD41h
LFD44:
    pop de                                      ; FD44h
    pop hl                                      ; FD45h
    pop bc                                      ; FD46h
    pop af                                      ; FD47h
LFD48:
    ret                                         ; FD48h
LFD49:
    ld hl,003E8h                                ; FD49h
LFD4C:
    ld d,c                                      ; FD4Ch
    call LFE79                                  ; FD4Dh
    ret c                                       ; FD50h
    ld a,c                                      ; FD51h
    cp 0DEh                                     ; FD52h
    jp nc,LFD49                                 ; FD54h
    cp 005h                                     ; FD57h
    jp c,LFD49                                  ; FD59h
    sub d                                       ; FD5Ch
    jp nc,LFD62                                 ; FD5Dh
    cpl                                         ; FD60h
    inc a                                       ; FD61h
LFD62:
    cp 008h                                     ; FD62h
    jp nc,LFD49                                 ; FD64h
    dec hl                                      ; FD67h
    ld a,h                                      ; FD68h
    or l                                        ; FD69h
    jp nz,LFD4C                                 ; FD6Ah
    ld hl,00000h                                ; FD6Dh
    ld b,l                                      ; FD70h
    ld d,l                                      ; FD71h
LFD72:
    call LFE79                                  ; FD72h
    ret c                                       ; FD75h
    add hl,bc                                   ; FD76h
    dec d                                       ; FD77h
    jp nz,LFD72                                 ; FD78h
    ld bc,006AEh                                ; FD7Bh
    add hl,bc                                   ; FD7Eh
    ld a,h                                      ; FD7Fh
    rra                                         ; FD80h
    and 07Fh                                    ; FD81h
    ld d,a                                      ; FD83h
    add hl,hl                                   ; FD84h
    ld a,h                                      ; FD85h
    sub d                                       ; FD86h
    ld d,a                                      ; FD87h
    sub 009h                                    ; FD88h
    ld (08FFFh),a                               ; FD8Ah
    ld a,d                                      ; FD8Dh
    add a,a                                     ; FD8Eh
    add a,d                                     ; FD8Fh
    and 0FCh                                    ; FD90h
    rrca                                        ; FD92h
    rrca                                        ; FD93h
    sub 005h                                    ; FD94h
    ld (08FFEh),a                               ; FD96h
    ret                                         ; FD99h
LFD9A:
    push hl                                     ; FD9Ah
    push bc                                     ; FD9Bh
    push af                                     ; FD9Ch
    ld a,c                                      ; FD9Dh
    ld hl,(08FF3h)                              ; FD9Eh
    push af                                     ; FDA1h
    ld a,l                                      ; FDA2h
    sub 00Ah                                    ; FDA3h
    ld l,a                                      ; FDA5h
    call LFDD6                                  ; FDA6h
    pop af                                      ; FDA9h
    ld b,008h                                   ; FDAAh
LFDAC:
    rrca                                        ; FDACh
    call c,LFDCA                                ; FDADh
    call nc,LFDC1                               ; FDB0h
    dec b                                       ; FDB3h
    jp nz,LFDAC                                 ; FDB4h
    call LFDCA                                  ; FDB7h
    call LFDCA                                  ; FDBAh
    pop af                                      ; FDBDh
    pop bc                                      ; FDBEh
    pop hl                                      ; FDBFh
    ret                                         ; FDC0h
LFDC1:
    ld hl,(08FF3h)                              ; FDC1h
    nop                                         ; FDC4h
    nop                                         ; FDC5h
    call LFDD6                                  ; FDC6h
    ret                                         ; FDC9h
LFDCA:
    call LFDD1                                  ; FDCAh
    call LFDD1                                  ; FDCDh
    ret                                         ; FDD0h
LFDD1:
    ld hl,(08FE9h)                              ; FDD1h
    nop                                         ; FDD4h
    nop                                         ; FDD5h
LFDD6:
    push af                                     ; FDD6h
LFDD7:
    dec l                                       ; FDD7h
    jp nz,LFDD7                                 ; FDD8h
    ld a,00Fh                                   ; FDDBh
    ld (0FFE3h),a                               ; FDDDh
LFDE0:
    dec h                                       ; FDE0h
    jp nz,LFDE0                                 ; FDE1h
    ld a,00Eh                                   ; FDE4h
    ld (0FFE3h),a                               ; FDE6h
    pop af                                      ; FDE9h
    ret                                         ; FDEAh

; Вход чтения байта с магнитной ленты.
sp580TapeRead:
    push hl                                     ; FDEBh
    push bc                                     ; FDECh
    push de                                     ; FDEDh
    ld hl,LFEF6                                 ; FDEEh
    push hl                                     ; FDF1h
    ld a,(08FFFh)                               ; FDF2h
    ld d,a                                      ; FDF5h
LFDF6:
    call LFE8C                                  ; FDF6h
    ret c                                       ; FDF9h
    ld a,(0FFE1h)                               ; FDFAh
    rrca                                        ; FDFDh
    jp nc,LFDF6                                 ; FDFEh
LFE01:
    call LFE8C                                  ; FE01h
    ret c                                       ; FE04h
    ld a,(0FFE1h)                               ; FE05h
    rrca                                        ; FE08h
    jp c,LFE01                                  ; FE09h
    ld e,000h                                   ; FE0Ch
    call LFE61                                  ; FE0Eh
LFE11:
    ld b,c                                      ; FE11h
    call LFE61                                  ; FE12h
    ret c                                       ; FE15h
    ld a,b                                      ; FE16h
    add a,c                                     ; FE17h
    jp c,LFE11                                  ; FE18h
    cp d                                        ; FE1Bh
    jp c,LFE11                                  ; FE1Ch
    ld l,008h                                   ; FE1Fh
LFE21:
    call LFE3F                                  ; FE21h
    cp 004h                                     ; FE24h
    ccf                                         ; FE26h
    ret c                                       ; FE27h
    cp 002h                                     ; FE28h
    ccf                                         ; FE2Ah
    ld a,d                                      ; FE2Bh
    rra                                         ; FE2Ch
    ld d,a                                      ; FE2Dh
    ld a,c                                      ; FE2Eh
    rrca                                        ; FE2Fh
    call nc,LFE65                               ; FE30h
    call LFE61                                  ; FE33h
    dec l                                       ; FE36h
    jp nz,LFE21                                 ; FE37h
    call LFE8C                                  ; FE3Ah
    ld a,d                                      ; FE3Dh
    ret                                         ; FE3Eh
LFE3F:
    ld a,(08FFEh)                               ; FE3Fh
    ld b,a                                      ; FE42h
    ld c,000h                                   ; FE43h
LFE45:
    ld a,(0FFE1h)                               ; FE45h
    rrca                                        ; FE48h
    xor e                                       ; FE49h
    jp p,LFE57                                  ; FE4Ah
    ld a,e                                      ; FE4Dh
    cpl                                         ; FE4Eh
    ld e,a                                      ; FE4Fh
    inc c                                       ; FE50h
    dec b                                       ; FE51h
    jp nz,LFE45                                 ; FE52h
    ld a,c                                      ; FE55h
    ret                                         ; FE56h
LFE57:
    nop                                         ; FE57h
    nop                                         ; FE58h
    nop                                         ; FE59h
    inc a                                       ; FE5Ah
    dec b                                       ; FE5Bh
    jp nz,LFE45                                 ; FE5Ch
    ld a,c                                      ; FE5Fh
    ret                                         ; FE60h
LFE61:
    call LFE8C                                  ; FE61h
    ret c                                       ; FE64h
LFE65:
    ld c,000h                                   ; FE65h
LFE67:
    inc c                                       ; FE67h
    jp z,LFE77                                  ; FE68h
    ld a,(0FFE1h)                               ; FE6Bh
    rrca                                        ; FE6Eh
    xor e                                       ; FE6Fh
    jp p,LFE67                                  ; FE70h
    ld a,e                                      ; FE73h
    cpl                                         ; FE74h
    ld e,a                                      ; FE75h
    ret                                         ; FE76h
LFE77:
    dec c                                       ; FE77h
    ret                                         ; FE78h
LFE79:
    call LFE8C                                  ; FE79h
    ret c                                       ; FE7Ch
    ld a,(0FFE1h)                               ; FE7Dh
    rrca                                        ; FE80h
    jp c,LFE79                                  ; FE81h
    ld e,000h                                   ; FE84h
    call LFE65                                  ; FE86h
    jp LFE67                                    ; FE89h
LFE8C:
    ld a,(0FFE1h)                               ; FE8Ch
    rrca                                        ; FE8Fh
    rrca                                        ; FE90h
    ccf                                         ; FE91h
    nop                                         ; FE92h
    nop                                         ; FE93h
    ret                                         ; FE94h
LFE95:
    pop hl                                      ; FE95h
    xor a                                       ; FE96h
    or h                                        ; FE97h
    or l                                        ; FE98h
    or d                                        ; FE99h
    or e                                        ; FE9Ah
    jp nz,LFEC7                                 ; FE9Bh
LFE9E:
    ld a,0FFh                                   ; FE9Eh
    call sp580TapeReadSelect                    ; FEA0h
    ld l,a                                      ; FEA3h
    ld a,008h                                   ; FEA4h
    call sp580TapeReadSelect                    ; FEA6h
    ld h,a                                      ; FEA9h
    ld (08FE3h),hl                              ; FEAAh
    ld a,008h                                   ; FEADh
    call sp580TapeReadSelect                    ; FEAFh
    ld e,a                                      ; FEB2h
    ld a,008h                                   ; FEB3h
    call sp580TapeReadSelect                    ; FEB5h
    ld d,a                                      ; FEB8h
LFEB9:
    ld a,008h                                   ; FEB9h
LFEBB:
    call sp580TapeReadSelect                    ; FEBBh
    ld (hl),a                                   ; FEBEh
    call LFCC3                                  ; FEBFh
    inc hl                                      ; FEC2h
    jp nz,LFEB9                                 ; FEC3h
    ret                                         ; FEC6h
LFEC7:
    ld a,0FFh                                   ; FEC7h
    jp LFEBB                                    ; FEC9h
LFECC:
    ld hl,(08FF8h)                              ; FECCh
    jp (hl)                                     ; FECFh

; Вывод символа на принтер через второй ВВ55.
sp580Printer:
    ld a,090h                                   ; FED0h
    ld (0FFE7h),a                               ; FED2h
    ld a,003h                                   ; FED5h
    ld (0FFE6h),a                               ; FED7h
LFEDA:
    ld a,(0FFE4h)                               ; FEDAh
    and 040h                                    ; FEDDh
    jp nz,LFEDA                                 ; FEDFh
    ld a,c                                      ; FEE2h
    cp 080h                                     ; FEE3h
    ret nc                                      ; FEE5h
    cp 018h                                     ; FEE6h
    jp nz,LFEED                                 ; FEE8h
    ld a,020h                                   ; FEEBh
LFEED:
    cpl                                         ; FEEDh
    ld (0FFE5h),a                               ; FEEEh
    xor a                                       ; FEF1h
    ld (0FFE6h),a                               ; FEF2h
    ret                                         ; FEF5h
LFEF6:
    pop de                                      ; FEF6h
    pop bc                                      ; FEF7h
    pop hl                                      ; FEF8h
    ret                                         ; FEF9h
LFEFA:
    cp 042h                                     ; FEFAh
    jp z,sp580Debugger                          ; FEFCh
    cp 047h                                     ; FEFFh
    jp z,LFA48                                  ; FF01h
    cp 051h                                     ; FF04h
    jp z,LC806                                  ; FF06h
    jp LFF38                                    ; FF09h

; Байты перед шаблоном переменных.
sp580DataFF0C:
    DB 041h,041h                                ; FF0Ch

; Копируется в 8FDFh–8FFFh.
sp580InitialState:
    DB 05Bh,0C0h,09Fh,08Fh,0ABh,08Fh,042h,0C3h  ; FF0Eh
    DB 080h,018h,015h,012h,000h,000h,080h,0FFh  ; FF16h
    DB 000h,05Fh,012h,002h,026h,028h,000h,026h  ; FF1Eh
    DB 0FBh,0D0h,0FEh,000h,000h,008h,000h,000h  ; FF26h
    DB 03Ch                                     ; FF2Eh
    ld hl,0F0F0h                                ; FF2Fh
    ld (08FF1h),hl                              ; FF32h
    jp LC0EB                                    ; FF35h
LFF38:
    cp 050h                                     ; FF38h
    jp z,LC809                                  ; FF3Ah
    jp sp580CommandError                        ; FF3Dh
    DB 000h                                     ; FF40h
LFF41:
    ld h,(hl)                                   ; FF41h
    ld l,a                                      ; FF42h
    push hl                                     ; FF43h
    jp LC803                                    ; FF44h

; Приглашение и строки команд монитора.
sp580Prompt:
    DB 00Dh,00Ah,007h,020h,062h,032h,03Eh,000h  ; FF47h
LFF4F:
    DB 00Dh,00Ah,018h,018h,018h,018h,000h       ; FF4Fh
LFF56:
    DB 008h,07Fh,008h,000h                      ; FF56h
LFF5A:
    DB 01Fh,01Bh,059h,038h,038h,007h,08Bh,020h  ; FF5Ah
    DB 044h,044h,054h,02Eh,053h,050h,035h,038h  ; FF62h
    DB 030h,020h,08Ch,000h                      ; FF6Ah
LFF6E:
    DB 00Dh,00Ah,044h,041h,054h,045h,020h,03Eh  ; FF6Eh
    DB 000h                                     ; FF76h
LFF77:
    DB 00Dh,00Ah,04Eh,041h,04Dh,045h,020h,03Eh  ; FF77h
    DB 000h                                     ; FF7Fh

; Таблица кодов к строкам матрицы клавиатуры.
sp580KeyTable:
    DB 081h,00Ch,019h,01Ah,020h,020h,020h,008h  ; FF80h
    DB 08Ah,018h,00Ah,00Dh,000h,000h,000h,000h  ; FF88h
    DB 051h,05Eh,053h,04Dh,049h,054h,058h,042h  ; FF90h
    DB 040h,02Ch,02Fh,05Fh,000h,000h,000h,000h  ; FF98h
    DB 046h,059h,057h,041h,050h,052h,04Fh,04Ch  ; FFA0h
    DB 044h,056h,05Ch,02Eh,000h,000h,000h,000h  ; FFA8h
    DB 04Ah,043h,055h,04Bh,045h,04Eh,047h,05Bh  ; FFB0h
    DB 05Dh,05Ah,048h,03Ah,000h,000h,000h,000h  ; FFB8h
    DB 02Bh,031h,032h,033h,034h,035h,036h,037h  ; FFC0h
    DB 038h,039h,030h,02Dh,000h,000h,000h,000h  ; FFC8h
    DB 01Bh,009h,000h,001h,002h,003h,004h,005h  ; FFD0h
    DB 006h,08Ch,08Bh,01Fh,000h,000h,000h,000h  ; FFD8h
