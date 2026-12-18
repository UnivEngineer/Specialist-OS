"""Подсчитать проверки целевого образа при запуске напрямую и через RUN."""

import argparse
from dataclasses import dataclass
import json
from pathlib import Path
import re
import runpy
import struct
import sys

from mcp_pool import lease

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'scripts/images'))
from executable import Image, checksum, decode, encode

Bench = runpy.run_path(str(ROOT / 'source-apps/diskbench/check-emulator.py'))['Bench']
FILE_API = runpy.run_path(str(Path(__file__).with_name('file-api.py')))
KEYS = {' ': 'space', ':': 'colon', '.': 'period', '/': 'slash'}
FAULTS = ('intact', 'header', 'body')


def symbols(name):
    source = (ROOT / 'bin' / f'{name}.sym').read_text(encoding='utf-8-sig')
    return {key: int(value, 16) for key, value in
            re.findall(r'^([\w.]+): EQU 0x([\dA-Fa-f]+)', source, re.M)}


@dataclass(frozen=True)
class Fixture:
    drive: str
    kind: str
    fault: str
    load: int
    body: bytes
    packet: bytes

    @property
    def path(self):
        return f'{self.drive}:/{self.kind[0]}{self.fault[0]}.COM'


def fixtures(kernel):
    layouts = [
        ('F', 'MAIN', kernel['IMAGE_FLAG_MAIN'], 0x6100),
        ('F', 'BANK', kernel['IMAGE_FLAG_BANK'], 0x5400),
        ('F', 'DRIVER', kernel['IMAGE_FLAG_DRIVER'], kernel['DOS_BANK_DRIVER_ADDR'] + 0x100),
        ('A', 'MAIN', kernel['IMAGE_FLAG_MAIN'], 0x6100),
    ]
    for index, (drive, kind, flags, load) in enumerate(layouts):
        length = 2117 + 7 * index
        # MVI A,tag; ORA A; RET. Остаток заставляет буферизованный путь читать несколько кусков.
        body = bytes((0x3e, 0x51 + index, 0xb7, 0xc9))
        body += bytes((17 * i + index) & 255 for i in range(length - len(body)))
        packed = encode(Image(data=body, load=load, entry=load, flags=flags), 'com')
        for fault in FAULTS:
            packet = bytearray(packed)
            if fault == 'header':
                packet[kernel['IMAGE_HEADER_CHECKSUM']] ^= 1
            if fault == 'body':
                packet[-1] ^= 1
            yield Fixture(drive, kind, fault, load, body, bytes(packet))


def registers(machine):
    state = machine.call('cpu_state')
    return state['breaked'], {key: val['dec'] for key, val in state['registers'].items()}


def verify_fixtures(kernel, test_files):
    head_size = kernel['IMAGE_HEADER_SIZE']
    head_sum = kernel['IMAGE_HEADER_CHECKSUM']
    assert len({fixture.path for fixture in test_files}) == len(test_files)
    for fixture in test_files:
        header, body = fixture.packet[:head_size], fixture.packet[head_size:]
        load, entry, length, body_sum = struct.unpack_from('<4H', header, 6)
        assert load == entry == fixture.load and length == len(body) == len(fixture.body)
        assert (checksum(header[:head_sum]) == struct.unpack_from('<H', header, head_sum)[0]) == (
            fixture.fault != 'header')
        assert (checksum(body) == body_sum) == (fixture.fault != 'body')
        assert body[:4] == fixture.body[:4]


def verify_system(path):
    read_file = runpy.run_path(str(Path(__file__).with_name('check-copy.py')))['get_file']
    packed = path.read_bytes()
    for name in ('BIOS', 'DOS'):
        assert read_file(packed, f'DOS/{name}.SYS')[1] == (ROOT / 'bin' / f'{name}.sys').read_bytes(), name
    raw = read_file(packed, 'DOS/RUN.COM')[1]
    assert decode(raw, 'com').data == (ROOT / 'bin/RUN.i80').read_bytes(), 'RUN'
    core = read_file(packed, 'DOS/NC_CORE.DLL')[1]
    assert core == (ROOT / 'bin/NC_CORE.dll').read_bytes(), 'NC_CORE'


def wait_for_nc(machine, kernel, poll):
    for _ in range(120):
        machine.until(poll, 120)
        if machine.read(kernel['bankPage'], 1)[0] > kernel['DOS_IO_PAGE']:
            return
        machine.call('debug_step', mode='into')
    raise AssertionError('Не достигнут опрос клавиатуры NC в EXEC')


def page(machine, number):
    machine.write(0xfffd if number else 0xfffc, bytes([number - 1 if number else 0]))


def save_fixtures(machine, kernel, test_files):
    page(machine, 0)
    for fixture in test_files:
        machine.write(0x3400, fixture.path.encode('ascii') + b'\0')
        machine.write(0x4000, fixture.packet)
        machine.write(0x3200, struct.pack('<3H', 0x3400, 0x4000, len(fixture.packet)) + bytes(34))
        callback = lambda op, hl=0, a=0: FILE_API['main_call'](machine, kernel, op, hl, a)
        FILE_API['path_io'](machine, callback, kernel, 0x3200, writing=True)
        assert machine.read(0x3206, 2) == struct.pack('<H', len(fixture.packet)), fixture.path


def type_command(machine, command, address):
    machine.call('bp_clear')
    machine.call('emu_run_for', ms=500)
    machine.tap('esc')
    machine.call('emu_run_for', ms=250)
    for char in command:
        machine.tap(KEYS.get(char, char.lower()))
    assert machine.read(address, len(command)).upper() == command.upper().encode('ascii'), command


def count_command(machine, kernel, bios, run, nc, fixture, via_run, screenshot=None):
    command = ('C:/DOS/RUN.COM ' if via_run else '') + fixture.path
    poll = nc['ncBankInputPoll']
    type_command(machine, command, nc['CMD_LINE'])
    if screenshot is not None:
        machine.screenshot(screenshot)

    dos_page = kernel['DOS_IO_PAGE']
    header_len = kernel['IMAGE_HEADER_SIZE']
    header_prefix = fixture.packet[:header_len]
    checksum_size = kernel['IMAGE_HEADER_CHECKSUM']
    probes = {fixture.load, bios['bios_calcCS'], kernel['MEM_IO_CHECKSUM']}
    probes.update(kernel[name] for name in ('calcCS', 'imageLoad', 'imageCheckSum',
                                            'kiSumChunk', 'imageError'))
    for address in probes:
        machine.call('bp_set', addr=address, type='exec')

    counts = dict(header=0, loads=0, computed=[], local=0, direct=0, buffered=[],
                  errors=0, entries=0)
    sum_ranges = []
    target_events = {kernel[name]: event for name, event in
                     (('imageLoad', 'loads'), ('imageCheckSum', 'computed'),
                      ('imageError', 'errors'), ('kiSumChunk', 'buffered'))}
    shell_trap = False
    machine.tap('enter')
    for _ in range(600):
        stopped, regs = registers(machine)
        if not stopped:
            machine.call('emu_run_for', ms=250)
            continue
        pc = regs['pc']
        bank = machine.read(kernel['bankPage'], 1)[0]
        if pc == poll and bank > dos_page and shell_trap:
            break
        if pc in (bios['bios_calcCS'], kernel['MEM_IO_CHECKSUM']):
            sum_ranges.append((bank, hex(pc), hex(regs['hl']), hex(regs['de'])))
        if bank == dos_page and pc == kernel['calcCS'] and regs['de'] - regs['hl'] + 1 == checksum_size:
            if machine.read(regs['hl'], header_len) == header_prefix:
                counts['header'] += 1
        if bank == 0 and pc == bios['bios_calcCS'] and regs['hl'] == run['rksHeader']:
            if machine.read(regs['hl'], header_len) == header_prefix:
                counts['header'] += 1
        if pc == fixture.load:
            expected_page = {'MAIN': bank == 0, 'DRIVER': bank == dos_page, 'BANK': bank > dos_page}
            if expected_page[fixture.kind] and machine.read(pc, 4) == fixture.body[:4]:
                counts['entries'] += 1
        if regs['hl'] == fixture.load and regs['de'] - regs['hl'] + 1 == len(fixture.body):
            if bank == dos_page and pc == kernel['calcCS']:
                counts['local'] += 1
            if (bank == 0 and pc == bios['bios_calcCS']
                    or bank > dos_page and pc == kernel['MEM_IO_CHECKSUM']):
                counts['direct'] += 1
        event = target_events.get(pc)
        if bank == dos_page and event and machine.read(kernel['v_imageHeader'], header_len) == header_prefix:
            if event in ('loads', 'errors'):
                counts[event] += 1
            elif event == 'computed' or regs['bc']:
                counts[event].append(regs['bc'])
        if counts['header'] and not shell_trap:
            machine.call('bp_set', addr=poll, type='exec')
            shell_trap = True
        machine.call('debug_step', mode='into')
        machine.call('emu_run_for', ms=250)
    else:
        raise AssertionError((command, counts, sum_ranges, machine.call('cpu_state')))
    machine.call('bp_clear')

    context = (command, fixture.fault, counts, sum_ranges)
    body_passes, partial = divmod(sum(counts['buffered']), len(fixture.body))
    assert partial == 0, context
    assert counts['header'] == 1, context
    assert counts['entries'] == int(fixture.fault == 'intact'), context
    assert counts['errors'] == int(fixture.fault != 'intact'), context
    expected_body = int(fixture.fault != 'header')
    actual_body = fixture.packet[header_len:]
    assert counts['loads'] == expected_body, context
    assert counts['computed'] == ([checksum(actual_body)] if expected_body else []), context
    assert counts['local'] + counts['direct'] + body_passes == expected_body, context
    if expected_body:
        route = 'local' if fixture.kind == 'DRIVER' else 'buffered' if fixture.drive == 'A' else 'direct'
        if route == 'buffered':
            assert body_passes == 1 and len(counts['buffered']) > 1, context
        else:
            assert counts[route] == 1, context
    print(command, fixture.fault, counts, flush=True)
    return {'command': command, 'fault': fixture.fault, 'bytes': len(fixture.body), **counts}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--port', type=int, choices=range(19781, 19797))
    parser.add_argument('--system', type=Path, help='Системный образ, соответствующий символам bin')
    parser.add_argument('--fixtures-only', action='store_true', help='Собрать и проверить образы без Emu80')
    args = parser.parse_args()
    kernel = symbols('banked/KERNEL')
    test_files = list(fixtures(kernel))
    verify_fixtures(kernel, test_files)
    if args.fixtures_only:
        print(f'{len(test_files)} fixtures, lengths {[len(f.body) for f in test_files[::len(FAULTS)]]}')
        return
    bios, run, nc = map(symbols, ('BIOS', 'RUN', 'NC_CORE'))
    with lease(port=args.port, system=args.system,
               artifact_root=ROOT / '.local/run-checksums') as slot:
        verify_system(slot.media_dir / 'system-flash.bin')
        machine = Bench(slot.url)
        with machine.keep_alive():
            machine.call('emu_speed', factor=32)
            machine.stop_at(nc['ncBankInputPoll'])
            wait_for_nc(machine, kernel, nc['ncBankInputPoll'])
            save_fixtures(machine, kernel, test_files)
            machine.stop_at(nc['ncBankInputPoll'])
            machine.call('emu_reset')
            wait_for_nc(machine, kernel, nc['ncBankInputPoll'])
            rows = []
            for fixture in test_files:
                for via_run in (False, True):
                    shot = slot.artifacts / 'run-command.png' if len(rows) == 1 else None
                    rows.append(count_command(machine, kernel, bios, run, nc, fixture, via_run, shot))
            (slot.artifacts / 'checksums.json').write_text(json.dumps(rows, indent=2) + '\n', encoding='utf-8')
            print(f'PASS {len(rows)} запусков, {slot.artifacts}', flush=True)


if __name__ == '__main__':
    main()
