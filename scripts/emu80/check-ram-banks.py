"""Холодный и тёплый старт MMX, логические блоки RAM-диска и физические банки."""
import argparse
from pathlib import Path
import runpy
import struct
from mcp_pool import lease

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / '.local/banks-emu'
bench = runpy.run_path(str(ROOT / 'source-apps/diskbench/check-emulator.py'))
symbols = bench['symbols']
kernel = symbols(ROOT / 'bin/banked/KERNEL.sym')
boot = symbols(ROOT / 'bin/bootstrap/BOOT.sym')
nc = symbols(ROOT / 'bin/NC_CORE.sym')
cli = symbols(ROOT / 'bin/CLI.sym')
files = runpy.run_path(str(ROOT / 'scripts/emu80/file-api.py'))
main = symbols(ROOT / 'bin/NC.sym')


def verify(count, full=False):
    system = None
    if full:
        assert count >= 2
        # Только в копии AUTOEXEC внутри тестового слота. Диск занимает всё ДОЗУ,
        # кроме DOS. До запуска NC останавливаемся на следующей команде.
        rom = (ROOT / 'images/C-Flash-512k-MMX-System-Emu80.bin').read_bytes()
        old = b'RAMDISK.COM -LETTER F'
        new = f'RAMDISK.COM -P {count-1}'.encode()
        assert rom.count(old) == 1 and len(new) <= len(old)
        system = OUT / f'full-{count}.bin'
        system.write_bytes(rom.replace(old, new.ljust(len(old))))
    with lease(size=8, artifact_root=OUT, ram_banks=count, system=system) as slot:
        assert slot.hwnd and slot.verify_owner()
        m = bench['Bench'](slot.url)

        def stop(pc, page=None):
            m.stop_at(pc)
            return m.until(pc, 80, page=page)['registers']

        def bank(number):
            m.write(0xfffd, bytes([number]))

        def check_start(warm):
            m.call('bp_clear')
            m.call('emu_reset')
            if count == 256 and not warm:
                stop(boot['installPages'])
                m.call('bp_clear')
                m.call('emu_run_for', ms=150)
                def counter():
                    return b''.join(m.read(column * 256 + 162, 16)
                                    for column in range(0xa6, 0xaa))
                first = counter()
                m.screenshot(OUT / 'count-start.png')
                stop(boot['installDosProfile'])
                assert any(first) and first != counter()
                m.screenshot(OUT / 'count-end.png')
            stop(boot['bootBiosStart'])
            assert m.read(kernel['bankPageCount'], 1) == bytes([count % 256])
            assert m.read(boot['BIOS_BOOT_WARM'], 1) == bytes([warm])
            if warm:
                return
            if full:
                stop(kernel['memoryRamDiskReady'], 1)
            elif count - 1 - pages < 2:
                stop(main['mainLoop'], 0)
            else:
                stop(nc['ncBankInputPoll'], min(pages, 16) + 2)
            m.screenshot(OUT / f'{count}-{pages}.png')

        def check_files():
            # Пять файлов пересекают первый хвост FE00h. Содержимое различается
            # и между файлами, и между соседними секторами.
            m.call('bp_clear')
            m.call('emu_run_for', ms=500)
            m.stop_at(cli['cliPrompt'])
            m.tap('f10')
            m.until(cli['cliPrompt'], 100, page=0)

            def call(op, **kwargs):
                return files['main_call'](m, kernel, op, **kwargs)

            for writing in (True, False):
                for i in range(5):
                    data = bytes((x ^ (x >> 8) ^ i) & 255 for x in range(15001))
                    m.write(0x3400, f'F:\\BANK{i}.BIN'.encode() + bytes(1))
                    m.write(0x3200, struct.pack('<3H', 0x3400, 0x4000, len(data)) + bytes(34))
                    m.write(0x4000, data if writing else bytes(len(data)))
                    files['path_io'](m, call, kernel, 0x3200, writing)
                    assert int.from_bytes(m.read(0x3206, 2), 'little') == len(data)
                    if not writing:
                        assert m.read(0x4000, len(data)) == data

        def sector(lba, mode, error=None):
            # Вызываем собранный драйвер из DOS, используя временную область
            # и стек тестового слота. После проверки выполняется Reset.
            bank(0)
            m.write(0xb000, b'\xcd' + struct.pack('<H', kernel['dosRamDriver']))
            m.call('regs_set', pc=0xb000, sp=0xeef0, bc=mode << 8, de=lba, hl=0xb100)
            af = stop(0xb003, 1)['af']['dec']
            assert bool(af & 1) == (error is not None), (count, lba, mode, af)
            if error is not None:
                assert af >> 8 == error, (count, lba, mode, af, error)

        pages = min(4, max(1, count - 3)) if count > 1 else 0
        pages = max(pages, count - 1 - kernel['MEM_ALLOC_RECORDS'])
        if full:
            pages = count - 1
        m.call('debug_break')
        m.call('emu_speed', factor=32)
        try:
            check_start(False)
            if count == 256 and not full:
                check_files()
            bank(0)
            assert m.read(kernel['memoryRamPages'], 1) == bytes([pages])
            assert m.read(kernel['memoryRamOwner'], 1) == bytes([int(pages > 0)])
            if pages:
                for index in sorted({0, pages - 1, 15, 16, 127, 128, 144}):
                    if index >= pages:
                        continue
                    physical = index + 1 if index < 16 else count - 1 - (index - 16)
                    lba = index * 256 + 253
                    data = bytes((x ^ index for x in range(256)))
                    bank(0)
                    m.write(0xb100, data)
                    sector(lba, 1)
                    bank(physical)
                    assert m.read(0xfd00, 256) == data, (index, physical)
                    bank(0)
                    m.write(0xb100, bytes(256))
                    sector(lba, 2)
                    assert m.read(0xb100, 256) == data
                for bad in (254, 255, pages * 256):
                    sector(bad, 1, kernel['DOS_ERR_ARGUMENT'])
            else:
                sector(0, 2, kernel['DOS_ERR_NO_MEDIA'])
            bank(count - 1)
            marker = m.read(0xffbe, 1)
            check_start(True)
            bank(count - 1)
            assert m.read(0xffbe, 1) == marker
            print(f'PASS {count} banks, F: {pages}', flush=True)
        except Exception:
            m.screenshot(OUT / f'failed-{count}.png')
            raise


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('counts', type=int, nargs='*')
    parser.add_argument('--full', action='store_true')
    args = parser.parse_args()
    if not args.counts:
        args.counts = [256] if args.full else [1, 16, 17, 127, 128, 255, 256]
    if args.full and 1 in args.counts:
        parser.error("Для -P нужен хотя бы один банк сверх DOS")
    OUT.mkdir(exist_ok=True, parents=True)
    for count in args.counts:
        verify(count, args.full)
