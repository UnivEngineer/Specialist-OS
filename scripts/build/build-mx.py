"""Build the standalone MX reset ROM and the reserved boot area of its diskette."""
from pathlib import Path
import runpy
import struct
import sys
import zlib

from build_cache import python_build

ROOT = Path(__file__).absolute().parents[2]
BIN = ROOT / 'bin'
OUT = BIN / 'mx'
BOOT_FONT = BIN / 'fonts/Default.i80'
ROM_FONT = BIN / 'fonts/Graph8x4.i80'
PACK = runpy.run_path(str(ROOT / 'scripts/build/pack-dos.py'))
EXE = runpy.run_path(str(ROOT / 'scripts/images/executable.py'))


def build():
    OUT.mkdir(exist_ok=True)
    bios = PACK['symbols'](BIN / 'BIOS.sym')
    kernel = (BIN / 'DOS.sys').read_bytes()
    padded = kernel + bytes(-len(kernel) % 512)
    sectors = len(padded) // 512
    dos = PACK['symbols'](BIN / 'banked/KERNEL.sym')
    start = dos['DOS_BANK_CODE_ADDR']
    # Cold boot writes the cookie and RAM freshness after copying the last sector.
    if not sectors or start + len(kernel) > dos['dosWorkStart'] or start + len(padded) > dos['DOS_BANK_DATA_ADDR']:
        raise ValueError('Invalid MX kernel load range')
    # Stage envelope is part of the disk format. Only the upper bound and
    # entry address are part of the ROM contract.
    loader = OUT / 'loader.bin'
    font = (ROOT / 'assets/system-rom/fonts/6x8-KOI8.pf').read_bytes()
    prompt = b'Please insert boot disk or ROM card, and press Reset.'
    width = len(prompt) * 6
    columns = (width + 7) // 8
    if columns > 48:
        raise ValueError('The MX boot message is wider than the screen')
    rows = []
    for y in range(8):
        bits = 0
        for char in prompt:
            bits = (bits << 6) | (font[char * 8 + y] & 63)
        rows.append((bits << (columns * 8 - width)).to_bytes(columns, 'big'))
    (OUT / 'prompt.bin').write_bytes(bytes(pixel for column in zip(*rows) for pixel in column))
    PACK['assemble'](ROOT / 'source/bootstrap/MXSECTOR.asm', loader, [])
    PACK['assemble'](ROOT / 'source/bootstrap/MXSECTOR.asm', OUT / 'MxRom2.bin', ['MX_BOOT_MINIMAL=1'])
    profile = PACK['symbols'](loader.with_suffix('.sym'))
    stage_base = profile['BOOT_BIOS_BASE']
    stage_limit = profile['MX_STAGE_LIMIT']
    stage_sectors = (stage_limit - stage_base) // 512
    # ROM вызывает fdTransfer уже при первом обращении к загрузочной дискете.
    service = (BIN / 'FLOPPYSVC.bin').read_bytes()
    size, entry, count = struct.unpack_from('<3H', service)
    if entry or len(service) != 6 + size + 2 * count:
        raise ValueError('Invalid boot floppy service descriptor')
    floppy = EXE['Image'](service[6:6+size], reloc_kind=EXE['WORD16'],
                          relocations=EXE['relocation_table'](service[6+size:]))
    (OUT / 'fd-resident.bin').write_bytes(EXE['relocated_body'](floppy, dos['DOS_FLOPPY_ADDR']))
    bios_bytes = (BIN / 'BIOS.sys').read_bytes()
    io_bytes = (BIN / 'IO.sys').read_bytes()
    mem_bytes = (BIN / 'MEM.sys').read_bytes()
    rom_font = ROM_FONT.read_bytes()
    rom_bundle_id = zlib.crc32(bios_bytes + rom_font + io_bytes + mem_bytes)
    boot_id = zlib.crc32(padded + (BIN / "BIOS.main-profile.bin").read_bytes() + (BIN / "DOS.defaults.bin").read_bytes() + BOOT_FONT.read_bytes() + (BIN/'bootstrap/CtrlMXOS.bin').read_bytes() + rom_bundle_id.to_bytes(4, 'little'))
    imports = {'MX_DEFAULT_FONT_BYTES': BOOT_FONT.stat().st_size, 'MX_ROM_BUNDLE_ID': rom_bundle_id, 'MX_ROM_FONT_BYTES': len(rom_font),
               'MX_ROM_IO_BYTES': len(io_bytes), 'MX_ROM_MEM_BYTES': len(mem_bytes),
               'MX_BOOT_ID': boot_id, 'MX_BOOT_COOKIE': dos['mxBootCookie'],
               'MX_DISK_SECTORS': sectors, 'MX_KERNEL_LBA': 2 + stage_sectors,
               'MX_BOOT_FLOPPY_END': dos['bootFloppyEnd'], 'MX_FLOPPY_ADDR': dos['DOS_FLOPPY_ADDR'],
               'MX_BOOT_FLOPPY_RECORD': dos['bootFloppyRecord'],
               'MX_BOOT_FLOPPY_RECORD_BYTES': dos['bootFloppyRecordEnd'] - dos['bootFloppyRecord'],
               'MX_ROM_BLOCKS': bios['biosBootRomBlocks'], 'MX_ROM_SLOT': bios['systemDriverBase'],
               'MX_ROM_SLOT_END': bios['systemDriverLimit'], 'MX_COPY_SECTOR': bios['bankCopySector'],
               'MX_ROM_TABLE': bios['v_drives'] + 2 * bios['SYSTEM_DRIVE'], 'MX_ROM_INFO': bios['v_diskInfo'],
               'MX_ROM_CAPS': bios['DISK_CAP_READ'] | (bios['DISK_TECH_MX_SYSTEM_ROM'] << 8),
               'MX_DOS_LOCAL_A': dos['dosSystemDriver'], 'MX_DOS_NEAR_COPY': dos['memcpy_bc_hl'],
               'MX_CALC_CS': bios['bios_calcCS']}
    imports['MX_ROM_MASK'] = PACK['symbols'](BIN / 'banked/LOCALBLOCK.sym')['memRomMask']
    for name in bios:
        if name.startswith(('IO_FDD_', 'IO_PROG_', 'DOS_ERR_')) or name in (
                'IO_PAGE_ROM', 'DISK_CAP_READ', 'DISK_TECH_MX_VV55_FLASH', 'DRIVER_KIND_FLOPPY'):
            imports[name] = bios[name]
    (OUT / 'imports.inc').write_text(''.join(f'{k} = {v}\n' for k, v in imports.items()))
    driver_tools = runpy.run_path(str(ROOT/'scripts/build/build-rom-driver.py'))
    driver_tools['boot_driver'](ROOT/'source/bootstrap/MXROM.asm',OUT/'MXROM',
                                bios['systemDriverBase'],bios['systemDriverLimit'],PACK,EXE)
    PACK['assemble'](ROOT / 'source/bootstrap/MXFLASH.asm', OUT / 'flash-resident.bin', [])
    checksum = runpy.run_path(str(ROOT / 'scripts/images/executable.py'))['checksum']
    checks = OUT / 'checks.bin'
    checks.write_bytes(b''.join(struct.pack('<H', checksum(padded[i:i+512]))
                                for i in range(0, len(padded), 512)))
    assemble = PACK['assemble']
    stage = OUT / 'stage.bin'
    assemble(ROOT / 'source/bootstrap/MXBOOT.asm', stage, [])

    config = PACK['symbols'](stage.with_suffix('.sym'))
    payload = bytearray(stage_limit - stage_base)
    occupied = []

    def place(binary, destination, length=None):
        body = binary.read_bytes()
        if length is not None:
            if len(body) < length:
                raise ValueError(f'Short MX staging segment for {binary.name}')
            body = body[:length]
        end = destination + len(body)
        if destination < stage_base or end > stage_limit or any(destination < b and a < end for a, b in occupied):
            raise ValueError(f'Overlapping MX staging area for {binary.name}')
        occupied.append((destination, end))
        payload[destination-stage_base:end-stage_base] = body

    def write_volume(name):
        header = b'MXB1' + bytes([stage_sectors]) + (sum(payload) & 0xffff).to_bytes(2, 'little')
        (OUT / name).write_bytes(header.ljust(512, bytes(1)) + payload + padded)

    # В обоих вариантах дискета поставляет ступень, эталоны MAIN и переменные DOS.
    place(stage, config['BOOT_STAGE_BASE'])
    place(checks, config['mxChecks'])
    place(BIN / 'BIOS.vectors.bin', config['bootBiosVectors'],
          config['bootBiosVectorsEnd'] - config['bootBiosVectors'])
    place(BIN / 'BIOS.main-profile.bin', config['bootMainProfile'])
    place(BIN / 'DOS.defaults.bin', config['bootDosDefaults'])
    write_volume('reserved-rom.bin')

    # Без комплекта в ПЗУ те же позиции, что заполняет mxPickBundle, читает дискета.
    place(BIN / 'BIOS.sys', stage_base)
    place(BOOT_FONT, config['BOOT_FONT_ROM'])
    place(BIN / 'IO.sys', config['BOOT_IO_ROM'])
    place(BIN / 'MEM.sys', config['BOOT_MEM_ROM'])
    write_volume('reserved.bin')
    # The ROM reset jumps to the first FAT data cluster. Keep the fixed
    # recovery vectors used by stages built for both ROM layouts.
    assemble(ROOT / 'source/bootstrap/SECTOR.asm', OUT / 'rom-sector.bin', ['MX_LINEAR_SECTOR=1'])
    boot_vectors = loader.read_bytes()[:9]
    if boot_vectors[::3] != b'\xc3\xc3\xc3':
        raise ValueError('Missing MX ROM entry vectors')
    recovery = bytearray((bytes(3) + boot_vectors[3:]).ljust(256, b'\xff'))
    recovery[0x20:0x24] = rom_bundle_id.to_bytes(4, 'little')
    (OUT / 'rom-recovery.bin').write_bytes(recovery)
    write_manuals()


def write_manuals():
    # Split on existing section headings, retaining every original byte.
    manuals = [
        ('games/families/elite/manuals/Elite.txt', 'ELITE',
         ('Орбитальная станция.', 'Боевые действия.', 'Снаряжение и вооружение.')),
        ('system-rom/README.TXT', 'GUIDE',
         ('4. Диски, каталоги и команды', '6. Настройка: AUTOEXEC и драйверы')),
    ]
    for source, stem, headings in manuals:
        lines = (ROOT / 'assets' / source).read_bytes().splitlines(keepends=True)
        start = 0
        for index, heading in enumerate((*headings, None), 1):
            end = len(lines) if heading is None else next(
                n for n in range(start, len(lines)) if lines[n].strip() == heading.encode('koi8-r'))
            part = b''.join(lines[start:end])
            if not 0 < len(part) <= 8192:
                raise ValueError(f'{stem} part {index} exceeds the MAIN reading budget')
            (OUT / f'{stem}{index}.TXT').write_bytes(part)
            start = end


if __name__ == '__main__':
    sys.exit(python_build(__file__, 'Original MX bootstrap', build,
        asm=['source/bootstrap/MXBOOT.asm', 'source/bootstrap/MXSECTOR.asm', 'source/bootstrap/SECTOR.asm', 'source/bootstrap/MXFLASH.asm', 'source/bootstrap/MXROM.asm'],
        inputs=['bin/banked/KERNEL.sym', 'bin/FLOPPYSVC.bin', 'bin/BIOS.sym', 'bin/BIOS.sys', 'bin/BIOS.main-profile.bin', 'bin/BIOS.vectors.bin', 'bin/DOS.sys', 'bin/DOS.defaults.bin', 'bin/IO.sys', 'bin/MEM.sys', BOOT_FONT, ROM_FONT,
                'bin/banked/LOCALBLOCK.sym', 'bin/bootstrap/config.inc', 'bin/bootstrap/CtrlMXOS.bin',
                'scripts/build/pack-dos.py', 'scripts/build/build-rom-driver.py', 'scripts/images/executable.py', 'scripts/images/cpu.py',
                'assets/system-rom/boot-system.bin', 'assets/system-rom/fonts/6x8-KOI8.pf', 'assets/system-rom/README.TXT',
                'assets/games/families/elite/manuals/Elite.txt'],
        outputs=[OUT / name for name in ('reserved.bin', 'reserved-rom.bin', 'rom-sector.bin', 'rom-recovery.bin', 'loader.bin', 'MxRom2.bin', 'GUIDE1.TXT', 'GUIDE2.TXT',
                                         'GUIDE3.TXT', 'ELITE1.TXT', 'ELITE2.TXT', 'ELITE3.TXT', 'ELITE4.TXT')],
        scan_outputs=[OUT], exclude=[OUT], input_content=True))
