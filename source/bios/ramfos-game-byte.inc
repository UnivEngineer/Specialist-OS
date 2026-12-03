; MAGIE пишет непосредственно в D400h, в частности 06h при входе в зал.
; В самостоятельном RAMFOS этот адрес лежит за нижней частью ядра.
ramfosGameByte: DB 0
    ASSERT ramfosGameByte == 0D400h
