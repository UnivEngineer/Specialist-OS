"""Link each DOS overlay against the current kernel addresses."""
import argparse
import os
from pathlib import Path
import re
import runpy
import sys

from tempfile import TemporaryDirectory

ROOT = Path(__file__).absolute().parents[2]
OVERLAYS = {
    'ENUM': 'enum',
    'FILEOPS': 'fileops',
    'FONTLOAD': 'fontload',
    'FONTMODE': 'fontmode',
}
KERNEL = ROOT / 'bin/banked/KERNEL.sym'


def assemble_overlay(name, output, defines=()):
    component = OVERLAYS[name]
    pack = runpy.run_path(str(ROOT / 'scripts/build/pack-dos.py'))
    symbols = pack['symbols'](KERNEL)
    host_component = 'fontload' if name == 'FONTMODE' else component
    host = ROOT / f'source/dos/{host_component}-host.inc'
    names = re.findall(r'^\s*DW (\S+)', host.read_text(encoding='utf-8'), re.M)
    source = ROOT / f'source/{component}/{name}.asm'
    header = ''.join(f'{key} = 0{symbols[key]:04X}h\n' for key in names)
    if host_component == 'fontload':
        for filename in ('ctrl-arena.inc', 'bios-imports.inc'):
            header += pack['include'](ROOT / 'bin' / filename) + '\n'
    with TemporaryDirectory() as scratch:
        unit = Path(scratch) / source.name
        unit.write_text(header + pack['include'](source) + '\n', encoding='utf-8')
        pack['assemble'](unit, output, defines)
    return symbols


def build(name):
    output = ROOT / f'bin/{name}.i80'
    symbols = assemble_overlay(name, output)
    cpu = runpy.run_path(str(ROOT / 'scripts/images/cpu.py'))
    pack = runpy.run_path(str(ROOT / 'scripts/build/pack-dos.py'))
    listing = output.with_suffix('.sym')
    meta = pack['symbols'](listing)
    origin = 0
    if meta['IMAGE_MEM_END'] > symbols['DOS_BANK_DRIVER_END'] - symbols['DOS_ARENA_START']:
        raise ValueError(f'{name} exceeds the DOS arena')
    fields = cpu['fields_from_symbols'](listing.read_text(encoding='utf-8'))
    output.with_suffix('.cpu').write_text(cpu['format_cpu'](origin, flags=1, fields=fields), encoding='ascii')


def main():
    from build_cache import main as cached_build

    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--force', action='store_true')
    parser.add_argument('--run-build', choices=OVERLAYS, help=argparse.SUPPRESS)
    args = parser.parse_args()
    if args.run_build:
        build(args.run_build)
        return 0

    os.chdir(ROOT)
    for name, component in OVERLAYS.items():
        options = [name, '--input-content', '--asm', str(ROOT / f'source/{component}/{name}.asm')]
        if name in ('FONTLOAD', 'FONTMODE'):
            for header in ('ctrl-arena.inc', 'bios-imports.inc', 'BIOS.vectors.bin'):
                options.extend(('--input', str(ROOT / 'bin' / header)))
        for path in (KERNEL, ROOT / ('source/dos/fontload-host.inc' if name == 'FONTMODE' else f'source/dos/{component}-host.inc'), ROOT / 'scripts/build/pack-dos.py', ROOT / 'scripts/images/cpu.py'):
            options.extend(('--input', str(path)))
        for extension in ('i80', 'cpu', 'lst', 'sym'):
            options.extend(('--output', str(ROOT / f'bin/{name}.{extension}')))
        if args.force:
            options.append('--force')
        result = cached_build([*options, '--', __file__, '--run-build', name])
        if result:
            return result
    return 0


if __name__ == '__main__':
    sys.exit(main())
