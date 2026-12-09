# StarWars для «Специалиста»

Историческое семейство трёхмерных космических игр **StarWars**. Название подтверждается объёмным логотипом `STAR WARS` в самой игре. Здесь собраны шесть побайтно различных игровых нагрузок: две редакции игры, платформенные адаптации и копии с различным сохранённым состоянием.

Все программы загружаются с `0000h`. Код исторических игр не изменялся. Для монохромных W2 на H: выбран STD. Команда `RUN H:Space3D/StarWars/StarWar2.exe` выбирает резидентный профиль из заголовка; соседний `StarWar2.rks` использует STD по умолчанию. Цветной порт поставляется отдельно как `SW2-RF.exe`.

## Платформенные копии

| Файл | Редакция / платформа | BIOS и аппаратные адреса | Графика | Звук |
|---|---|---|---|---|
| [StarWars-std.rks](originals/StarWars-std.rks) | W1, классический STD | Monitor-совместимые `C337h/C037h`, также `C818h`; ВВ55 `FF00h–FF03h` | Монохром | Программный, ВВ55 и `C170h` |
| [StarWars-std-C800.rks](repacked/StarWars-std-C800.rks) | W1, STD с BIOS C800h | Входы `C803h/C809h`; аппаратные обращения остались STD `FF00h–FF03h` | Монохром | Программный |
| [StarWars2-std.rks](repacked/StarWars2-std.rks) | W2, STD, исходная ленточная нагрузка | Monitor-совместимый BIOS, ВВ55 `FF00h–FF03h` | Монохром | Программный |
| [StarWars2-std-germanovitsh.rks](originals/StarWars2-std-germanovitsh.rks) | W2, STD, архив Germanovitsh | То же; другое сохранённое состояние звёзд и игровых данных | Монохром | Программный |
| [StarWars2-mx.cpu](originals/StarWars2-mx.cpu) / [I80](originals/StarWars2-mx.i80) | W2, монохромный, запуск STD | ВВ55 `FFE0h–FFE3h`; Monitor-совместимые `C337h/C037h`, курсор `8FFCh` | Монохром | Программный |
| [StarWars2-ramfos.exe](repacked/StarWars2-ramfos.exe) | W2, MX + RAMFOS | Курсор `C63Eh`, печать `C809h`, setColor `C84Bh`; регистр цвета `FFF8h` | Цвет MX | Программный, собственный beep через `FFE3h` |

ВИ53 эти шесть вариантов не используют. Наличие EXE обозначает контейнер и целевую платформу, а не автоматически подтверждённую совместимость с любой версией ОС. В частности, RAMFOS-вариант нельзя напрямую считать совместимым с нынешней MXOS: `C84Bh` у MXOS — удаление файла, а `C63Eh` не является RAMFOS-переменной курсора. Вариант `std-C800` не является полноценным переносом аппаратуры на MX.

## Какие входы BIOS используются

`C800` в суффиксе обозначает таблицу входов BIOS, а не число цветов. Ожидание клавиши в ней находится по `C803h`, вывод символа — по `C809h`; старые входы тех же операций — `C337h` и `C037h`.

| Варианты | Ожидание клавиши | Вывод символа | Другие особенности |
|---|---|---|---|
| `StarWars-std-C800` | `C803h` | `C809h` | Сохраняет также старые `C438h`, `C010h`, `C170h`; строки выводятся и через `C818h`. Это смешанное использование BIOS. |
| `StarWars-std` | `C337h` | `C037h` | Строки — через `C438h` и расширенный `C818h`. |
| `StarWars2-std`, `StarWars2-std-germanovitsh`, `StarWars2-mx` | `C337h` | `C037h` | Собственный вывод строк; курсор в `8FFCh`, звук через старый `C170h`. Суффикс `-mx` сохранён у архивных файлов с адресами ВВ55 `FFE0h–FFE3h`. |
| `StarWars2-ramfos` | `C803h` | `C809h` | Таблица C800 с семантикой RAMFOS: также `C818h`, `C81Bh`, `C84Bh` и курсор `C63Eh`. |

Таким образом, кроме `std-C800`, таблицу C800 для основных операций использует также цветной RAMFOS-порт. Остальные четыре варианта используют старые входы клавиатуры/символа; W1 при этом обращается и к расширенному `C818h`.

## Исторические имена и происхождение

Имена с `2` в старых архивах ненадёжны: исторический `StarWar2.rks` содержит W1, тогда как `StarW2` — W2. Таблица связывает именно нагрузки, а не только похожие имена.

Исторический конфликт имён: `STARWARS.RKS` встречается и у вариантов «Бурана»; в одной из версий в меню написано «Звёздные войны». Поэтому имя файла само по себе не определяет игру. Таблица ниже относится к трёхмерному семейству StarWars.

Базовый путь внешнего локального архива: `D:/Projects/RetroPC/Specialist/`. Его файлы сохранены на прежних местах; в `originals` перенесены файлы этого репозитория и добавлены побайтные копии двух внешних вариантов.

| Нормализованный исторический файл в `originals` | Прежние имена той же нагрузки | Происхождение |
|---|---|---|
| [StarWars-std-C800.cpu](originals/StarWars-std-C800.cpu) | `StarW.exe`, `STARW.0.EXE`, `STARWARS_MY.RKS`, `STARWAR.rks`; также `STARWARS.RKS` в RAMFOS Games-Std | Перенесён `assets/games/StarW.exe`. Внешние совпадения: `Soft/games_my/STARWARS_MY.RKS`, `Soft/games_my_test/STARWAR.rks`, `MySoft/RAMFOS/ROM/disabled/Games-Std/STARWARS.RKS`; `OS/MXOS-master/ROM-disabled/games-std/STARW.0.EXE` и аналогичные MySoft-копии. |
| [StarWars-std.rks](originals/StarWars-std.rks) | `StarWar2.rks`, `STARWAR2.RKS`, `starwar2.rks` | Перенесён `assets/games/StarWar2.rks`. Совпадает с `Soft/games1_rks/STARWAR2.RKS`, `Soft/games_my/STARWAR2.RKS` и членом `STARWAR2.RKS` архива `specialist-mx.org/Games/games1_rks.rar`; копии есть в SD-каталогах эмуляторов. |
| [StarWars2-mx.cpu](originals/StarWars2-mx.cpu) / [I80](originals/StarWars2-mx.i80) | `STAR_W2.CPU` / `STAR_W2.I80`; нагрузка также известна как `StarW2.exe`, `STARW2.0.EXE` и `star_w2.i80` | Пара взята из `Soft/games_mx_i80`. Сырая нагрузка совпадает с архивами `specialist-mx.org/Games/games_mx_i80.rar` и `specialist-mx.org/Soft/SPMX_java.rar`, а также с копиями MXOS/RAMFOS. |
| [StarWars2-mx.rks.bin](originals/StarWars2-mx.rks.bin) | `STAR_W2.RKS` | Побайтный файл из `Soft/games_my_test`. Все 9216 байт объявленной нагрузки совпадают с I80. |
| [StarWars2-ramfos.cpu](originals/StarWars2-ramfos.cpu) | `StarW2X.exe`, `Starwar..EXE`, `Star-W2.0.EXE`, `StarW2.0.EXE`, `Starwar.i80` | Перенесён `assets/games/StarW2X.exe`. Побайтные совпадения: `Soft/Lafan/LafanG2/GameMX3/Starwar..EXE`, `Soft/Lafan/bst_mx0/Games/Gam0/Starwar..EXE`, `MySoft/RAMFOS/ROM/makeROM/Star-W2.0.EXE`; `specialist-mx.org/Soft/SPMX_java.rar :: SPMX_java/files_cpu/Starwar.i80`; также ROM-копии MXOS/RAMFOS. |
| [StarWars2-std-tape.rks.bin](originals/StarWars2-std-tape.rks.bin) | `12.rks`, внутри ленточное имя `STAR WARS` | Побайтная копия `Soft/games_rks/12.rks`, также найден в `specialist-mx.org/Games/rks_games.rar :: 12.rks`. Полный файл 10000 байт: синхропоследовательность/имя, RKS-заголовок с +778, нагрузка 9216 байт с +782, исходный хвост. Суффикс `.bin` исключает его из поиска обычных RKS. |
| [StarWars2-std-germanovitsh.rks](originals/StarWars2-std-germanovitsh.rks) | `STAR WAR 0_23FF_B8A2.rks`, `STAR WAR-2 0_23FF_B8A2.rks` | Оба члена `specialist-mx.org/Soft/germanovitsh.rar`, каталог `Games/`, побайтно одинаковы; в `originals` сохранён один экземпляр. Размер 9222 байта, исходная сумма `B8A2h` корректна. |

31.10.2026 в [исправленном RKS](repaired/StarWars2-mx.rks) изменены только два байта хвоста суммы, `00 00` → `E3 13` (`13E3h`). Заголовок и нагрузка совпадают с архивным контейнером. Суффикс `.bin` исключает архивную копию из проверки обычных RKS.

Сумма рассчитана по имеющейся архивной нагрузке. Команда `python -X utf8 scripts/games/repair-rks-checksums.py` сверяет SHA-256 исходных файлов, воспроизводит исправление хвостов и независимо проверяет суммы всех обычных RKS. Хеши и размеры записываются в `docs/games/rks-repair-001.json`.

Сценарий `scripts/games/package-starwars.py` сверяет SHA-256 исходных файлов, архивной нагрузки MX из `mx/` и исправленного MX RKS. Два готовых STD RKS публикуются из `originals/`, остальные контейнеры создаются в `repacked/`.

## Редакции игры

W1 показывает объёмный логотип и сюжет о единственном крейсере галактики, который должен уничтожить разведывательный отряд агрессора. Два W1 отличаются BIOS-вызовами, текстовым оформлением, сохранёнными переменными и временными данными.

У W2 заставка `ВЕРСИЯ 2`, `СВОБОДНЫЙ ПОИСК`, `*SYNCHROM* (C)1989`. Есть базы и истребители, сообщения о стыковке и столкновении с базой, энергия, изменение скорости, бортовой информатор и статистика эффективности. Вершины и рёбра самого логотипа W1/W2 побайтно одинаковы.

`StarWars2-mx.i80` и нагрузка `StarWars2-std.rks` отличаются ровно 12 байтами адресов ВВ55 (`FFE0h–FFE3h` против `FF00h–FF03h`). В конфигурации Emu80 для STD окно `F800h–FFFFh` отдано одному ВВ55, обе группы адресов выбирают те же четыре регистра. В Emu80 оба файла на H: проверены из NC без ключей RUN. После выбора ранга 1 и пробела стрелка вправо за 360 мс меняет байт управления 1BA1h с 0 до −2; без ввода он остаётся нулём. Кадры EXE и RKS при одинаковом вводе совпадают. Germanovitsh-вариант отличается от STD-нагрузки 416 байтами звёздного поля, указателей, переменных, флагов и сохранённых счётчиков.

RAMFOS-порт меняет цвет, BIOS и клавиши. В его справке используются `+`, `-`, пробел, `F1`, `F3`, `F2` вместо исходных `HOME`, `НРФ`, `ПВ`, `HELP`, `STOP`, `RUN`.

## Имена в образе GAMES

| Имя на диске | Файл в этом каталоге |
|---|---|
| `StarWars.rks` | [StarWars-std.rks](originals/StarWars-std.rks) |
| `SW-C800.rks` | [StarWars-std-C800.rks](repacked/StarWars-std-C800.rks) |
| `StarWar2.rks` | [StarWars2-std.rks](repacked/StarWars2-std.rks) |
| `SW2-GERM.rks` | [StarWars2-std-germanovitsh.rks](originals/StarWars2-std-germanovitsh.rks) |
| `StarWar2.exe` (STD) | [StarWars2-mx.cpu](originals/StarWars2-mx.cpu) / [I80](originals/StarWars2-mx.i80) |
| `SW2-RF.exe` | [StarWars2-ramfos.exe](repacked/StarWars2-ramfos.exe) |

Имена задаёт `assets/H-Flash-2M-Games.txt`; код и нагрузка при включении в образ не меняются.

## Воспроизведение контейнеров и проверка

Из корня репозитория:

```powershell
python -X utf8 scripts/games/package-starwars.py
python -X utf8 scripts/games/package-starwars.py --check
```

Сценарий проверяет SHA-256 эталонов, оригинальную пару CPU/I80 и три переупакованных контейнера. У `StarWars-std-C800` исходная сырая нагрузка упаковывается в RKS. У ленточного `StarWars2-std` извлекается объявленная нагрузка с +782 и создаётся обычный RKS с правильной суммой. Нагрузка RAMFOS упаковывается в EXE v2. Код и адрес загрузки сохраняются; внешние архивы для повторения не нужны.

В GAMES (Games2M) включены все шесть платформенных копий для пользовательской проверки. Короткие имена FAT 8.3 приведены в таблице ниже. MX-порт W1 не найден, поэтому `StarWars.exe` не создаётся.

Проверены структура контейнеров, контрольные суммы, SHA-256 исторических файлов и побайтная идентичность нагрузок. В исследовании 01.11.2026 CPU-модель дошла до ввода ранга и заставок всех шести вариантов; это не полная игровая/аппаратная приёмка. В W2 обнаружены исторические переходы на байт `08h` с недокументированной NOP-семантикой 8080; бинарники не исправлялись. Цвета на реальной плате, частоты звука и прохождение не проверялись. Подробные локальные материалы: `docs/games/starwar-engine-001`, `starwar-platforms-002`, `starwar-package-003`.
