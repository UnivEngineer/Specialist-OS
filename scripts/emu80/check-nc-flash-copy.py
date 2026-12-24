"""F5 из NC в видимом Emu80. Проверяет только одноразовые копии C: и H:."""
from pathlib import Path
import runpy
import re

from mcp_pool import lease

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / '.local/nc-flash-copy'
bench = runpy.run_path(str(ROOT / 'source-apps/diskbench/check-emulator.py'))
get_file = runpy.run_path(str(ROOT / 'scripts/emu80/check-copy.py'))['get_file']


def symbols(path):
    return {name: int(value, 16) for name, value in re.findall(
        r'^([\w.]+): EQU 0x([\da-fA-F]+)', path.read_text(), re.M)}


def check(banks, fault=False):
    page = 6 if banks > 1 else 0
    nc = symbols(ROOT / ('bin/NC_CORE.sym' if page else 'bin/NC.sym'))
    dos = symbols(ROOT / 'bin/banked/KERNEL.sym')
    driver = symbols(ROOT / 'bin/banked/LOCALDRV2.sym')
    label = ('EXEC' if page else 'MAIN') + ('-timeout' if fault else '')
    with lease(ram_banks=banks, artifact_root=OUT) as slot:
        assert slot.hwnd and slot.verify_owner()
        m = bench['Bench'](slot.url)
        m.call('debug_break')
        m.call('emu_speed', factor=32)
        m.call('emu_reset')
        disk = slot.media_dir / 'flash-disk.bin'
        original = disk.read_bytes()
        source = get_file((slot.media_dir / 'system-flash.bin').read_bytes(), 'README.TXT')[1]

        def stop(pc, bank=page):
            m.stop_at(pc)
            return m.until(pc, seconds=90, page=bank)['cpu_ticks']

        stop(nc['ncBankInputPoll' if page else 'mainLoop_cursorReady'])
        m.call('bp_clear')
        # Штатный образ и NC.CFG. README.TXT идёт после четырёх каталогов и BAT.
        for key in ['down'] * 5 + ['f5']:
            m.call('emu_run_for', ms=120)
            m.tap(key)
        m.call('emu_run_for', ms=600)
        m.stop_at(nc['copyFileInt'])
        m.tap('enter')
        start = m.until(nc['copyFileInt'], page=page)['cpu_ticks']
        assert m.read(nc['vars.input'], 14).split(b'\0')[0].upper() == b'H:\\README.TXT'
        assert m.read(nc['ncDialogActive'], 1) == b'\1'
        snapshot = m.read(nc['ncDialogRequest'], 4)
        m.stop_at(nc['ncFileopsLoop'])
        m.call('bp_set', addr=nc['ncDialogClose'], type='exec')
        m.until(nc['ncFileopsLoop'], page=page)
        assert m.read(nc['ncDialogRequest'], 4) == snapshot
        assert m.read(nc['ncProgressVisible'], 1) == b'\1'
        assert m.read(nc['ncProgressPhase'], 1)[0] == dos['FILEOPS_PHASE_PREPARE']
        stop(dos['fatFindClusterFirst'], 1)
        m.screenshot(OUT / f'{label}-prepare.png')
        allocated = stop(dos['fileCreate_prepareDone'], 1)
        assert allocated - start < 5 * 2_000_000, 'Повторный обход занятой части FAT'
        if fault:
            # Дождаться первого переданного блока. Для одной страницы AT2MXF
            # вместо чтения ВВ55 подать комплемент ожидаемого последнего байта.
            stop(nc['ncFileopsLoop'])
            assert m.read(nc['ncProgressPhase'], 1)[0] == dos['FILEOPS_PHASE_COPY']
            poll = driver['wcPoll']
            begin = stop(poll, 1)
            load = b'\x3a' + driver['IO_PROG_A'].to_bytes(2, 'little')
            assert m.read(driver['wcSample'], 3) == load
            m.write(driver['wcSample'], bytes.fromhex('79 2f 00'))
            timeout = stop(driver['wcTimeout'], 1)
            m.write(driver['wcSample'], load)
            assert timeout - begin == 65536 * 78 + 256 * 15
        stop(nc['ncFileopsDone'])
        end = stop(nc['copyFileErrorCode' if fault else 'ncRefreshDirty'])
        if fault:
            assert m.call('cpu_state')['registers']['af']['dec'] >> 8 == dos['DOS_ERR_IO']
        m.call('bp_clear')
        m.call('emu_run_for', ms=1800)
        m.screenshot(OUT / f'{label}-result.png')
        after = disk.read_bytes()
        if fault:
            size = int.from_bytes(original[11:13], 'little')
            first = int.from_bytes(original[14:16], 'little') * size
            last = first + original[16] * int.from_bytes(original[22:24], 'little') * size
            assert after[first:last] == original[first:last]
            try:
                get_file(after, 'README.TXT')
            except StopIteration:
                pass
            else:
                raise AssertionError('Осталась незавершённая копия')
        else:
            assert get_file(after, 'README.TXT')[1] == source
        print(f'{label} PASS, allocation complete {(allocated-start)/2e6:.3f}s, '
              f'total {(end-start)/2e6:.3f}s', flush=True)


if __name__ == '__main__':
    check(1)
    check(16)
    check(16, fault=True)
