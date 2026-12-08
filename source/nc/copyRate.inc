;----------------------------------------------------------------------------
; MXOS
; Начать интервал измерения при старте COPY/MOVE, пропуске файла, подготовке
; дерева или выходе из вопроса о замене.
; вход:
;   vars.fileJob содержит последний ответ FILEOPS. ncProgressTimer установлен
;   только при захваченном TIMER_CLOCK.
; выход:
;   Запомнены счётчик пропусков, позиция в байтах и, при наличии часов,
;   отметка времени. AF и HL разрушены, BC и DE сохранены.
;----------------------------------------------------------------------------
ncRateReset:
    ld a,(vars.fileJob.skipSerial)
    ld (ncRateSkip),a
    ld hl,(vars.fileJob.bytes)
    ld (ncRatePosition),hl
    ld a,(ncProgressTimer)
    or a
    ret z
    call ncProgressReadClock
    ld (ncRateClock),hl
    ret

;----------------------------------------------------------------------------
; MXOS
; Разместить путь и скорость в одной строке после открытия или смены фазы.
; вход:
;   vars.fileJob содержит текущую фазу и тип операции, ncFontWidth — ширину знака.
; выход:
;   ncProgressPathChars — ширина пути в знаках, ncRateX — начало правого поля
;   в полупикселях или ноль. AF, BC, DE, HL и флаги рабочие.
;----------------------------------------------------------------------------
NC_RATE_CHARS = 11              ; До "255.9 KiB/s".
ncRateLayout:
    ld hl,240
    call ncProgressFieldWidth
    ld a,b
    ld (ncProgressPathChars),a
    xor a
    ld (ncRateX),a
    ld a,(vars.fileJob.phase)
    or a                        ; COPY = 0, включая перенос между дисками.
    ret nz
    ld a,(vars.fileJob.mode)
    cp FILEOPS_MOVE
    jp nz,ncRateReserve
    ld hl,vars.copyRequest.sourceDrive
    ld a,(hl)
    inc hl
    cp (hl)
    ret z
ncRateReserve:
    ld a,b
    sub NC_RATE_CHARS+1         ; Между путём и скоростью одно знакоместо.
    ld (ncProgressPathChars),a
    inc a
    call ncTextAdvance
    add a,36                    ; Левый край строки в полупикселях.
    ld (ncRateX),a
    ld hl,0FFFEh                ; Первое значение после очистки окна.
    ld (ncRateLast),hl
    ret

;----------------------------------------------------------------------------
; MXOS
; Вывести текущую скорость переноса с одним знаком после точки.
; вход:
;   Окно открыто. ncRateClock и ncRatePosition относятся к началу интервала.
; выход:
;   Поле выровнено вправо. При отсутствии часов или коротком интервале выведен
;   прочерк. Обновлены отметки. AF, BC, DE, HL и флаги рабочие.
;----------------------------------------------------------------------------
ncRateDraw:
    ld a,(ncRateX)
    or a
    ret z
ncRateMeasure:
    ld a,(ncProgressTimer)
    or a
    jp z,ncRateUnknown
    call ncProgressReadClock
    ex de,hl
    ld hl,(ncRateClock)
    push de
    call ncProgressSubtract     ; Убывающий счётчик ВИ53, по модулю 65536.
    ex (sp),hl
    ld (ncRateClock),hl
    ld hl,(ncRatePosition)
    ex de,hl
    ld hl,(vars.fileJob.bytes)
    ld (ncRatePosition),hl
    call ncProgressSubtract     ; Интервал экрана при 2 МГц переносит <64 КиБ.
    pop de                      ; HL = записанные байты, DE = тики по 128 мкс.
    push hl
    ld hl,1953
    call mon2_cmp_hl_de
    pop hl
    jp nc,ncRateUnknown
    ; Десятые КиБ/с = байты * 76,293945 / тики. Берём 76,25 (-0,058%).
    ; Масштабируем оба операнда, чтобы произведение помещалось в слово.
ncRateScale:
    ld a,h
    cp 3
    jp c,ncRateScaled
    call ncMath.div_hl_2
    ex de,hl
    call ncMath.div_hl_2
    ex de,hl
    jp ncRateScale
ncRateScaled:
    push de
    push hl
    call ncMath.div_hl_2
    call ncMath.div_hl_2
    ex (sp),hl
    ld de,76
    call ncMath.mul_hl_de
    pop de
    add hl,de
    pop de
    call ncMath.div_hl_de
    jp ncRateChanged
ncRateUnknown:
    ld hl,0FFFFh
ncRateChanged:
    ex de,hl
    ld hl,(ncRateLast)
    call mon2_cmp_hl_de
    ret z                       ; Текст уже на экране.
    ex de,hl
    ld (ncRateLast),hl
    push hl
    call ncProgressTextBegin
    pop hl
    ld a,h
    cp 0FFh
    ld a,'-'
    jp z,ncRateAppend
    ld de,10
    call ncMath.div_hl_de
    push de
    ex de,hl
    call ncProgressAppendWord
    ld a,'.'
    call ncProgressAppendChar
    pop de
    ld a,e
    add a,'0'
ncRateAppend:
    call ncProgressAppendChar
    ld hl,ncRateUnit
    call ncProgressAppend
    ld a,30
    call uiModalBodyY
    ld a,(ncRateX)
    ld h,a
    ld l,e
    call mx_setCursorPos
    ld hl,vars.displayPath
    ld b,NC_RATE_CHARS
    jp ncPrintRightField

ncRateUnit:          DB " KiB/s",0
ncRateClock:         DW 0
ncRatePosition:      DW 0
ncRateLast:          DW 0
ncRateSkip:          DB 0
ncRateX:             DB 0
ncProgressPathChars: DB 0
