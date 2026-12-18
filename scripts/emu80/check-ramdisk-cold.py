"""Bootstrap: случайное ОЗУ F:, сохранение при Reset и Enter после ошибки AUTOEXEC."""
from pathlib import Path
import argparse
import runpy
from mcp_pool import lease

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / 'bin/tests/ramdisk-cold'
OUT.mkdir(parents=True, exist_ok=True)
h = runpy.run_path(str(ROOT / 'source-apps/diskbench/check-emulator.py'))
k = h['symbols'](ROOT / 'bin/banked/KERNEL.sym')
b = h['symbols'](ROOT / 'bin/BIOS.sym')
s = h['symbols'](ROOT / 'bin/bootstrap/BOOT.sym')
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--banks', type=int, choices=range(1, 257), metavar='1..256', default=8)
banks = parser.parse_args().banks
ram_pages = min(4, max(1, banks - 3)) if banks > 1 else 0
ram_pages = max(ram_pages, banks - 1 - k['MEM_ALLOC_RECORDS'])
bank_nc = banks - 1 - ram_pages >= 2
nc = 'NC_CORE' if bank_nc else 'NC'
nc_poll = h['symbols'](ROOT / f'bin/{nc}.sym')['ncBankInputPoll' if bank_nc else 'mainLoop']
nc_entry = (ROOT / f'bin/{nc}.i80').read_bytes()[:12]
nc_base = 0x100 if bank_nc else 0


def page(bank):
    m.write(0xfffd if bank else 0xfffc, bytes([bank-1 if bank else 0]))


def reset_to(address):
    page(0)
    m.stop_at(address)
    m.call('emu_reset')
    m.until(address, 60, page=0)


def pool():
    page(1)
    assert m.read(k['kernelRamDrive'], 1) == bytes([5])
    result = tuple(m.read(k[name], 1)[0] for name in
                   ('memoryRamPages', 'memoryRamOwner', 'memoryRamFresh'))
    page(0)
    return result


def wait_nc():
    m.stop_at(nc_poll)
    for _ in range(120):
        m.until(nc_poll, 120)
        current = m.read(k['bankPage'], 1)[0]
        expected_page = current > 1 if bank_nc else current == 0
        if expected_page and m.read(nc_base, len(nc_entry)) == nc_entry:
            return
        m.call('debug_step', mode='into')
    raise AssertionError(f'Ожидался обработчик ввода {nc}')


with lease(size=8, artifact_root=OUT / 'slots', ram_banks=banks) as slot:
    # Отсутствующие банки зеркалируют установленные.
    config = slot.media_dir / 'cold.conf'
    with config.open('a', encoding='utf-8') as stream:
        for i in range(banks, 256):
            stream.write(f'\nramDiskSpace.page = {i}, &ramDisk{i % banks}\n')
    slot.cold_boot(system=ROOT / 'images/C-Flash-512k-MMX-System.bin',
                   disk=ROOT / 'images/H-Flash-2M-Games.bin',
                   floppy=ROOT / 'images/A-Floppy-720k-Programs.img')
    m = h['Bench'](slot.url)
    m.call('emu_speed', factor=32)
    # Уничтожаем первый сектор и код хвоста только в собственном стенде.
    # Готовность DOS остаётся 1: именно проверка хвоста должна запретить warm.
    page(1)
    m.write(k['v_dosModuleReady'], b'\1')
    m.write(k['memoryRamFresh'], b'\0')
    page(2)
    random_boot = bytearray((i*37+19) & 255 for i in range(256))
    random_boot[3:5] = b'MX'  # Не доверять даже случайно похожему заголовку.
    m.write(0, random_boot)
    m.write(s['BOOT_RAM_SIGNATURE'], bytes(8))
    reset_to(s['bootBiosStart'])
    assert m.read(s['biosBootPages'], 1) == bytes([banks % 256])
    assert any(m.read(0x9000, 0x3000)), 'Ожидалась заставка'
    page(1)
    assert m.read(k['memoryRamFresh'], 1) == b'\1', 'Признак нового ОЗУ не передан DOS'
    page(0)
    m.stop_at(s['printString'])
    m.until(s['printString'], 40, page=0)
    assert m.read(0x9000, 0x3000) == bytes(0x3000), 'Заставка осталась под версией BIOS'
    wait_nc()
    print(f'Банков ДОЗУ: {banks}, банков F: {ram_pages}, оболочка {nc}', flush=True)
    if not ram_pages:
        assert pool()[:2] == (0, 0)
        reset_to(s['bootBiosStart'])
        wait_nc()
        raise SystemExit(0)
    assert pool() == (ram_pages, 1, 0), pool()
    page(2)
    boot = m.read(0, 256)
    assert boot[11:13] == b'\0\x01' and boot[19:21] == bytes([0, ram_pages])
    assert boot[54:62] == b'FAT16   '
    marker = bytes((i*13+71) & 255 for i in range(256))
    m.write(0x6000, marker)
    reset_to(s['bootBiosStart'])
    assert m.read(s['biosBootWarm'], 1) == b'\1'
    wait_nc()
    assert pool() == (ram_pages, 1, 0), pool()
    page(2)
    assert m.read(0, 256) == boot
    assert m.read(0x6000, 256) == marker
    page(0)
    print('PASS: random RAM + lost MEM tail formats F:; warm Reset preserves F:', flush=True)
    if banks != 8:
        raise SystemExit(0)
    # Геометрия закреплённого тома не совпадает с его загрузочным сектором.
    page(1)
    m.write(k['memoryRamPages'], b'\x03')
    reset_to(b['biosBootWaitEnter'])
    m.screenshot(OUT / 'autoexec-error.png')
    m.call('bp_clear')
    m.call('emu_run_for', ms=500)
    m.stop_at(b['biosBootWaitEnter'])
    m.tap('x')
    m.until(b['biosBootWaitEnter'], 10, page=0)
    m.call('bp_clear')
    m.call('emu_run_for', ms=500)
    m.stop_at(nc_poll)
    m.tap('enter')
    wait_nc()
    print('PASS: AUTOEXEC failure waits for Enter; another key does not dismiss it', flush=True)
