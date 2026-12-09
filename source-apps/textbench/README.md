# Бенчмарк банкового вывода текста

## Автономный TextBen.com

`powershell.exe -NoProfile -File scripts/build/build-project.ps1 OS` собирает TextBen.com и его банковый TextBank.dll. Образ Games2M размещает оба в `H:\Bench\FontBen\`. Запуск из NC после перехода в этот каталог — `TextBen.com`, возврат — Enter. DLL загружается с диска запуска.

Тест измеряет прямой `mx_printChar` и пакетный MXOS_CALL_REGS PRINT_STRING_BANK из MAIN и отдельного EXEC-банка. Выводятся 32 строки по 48 печатных символов с CR/LF, включая перенос и прокрутку. Банковый PRINT_STRING_BANK переносит порции до 256 байт в буфер BIOS в MAIN. Разбиение и межбанковые переходы выполняет штатный адаптер IO/MEM.

TextBen загружает TextBank.dll в EXEC через MODULE_LOAD, вызывает MODULE_CALL для каждого прохода из 32 строк и выгружает DLL через MODULE_UNLOAD. Контекст и стек обслуживает MEM. При отсутствии файла, свободного банка или ошибке вызова показывается сообщение. Штатный AUTOEXEC ограничивает RAM-диск четырьмя банками, оставляя остальную ДОЗУ модулям.

Время ВИ53 при CLK1=2 МГц считается внутри модуля. Вызовы печати и чтение таймера входят в замер. Загрузка, вызов и выгрузка DLL проходят вне замера. После каждой строки читается счётчик, чтобы не переполнить его период. BANK обозначает отдельный исполняемый банк приложения. Проверка запуска из NC, результатов, выгрузки и возврата выполняется командой `python scripts/emu80/check-textbench.py --port 19783 --report docs/bench/module-api/text`.

## Исходники и сборка

`TextBen.asm` содержит MAIN-программу, `TextBank_dll.asm` собирает TextBank.dll, `bank-runtime.inc` вызывает его, `module-timing.inc` измеряет время, а `standalone.inc` содержит общую оболочку. `FontBank_com.asm` собирает FontBank.com для FontLab. Оба банковых компонента подключают `bank-loop.inc`.

Компоненты собирает `powershell.exe -NoProfile -File scripts/build/build-project.ps1 OS`. Образ создаёт `powershell.exe -NoProfile -File scripts/images/build-image.ps1 Games2M`.

Приложение настраивает ВИ53 через `lib/timing-pit.inc` и читает убывающий счётчик прямым `CALL io_pitRead`. Отсчёт занимает 71 такт 8080 вместе с CALL и RET в MAIN и в исполняемом банке. [Интерфейс измерительного таймера](../../sdk/asm/lib/timing.md)
