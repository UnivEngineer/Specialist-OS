"""Проверка SDPVV в видимом Emu80 на копиях штатного образа sd_spec.img."""
import argparse
import ctypes
import os
from pathlib import Path
import runpy
from tempfile import TemporaryDirectory

from mcp_pool import lease

ROOT = Path(__file__).resolve().parents[2]
BENCH = runpy.run_path(str(ROOT / 'source-apps/diskbench/check-emulator.py'))
NC = BENCH['symbols'](ROOT / 'bin/NC_CORE.sym')
DOS = BENCH['symbols'](ROOT / 'bin/banked/KERNEL.sym')
read_tree = runpy.run_path(str(ROOT / 'scripts/tests/check-nested-image.py'))['read_tree']
POLL = NC['ncBankInputPoll']
BUFFER = 0x3043  # Проверяем в том числе невыравненный буфер клиента.


def command(machine, text, shot, keys=None, interact=None):
    machine.call('bp_clear')
    machine.call('emu_run_for', ms=500)
    machine.tap('esc')
    machine.call('emu_run_for', ms=250)
    names = {' ': 'space', ':': 'colon', '.': 'period', '/': 'slash', '-': 'minus'}
    for ch in keys or text.lower():
        machine.tap(names.get(ch, ch))
    machine.stop_at(POLL)
    machine.until(POLL, page=6)
    actual = machine.read(NC['CMD_LINE'], len(text))
    assert actual.upper() == text.encode('ascii'), (text, actual)
    machine.screenshot(shot)
    machine.stop_at(NC['ncCommandRun'])
    machine.tap('enter')
    machine.until(NC['ncCommandRun'], page=6)
    if interact:
        # CLI возвращает управление NC до запуска внешней COM.
        interact(machine, shot.parent)
    else:
        machine.stop_at(NC['ncCommandResult'])
        state = machine.until(NC['ncCommandResult'], 120, page=6)
        assert not state['flags']['C'], (text, state)
    machine.stop_at(POLL)
    machine.until(POLL, 120, page=6)


def diskbench(machine, out):
    """Проверить ввод D, работу трёх DLL с резидентами и оба способа обмена."""
    sym = BENCH['symbols'](ROOT / 'source-apps/diskbench/build/DISKBEN.sym')
    machine.stop_at(sym['menu_drive'])
    machine.until(sym['menu_drive'], page=0)
    machine.call('bp_clear')
    machine.line('d')
    machine.call('emu_run_for', ms=1500)
    machine.screenshot(out / 'drive-d.png')
    assert machine.read(sym['v_drive'], 1) == bytes([3])
    assert machine.read(sym['v_technology'], 1) == bytes([DOS['DISK_TECH_SD']])
    # Стереть MAIN, выбрать ALL и заменить проверку первой цифрой.
    assert machine.read(sym['inputBuffer'], 2) == b'0\0'
    machine.tap('backspace')
    assert machine.read(sym['inputBuffer'], 1) == bytes(1)
    machine.line('3')
    for initial, value in (('2', ''), ('0', '1'), ('1', ''), ('8', '')):
        machine.call('emu_run_for', ms=500)
        assert machine.read(sym['inputBuffer'], 2) == initial.encode() + bytes(1)
        machine.line(value)
    machine.call('emu_run_for', ms=500)
    assert machine.read(sym['inputBuffer'], 2) == b'0\0'
    machine.screenshot(out / 'diskbench-menu.png')
    machine.stop_at(sym['exit_wait'])
    machine.line('')
    machine.until(sym['exit_wait'], 120, page=0)
    machine.screenshot(out / 'diskbench.png')
    assert machine.read(sym['v_fileKiB'], 1) == bytes([8])
    for index, name in enumerate(('MAIN', 'DOS', 'BANK')):
        stats = machine.read(sym['batchStats'] + index * 88, 88)
        ticks = [int.from_bytes(stats[n:n + 4], 'little') for n in (0, 10, 20, 30, 40, 44)]
        assert all(ticks), (name, ticks)
    machine.call('bp_clear')
    machine.call('emu_run_for', ms=250)
    machine.tap('space')


def raw_test(machine, data, base):
    # После клавиатурных тестов вызовы идут из MAIN через публичный шлюз MXOS.
    machine.write(0xfffc, bytes(1))

    def invoke(name, a=0, op=0, de=0, error=0):
        gateway = DOS['mx_callRegs'].to_bytes(2, 'little')
        number = DOS[name].to_bytes(2, 'little')
        # MVI A, a / CALL mx_callRegs / DW номер / JMP 2007h
        machine.write(0x2000, bytes([0x3e, a, 0xcd]) + gateway + number + bytes.fromhex('c30720'))
        machine.stop_at(0x2007)
        machine.call('regs_set', pc=0x2000, sp=0x8c00, bc=op << 8, de=de, hl=BUFFER)
        state = machine.until(0x2007, 10)
        regs = {k: v['dec'] for k, v in state['registers'].items()}
        assert state['flags']['C'] == bool(error) and regs['sp'] == 0x8c00, regs
        if error:
            assert regs['af'] >> 8 == error, regs
        return regs

    def raw(op, lba=0, error=0):
        return invoke('MXOS_DOS_RAW_IO', op=op, de=lba, error=error)

    for drive in (0, 2, 5, 7, 3):
        invoke('MXOS_DOS_FILE_GET_SET_DRIVE', a=drive, de=1)
        raw(2)
        if drive == 0:
            # Проверка общего пути B=5 на копии дискеты.
            raw(5)
    assert raw(3)['de'] == 4095
    assert raw(255)['bc'] == (DOS['DISK_TECH_SD'] << 8) | 7
    assert machine.read(BUFFER, 6) == b'SDPVV\0'
    for lba in (0, 1, 7, 43, 127, 128, 3171, 4094):
        raw(2, lba)
        pos = (base + lba) * 512
        assert machine.read(BUFFER, 512) == data[pos:pos + 512], lba
    block = bytes((i * 37 + 3) & 255 for i in range(512))
    machine.write(BUFFER, block)
    raw(1, 4094)
    machine.write(BUFFER, bytes(512))
    raw(2, 4094)
    assert machine.read(BUFFER, 512) == block
    block = bytes(x ^ 0x55 for x in block)
    machine.write(BUFFER, block)
    raw(5, 4094)
    raw(4)
    raw(2, 4094)
    assert machine.read(BUFFER, 512) == block
    for op, lba in ((1, 4095), (2, 65535), (7, 0)):
        raw(op, lba, DOS['DOS_ERR_ARGUMENT'])
    raw(2, 4093)
    assert machine.read(BUFFER, 512) == data[-1024:-512]
    return data[:-512] + block


def check(mode, source, seed):
    with lease(sd_pvv=source) as slot:
        assert slot.verify_owner()
        machine = BENCH['Bench'](slot.url)
        with machine.keep_alive():
            machine.call('emu_speed', factor=32)
            machine.call('emu_reset')
            machine.stop_at(POLL)
            machine.until(POLL, 120, page=6)
            machine.call('bp_clear')
            mounted = mode in ('bench', 'files', 'mbr', 'volume')
            image = slot.media_dir / 'sd-pvv.img'
            if mode in ('bench', 'files'):
                command(machine, 'KEYMAP JCUKEN', slot.artifacts / 'layout.png', 'lunxfz osglut')
            if mode == 'bench':
                command(machine, 'H:/BENCH/DISKBEN/DISKBEN.COM', slot.artifacts / 'bench-cmd.png',
                        interact=diskbench)
            if mode == 'files':
                for i, line in enumerate(('D:', 'COPY D:/GAMES/ZOO.RKS F:/ZOO.RKS',
                                          'COPY F:/ZOO.RKS D:/PVVTEST.RKS', 'C:', 'D:')):
                    command(machine, line, slot.artifacts / f'cmd{i}.png')
                machine.screenshot(slot.artifacts / 'drive.png')
            machine.write(0xfffd, bytes(1))
            assert machine.read(DOS['kernelSdDrive'], 1) == bytes([3 if mounted else 255])
            if mode in ('mbr', 'volume'):
                expected = raw_test(machine, seed, int(mode == 'mbr'))
                assert image.read_bytes() == expected
            if mode == 'invalid':
                assert image.read_bytes() == seed
            if mode == 'off':
                assert machine.read(0xfff5, 1) == b'\xff'
        if mode in ('bench', 'files'):
            # QFile хранит последнюю запись до seek/close. Проверяем образ
            # после штатного выхода из своего слота, без лишних CMD17 в госте.
            if not slot.verify_owner() or not slot.hwnd:
                raise RuntimeError('Потерян тестовый экземпляр Emu80')
            if not ctypes.windll.user32.PostMessageW(slot.hwnd, 0x0010, 0, 0):  # WM_CLOSE
                raise ctypes.WinError()
            status = slot.process.wait(timeout=10)
            assert status == 0, status
            result = image.read_bytes()
            assert result[:512] == seed[:512]
            files, dirs = read_tree(seed[512:], fat12=True)
            if mode == 'files':
                files['PVVTEST.RKS'] = files['GAMES/ZOO.RKS']
            assert read_tree(result[512:], fat12=True) == (files, dirs)
        print(mode, 'OK', slot.artifacts)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--seed', type=Path, default=Path(os.getenv('SPECIALIST_EMU80_DIR', '.')) / 'spec/sd_spec.img')
    source = parser.parse_args().seed
    seed = source.read_bytes()
    assert len(seed) == 4096 * 512 and seed[454:462] == bytes.fromhex('01000000ff0f0000')
    check('bench', source, seed)
    check('files', source, seed)
    check('mbr', source, seed)
    with TemporaryDirectory() as folder:
        volume = Path(folder) / 'volume.img'
        volume.write_bytes(seed[512:])
        check('volume', volume, seed[512:])
        # В BPB заявлен больший размер, чем в записи раздела.
        invalid = seed[:458] + bytes.fromhex('fe0f') + seed[460:]
        volume.write_bytes(invalid)
        check('invalid', volume, invalid)
    check('off', None, None)
    assert source.read_bytes() == seed


if __name__ == '__main__':
    main()
