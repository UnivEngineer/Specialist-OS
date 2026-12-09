"""Проверка чередования данных Games2M и совпадения с входным манифестом."""
import argparse
import csv
import json
import runpy
from dataclasses import replace
import struct
from pathlib import Path
from executable import convert, decode, encode

ROOT = Path(__file__).resolve().parents[2]
FOLDER_MODES = {'GAMES/MXRF': 'MXRF', 'GAMES/MXMON2': 'STD', 'GAMES/RAMFOS': 'RF',
                'GAMES/MON2': 'MON', 'GAMES/SP580': 'MON:SP580'}


def check_unique_games(volumes):
    seen = {}
    for disk, files in volumes:
        for name, packed in files.items():
            ext = Path(name).suffix.lower()
            if ext not in ('.rks', '.exe'):
                continue
            image = decode(packed, ext)
            key = image.load, image.entry, image.data
            location = f'{disk}/{name}'
            if key in seen:
                raise ValueError(f'Повтор игрового тела и адресов: {seen[key]} и {location}')
            seen[key] = location
    return len(seen)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    standard = ROOT / 'assets/H-Flash-2M-Games.txt'
    parser.add_argument('--manifest', type=Path, default=standard)
    parser.add_argument('--other-image', type=Path, help='Сверить уникальность игр внутри двух томов и между ними')
    args = parser.parse_args()
    standard_image = args.manifest.resolve() == standard
    manifest = args.manifest.read_text(encoding='utf-8-sig').splitlines()
    stem = args.manifest.stem
    image = b''.join((ROOT / f'images/{stem}-chip{i}.bin').read_bytes() for i in range(1, 5))
    word = lambda n: struct.unpack_from('<H', image, n)[0]
    secsize = word(11)
    fatstart = word(14) * secsize
    rootsector = word(14) + image[16] * word(22)
    datastart = rootsector + (word(17) * 32 + secsize - 1) // secsize
    assert len(image) == 2097152 and datastart < 2048
    assert image == (ROOT / f'images/{stem}.bin').read_bytes()
    entries = {}
    read_tree = runpy.run_path(str(ROOT / 'scripts/tests/check-nested-image.py'))['read_tree']
    files_by_path, _ = read_tree(image, entries)
    with (ROOT / 'assets/games/catalog.csv').open(encoding='utf-8-sig', newline='') as catalog:
        games = {'games/' + row['File'].replace('\\', '/').lower(): row for row in csv.DictReader(catalog)}
    label_lines = [line.strip()[7:].strip() for line in manifest if line.strip().startswith('@label ')]
    assert len(label_lines) == 1
    assert image[0x2B:0x36] == label_lines[0].ljust(11).encode('ascii')
    allclusters = set()
    chips = [0] * 4
    capacity = [2048 - datastart, 2048, 2048, 2048]
    next_chip = 0
    files = 0
    for line in manifest:
        if not line.strip() or line.lstrip().startswith(('#','@')):
            continue
        fields = line.split()
        name, source = fields[:2]
        explicit = fields.pop().split('=', 1)[1].upper() if fields[-1].upper().startswith('MODE=') else None
        ext = Path(name).suffix[1:].lower()
        entry = entries[name]
        path = ROOT / 'assets' / source
        address = int(fields[2], 0) if len(fields) >= 3 else 0
        if ext in ('com', 'exe', 'dll', 'fnt', 'rks'):
            expected, program = convert(path, ext, address)
            mode = explicit if ext == 'exe' else None
            folder = name.upper().rpartition('/')[0]
            if folder in FOLDER_MODES:
                assert explicit == FOLDER_MODES[folder], (name, explicit)
                assert ext == 'exe' or (ext == 'rks' and explicit == 'STD'), name
            if explicit and ext == 'rks':
                assert explicit == 'STD', name
            if source.lower().startswith('games/') and ext == 'exe':
                game = games[source.lower()]
                if mode is None:
                    mode = game['RunMode']
                    if standard_image:
                        mode = {'MON': 'STD', 'RF': 'MXRF'}.get(mode, mode)
            if mode:
                mode, _, monitor = mode.partition(':')
                number = {'AUTO': 0, 'NATIVE': 0, 'MXOS': 1, 'MX': 1, 'STD': 2, 'MON': 3, 'RF': 4, 'MXRF': 5}[mode]
                expected = encode(replace(program, mode=number, monitor=(monitor or program.monitor) if number == 3 else ""), ext)
        else:
            expected = path.read_bytes()
        stored_size = struct.unpack_from('<I', entry, 28)[0]
        assert entry[18:20] == bytes(2), name
        assert stored_size == len(expected), (name, stored_size, len(expected))
        count = (len(expected) + secsize - 1) // secsize
        c = struct.unpack_from('<H', entry, 26)[0]
        data = bytearray()
        for n in range(count):
            assert 2 <= c < word(19) - datastart + 2
            assert c not in allclusters, (name, c)
            allclusters.add(c)
            sector = datastart + c - 2
            chip = sector // 2048
            while chips[next_chip] == capacity[next_chip]:
                next_chip = (next_chip + 1) % 4
            assert chip == next_chip, (name, n, chip, next_chip)
            chips[chip] += 1
            next_chip = (chip + 1) % 4
            data += image[sector * secsize:(sector + 1) * secsize]
            following = struct.unpack_from('<H', image, fatstart + 2*c)[0]
            if n == count - 1:
                assert 0xFFF8 <= following <= 0xFFFF, name
            c = following
        assert bytes(data[:len(expected)]) == expected, name
        files += 1
    # read_tree также проверил владение кластерами каталогов, обе FAT и свободные записи.
    assert files == len(files_by_path)
    report = dict(files=files, dataSectors=len(allclusters), sectorsPerChip=chips,
                  metadataChip=0, allPayloadsMatch=True, noSharedClusters=True,
                  numbering='physical, compatible with Flash and FlashFst')
    if args.other_image:
        other_files, _ = read_tree(args.other_image.read_bytes())
        report['uniqueExecutables'] = check_unique_games(((stem, files_by_path), (args.other_image.stem, other_files)))
        other_manifest = ROOT / 'assets' / args.other_image.with_suffix('.txt').name
        if other_manifest.is_file():
            games_on_disks = []
            for lines, contents in ((manifest, files_by_path), (other_manifest.read_text(encoding='utf-8-sig').splitlines(), other_files)):
                names = [fields[0] for line in lines if len(fields := line.split()) >= 2
                         and fields[1].lower().startswith('games/') and Path(fields[0]).suffix.lower() in ('.rks', '.exe')]
                assert set(names) <= contents.keys()
                games_on_disks.extend(names)
            report['uniqueGames'] = len(games_on_disks)
    path = ROOT / 'docs/flash/interleave-001' / ('image.json' if standard_image else f'{stem}.json')
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(report, indent=2) + '\n', encoding='utf-8')
    print(json.dumps(report, ensure_ascii=False))


if __name__ == '__main__':
    main()
