; Переходы RAMFOS с C800h; первые 12 входят также в фиксированную таблицу F800h.
    IFDEF BIOS_RAMFOS_HIGH_PREFIX
    jp biosCompatExit
    ELSE
    jp ramfosInit                ; C800h
    ENDIF
    jp ramfosKeyWait             ; C803h
    jp ramfosTapeReadUnavailable ; C806h
    jp ramfosPrint               ; C809h
    jp ramfosDeviceNoop          ; C80Ch
    jp ramfosPrintA              ; C80Fh
    jp ramfosKeyCheck            ; C812h
    jp ramfosPrintHex            ; C815h
    jp ramfosString              ; C818h
    jp ramfosKeyScan             ; C81Bh
    jp ramfosGetCursor           ; C81Eh
    jp ramfosGetGlyph            ; C821h
    IFNDEF BIOS_RAMFOS_HIGH_PREFIX
    jp ramfosTapeReadUnavailable ; C824h
    jp ramfosDeviceNoop          ; C827h
    jp calcCS                    ; C82Ah
    jp ramfosBottomLine          ; C82Dh
    jp ramfosGetTop              ; C830h
    jp ramfosSetTop              ; C833h
    jp ramfosInput               ; C836h
    jp strToHex                  ; C839h
    jp ramfosSetCursor           ; C83Ch
    jp ramfosDeviceNoop          ; C83Fh
    jp ramfosDeviceNoop          ; C842h
    jp ramfosCancel              ; C845h
    jp beepTimer                 ; C848h
    jp ramfosSetColor            ; C84Bh
    jp ramfosClear               ; C84Eh
    jp ramfosOldBeep             ; C851h
    jp cmp_hl_de                 ; C854h
    jp ramfosDeviceNoop          ; C857h
    jp ramfosCycleTapeMode       ; C85Ah
    ENDIF
