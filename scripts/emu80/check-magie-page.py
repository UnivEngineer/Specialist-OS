"""Проверка штатного запуска архивной MAGIE с H: и первого побайтового обмена."""
from pathlib import Path
import hashlib
import sys

ROOT = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(ROOT / 'scripts' / part) for part in ('games', 'emu80', 'images')]
from campaign_guest import Guest, symbols
from campaign_media import DISK, SYSTEM, read_tree, trial_disk
from executable import Image, decode, encode
from mcp_pool import WorkerMachine


def read_bank(g, physical, address, length):
    previous = g.read(g.k['bankPage'], 1)[0]
    port = 'IO_PAGE_RAM' if physical is None else 'IO_PAGE_RAMD'
    g.write(g.bios[port], bytes([physical or 0]))
    try:
        return g.read(address, length)
    finally:
        port = 'IO_PAGE_RAMD' if previous else 'IO_PAGE_RAM'
        g.write(g.bios[port], bytes([max(0, previous - 1)]))


def movement_tick(g, key, code):
    # 22BDh — возврат из F81Bh, 22BAh — следующий игровой опрос.
    g.call('kbd_send', keys=[key], action='press')
    try:
        assert g.seek(0x22bd, 2000, lambda: g.regs()['af'] >> 8 == code), g.regs()
    finally:
        g.call('kbd_send', keys=[key], action='release')
    assert g.seek(0x22ba, 15000), g.regs()
    return g.frame(key)


def launch_probe(machine, out, files, name, body, stop):
    probe = out / (name + '.bin')
    probe.write_bytes(trial_disk(encode(Image(body, 0x2000, 0x2000, mode=5), 'exe'), 'exe')[0])
    slot = machine.start(disk=probe, system=SYSTEM, floppy=ROOT/'images/A-Floppy-720k-Programs.img')
    g = Guest(slot, out, ROOT/'bin', 'RAMFOS', files, {})
    assert g.shell(reset=True)
    g.line('H:/PROBE.EXE', name + '-command')
    g.points(stop)
    g.tap('enter')
    def in_probe():
        return g.read(g.k['bankPage'], 1) == b'\x00' and g.read(0x2000, len(body)) == body
    assert ((g.regs()['pc'] == stop and in_probe()) or
            g.seek(stop, 20000, check=in_probe)), g.regs()
    return g


def check_software_return(machine, out, files, through_bios):
    # Заполнить FE00h–FFBFh через F839h и выйти одним из двух штатных способов.
    overwrite = bytes.fromhex(
        '21 00 FE 0E 27 3E 03 CD 39 F8 23 7C FE FF C2 05 20 7D FE C0 C2 05 20')
    leave = bytes.fromhex('C3 00 F8') if through_bios else b'\xc9'
    name = 'F800' if through_bios else 'RET'
    g = launch_probe(machine, out, files, name, overwrite + leave, 0x2000 + len(overwrite))
    assert not g.regs()['af'] & 1
    assert read_bank(g, 0, g.k['legacyPageOwner'], 1) != bytes(1), (
        g.regs(), g.read(g.bios['RAMFOS_PAGE_STATE'], 1), read_bank(g, 0, g.k['appOwner'], 1),
        read_bank(g, 0, g.k['legacyPageRecord'], 2), read_bank(g, 0, g.k['dosLegacyRamfosError'], 1))
    guard = g.bios['BANK_COPY_GUARD_ADDR']
    record = int.from_bytes(read_bank(g, 0, g.k['legacyPageRecord'], 2), 'little')
    selector = read_bank(g, 0, record, 1)[0] - 1
    assert read_bank(g, selector, 0xfe00, 256) == b'\x27' * 256
    assert read_bank(g, selector, 0xff00, 192) == b'\x27' * 192
    assert read_bank(g, selector, guard, 1) == b'\x27'
    original = read_bank(g, 0, guard, 4)
    if through_bios:
        g.write(guard, bytes(value ^ 255 for value in original))
        assert g.seek(g.bios['biosMemWarning'], 10000), g.regs()
        assert g.read(guard, 4) == original
        assert g.seek(g.bios['getch'], 3000), g.regs()
        g.points()
        g.advance(500)
        g.key('space', 300, 200)
    assert g.shell(), g.regs()
    assert read_bank(g, 0, g.k['legacyPageOwner'], 1) == bytes(1)
    assert read_bank(g, selector, guard, 4) == original
    assert read_bank(g, selector, 0xfe00, 16) == read_bank(g, 0, 0xfe00, 16)
    vectors = (ROOT / 'bin/BIOS.vectors.bin').read_bytes()[0x36:0x3c]
    assert read_bank(g, None, 0xf836, 6) == vectors
    print(f'{name}: restored DATA, released the page and returned to NC', flush=True)


def check_exhaustion(machine, out, files):
    # Реальное приложение занимает целые DATA-страницы через DOS до отказа.
    # После обращения к F839h делает обычный RET в загрузчик.
    b = symbols(ROOT/'bin', 'BIOS')
    def word(value):
        return value.to_bytes(2, 'little')
    alloc = (bytes([0x06, b['MEM_ALLOC_ANY'], 0x21]) + word(b['MEM_DATA_LIMIT'])
             + bytes([0x3e, b['MEM_OP_ALLOC'], 0xcd]) + word(b['mx_callRegs'])
             + word(b['MXOS_DOS_MEMORY']) + b'\xd2\x00\x20')
    byte_call = bytes.fromhex('3E 03 21 00 90 0E 27 CD 39 F8')
    body = alloc + byte_call + b'\xc9'
    g = launch_probe(machine, out, files, 'full', body, 0x2000 + len(body) - 1)
    assert g.regs()['af'] & 1 and g.read(g.bios['RAMFOS_PAGE_STATE'],1) == b'\xff'
    error = g.k['dosLegacyRamfosError']
    assert read_bank(g, 0, error, 1) == bytes([g.k['MEM_ERROR_NOMEM']])
    wait = g.k['legacyReportError.wait']
    assert g.seek(wait, 18000), g.regs()
    g.frame('no-page')
    g.points(wait)
    g.call('debug_step', mode='into')
    g.advance(500)
    assert g.key('x', 200, 350) == wait, g.regs()
    g.points()
    g.advance(500)
    g.key('enter', 200, 200)
    assert g.shell()
    print('Full memory: real DOS refusal, error E3h, X ignored, Enter returned to NC',flush=True)


def main():
    assets = {k.upper(): v for k, v in read_tree(DISK.read_bytes())[0].items()}
    image = decode(assets['MX/MAGIE_.EXE'], 'exe')
    assert image.data == (ROOT / 'assets/games/mx/magie_.i80').read_bytes()
    assert (image.mode, image.entry, image.load) == (5, 0xb50, 0xb50)
    out = ROOT / 'docs/compat/legacy-ramfos-page'
    out.mkdir(exist_ok=True, parents=True)
    files = {k.upper(): v for k, v in read_tree(SYSTEM.read_bytes())[0].items()}
    machine = WorkerMachine(16, None, out / 'slots')
    try:
        slot = machine.start(disk=DISK, system=SYSTEM, floppy=ROOT / 'images/A-Floppy-720k-Programs.img')
        g = Guest(slot, out, ROOT / 'bin', 'RAMFOS', files, {})
        assert g.shell(reset=True)
        tap = g.tap
        def keyboard(key):
            if key == '_':
                g.call('kbd_send', keys=['shift', '0'], action='tap', duration_ms=120)
                g.advance(150)
            else:
                tap(key)
        g.tap = keyboard
        g.line('H:/MX/MAGIE_.EXE', 'command')
        g.points(0x8923)
        g.tap('enter')
        assert g.regs()['pc'] == 0x8923 or g.seek(0x8923), g.regs()
        assert g.read(g.bios['RAMFOS_PAGE_STATE'], 1) == bytes(1)
        g.frame('choice')
        g.points(0xf839)
        g.advance(600)
        for _ in range(3):
            g.key('1', 150, 100)
            if g.regs()['pc'] == 0xf839:
                break
            g.advance(2500)
            if g.regs()['pc'] == 0xf839:
                break
        assert g.regs()['pc'] == 0xf839, g.regs()
        first = g.regs()
        assert first['af'] >> 8 == 3 and 0x9000 <= first['hl'] < 0xc000, first
        addr = int.from_bytes(g.read(first['sp'],2), 'little')
        assert g.seek(addr, 20000), g.regs()
        record = int.from_bytes(read_bank(g, 0, g.k['legacyPageRecord'], 2), 'little')
        selector = read_bank(g, 0, record, 1)[0] - 1
        assert 0 < selector < 16 and g.read(g.bios['RAMFOS_PAGE_STATE'],1) == b'\x01'
        assert read_bank(g, selector, first['hl'], 1) == bytes([first['bc'] & 255])
        print('First F839h', first, 'physical page', selector, flush=True)
        assert read_bank(g, 0, record, 6) == (bytes([selector+1, 0, 0]) +
            g.k['MEM_DATA_LIMIT'].to_bytes(2, 'little') + bytes([g.k['LEGACY_RAMFOS_APP']]))
        g.points()
        g.advance(3000)
        print('Screen', g.frame('play'), flush=True)
        g.advance(11000)
        g.key('space',200,100)
        g.advance(5500)
        g.points(0x22b4)
        g.key('enter',200,100)
        assert g.regs()['pc'] == 0x22b4 or g.seek(0x22b4), g.regs()
        assert g.regs()['de'] == g.bios['ramfosGameByte'] == 0xd400
        assert g.regs()['af'] >> 8 == 6
        neighbors = g.read(0xd3ff, 3)
        g.call('debug_step', mode='into')
        assert g.read(0xd3ff, 3) == neighbors[:1] + b'\x06' + neighbors[2:]
        # В первом игровом опросе карта закончена, динамические спрайты ещё
        # не сдвинулись. Сопоставляем те же 12 КиБ с автономным RAMFOS.
        assert g.seek(0x22ba, 15000), g.regs()
        mask = b''.join(g.read(at, 256) for at in range(0x9000, 0xc000, 256))
        attrs = b''.join(read_bank(g, selector, at, 256) for at in range(0x9000, 0xc000, 256))
        assert hashlib.sha256(mask).hexdigest() == (
            '504bfa8f2b1821482996b848b60c245b8a168030afd66d62b7bac3030ba26aed')
        assert hashlib.sha256(attrs).hexdigest() == (
            '51697fa6f6f5df3f27eab612a8078e9c17f552a89f533110c8261880abb6eaa7')
        (out/'first-poll-bitmap.bin').write_bytes(mask)
        (out/'first-poll-attributes.bin').write_bytes(attrs)
        assert g.frame('first-poll')['rgb_sha256'] == (
            '4d7c58d201d95fcac53d20b1cd212b7277595c71d1c00e1c7b2a6e0d1737d20f')
        print('First room matches standalone RAMFOS: bitmap, attributes and RGB', flush=True)
        assert movement_tick(g, 'right', 0x18)['rgb_sha256'] == (
            '04131c0acd7ed410c5ce183a6fbcd0ad134236109db32b85e4073b0b9ded5dae')
        assert movement_tick(g, 'left', 0x08)['rgb_sha256'] == (
            '8bb4fb4fa146751f4084acb3175ee56df36ec58975bb0592ed36de8e5db7bc4e')
        print('Right and left game ticks match standalone RAMFOS RGB', flush=True)
        # Reset восстанавливает хвост занятой DATA-страницы и освобождает её.
        guard = g.bios['BANK_COPY_GUARD_ADDR']
        expected_guard = read_bank(g, 0, guard, 4)
        g.write(g.bios['IO_PAGE_RAMD'], bytes([selector]))
        g.write(0xfe00, b'\x27' * 448)
        g.write(g.bios['IO_PAGE_RAM'], b'\x00')
        assert g.shell(reset=True)
        assert read_bank(g, 0, g.k['legacyPageOwner'], 1) == bytes(1)
        assert read_bank(g, selector, guard, 4) == expected_guard
        assert read_bank(g, selector, 0xfe00, 16) == read_bank(g, 0, 0xfe00, 16)
        assert read_bank(g, 0, record, 1) == b'\xff' or read_bank(g, 0, record+5, 1) != bytes([g.k['LEGACY_RAMFOS_APP']])
        print('Reset returned to NC', flush=True)
        check_software_return(machine, out, files, through_bios=True)
        check_software_return(machine, out, files, through_bios=False)
        check_exhaustion(machine, out, files)
    finally:
        machine.close()


if __name__ == '__main__':
    main()
