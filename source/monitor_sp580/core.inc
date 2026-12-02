; Восстановлено из assets/programs/SP-580.COM. Адреса и байты сохранены.


; Холодный вход, устанавливает стек и ВВ55.
sp580ColdEntry:
    jp LC003                                    ; C000h
LC003:
    ld sp,08F9Fh                                ; C003h
    ld a,082h                                   ; C006h
    ld (0FFE3h),a                               ; C008h
    jp sp580Vectors                             ; C00Bh
    nop                                         ; C00Eh
    nop                                         ; C00Fh

; Стековая очистка видеопамяти, заполнитель из 8FFAh.
sp580ClearScreen:
    ld hl,00000h                                ; C010h
    add hl,sp                                   ; C013h
    ld (08FC4h),hl                              ; C014h
    ld sp,0C000h                                ; C017h
    ld hl,(08FFAh)                              ; C01Ah
    ld bc,00400h                                ; C01Dh
LC020:
    push hl                                     ; C020h
    push hl                                     ; C021h
    push hl                                     ; C022h
    push hl                                     ; C023h
    push hl                                     ; C024h
    push hl                                     ; C025h
    dec bc                                      ; C026h
    ld a,b                                      ; C027h
    or c                                        ; C028h
    jp nz,LC020                                 ; C029h
    ld hl,(08FC4h)                              ; C02Ch
    ld sp,hl                                    ; C02Fh
LC030:
    ld hl,00008h                                ; C030h
LC033:
    ld (08FFCh),hl                              ; C033h
    ret                                         ; C036h
    jp sp580PrintChar                           ; C037h

; Вывод A двумя шестнадцатеричными цифрами.
sp580PrintHex:
    push af                                     ; C03Ah
    rrca                                        ; C03Bh
    rrca                                        ; C03Ch
    rrca                                        ; C03Dh
    rrca                                        ; C03Eh
    call LC043                                  ; C03Fh
    pop af                                      ; C042h
LC043:
    and 00Fh                                    ; C043h
    cp 00Ah                                     ; C045h
    jp m,LC04C                                  ; C047h
    add a,007h                                  ; C04Ah
LC04C:
    add a,030h                                  ; C04Ch
LC04E:
    ld c,a                                      ; C04Eh

; Вывод символа C через указатель обработчика в 8FDFh.
sp580PrintChar:
    push af                                     ; C04Fh
    push bc                                     ; C050h
    push hl                                     ; C051h
    push de                                     ; C052h
    ld hl,LFD44                                 ; C053h
    push hl                                     ; C056h
    ld hl,(08FDFh)                              ; C057h
    jp (hl)                                     ; C05Ah
    call sp580KeyScan                           ; C05Bh
    cp 08Ah                                     ; C05Eh
    call z,sp580ReadKey                         ; C060h
    ld a,(08FEFh)                               ; C063h
    or a                                        ; C066h
    call nz,LFECC                               ; C067h
    ld a,(08FEBh)                               ; C06Ah
    dec a                                       ; C06Dh
    jp m,LC0D6                                  ; C06Eh
    jp z,LC08C                                  ; C071h
    jp po,LC0AC                                 ; C074h
    ld a,c                                      ; C077h
    sub 020h                                    ; C078h
    ld c,a                                      ; C07Ah
    ld a,(08FFDh)                               ; C07Bh
LC07E:
    dec c                                       ; C07Eh
    jp m,LC0C1                                  ; C07Fh
    cp 0BEh                                     ; C082h
    jp nc,LC0C1                                 ; C084h
    add a,003h                                  ; C087h
    jp LC07E                                    ; C089h
LC08C:
    ld a,c                                      ; C08Ch
    cp 059h                                     ; C08Dh
    jp nz,LC09D                                 ; C08Fh
    ld hl,00008h                                ; C092h
    ld (08FFCh),hl                              ; C095h
    ld a,002h                                   ; C098h
    jp LC0C5                                    ; C09Ah
LC09D:
    cp 050h                                     ; C09Dh
    jp nz,LC0C4                                 ; C09Fh
    ld a,(08FEFh)                               ; C0A2h
    cpl                                         ; C0A5h
    ld (08FEFh),a                               ; C0A6h
    jp LC0C4                                    ; C0A9h
LC0AC:
    ld a,c                                      ; C0ACh
    sub 020h                                    ; C0ADh
    ld c,a                                      ; C0AFh
    ld a,(08FFCh)                               ; C0B0h
LC0B3:
    dec c                                       ; C0B3h
    jp m,LC0CE                                  ; C0B4h
    cp 0F5h                                     ; C0B7h
    jp nc,LC0CE                                 ; C0B9h
    add a,00Ah                                  ; C0BCh
    jp LC0B3                                    ; C0BEh
LC0C1:
    ld (08FFDh),a                               ; C0C1h
LC0C4:
    xor a                                       ; C0C4h
LC0C5:
    ld (08FEBh),a                               ; C0C5h
    ret                                         ; C0C8h
LC0C9:
    ld a,001h                                   ; C0C9h
    jp LC0C5                                    ; C0CBh
LC0CE:
    ld (08FFCh),a                               ; C0CEh
    ld a,004h                                   ; C0D1h
    jp LC0C5                                    ; C0D3h
LC0D6:
    ld a,c                                      ; C0D6h
    cp 01Bh                                     ; C0D7h
    jp z,LC0C9                                  ; C0D9h
    cp 08Ch                                     ; C0DCh
    jp z,LC11F                                  ; C0DEh
    cp 08Bh                                     ; C0E1h
    jp z,LC126                                  ; C0E3h
    cp 007h                                     ; C0E6h
    jp nz,LC12C                                 ; C0E8h
LC0EB:
    push hl                                     ; C0EBh
    push de                                     ; C0ECh
    push bc                                     ; C0EDh
    ld hl,(08FF1h)                              ; C0EEh
    ld a,h                                      ; C0F1h
    rra                                         ; C0F2h
    ld c,a                                      ; C0F3h
    xor a                                       ; C0F4h
    ld e,a                                      ; C0F5h
    ld d,l                                      ; C0F6h
LC0F7:
    ld (0FFE2h),a                               ; C0F7h
    dec d                                       ; C0FAh
    jp nz,LC101                                 ; C0FBh
    ld d,l                                      ; C0FEh
    xor 020h                                    ; C0FFh
LC101:
    dec e                                       ; C101h
    jp nz,LC0F7                                 ; C102h
    ld b,a                                      ; C105h
    ld a,h                                      ; C106h
    cp c                                        ; C107h
    jp nz,LC10E                                 ; C108h
    ld a,l                                      ; C10Bh
    rlca                                        ; C10Ch
    ld l,a                                      ; C10Dh
LC10E:
    ld a,b                                      ; C10Eh
    dec h                                       ; C10Fh
    jp nz,LC0F7                                 ; C110h
    pop bc                                      ; C113h
    pop de                                      ; C114h
    pop hl                                      ; C115h
    ret                                         ; C116h
LC117:
    call sp580ComputeChecksum                   ; C117h
    ld h,b                                      ; C11Ah
    ld l,c                                      ; C11Bh
    jp LFBB5                                    ; C11Ch
LC11F:
    ld hl,00000h                                ; C11Fh
LC122:
    ld (08FFAh),hl                              ; C122h
    ret                                         ; C125h
LC126:
    ld hl,0FFFFh                                ; C126h
    jp LC122                                    ; C129h
LC12C:
    ld a,(08FFCh)                               ; C12Ch
    cp 0F8h                                     ; C12Fh
    call nc,LC1FA                               ; C131h
    ld a,c                                      ; C134h
    ld hl,(08FFCh)                              ; C135h
    cp 01Fh                                     ; C138h
    jp z,sp580ClearScreen                       ; C13Ah
    jp nc,LC163                                 ; C13Dh
    cp 00Dh                                     ; C140h
    jp z,LC2B1                                  ; C142h
    cp 018h                                     ; C145h
    jp z,LC29C                                  ; C147h
    cp 008h                                     ; C14Ah
    jp z,LC2B6                                  ; C14Ch
    cp 019h                                     ; C14Fh
    jp z,LC2C4                                  ; C151h
    cp 01Ah                                     ; C154h
    jp z,LC2D0                                  ; C156h
    cp 00Ch                                     ; C159h
    jp z,LC030                                  ; C15Bh
    cp 00Ah                                     ; C15Eh
    jp z,LC2A8                                  ; C160h
LC163:
    ld a,h                                      ; C163h
    cp 0BEh                                     ; C164h
    jp c,LC179                                  ; C166h
    ld a,l                                      ; C169h
    add a,00Ah                                  ; C16Ah
    ld l,a                                      ; C16Ch
    jp LC173                                    ; C16Dh
    jp LC0EB                                    ; C170h
LC173:
    ld (08FFCh),a                               ; C173h
    ld h,000h                                   ; C176h
    ld a,h                                      ; C178h
LC179:
    add a,003h                                  ; C179h
    ld (08FFDh),a                               ; C17Bh
    ex de,hl                                    ; C17Eh
    call LC26A                                  ; C17Fh
    ld a,(08FC0h)                               ; C182h
    ld b,a                                      ; C185h
    push bc                                     ; C186h
    ld a,07Fh                                   ; C187h
    ld (08FC0h),a                               ; C189h
    push de                                     ; C18Ch
    jp LC195                                    ; C18Dh
LC190:
    dec b                                       ; C190h
    jp nz,LC190                                 ; C191h
    ret                                         ; C194h
LC195:
    ld de,LC7F8                                 ; C195h
    call LC1A1                                  ; C198h
    pop de                                      ; C19Bh
    pop bc                                      ; C19Ch
    ld a,b                                      ; C19Dh
    ld (08FC0h),a                               ; C19Eh
LC1A1:
    ld b,008h                                   ; C1A1h
LC1A3:
    ld a,(de)                                   ; C1A3h
    ld l,a                                      ; C1A4h
    ld h,000h                                   ; C1A5h
    ld a,c                                      ; C1A7h
LC1A8:
    add hl,hl                                   ; C1A8h
    add hl,hl                                   ; C1A9h
    dec a                                       ; C1AAh
    jp nz,LC1A8                                 ; C1ABh
    push hl                                     ; C1AEh
    inc de                                      ; C1AFh
    dec b                                       ; C1B0h
    jp nz,LC1A3                                 ; C1B1h
    ld b,008h                                   ; C1B4h
    ld hl,(08FC6h)                              ; C1B6h
LC1B9:
    pop de                                      ; C1B9h
    ld a,d                                      ; C1BAh
    call LC1CC                                  ; C1BBh
    ld (hl),a                                   ; C1BEh
    inc h                                       ; C1BFh
    ld a,e                                      ; C1C0h
    call LC1CC                                  ; C1C1h
    ld (hl),a                                   ; C1C4h
    dec h                                       ; C1C5h
    dec l                                       ; C1C6h
    dec b                                       ; C1C7h
    jp nz,LC1B9                                 ; C1C8h
    ret                                         ; C1CBh
LC1CC:
    ld c,a                                      ; C1CCh
    ld a,(08FC0h)                               ; C1CDh
    cp 07Fh                                     ; C1D0h
    ld a,c                                      ; C1D2h
    jp z,LC28D                                  ; C1D3h
    xor (hl)                                    ; C1D6h
    ret                                         ; C1D7h
LC1D8:
    ld hl,(08FFCh)                              ; C1D8h
    inc hl                                      ; C1DBh
    inc hl                                      ; C1DCh
    ld (08FFCh),hl                              ; C1DDh
    ld a,(08FF0h)                               ; C1E0h
    ld c,a                                      ; C1E3h
    call LC1F0                                  ; C1E4h
    ld hl,(08FFCh)                              ; C1E7h
    dec hl                                      ; C1EAh
    dec hl                                      ; C1EBh
    ld (08FFCh),hl                              ; C1ECh
    ret                                         ; C1EFh
LC1F0:
    ld hl,(08FFCh)                              ; C1F0h
    ex de,hl                                    ; C1F3h
    call LC26A                                  ; C1F4h
    jp LC1A1                                    ; C1F7h
LC1FA:
    ld a,c                                      ; C1FAh
    cp 00Ah                                     ; C1FBh
    jp z,LC20B                                  ; C1FDh
    cp 01Ah                                     ; C200h
    jp z,LC20B                                  ; C202h
    ld a,(08FFDh)                               ; C205h
    cp 0BEh                                     ; C208h
    ret c                                       ; C20Ah
LC20B:
    push hl                                     ; C20Bh
    push de                                     ; C20Ch
    push bc                                     ; C20Dh
    ld hl,00000h                                ; C20Eh
    add hl,sp                                   ; C211h
    ld (08FC4h),hl                              ; C212h
    ld hl,0900Ah                                ; C215h
    ld sp,hl                                    ; C218h
    ld l,000h                                   ; C219h
    ld b,030h                                   ; C21Bh
LC21D:
    ld c,03Dh                                   ; C21Dh
LC21F:
    pop de                                      ; C21Fh
    ld (hl),e                                   ; C220h
    inc hl                                      ; C221h
    ld (hl),d                                   ; C222h
    inc hl                                      ; C223h
    pop de                                      ; C224h
    ld (hl),e                                   ; C225h
    inc hl                                      ; C226h
    ld (hl),d                                   ; C227h
    inc hl                                      ; C228h
    dec c                                       ; C229h
    jp nz,LC21F                                 ; C22Ah
    ld hl,(08FFAh)                              ; C22Dh
    pop de                                      ; C230h
    push hl                                     ; C231h
    push hl                                     ; C232h
    push hl                                     ; C233h
    push hl                                     ; C234h
    push hl                                     ; C235h
    push hl                                     ; C236h
    push hl                                     ; C237h
    push hl                                     ; C238h
    ld hl,00000h                                ; C239h
    add hl,sp                                   ; C23Ch
    inc h                                       ; C23Dh
    ld l,00Ah                                   ; C23Eh
    ld sp,hl                                    ; C240h
    ld l,000h                                   ; C241h
    dec b                                       ; C243h
    jp nz,LC21D                                 ; C244h
    ld hl,(08FC4h)                              ; C247h
    ld sp,hl                                    ; C24Ah
    ld hl,000F8h                                ; C24Bh
    ld (08FFCh),hl                              ; C24Eh
    jp LC260                                    ; C251h

; Вернуть ВВ55 в режим опроса клавиатуры.
sp580KeybMode82:
    ld a,082h                                   ; C254h
    ld (0FFE3h),a                               ; C256h
    ret                                         ; C259h

; Перевести ВВ55 в режим чтения.
sp580KeybMode91:
    ld a,091h                                   ; C25Ah
    ld (0FFE3h),a                               ; C25Ch
    ret                                         ; C25Fh
LC260:
    pop bc                                      ; C260h
    pop de                                      ; C261h
    pop hl                                      ; C262h
    ld a,c                                      ; C263h
    cp 00Ah                                     ; C264h
    ret nz                                      ; C266h
    ld c,01Ah                                   ; C267h
    ret                                         ; C269h
LC26A:
    ld a,c                                      ; C26Ah
    and 07Fh                                    ; C26Bh
    ld (08FC0h),a                               ; C26Dh
    ld hl,(08FE7h)                              ; C270h
    add a,l                                     ; C273h
    ld l,a                                      ; C274h
    add hl,hl                                   ; C275h
    add hl,hl                                   ; C276h
    add hl,hl                                   ; C277h
    ex de,hl                                    ; C278h
    ld a,h                                      ; C279h
    and 003h                                    ; C27Ah
    ld c,a                                      ; C27Ch
    ld a,005h                                   ; C27Dh
    sub c                                       ; C27Fh
    ld c,a                                      ; C280h
    ld a,h                                      ; C281h
    and 0FCh                                    ; C282h
    rrca                                        ; C284h
    rrca                                        ; C285h
    add a,090h                                  ; C286h
    ld h,a                                      ; C288h
    ld (08FC6h),hl                              ; C289h
    ret                                         ; C28Ch
LC28D:
    ld c,a                                      ; C28Dh
    ld a,(08FFAh)                               ; C28Eh
    or a                                        ; C291h
    jp nz,LC299                                 ; C292h
    ld a,c                                      ; C295h
    cpl                                         ; C296h
    and (hl)                                    ; C297h
    ret                                         ; C298h
LC299:
    ld a,(hl)                                   ; C299h
    or c                                        ; C29Ah
    ret                                         ; C29Bh
LC29C:
    ld a,h                                      ; C29Ch
    cp 0BEh                                     ; C29Dh
    jp nc,LC2A8                                 ; C29Fh
    add a,003h                                  ; C2A2h
    ld h,a                                      ; C2A4h
    jp LC033                                    ; C2A5h
LC2A8:
    ld h,000h                                   ; C2A8h
    ld a,l                                      ; C2AAh
    add a,00Ah                                  ; C2ABh
    ld l,a                                      ; C2ADh
    jp LC033                                    ; C2AEh
LC2B1:
    ld h,000h                                   ; C2B1h
    jp LC033                                    ; C2B3h
LC2B6:
    ld a,h                                      ; C2B6h
    cp 002h                                     ; C2B7h
    jp c,LC2C2                                  ; C2B9h
    sub 003h                                    ; C2BCh
    ld h,a                                      ; C2BEh
    jp LC033                                    ; C2BFh
LC2C2:
    ld h,0BDh                                   ; C2C2h
LC2C4:
    ld a,l                                      ; C2C4h
    cp 011h                                     ; C2C5h
    jp c,LC033                                  ; C2C7h
    sub 00Ah                                    ; C2CAh
    ld l,a                                      ; C2CCh
    jp LC033                                    ; C2CDh
LC2D0:
    ld a,l                                      ; C2D0h
    cp 0F5h                                     ; C2D1h
    jp nc,LC033                                 ; C2D3h
    add a,00Ah                                  ; C2D6h
    ld l,a                                      ; C2D8h
    jp LC033                                    ; C2D9h
LC2DC:
    call LC3F0                                  ; C2DCh
LC2DF:
    call LFCC3                                  ; C2DFh
    jp nz,LC2E8                                 ; C2E2h
LC2E5:
    inc sp                                      ; C2E5h
    inc sp                                      ; C2E6h
    ret                                         ; C2E7h
LC2E8:
    inc hl                                      ; C2E8h
    ret                                         ; C2E9h
LC2EA:
    ld l,020h                                   ; C2EAh
LC2EC:
    ld a,(0FFE1h)                               ; C2ECh
    or 003h                                     ; C2EFh
    cp 0FFh                                     ; C2F1h
    jp z,LFC7A                                  ; C2F3h
    dec l                                       ; C2F6h
    jp nz,LC2EC                                 ; C2F7h
    ld c,0FDh                                   ; C2FAh
LC2FC:
    inc c                                       ; C2FCh
    rrca                                        ; C2FDh
    jp c,LC2FC                                  ; C2FEh
    ld a,c                                      ; C301h
    rlca                                        ; C302h
    rlca                                        ; C303h
    rlca                                        ; C304h
    rlca                                        ; C305h
    ld hl,(08FEDh)                              ; C306h
    add a,l                                     ; C309h
    dec b                                       ; C30Ah
    or b                                        ; C30Bh
    ld l,a                                      ; C30Ch
    ld a,(hl)                                   ; C30Dh
    cp 081h                                     ; C30Eh
    jp nz,LFC7D                                 ; C310h
    ld a,(08FECh)                               ; C313h
    cpl                                         ; C316h
    ld (08FECh),a                               ; C317h
    ld hl,04003h                                ; C31Ah
    ld (08FF1h),hl                              ; C31Dh
    call LC0EB                                  ; C320h
    ld a,0FEh                                   ; C323h
    jp LFC7A                                    ; C325h
LC328:
    xor a                                       ; C328h
    ld (08FC1h),a                               ; C329h
    ld a,(08FF5h)                               ; C32Ch
    or a                                        ; C32Fh
    call z,LC1D8                                ; C330h
    ld a,(08FC2h)                               ; C333h
    ret                                         ; C336h

; Вектор ввода клавиши через переменную 8FE5h.
sp580ReadKey:
    push hl                                     ; C337h
    push bc                                     ; C338h
    push de                                     ; C339h
    ld hl,LFEF6                                 ; C33Ah
    push hl                                     ; C33Dh
    ld hl,(08FE5h)                              ; C33Eh
    jp (hl)                                     ; C341h
    xor a                                       ; C342h
    ld (08FF5h),a                               ; C343h
LC346:
    call LC1D8                                  ; C346h
    ld hl,001FFh                                ; C349h
LC34C:
    dec hl                                      ; C34Ch
    call LFCD9                                  ; C34Dh
    or a                                        ; C350h
    jp nz,LC328                                 ; C351h
    ld a,h                                      ; C354h
    or l                                        ; C355h
    jp nz,LC34C                                 ; C356h
    ld a,(08FF5h)                               ; C359h
    cpl                                         ; C35Ch
    ld (08FF5h),a                               ; C35Dh
    jp LC346                                    ; C360h
LC363:
    push hl                                     ; C363h
    ld hl,LFF4F                                 ; C364h
    call sp580PrintString                       ; C367h
    pop hl                                      ; C36Ah
    ret                                         ; C36Bh
LC36C:
    ld a,(0FFE1h)                               ; C36Ch
    and 002h                                    ; C36Fh
    jp z,LC36C                                  ; C371h
    jp LFCF2                                    ; C374h

; Выбрать способ чтения магнитной ленты.
sp580TapeReadSelect:
    push bc                                     ; C377h
    push de                                     ; C378h
    ld c,000h                                   ; C379h
    ld d,a                                      ; C37Bh
    ld a,(0FFE1h)                               ; C37Ch
    and 001h                                    ; C37Fh
    ld e,a                                      ; C381h
LC382:
    ld a,c                                      ; C382h
    and 07Fh                                    ; C383h
    rlca                                        ; C385h
    ld c,a                                      ; C386h
LC387:
    ld a,(0FFE1h)                               ; C387h
    cp 080h                                     ; C38Ah
    jp c,sp580CommandError                      ; C38Ch
    and 001h                                    ; C38Fh
    cp e                                        ; C391h
    jp z,LC387                                  ; C392h
    or c                                        ; C395h
    ld c,a                                      ; C396h
    call LC3C9                                  ; C397h
    ld a,(0FFE1h)                               ; C39Ah
    and 001h                                    ; C39Dh
    ld e,a                                      ; C39Fh
    ld a,d                                      ; C3A0h
    or a                                        ; C3A1h
    jp p,LC3BE                                  ; C3A2h
    ld a,c                                      ; C3A5h
    cp 0E6h                                     ; C3A6h
    jp nz,LC3B2                                 ; C3A8h
    xor a                                       ; C3ABh
    ld (08FC2h),a                               ; C3ACh
    jp LC3BC                                    ; C3AFh
LC3B2:
    cp 019h                                     ; C3B2h
    jp nz,LC382                                 ; C3B4h
    ld a,0FFh                                   ; C3B7h
    ld (08FC2h),a                               ; C3B9h
LC3BC:
    ld d,009h                                   ; C3BCh
LC3BE:
    dec d                                       ; C3BEh
    jp nz,LC382                                 ; C3BFh
    ld a,(08FC2h)                               ; C3C2h
    xor c                                       ; C3C5h
    pop de                                      ; C3C6h
    pop bc                                      ; C3C7h
    ret                                         ; C3C8h
LC3C9:
    ld a,(08FFFh)                               ; C3C9h
    ld b,a                                      ; C3CCh
    jp LC190                                    ; C3CDh
    ret                                         ; C3D0h
LC3D1:
    ld hl,(08FE1h)                              ; C3D1h
    ret                                         ; C3D4h
LC3D5:
    ld (08FE1h),hl                              ; C3D5h
    ret                                         ; C3D8h

; Контрольная сумма диапазона.
sp580ComputeChecksum:
    ld bc,00000h                                ; C3D9h
LC3DC:
    ld a,(hl)                                   ; C3DCh
    add a,c                                     ; C3DDh
    ld c,a                                      ; C3DEh
    push af                                     ; C3DFh
    call LFCC3                                  ; C3E0h
    jp z,LC2E5                                  ; C3E3h
    pop af                                      ; C3E6h
    ld a,b                                      ; C3E7h
    adc a,(hl)                                  ; C3E8h
    ld b,a                                      ; C3E9h
    call LC2DF                                  ; C3EAh
    jp LC3DC                                    ; C3EDh
LC3F0:
    call sp580KeyScan                           ; C3F0h
    cp 02Eh                                     ; C3F3h
    ret nz                                      ; C3F5h
    jp sp580CommandError                        ; C3F6h
    jp LFE9E                                    ; C3F9h
LC3FC:
    ld hl,(08FFCh)                              ; C3FCh
    ret                                         ; C3FFh

; Растры знаков, по восемь байт на знакоместо.
sp580Font:
    DB 000h,000h,000h,000h,000h,000h,000h,000h  ; C400h
    DB 038h,038h,038h,038h,000h,000h,000h,000h  ; C408h
    DB 007h,007h,007h,007h,000h,000h,000h,000h  ; C410h
    DB 03Fh,03Fh,03Fh,03Fh,000h,000h,000h,000h  ; C418h
    DB 000h,000h,000h,000h,007h,007h,007h       ; C420h

; Сравнить адреса HL и DE.
sp580CompareHLDE:
    ld a,h                                      ; C427h
    cp d                                        ; C428h
    ret nz                                      ; C429h
    ld a,l                                      ; C42Ah
    cp e                                        ; C42Bh
    ret                                         ; C42Ch
LC42D:
    ld a,(hl)                                   ; C42Dh
    ld (bc),a                                   ; C42Eh
    inc hl                                      ; C42Fh
    inc bc                                      ; C430h
    call sp580CompareHLDE                       ; C431h
    jp nz,LC42D                                 ; C434h
    ret                                         ; C437h
    jp LF818                                    ; C438h
    DB 03Fh,007h,007h,007h,007h,000h,000h,000h  ; C43Bh
    DB 000h,000h,000h,000h,000h,00Ch,00Ch,03Fh  ; C443h
    DB 02Dh,00Ch,00Ch,012h,021h,000h,000h,000h  ; C44Bh
    DB 000h,000h,000h,000h,000h,00Ch,01Eh,03Fh  ; C453h
    DB 00Ch,00Ch,00Ch,00Ch,00Ch,000h,000h,000h  ; C45Bh
    DB 000h,000h,000h,000h,000h,000h,000h,000h  ; C463h
    DB 000h,000h,000h,000h,000h,008h,00Ch,02Eh  ; C46Bh
    DB 03Fh,03Fh,02Eh,00Ch,008h,00Ch,00Ch,00Ch  ; C473h
    DB 00Ch,00Ch,03Fh,01Eh,00Ch,000h,000h,000h  ; C47Bh
    DB 000h,038h,038h,038h,038h,038h,038h,038h  ; C483h
    DB 038h,038h,038h,038h,038h,007h,007h,007h  ; C48Bh
    DB 007h,038h,038h,038h,038h,03Fh,03Fh,03Fh  ; C493h
    DB 03Fh,038h,038h,038h,038h,000h,000h,000h  ; C49Bh
    DB 000h,03Fh,03Fh,03Fh,03Fh,038h,038h,038h  ; C4A3h
    DB 038h,03Fh,03Fh,03Fh,03Fh,007h,007h,007h  ; C4ABh
    DB 007h,03Fh,03Fh,01Fh,03Fh,03Fh,03Fh,03Fh  ; C4B3h
    DB 03Fh,03Fh,03Fh,03Fh,03Fh,000h,000h,000h  ; C4BBh
    DB 000h,000h,000h,000h,000h,000h,000h,000h  ; C4C3h
    DB 000h,000h,000h,000h,000h,000h,000h,000h  ; C4CBh
    DB 000h,000h,000h,000h,000h,00Ch,00Ch,00Ch  ; C4D3h
    DB 00Ch,00Ch,00Ch,00Ch,00Ch,000h,000h,000h  ; C4DBh
    DB 03Fh,03Fh,000h,000h,000h,004h,00Ch,01Dh  ; C4E3h
    DB 03Fh,03Fh,01Dh,00Ch,004h,038h,020h,020h  ; C4EBh
    DB 027h,03Dh,005h,005h,005h,000h,000h,000h  ; C4F3h
    DB 000h,000h,000h,000h,000h,000h,000h,000h  ; C4FBh
    DB 000h,000h,000h,000h,000h,004h,004h,004h  ; C503h
    DB 004h,004h,000h,004h,000h,00Ah,00Ah,00Ah  ; C50Bh
    DB 000h,000h,000h,000h,000h,00Ah,00Ah,01Fh  ; C513h
    DB 00Ah,01Fh,00Ah,00Ah,000h,000h,011h,00Eh  ; C51Bh
    DB 00Ah,00Eh,011h,000h,000h,018h,019h,002h  ; C523h
    DB 004h,008h,013h,003h,000h,004h,00Ah,00Ah  ; C52Bh
    DB 00Ch,015h,012h,00Dh,000h,006h,006h,002h  ; C533h
    DB 004h,000h,000h,000h,000h,002h,004h,008h  ; C53Bh
    DB 008h,008h,004h,002h,000h,008h,004h,002h  ; C543h
    DB 002h,002h,004h,008h,000h,000h,004h,015h  ; C54Bh
    DB 00Eh,015h,004h,000h,000h,000h,004h,004h  ; C553h
    DB 01Fh,004h,004h,000h,000h,000h,000h,000h  ; C55Bh
    DB 00Ch,00Ch,004h,008h,000h,000h,000h,000h  ; C563h
    DB 01Fh,000h,000h,000h,000h,000h,000h,000h  ; C56Bh
    DB 000h,000h,00Ch,00Ch,000h,000h,001h,002h  ; C573h
    DB 004h,008h,010h,000h,000h,00Eh,011h,013h  ; C57Bh
    DB 015h,019h,011h,00Eh,000h,004h,00Ch,004h  ; C583h
    DB 004h,004h,004h,00Eh,000h,00Eh,011h,001h  ; C58Bh
    DB 006h,008h,010h,01Fh,000h,01Fh,001h,002h  ; C593h
    DB 006h,001h,011h,00Eh,000h,002h,006h,00Ah  ; C59Bh
    DB 012h,01Fh,002h,002h,000h,01Fh,010h,01Eh  ; C5A3h
    DB 001h,001h,011h,00Eh,000h,007h,008h,010h  ; C5ABh
    DB 01Eh,011h,011h,00Eh,000h,01Fh,001h,002h  ; C5B3h
    DB 004h,008h,008h,008h,000h,00Eh,011h,011h  ; C5BBh
    DB 00Eh,011h,011h,00Eh,000h,00Eh,011h,011h  ; C5C3h
    DB 00Fh,001h,002h,01Ch,000h,000h,00Ch,00Ch  ; C5CBh
    DB 000h,000h,00Ch,00Ch,000h,00Ch,00Ch,000h  ; C5D3h
    DB 00Ch,00Ch,004h,008h,000h,002h,004h,008h  ; C5DBh
    DB 010h,008h,004h,002h,000h,000h,000h,01Fh  ; C5E3h
    DB 000h,01Fh,000h,000h,000h,008h,004h,002h  ; C5EBh
    DB 001h,002h,004h,008h,000h,00Eh,011h,001h  ; C5F3h
    DB 002h,004h,000h,004h,000h,00Eh,011h,013h  ; C5FBh
    DB 015h,017h,010h,00Eh,000h,004h,00Ah,011h  ; C603h
    DB 011h,01Fh,011h,011h,000h,01Eh,011h,011h  ; C60Bh
    DB 01Eh,011h,011h,01Eh,000h,00Eh,011h,010h  ; C613h
    DB 010h,010h,011h,00Eh,000h,01Eh,009h,009h  ; C61Bh
    DB 009h,009h,009h,01Eh,000h,01Fh,010h,010h  ; C623h
    DB 01Eh,010h,010h,01Fh,000h,01Fh,010h,010h  ; C62Bh
    DB 01Eh,010h,010h,010h,000h,00Eh,011h,010h  ; C633h
    DB 010h,013h,011h,00Fh,000h,011h,011h,011h  ; C63Bh
    DB 01Fh,011h,011h,011h,000h,00Eh,004h,004h  ; C643h
    DB 004h,004h,004h,00Eh,000h,001h,001h,001h  ; C64Bh
    DB 001h,011h,011h,00Eh,000h,011h,012h,014h  ; C653h
    DB 018h,014h,012h,011h,000h,010h,010h,010h  ; C65Bh
    DB 010h,010h,011h,01Fh,000h,011h,01Bh,015h  ; C663h
    DB 015h,011h,011h,011h,000h,011h,011h,019h  ; C66Bh
    DB 015h,013h,011h,011h,000h,00Eh,011h,011h  ; C673h
    DB 011h,011h,011h,00Eh,000h,01Eh,011h,011h  ; C67Bh
    DB 01Eh,010h,010h,010h,000h,00Eh,011h,011h  ; C683h
    DB 011h,015h,012h,00Dh,000h,01Eh,011h,011h  ; C68Bh
    DB 01Eh,014h,012h,011h,000h,00Eh,011h,010h  ; C693h
    DB 00Eh,001h,011h,00Eh,000h,01Fh,004h,004h  ; C69Bh
    DB 004h,004h,004h,004h,000h,011h,011h,011h  ; C6A3h
    DB 011h,011h,011h,00Eh,000h,011h,011h,011h  ; C6ABh
    DB 00Ah,00Ah,004h,004h,000h,011h,011h,011h  ; C6B3h
    DB 015h,015h,015h,00Ah,000h,011h,011h,00Ah  ; C6BBh
    DB 004h,00Ah,011h,011h,000h,011h,011h,00Ah  ; C6C3h
    DB 004h,004h,004h,004h,000h,01Fh,001h,002h  ; C6CBh
    DB 00Eh,008h,010h,01Fh,000h,00Eh,008h,008h  ; C6D3h
    DB 008h,008h,008h,00Eh,000h,000h,010h,008h  ; C6DBh
    DB 004h,002h,001h,000h,000h,00Eh,002h,002h  ; C6E3h
    DB 002h,002h,002h,00Eh,000h,00Eh,011h,000h  ; C6EBh
    DB 000h,000h,000h,000h,000h,000h,000h,000h  ; C6F3h
    DB 000h,000h,000h,01Fh,000h,012h,015h,015h  ; C6FBh
    DB 01Dh,015h,015h,012h,000h,004h,00Ah,011h  ; C703h
    DB 011h,01Fh,011h,011h,000h,01Fh,010h,010h  ; C70Bh
    DB 01Eh,011h,011h,01Eh,000h,012h,012h,012h  ; C713h
    DB 012h,012h,01Fh,001h,000h,006h,00Ah,00Ah  ; C71Bh
    DB 00Ah,00Ah,01Fh,011h,000h,01Fh,010h,010h  ; C723h
    DB 01Eh,010h,010h,01Fh,000h,004h,01Fh,035h  ; C72Bh
    DB 015h,01Fh,004h,004h,000h,01Fh,011h,010h  ; C733h
    DB 010h,010h,010h,010h,000h,011h,011h,00Ah  ; C73Bh
    DB 004h,00Ah,011h,011h,000h,011h,011h,013h  ; C743h
    DB 015h,019h,011h,011h,000h,015h,011h,013h  ; C74Bh
    DB 015h,019h,011h,011h,000h,011h,012h,014h  ; C753h
    DB 018h,014h,012h,011h,000h,003h,005h,009h  ; C75Bh
    DB 009h,009h,009h,019h,000h,011h,01Bh,015h  ; C763h
    DB 015h,011h,011h,011h,000h,011h,011h,011h  ; C76Bh
    DB 01Fh,011h,011h,011h,000h,00Eh,011h,011h  ; C773h
    DB 011h,011h,011h,00Eh,000h,01Fh,011h,011h  ; C77Bh
    DB 011h,011h,011h,011h,000h,00Fh,011h,011h  ; C783h
    DB 00Fh,005h,009h,011h,000h,01Eh,011h,011h  ; C78Bh
    DB 01Eh,010h,010h,010h,000h,00Eh,011h,010h  ; C793h
    DB 010h,010h,011h,00Eh,000h,01Fh,004h,004h  ; C79Bh
    DB 004h,004h,004h,004h,000h,011h,011h,011h  ; C7A3h
    DB 00Ah,004h,008h,010h,000h,011h,015h,015h  ; C7ABh
    DB 00Eh,015h,015h,011h,000h,01Eh,011h,011h  ; C7B3h
    DB 01Eh,011h,011h,01Eh,000h,010h,010h,010h  ; C7BBh
    DB 01Eh,011h,011h,01Eh,000h,011h,011h,011h  ; C7C3h
    DB 019h,015h,015h,019h,000h,00Eh,011h,001h  ; C7CBh
    DB 006h,001h,011h,00Eh,000h,011h,015h,015h  ; C7D3h
    DB 015h,015h,015h,01Fh,000h,00Eh,011h,001h  ; C7DBh
    DB 007h,001h,011h,00Eh,000h,015h,015h,015h  ; C7E3h
    DB 015h,015h,01Fh,001h,000h,011h,011h,011h  ; C7EBh
    DB 01Fh,001h,001h,001h,000h                 ; C7F3h
LC7F8:
    DB 03Fh,03Fh,03Fh,03Fh,03Fh,03Fh,03Fh,03Fh  ; C7F8h
