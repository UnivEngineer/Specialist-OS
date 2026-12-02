"""Перенос прототипа RF_PAGE_MODULE по HIGH8 и сравнение RAW_LIM на 8080."""
from pathlib import Path
import argparse
import runpy
import subprocess
import sys
import tempfile


ROOT = Path(__file__).resolve().parents[2]
FONTS = ROOT / 'bin/fonts'
CPU = runpy.run_path(str(ROOT / 'scripts/tests/check-ramfos-font.py'))
FORMAT = runpy.run_path(str(ROOT / 'scripts/images/executable.py'))


def render(module, base, planes, encoding, bios, ticks, work):
    memory = bytearray(65536)
    system = (ROOT / 'bin/BIOS.boot.bin').read_bytes()
    memory[0xc000:0xc000+len(system)] = system
    body = FORMAT['relocated_body'](module, base)
    memory[base:base+len(body)] = body
    lower = 0x2100
    memory[lower:lower+len(planes)] = planes
    memory[CPU['VIDEO']] = CPU['BACKGROUND']
    memory[0x5800:0x5810] = bytes.fromhex('80 81 82 83 84 85 86 41 60 7e 7f e0 e1 fe ff 00')
    word, call = CPU['word'], CPU['call']
    code = b'\x11'+word(lower)+call(base) + bytes([0x3e, encoding])+call(base+18)
    cursor = bios['mon2_vars.cursorY']
    for phase in range(4):
        code += CPU['store'](cursor, ((12+phase) << 8) | (50+12*phase))
        code += bytes.fromhex('21 00 58 01 10 00') + call(base+15)
    result, clocks = CPU['execute'](memory, code, ticks, work)
    return result[CPU['VIDEO']], result[cursor:cursor+2], clocks


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--ticks', type=Path,
                        default=Path('D:/Projects/RetroPC/Specialist/MySoft/z88dk/bin/z88dk-ticks.exe'))
    args = parser.parse_args()
    bios = CPU['symbols'](ROOT / 'bin/BIOS.sym')
    with tempfile.TemporaryDirectory() as directory:
        work = Path(directory)
        for pre, name in enumerate(('RotateRF', 'PackedRF', 'FastRF')):
            raw, sym = work / 'module.bin', work / 'module.sym'
            subprocess.run([ROOT / 'tasm/sjasmplus.exe', '--i8080', f'--inc={ROOT / "bin"}', '-Wno-rdlow', '-DRF_PAGE_MODULE',
                            '-DRF_GROUP', f'-DRF_PRE={pre}', f'--raw={raw}', f'--sym={sym}',
                            (ROOT / 'source/font/RAMFNT.asm').as_posix()], check=True)
            labels = CPU['symbols'](sym)
            data = raw.read_bytes()
            size = labels['IMAGE_BODY_SIZE']
            offsets = FORMAT['relocation_table'](data[size:])
            module = FORMAT['Image'](data[:size], flags=labels['IMAGE_FLAGS'],
                                     reloc_kind=labels['IMAGE_RELOC_KIND'], align_log2=labels['IMAGE_ALIGN_LOG2'],
                                     relocations=offsets)
            package = work / f'{name}.dll'
            package.write_bytes(FORMAT['encode'](module, 'dll'))
            subprocess.run([sys.executable, ROOT / 'scripts/tests/check-reloc-stream.py', '--dll', package],
                           check=True)
            original = bios['FONT_ENGINE_BASE']
            fixed = work/'fixed.i80'
            subprocess.run([ROOT/'tasm/sjasmplus.exe', '--i8080', f'--inc={ROOT / "bin"}', '-Wno-rdlow', '-DRF_GROUP',
                            f'-DRF_PRE={pre}', f'--raw={fixed}', (ROOT/'source/font/RAMFNT.asm').as_posix()], check=True)
            assert FORMAT['relocated_body'](module, original) == fixed.read_bytes()
            top = (bios['FONT_ARENA_END'] - size) & 0xff00
            assert top != original and (top+labels['rfRaster']) % 256 == 0
            planes = (FONTS / f'{name}.pre').read_bytes() if pre else b''
            for encoding in (0, 255):
                expected = render(module, original, planes, encoding, bios, args.ticks, work)
                assert render(module, top, planes, encoding, bios, args.ticks, work) == expected
            print(f'{name}: {size} bytes, {len(offsets)} HIGH8, {top:04X}h PASS')


if __name__ == '__main__':
    main()
