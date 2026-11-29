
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
    for line in section.splitlines():
        if line.startswith('| `'):
            yield [cell.strip().strip('`') for cell in line.split('|')[1:-1]]


def main_time(cell):
    time = cell.split(' / ', 1)[0]
    if not re.fullmatch(r'\d+,\d{3}', time):
        raise ValueError(f'Некорректное время FontBen: {cell}')
    return time


def main():
    results = RESULTS.read_text(encoding='utf-8')
    ordinary = {r[0]: tuple(map(main_time, (r[7], r[9])))
                for r in rows_in_section(results, 'Общая таблица')
                if r[1:3] == ['Резидентный', 'Нет']}
    koi7 = {r[0]: tuple(map(main_time, (r[5], r[7])))
            for r in rows_in_section(results, 'Фиксированные KOI-7R, ноябрьская матрица')
            if r[1] == 'нет'}
    by_phase = {(r[0], r[3]): main_time(r[8])
                for r in rows_in_section(results, '8×8 при явном позиционировании')
                if r[1:3] == ['bios', 'Нет']}
    phases = {engine: [by_phase[engine, str(x)] for x in (0, 2, 4, 6)]
              for engine in PHASE_ENGINES}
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
