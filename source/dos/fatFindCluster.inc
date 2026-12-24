;----------------------------------------------------------------------------
; MXOS
;
; Поиск первой свободной ячейки FAT, начиная с кластера 2.
;
; вход:
;   Текущий том смонтирован, число кластеров задано в v_diskInfo.dataClusters.
;
; выход:
;   cf = 0: de и v_findCluster = номер свободной ячейки. FAT не изменяется.
;   cf = 1: a = 1. Причина в v_dosError (DOS_ERR_FULL или ошибка кэша).
;   bc, hl сохраняются. При ошибке de не содержит результата.
;----------------------------------------------------------------------------

fatFindClusterFirst:
            ld de,2

;----------------------------------------------------------------------------
; MXOS
;
; Поиск свободной ячейки FAT от указанного кластера.
;
; вход:
;   de = предпочтительный номер кластера (от 2). При выходе за верхнюю
;   границу тома поиск продолжается с кластера 2.
;
; выход:
;   cf = 0: de и v_findCluster = номер свободной ячейки. FAT не изменяется.
;   cf = 1: a = 1. Причина в v_dosError (DOS_ERR_FULL или ошибка кэша).
;   bc, hl сохраняются. При ошибке de не содержит результата.
;----------------------------------------------------------------------------

fatFindClusterAt:
            push hl
            push bc
            jp fatFindClusterCommon

;----------------------------------------------------------------------------
; MXOS
;
; Поиск следующего свободного кластера с учётом чередования чипов.
;
; вход:
;   v_findCluster = предыдущий кластер. v_diskInfo.allocationStep задаёт
;   шаг по чипам в секторах. При линейном поиске стартуем с v_findCluster+1.
;
; выход:
;   cf = 0: de и v_findCluster = номер свободной ячейки. FAT не изменяется.
;   cf = 1: a = 1. Причина в v_dosError (DOS_ERR_FULL или ошибка кэша).
;   bc, hl сохраняются. При ошибке de не содержит результата.
;----------------------------------------------------------------------------

fatFindClusterNext:
            push    hl
            push    bc
            ld hl,(v_diskInfo.allocationStep)
            ld a,h
            or l
            jp z,fatFindLinear
            ex de,hl
            ld hl,(v_diskInfo.totalSectors)
            dec hl
            call cmp_hl_de
            jp c,fatFindLinear
            ld a,(v_diskInfo.sectorsPerCluster)
            dec a
            jp nz,fatFindLinear

            ; Индекс от начала данных. После последнего чипа переходим
            ; на следующий адрес. Если на чипе 0 он занят метаданными,
            ; пробуем тот же адрес чипа 1, не повторяя поиск с начала FAT.
            ld hl,(v_findCluster)
            dec hl
            dec hl
            add hl,de
            jp c,fatFindLinear
            ex de,hl
            ld hl,(v_diskInfo.dataClusters)
            dec hl
            call cmp_hl_de
            jp nc,fatFindPreferred
fatFindWrapChip:
            ld hl,(v_diskInfo.totalSectors)
            ex de,hl
            inc hl
            call sub_hl_de
            jp nc,fatFindWrapped
            ex de,hl
            ld hl,(v_diskInfo.allocationStep)
            add hl,de
            jp nc,fatFindLinear
fatFindWrapped:
            ex de,hl
            ld hl,(v_diskInfo.dataClusters)
            dec hl
            call cmp_hl_de
            jp c,fatFindLinear
fatFindPreferred:
            inc de
            inc de
            call fatFindProbe
            jp c,fatFindClusterReturnError
            jp z,fatFindClusterOk
            ; Занятый адрес — только промах подсказки. Ищем рядом с
            ; хвостом цепочки, а не с начала заполненного соседнего чипа.
fatFindLinear:
            ld      hl, (v_findCluster)
            inc     hl
            ex      de, hl

fatFindClusterCommon:
            ld      hl, (v_diskInfo.dataClusters)
            ld      b, h
            ld      c, l
            ld a,b
            or c
            jp z,fatFindClusterFailed
fatFindClusterLoop:
            ld hl,(v_diskInfo.dataClusters)
            inc hl
            call sub_hl_de             ; сколько ячеек за кандидатом
            jp nc,fatFindCandidate
fatFindWrap:
            ld de,2
            ld hl,(v_diskInfo.dataClusters)
fatFindCandidate:
            ; В хвосте тома проверяем границу на каждой записи. В остальной
            ; FAT16 можно просмотреть до 64 ячеек за одно обращение к кэшу:
            ; минимальный сектор 128 байт, все размеры кратны ему.
            ld a,h
            or a
            jp z,fatFindOne
    IFDEF BANKED_DOS_BUILD
            ld a,(v_fat12)
            or a
            jp nz,fatFindOne
    ELSE
            xor a
    ENDIF
            push de
            call getFatCellAddress     ; A=0, без модификации
            pop de
            jp c,fatFindClusterReturnError
; 25 байт. Занятая ячейка — 93 такта, на границе группы 103 плюс
; следующий запрос кэша. Два чтения RAM на ячейку, без портов.
fatFindCached:
            ld a,(hl)
            inc hl
            or (hl)
            inc hl
            ex de,hl
            jp z,fatFindClusterOk
            ex de,hl
            inc de
            dec bc
            ld a,b
            or c
            jp z,fatFindClusterFailed
            ld a,e
            and 63
            jp nz,fatFindCached
            jp fatFindClusterLoop
fatFindOne:
            call fatFindProbe
            jp c,fatFindClusterReturnError
            jp z,fatFindClusterOk
            ex de,hl
            inc de
            dec bc
            ld a,b
            or c
            jp nz,fatFindClusterLoop
fatFindClusterFailed:
            ld a,DOS_ERR_FULL
            call dosSetError
fatFindClusterReturnError:
            pop     bc
            pop     hl
            ld      a, 1
            scf
            ret
fatFindClusterOk:
            ld      (v_findCluster), hl
            ex      de, hl
            pop     bc
            pop     hl
            or      a
            ret

; Проверка одной ячейки FAT12/16 по номеру DE.
; На выходе HL — номер, при CF=0 DE — значение и Z означает свободную
; ячейку. При CF=1 ошибка кэша. BC сохранён, AF рабочие.
fatFindProbe:
            ld h,d
            ld l,e
            call fatReadCluster
            ret c
            ld a,d
            or e
            ret
