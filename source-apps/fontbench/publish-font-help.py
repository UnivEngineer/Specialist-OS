
"""Обновить таблицы в C:\\FONTS\\README.TXT из текущих результатов FontBen."""

from pathlib import Path
import re


ROOT = Path(__file__).resolve().parents[2]
RESULTS = ROOT / 'source-apps/fontbench/RESULTS.MD'
HELP = ROOT / 'assets/system-rom/fonts/README.TXT'
ORDINARY_ENGINES = (
    '6x8/Rotate', '6x8/Fast', '6x8/Packed',
    '8x8/Rotate', '8x8/Fast', '8x8/Packed',
    '4x8/Fast', '4x8/Packed', '4x8/Compact',
)
KOI7_ENGINES = ('6x8/RotateK7', '6x8/PackedK7', '6x8/HybridK7', '6x8/FastK7')
PHASE_ENGINES = ('8x8/Rotate', '8x8/Fast', '8x8/Packed')


def rows_in_section(text, heading):
    section = text.split(f'\n## {heading}\n', 1)[1].split('\n## ', 1)[0]
    started = False
    for line in section.splitlines():
        if line.startswith('| `'):
            started = True
            yield [cell.strip().strip('`') for cell in line.split('|')[1:-1]]
        elif started:
            break


def main_time(cell):
    if not re.fullmatch(r'\d+,\d{3}', cell):
        raise ValueError(f'Некорректное время FontBen: {cell}')
    return cell


def main():
    results = RESULTS.read_text(encoding='utf-8')
    ordinary = {name: tuple(map(main_time, (string_z, raw_lim)))
                for name, string_z, raw_lim in rows_in_section(results, 'Время на корпус в MAIN')}
    koi7 = {name: tuple(map(main_time, (string_z, raw_lim)))
            for name, _, _, string_z, _, raw_lim in rows_in_section(results, 'Движки с ядром KOI-7R')}
    phases = {name: tuple(map(main_time, times))
              for name, *times in rows_in_section(results, '8×8 при явном позиционировании')}
    # Обновляем значения на месте, сохраняя порядок таблиц и редакторский текст.
    text = HELP.read_bytes().decode('koi8-r')
    heading = re.search(r'(?<=[\r\n])Замеры FontBen[^\r\n]*', text)
    if not heading:
        raise ValueError('В справке отсутствует раздел замеров FontBen')
    start = heading.end()
    end = text.index('Файлы и импорт', start)
    updated = text[start:end]
    for engines, readings in ((ORDINARY_ENGINES, ordinary), (KOI7_ENGINES, koi7),
                              (PHASE_ENGINES, phases)):
        for name in engines:
            times = readings[name]
            pattern = r'(?<=[\r\n])' + re.escape(name) + (r'( +\d+,\d{3})' * len(times)) + r'(?=[\r\n])'
            def replace(match):
                return name + ''.join(t.rjust(len(field)) for t, field in zip(times, match.groups()))
            updated, count = re.subn(pattern, replace, updated)
            if count != 1:
                raise ValueError(f'Строка {name}, значений {len(times)}, совпадений {count}')
    updated = text[:start] + updated + text[end:]
    HELP.write_bytes(updated.encode('koi8-r'))


if __name__ == '__main__':
    main()
