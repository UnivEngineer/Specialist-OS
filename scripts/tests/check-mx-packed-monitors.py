"""Проверить самораспаковку мониторов из ПЗУ 32 КиБ на 8080."""

import argparse
from pathlib import Path
import runpy
import struct
import subprocess
import sys
import tempfile


ROOT = Path(__file__).resolve().parents[2]
BIN = ROOT / 'bin'
word = struct.Struct('<H')


def execute(ticks, path, packed, stop):
    seed = bytearray(b'Z' * 65536)
    entry = 0xC000 + len(packed) - 3
    startup = bytes.fromhex('31 FE E1 3E 02 21 45 23 11 20 E0 C3') + word.pack(entry)
    seed[0x100:0x100 + len(startup)] = startup
    seed[0xC000:0xC000 + len(packed)] = packed
    source, result = path / 'input.bin', path / 'output.bin'
    source.write_bytes(seed)
    subprocess.run([ticks, '-m8080', '-pc', '100', '-end', f'{stop:x}', '-counter', '10000000',
                    '-output', result, source], check=True, capture_output=True, timeout=15)
    data = result.read_bytes()
    assert data[65542:65544] == word.pack(stop), data[65536:].hex()
    assert data[:0xC000] == seed[:0xC000]
    assert data[0xE020:0xE0A0] == seed[0xE020:0xE0A0]
    assert data[0xE1FE:0xE200] == seed[0xE1FE:0xE200]
    return data


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--ticks', type=Path, default=Path(
        'D:/Projects/RetroPC/Specialist/MySoft/z88dk/bin/z88dk-ticks.exe'))
    args = parser.parse_args()
    sys.path.insert(0, str(ROOT / 'scripts/build'))
    packer = runpy.run_path(str(ROOT / 'scripts/build/build-mx-monitors.py'))
    read_file = runpy.run_path(str(ROOT / 'scripts/emu80/check-copy.py'))['get_file']
    rom32 = (ROOT / 'images/C-ROM-32k-MX-System.bin').read_bytes()
    rom48 = (ROOT / 'images/C-ROM-48k-MX-System.bin').read_bytes()
    names = {'Monitor2X': 'MONITOR2', 'RamfosX': 'RAMFOS', 'SP580': 'SP580'}
    assert len(rom32) == 32768 and len(rom48) == 49152
    bundle = ('BOOT.SYS', 'BIOS.SYS', 'ROTATE.FNT', 'IO.SYS', 'MEM.SYS')
    for disk_file in bundle:
        assert read_file(rom32, disk_file)[1] == read_file(rom48, disk_file)[1], disk_file
    with tempfile.TemporaryDirectory() as temp:
        path = Path(temp)
        for component, filename in names.items():
            filename = f'DOS/{filename}.MON'
            raw = (BIN / f'{component}.mon').read_bytes()
            packed = (BIN / 'mx' / f'{component}.mon').read_bytes()
            assert read_file(rom32, filename)[1] == packed
            assert read_file(rom48, filename)[1] == raw
            result = execute(args.ticks, path, packed, 0xC000 + len(raw) - 3)
            assert result[65537] == 2
            assert result[65540:65542] == word.pack(0x2345)
            assert result[65544:65546] == word.pack(0xE1FE)
            assert result[65548:65550] == word.pack(0xE020)
            assert result[0xC000:0xC000 + len(raw)] == raw

            stream = packer['encode_shortest'](raw)
            corrupt = bytearray(packed)
            offset = packed.index(stream)
            corrupt[offset] ^= 0x80
            result = execute(args.ticks, path, corrupt, 0)
            assert result[0xC000:0xC000 + len(corrupt)] == corrupt
            print(f'{component}: {len(packed)} -> {len(raw)} B; контроль ошибки — OK')


if __name__ == '__main__':
    main()
