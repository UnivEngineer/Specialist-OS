"""Сравнить общие системные файлы в загрузочных образах MX и MMX."""
from pathlib import Path
import runpy


ROOT = Path(__file__).resolve().parents[2]
read_tree = runpy.run_path(str(ROOT / 'scripts/tests/check-nested-image.py'))['read_tree']
symbols = runpy.run_path(str(ROOT / 'scripts/build/pack-dos.py'))['symbols']


def main():
    floppy = (ROOT / 'images/A-Floppy-720k-MX-System.img').read_bytes()
    flash = (ROOT / 'images/C-Flash-512k-MMX-System-Emu80.bin').read_bytes()
    mx = {path.upper(): data for path, data in read_tree(floppy, fat12=True)[0].items()}
    mmx = {path.upper(): data for path, data in read_tree(flash)[0].items()}
    common = {path for path in mx.keys() & mmx.keys() if path.endswith(('.COM', '.DLL', '.FNT'))}
    for stem in ('NC', 'NC_MN', 'EDIT', 'EDIT_MN', 'CLI'):
        assert f'DOS/{stem}.COM' in common, stem
    for stem in ('FONTLOAD', 'FONTMODE', 'ENUM', 'FILEOPS'):
        assert f'DOS/{stem}.DLL' in common, stem
    for path in common:
        assert mx[path] == mmx[path], path

    profile = symbols(ROOT / 'bin/mx/loader.sym')
    stage = symbols(ROOT / 'bin/mx/stage.sym')
    assert floppy[512:516] == b'MXB1'
    stage_start = 2 * 512
    kernel_start = stage_start + floppy[516] * 512
    kernel = mmx['DOS/DOS.SYS']
    assert floppy[kernel_start:kernel_start+len(kernel)] == kernel, 'DOS.SYS'
    for stem, address in [('BIOS', profile['BOOT_BIOS_BASE']), ('IO', stage['BOOT_IO_ROM']),
                          ('MEM', stage['BOOT_MEM_ROM'])]:
        data = mmx[f'DOS/{stem}.SYS']
        offset = stage_start + address - profile['BOOT_BIOS_BASE']
        assert floppy[offset:offset+len(data)] == data, stem
    print(f'MX/MMX PASS: 4 system binaries and {len(common)} shared COM/DLL/FNT files')


if __name__ == '__main__':
    main()
