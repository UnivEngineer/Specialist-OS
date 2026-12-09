; Запись в соседние временные файлы. У пары I80/CPU обе части закрываются
; до замены имён. До завершения замены прежние файлы сохраняются как BAK.
    STRUCT SAVE_ITEM
name        BLOCK 11
tmp         BLOCK 11
bak         BLOCK 11
oldAttr     BLOCK 1
staged      BLOCK 1
backed      BLOCK 1
published   BLOCK 1
unprotected BLOCK 1
    ENDS
    STRUCT SAVE_WORK
body        SAVE_ITEM
desc        SAVE_ITEM
current     BLOCK 2
dir         BLOCK 2
savedDir    BLOCK 2
savedDrive  BLOCK 1
drive       BLOCK 1
entered     BLOCK 1
sequence    BLOCK 1
error       BLOCK 1
    ENDS

;----------------------------------------------------------------------------
; MXOS
;
; Выполнить замену одного файла или пары I80/CPU в целевом каталоге.
;
; вход:
;   Открыт work.inputHandle, проверены work.header, bodySize, bodyOffset и targetPath.
;   Рабочие флаги обнулены.
;
; выход:
;   CF=0 после закрытия и публикации всех файлов. При CF=1 и HL=1 выведена диагностика или
;   отмена. Рабочие регистры изменены.
;----------------------------------------------------------------------------

saveTransaction:
    call selectCallerDrive
    jp c,saveFailed
    ld hl,(work.targetPath)
    ld a,(work.outputKind)
    cp 3
    jp nz,.prepare
    call cpuMakePairPaths
    jp c,saveFailed
    ex de,hl                    ; первая запись — тело I80
.prepare:
    ld de,work.txn.body.name
    MXOS_CALL_REGS MXOS_DOS_FILE_NAME_PREPARE
    jp c,saveFailed
    ld a,(work.txn.body.name)
    cp ' '
    jp z,saveFailed
    ld a,DIR_OP_RESOLVED
    MXOS_CALL_REGS MXOS_DOS_DIRECTORY
    jp c,saveFailed
    ex de,hl
    ld (work.txn.dir),hl
    ld e,0
    MXOS_CALL_REGS MXOS_DOS_FILE_GET_SET_DRIVE
    ld (work.txn.drive),a
    ld a,DIR_OP_GET
    MXOS_CALL_REGS MXOS_DOS_DIRECTORY
    jp c,saveFailed
    ex de,hl
    ld (work.txn.savedDir),hl
    ld a,1
    ld (work.txn.entered),a
    call saveSelect
    jp c,saveFailed
    ld hl,work.txn.body
    call saveInspect
    jp c,saveFailed
    ld a,(work.outputKind)
    cp 3
    jp nz,.checked
    ld hl,work.txn.body.name
    ld de,work.txn.desc.name
    ld b,8
    call saveCopy
    ex de,hl
    ld (hl),'C'
    inc hl
    ld (hl),'P'
    inc hl
    ld (hl),'U'
    ld hl,work.txn.desc
    call saveInspect
    jp c,saveFailed
.checked:
    ld a,(work.txn.body.oldAttr)
    cp 0FFh
    jp nz,.confirm
    ld a,(work.outputKind)
    cp 3
    jp nz,.ready
    ld a,(work.txn.desc.oldAttr)
    inc a
    jp z,.ready
.confirm:
    ld a,(work.overwrite)
    or a
    jp nz,.ready
    ld hl,overwritePrompt
    call mon2_printStringOld
    call mon2_getchOld
    MXOS_CALL_REGS MXOS_BIOS_UPPERCASE
    push af
    ld c,10
    call mon2_printCharOld
    pop af
    cp 'Y'
    jp nz,saveCancelled
.ready:
    ld a,(work.batch)
    or a
    jp nz,.saving
    call wizardAttributes
    jp c,saveCancelled
.saving:
    ld hl,savingText
    call mon2_printStringOld
    ld hl,(work.targetPath)
    call FONT_ENGINE_RAWZ
    ld c,10
    call mon2_printCharOld
    ld hl,(work.bodyOffset)
    call seekInput
    jp c,saveFailed
    call relocStartPatch
    jp c,saveFailed
    ld hl,work.txn.body
    call saveStage
    jp c,saveFailed
    ld a,(work.outputKind)
    cp 3
    jp z,.body
    call writeHeader
    jp c,saveWriteFailed
.body:
    ld hl,(work.bodySize)
    ld (work.remaining),hl
.copy:
    call relocBodyBlock
    jp c,saveWriteFailed
    ld de,work.buffer
    call writeOutput
    jp c,saveWriteFailed
    ld hl,(work.remaining)
    ld a,h
    or l
    jp nz,.copy
    ld a,(work.reloc.keep)
    or a
    jp z,.regularTail
    call relocWriteTable
    jp c,saveWriteFailed
    jp .close
.regularTail:
    ld a,(work.outputKind)
    cp 3
    jp z,.close
    cp 1
    jp nz,.monitor
    ld de,work.bodySum
    ld bc,2
    jp .append
.monitor:
    ld a,(work.monitorTailBytes)
    or a
    jp z,.close
    ld b,0
    ld c,a
    ld de,work.monitorTail
.append:
    call writeOutput
    jp c,saveWriteFailed
.close:
    call closeOutput
    jp c,saveFailed
    ld a,(work.outputKind)
    cp 3
    jp nz,.commit
    ld hl,work.txn.desc
    call saveStage
    jp c,saveFailed
    call cpuWriteDescriptor
    jp c,saveWriteFailed
    call closeOutput
    jp c,saveFailed
.commit:
    call closeInput
    jp c,saveFailed
    call saveSelect
    jp c,saveFailed
    ld hl,work.txn.body
    call savePublish
    jp c,saveFailed
    ld a,(work.outputKind)
    cp 3
    jp nz,.discard
    ld hl,work.txn.desc
    call savePublish
    jp c,saveFailed
.discard:
    ld hl,work.txn.body
    call saveDropBackup
    jp c,saveNeedsHelp
    ld hl,work.txn.desc
    call saveDropBackup
    jp c,saveNeedsHelp
    call saveRestore
    ret nc
    jp saveNeedsHelp

;----------------------------------------------------------------------------
; MXOS
;
; Сделать каталог назначения текущим для операций с короткими именами.
;
; вход:
;   work.txn.drive и dir задают ранее разрешённые диск и каталог.
;
; выход:
;   CF и A содержат результат DOS. AF, DE и HL рабочие.
;----------------------------------------------------------------------------

saveSelect:
    ld a,(work.txn.drive)
    MXOS_CALL_REGS MXOS_DOS_FILE_SELECT_DRIVE
    ret c
    ld hl,(work.txn.dir)
    ex de,hl
    ld a,DIR_OP_SET
    MXOS_CALL_REGS MXOS_DOS_DIRECTORY
    ret

;----------------------------------------------------------------------------
; MXOS
;
; Восстановить текущий каталог целевого диска и ранее выбранный диск.
;
; вход:
;   Сохранён savedDrive, при entered также известны drive и savedDir.
;
; выход:
;   CF и A содержат результат DOS. AF, DE и HL рабочие.
;----------------------------------------------------------------------------

saveRestore:
    ld a,(work.txn.entered)
    or a
    jp z,.drive
    ld a,(work.txn.drive)
    MXOS_CALL_REGS MXOS_DOS_FILE_SELECT_DRIVE
    ret c
    ld hl,(work.txn.savedDir)
    ex de,hl
    ld a,DIR_OP_SET
    MXOS_CALL_REGS MXOS_DOS_DIRECTORY
    ret c
.drive:
;----------------------------------------------------------------------------
; MXOS
;
; Выбрать диск, с которого пользователь вызвал MKEXE.
;
; вход:
;   work.txn.savedDrive сохранён до открытия исходника или дескриптора CPU.
;
; выход:
;   CF и A содержат результат DOS. Относительные пути используют текущий каталог
;   этого диска. Регистры рабочие.
;----------------------------------------------------------------------------

selectCallerDrive:
    ld a,(work.txn.savedDrive)
    MXOS_CALL_REGS MXOS_DOS_FILE_SELECT_DRIVE
    ret

;----------------------------------------------------------------------------
; MXOS
;
; Получить атрибуты до предложения замены и исключить запись поверх каталога.
;
; вход:
;   HL указывает на SAVE_ITEM с именем 8.3 в активном каталоге назначения.
;
; выход:
;   CF=0, oldAttr содержит атрибуты или FFh для отсутствующей записи. При CF=1 файловая
;   операция запрещена. Регистры рабочие.
;----------------------------------------------------------------------------

saveInspect:
    ld (work.txn.current),hl
    ld c,0
    MXOS_CALL_REGS MXOS_DOS_FILE_GET_SET_ATTR
    jp nc,.found
    cp DOS_ERR_NOT_FOUND
    jp nz,invalid
    ld a,0FFh
    jp .store
.found:
    ld b,a
    and 018h                   ; каталог или метка
    jp nz,invalid
    ld a,b
.store:
    push af
    ld a,SAVE_ITEM.oldAttr
    call saveField
    pop af
    ld (hl),a
    or a
    ret

;----------------------------------------------------------------------------
; MXOS
;
; Вычислить адрес поля текущей записи.
;
; вход:
;   A = смещение поля SAVE_ITEM, work.txn.current указывает на запись.
;
; выход:
;   HL = адрес поля, DE = смещение. BC и A сохранены, флаги рабочие.
;----------------------------------------------------------------------------

saveField:
    ld e,a
    ld d,0
    ld hl,(work.txn.current)
    add hl,de
    ret

;----------------------------------------------------------------------------
; MXOS
;
; Скопировать короткую последовательность байтов вперёд.
;
; вход:
;   HL = источник, DE = назначение, B = число от 1 до 255.
;
; выход:
;   HL и DE указывают за последним байтом, B=0. AF рабочий, C сохранён.
;----------------------------------------------------------------------------

saveCopy:
    ld a,(hl)
    ld (de),a
    inc hl
    inc de
    dec b
    jp nz,saveCopy
    ret

;----------------------------------------------------------------------------
; MXOS
;
; Открыть временный выходной файл с отдельным именем, свободным в каталоге.
;
; вход:
;   HL = запись SAVE_ITEM. Каталог назначения разрешён, handle предыдущего результата закрыт.
;
; выход:
;   При CF=0 заполнены tmp, bak и work.outputHandle, установлен staged. При CF=1 файл не
;   создан. Регистры рабочие.
;----------------------------------------------------------------------------

saveStage:
    ld (work.txn.current),hl
    call saveSelect
    ret c
.pick:
    ld a,(work.txn.sequence)
    inc a
    jp z,invalid
    ld (work.txn.sequence),a
    ld a,SAVE_ITEM.tmp
    call saveField
    ex de,hl
    ld hl,stageName
    ld b,11
    call saveCopy
    ld a,SAVE_ITEM.tmp+6
    call saveField
    ld a,(work.txn.sequence)
    rrca
    rrca
    rrca
    rrca
    call saveNibble
    ld (hl),a
    inc hl
    ld a,(work.txn.sequence)
    call saveNibble
    ld (hl),a
    ld a,SAVE_ITEM.bak
    call saveField
    push hl
    ld a,SAVE_ITEM.tmp
    call saveField
    pop de
    ld b,8
    call saveCopy
    ld hl,bakExtension
    ld b,3
    call saveCopy
    ld a,SAVE_ITEM.tmp
    call saveVacant
    ret c
    jp z,.pick
    ld a,SAVE_ITEM.bak
    call saveVacant
    ret c
    jp z,.pick
    ld hl,work.outputHandle
    ld b,FILE_HANDLE
    call clearBytes
    ld a,SAVE_ITEM.tmp
    call saveField
    ld de,work.outputHandle
    ld b,11
    call saveCopy
    ld a,(work.txn.drive)
    ld (work.outputHandle+FH_DRIVE),a
    ld hl,(work.txn.dir)
    ld (work.outputHandle+FH_SEEK),hl
    ld a,FILE_MODE_CREATE|FILE_MODE_WRITE
    ld (work.outputHandle+FH_MODE),a
    ld hl,work.outputHandle
    ld a,FILE_OP_OPEN_AT
    call fileHandle
    jp c,saveStageError
    ld a,SAVE_ITEM.staged
    call saveField
    ld (hl),1
    or a
    ret

;----------------------------------------------------------------------------
; MXOS
;
; Запомнить код ошибки создания временного файла.
;
; вход:
;   CF=1, A = код DOS после FILE_OP_OPEN_AT.
;
; выход:
;   Сохранён код для диагностики, регистры и флаги сохранены.
;----------------------------------------------------------------------------

saveStageError:
    ld (work.txn.error),a
    ret

;----------------------------------------------------------------------------
; MXOS
;
; Получить шестнадцатеричную цифру имени временного файла.
;
; вход:
;   A = байт, используется младшая тетрада.
;
; выход:
;   A = символ 0–9 или A–F, флаги рабочие. Остальные регистры сохранены.
;----------------------------------------------------------------------------

saveNibble:
    and 15
    add a,'0'
    cp '9'+1
    ret c
    add a,'A'-'9'-1
    ret

;----------------------------------------------------------------------------
; MXOS
;
; Проверить свободное имя в каталоге назначения.
;
; вход:
;   A = смещение tmp или bak активной записи SAVE_ITEM.
;
; выход:
;   NC и NZ означают свободное имя, NC и Z — занятое. CF=1 при ошибке поиска. Регистры
;   рабочие.
;----------------------------------------------------------------------------

saveVacant:
    call saveField
    push hl
    GET_DE work.txn.current
    ld b,11
.compare:
    ld a,(de)
    xor (hl)
    and 0DFh
    jp nz,.lookup
    inc hl
    inc de
    dec b
    jp nz,.compare
    pop hl
    xor a
    ret
.lookup:
    pop hl
    ld c,0
    MXOS_CALL_REGS MXOS_DOS_FILE_GET_SET_ATTR
    jp c,.missing
    xor a
    ret
.missing:
    cp DOS_ERR_NOT_FOUND
    jp nz,invalid
    ld a,1
    or a
    ret

;----------------------------------------------------------------------------
; MXOS
;
; Переименовать старую запись в резервную, установить новую и её атрибуты.
;
; вход:
;   HL = SAVE_ITEM, временный файл успешно записан и закрыт. Активен каталог назначения.
;
; выход:
;   При CF=0 результат опубликован. При CF=1 состояние staged, backed, unprotected и
;   published определяет шаги отката. Регистры рабочие.
;----------------------------------------------------------------------------

savePublish:
    ld (work.txn.current),hl
    ld a,SAVE_ITEM.oldAttr
    call saveField
    ld a,(hl)
    inc a
    jp z,.install
    ld a,(hl)
    and 5
    jp z,.backup
    ld a,(hl)
    and 0FAh
    ld b,a
    ld c,1
    ld hl,(work.txn.current)
    MXOS_CALL_REGS MXOS_DOS_FILE_GET_SET_ATTR
    ret c
    ld a,SAVE_ITEM.unprotected
    call saveField
    ld (hl),1
.backup:
    ld a,SAVE_ITEM.bak
    call saveField
    ex de,hl
    ld hl,(work.txn.current)
    MXOS_CALL_REGS MXOS_DOS_FILE_RENAME
    ret c
    ld a,SAVE_ITEM.backed
    call saveField
    ld (hl),1
.install:
    ld a,SAVE_ITEM.tmp
    call saveField
    GET_DE work.txn.current
    MXOS_CALL_REGS MXOS_DOS_FILE_RENAME
    ret c
    ld a,SAVE_ITEM.staged
    call saveField
    ld (hl),0
    ld a,SAVE_ITEM.published
    call saveField
    ld (hl),1
    ld a,SAVE_ITEM.oldAttr
    call saveField
    ld a,(hl)
    cp 0FFh
    jp nz,.attrs
    ld a,020h
.attrs:
    ld b,a
    ld a,(work.wizard.attr)
    cp 0FFh
    jp z,.apply
    ld c,a
    ld a,b
    and 0FAh
    or c
    ld b,a
.apply:
    ld hl,(work.txn.current)
    ld c,1
    MXOS_CALL_REGS MXOS_DOS_FILE_GET_SET_ATTR
    ret

;----------------------------------------------------------------------------
; MXOS
;
; Освободить место прежней копии после публикации всей группы.
;
; вход:
;   HL = SAVE_ITEM, назначения уже опубликованы.
;
; выход:
;   CF=1 при ошибке удаления резервной записи, при CF=0 резерв отсутствует. Регистры рабочие.
;----------------------------------------------------------------------------

saveDropBackup:
    ld (work.txn.current),hl
    ld a,SAVE_ITEM.backed
    call saveField
    ld a,(hl)
    or a
    ret z
    ld a,SAVE_ITEM.bak
    call saveField
    MXOS_CALL_REGS MXOS_DOS_FILE_DELETE
    ret

;----------------------------------------------------------------------------
; MXOS
;
; Отменить выполненные операции над одной частью результата.
;
; вход:
;   HL = SAVE_ITEM, её флаги указывают завершённые операции. Активен каталог назначения.
;
; выход:
;   При CF=0 восстановлены прежние имя и атрибуты, временный файл удалён. При CF=1 требуется
;   восстановление с носителя. Регистры рабочие.
;----------------------------------------------------------------------------

saveUndo:
    ld (work.txn.current),hl
    ld a,SAVE_ITEM.published
    call saveField
    ld a,(hl)
    or a
    jp z,.restore
    ld hl,(work.txn.current)
    ld bc,1                    ; снять защиту со своей новой копии перед откатом
    MXOS_CALL_REGS MXOS_DOS_FILE_GET_SET_ATTR
    ret c
    ld hl,(work.txn.current)
    MXOS_CALL_REGS MXOS_DOS_FILE_DELETE
    ret c
.restore:
    ld a,SAVE_ITEM.backed
    call saveField
    ld a,(hl)
    or a
    jp z,.oldAttributes
    ld a,SAVE_ITEM.bak
    call saveField
    GET_DE work.txn.current
    MXOS_CALL_REGS MXOS_DOS_FILE_RENAME
    ret c
.oldAttributes:
    ld a,SAVE_ITEM.unprotected
    call saveField
    ld a,(hl)
    or a
    jp z,.temp
    ld a,SAVE_ITEM.oldAttr
    call saveField
    ld b,(hl)
    ld c,1
    ld hl,(work.txn.current)
    MXOS_CALL_REGS MXOS_DOS_FILE_GET_SET_ATTR
    ret c
.temp:
    ld a,SAVE_ITEM.staged
    call saveField
    ld a,(hl)
    or a
    ret z
    ld a,SAVE_ITEM.tmp
    call saveField
    MXOS_CALL_REGS MXOS_DOS_FILE_DELETE
    ret

;----------------------------------------------------------------------------
; MXOS
;
; Закрыть частично записанный файл и передать управление общему откату.
;
; вход:
;   A = ошибка записи, открыт временный work.outputHandle.
;
; выход:
;   Общий выход saveReport возвращает CF=1 и HL=1. Регистры рабочие.
;----------------------------------------------------------------------------

saveWriteFailed:
    ld (work.txn.error),a
    call closeOutput
;----------------------------------------------------------------------------
; MXOS
;
; Откатить изменения в обратном порядке и вывести диагностику.
;
; вход:
;   Флаги SAVE_ITEM отражают выполненные переименования, вход мог быть закрыт.
;
; выход:
;   CF=1, HL=1. При ошибке отката выведена подсказка о резервных файлах. Регистры рабочие.
;----------------------------------------------------------------------------

saveFailed:
    ld a,(work.inputHandle+FH_STATE)
    or a
    call nz,closeInput
    ld a,(work.txn.entered)
    or a
    jp z,.message
    call saveSelect
    jp c,saveNeedsHelp
    ld hl,work.txn.desc
    call saveUndo
    jp c,saveNeedsHelp
    ld hl,work.txn.body
    call saveUndo
    jp c,saveNeedsHelp
.message:
    ld a,(work.txn.error)
    ld hl,saveDirectoryFull
    cp DOS_ERR_DIR_FULL
    jp z,saveReport
    ld hl,saveDiskFull
    cp DOS_ERR_FULL
    jp z,saveReport
    ld hl,saveErrorText
    jp saveReport
;----------------------------------------------------------------------------
; MXOS
;
; Сообщить имена, по которым можно найти прежние данные после ошибки отката.
;
; вход:
;   Параметров нет. Файловые операции не завершились.
;
; выход:
;   Общий выход saveReport возвращает CF=1 и HL=1. Регистры рабочие.
;----------------------------------------------------------------------------

saveNeedsHelp:
    ld hl,recoveryText
    jp saveReport
;----------------------------------------------------------------------------
; MXOS
;
; Закрыть источник после отрицательного ответа или Escape.
;
; вход:
;   Открыт work.inputHandle, запись результата ещё не началась.
;
; выход:
;   Общий выход saveReport возвращает CF=1 и HL=1. Регистры рабочие.
;----------------------------------------------------------------------------

saveCancelled:
    call closeInput
    ld hl,cancelText
;----------------------------------------------------------------------------
; MXOS
;
; Восстановить каталог, напечатать сообщение и вернуть статус отказа.
;
; вход:
;   HL указывает на нуль-терминированную строку.
;
; выход:
;   CF=1, HL=1. Каталог и диск восстановлены, если это удалось DOS. Регистры рабочие.
;----------------------------------------------------------------------------

saveReport:
    push hl
    call saveRestore
    pop hl
    call mon2_printStringOld
    ld hl,1
    scf
    ret

stageName:      DB "MKEX0000TMP"
bakExtension:   DB "BAK"
savingText:     DB "Saving ",0
saveErrorText:  DB "Cannot save file. Check path, attributes and free space.",10,0
saveDirectoryFull: DB "Target directory is full. A temporary name is required.",10,0
saveDiskFull:      DB "Target disk is full.",10,0
recoveryText:   DB "Disk error: check MKEX*.BAK and MKEX*.TMP in target directory.",10,0
cancelText:     DB "Cancelled.",10,0

