"""Проверить C42Dh и прокрутку в MX/STD и восстановление верхних экранных входов."""
from pathlib import Path
import runpy
import struct
import sys

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT/'scripts/games'))
from campaign_guest import Guest, symbols
from mcp_pool import lease

build = ROOT/'bin'
b = symbols(build, 'BIOS')
output = ROOT/'.local/bios-local-move'
profile = tuple(runpy.run_path(str(ROOT/'scripts/tests/mem-image.py'))['read_main_copy_profile'](build, b))
word = lambda n: n.to_bytes(2, 'little')
with lease(port=19795, system=ROOT/'images/C-Flash-512k-MMX-System-Emu80.bin',
           disk=ROOT/'images/H-Flash-2M-Games.bin', artifact_root=output) as slot:
    g = Guest(slot, slot.artifacts, build, 'MAIN', {}, {})
    with g.keep_alive():
        assert g.shell(reset=True)
        # NC может остановиться в EXEC. Все пробы вызывают исторический вход MAIN.
        g.write(0xfffc, bytes(1))
        def invoke(entry, src, dest, count, std):
            start = 0x4800
            code = (b'\x3e\x03\x32\xff\xff' if std else b'') + b'\xcd' + word(entry)
            g.write(start, code)
            g.points(start+len(code))
            g.call('regs_set', pc=start, sp=0x5800, hl=src, de=count, bc=dest)
            assert g.advance(1500) == start+len(code)
            regs = g.regs()
            if std:
                g.write(0xf7fc, bytes(1))
            assert regs['sp'] == 0x5800
            return regs
        for std in (False, True):
            for src, dest, size in ((0x6030,0x6023,0),(0x6040,0x601f,1),(0x6031,0x6020,31),
                                    (0x6020,0x6031,32),(0x6101,0x6040,513),(0x6040,0x6101,513)):
                base = 0x6000
                data = bytearray((i*19+i//16)&255 for i in range(1024))
                g.write(base,data)
                regs = invoke(b['mon2_memcpy_bc_hl'],src,dest,src+size,std)
                data[dest-base:dest-base+size] = data[src-base:src-base+size]
                assert g.read(base,len(data)) == data and regs['hl']==src+size and regs['bc']==dest+size
            for src, dest in ((0x900a,0x9000),(0x9000,0x900a)):
                frame = bytearray((i*11+i//256)&255 for i in range(12288))
                g.write(0x9000,frame)
                invoke(b['uiCopyRect'],src,dest,48*256+246,std)
                for col in range(48):
                    a, z = src-0x9000+col*256,dest-0x9000+col*256
                    frame[z:z+246] = frame[a:a+246]
                assert g.read(0x9000,12288) == frame

        mutable = {b[name] + offset for name in ('memFixedVector', 'memFixedCallerSP') for offset in (1, 2)}
        exec_page = None
        for hardware_reset in (False, True):
            for address, body in profile:
                g.write(address, bytes(len(body)))
            if not hardware_reset:
                g.write(0xffff, bytes([3]))
                g.call('regs_set', pc=b['mon2_init'], sp=0x5800)
            shell = g.shell(reset=hardware_reset)
            assert shell, (hardware_reset, g.regs())
            if shell == 'NC EXEC':
                exec_page = g.read(b['bankPage'], 1)[0]
            g.write(0xfffc, bytes(1))
            for address, body in profile:
                restored = g.read(address, len(body))
                assert all(restored[i] == v for i, v in enumerate(body) if address + i not in mutable)

        def select(page):
            g.write(0xfffd if page else 0xfffc, bytes([page - 1 if page else 0]))

        def far_copy(source_page, source, target_page, target, size):
            select(0)
            g.write(0x6000, struct.pack('<BHBHH', source_page, source, target_page, target, size))
            regs = invoke(b['mx_memcpyFar'], 0x6000, 0x1234, 0x5678, False)
            assert not regs['af'] & 1
            assert (regs['hl'], regs['bc'], regs['de']) == (0x6000, 0x1234, 0x5678)

        address = b['DOS_BANK_PARTIAL_ADDR']
        initial = bytes((i * 19 + i // 32) & 255 for i in range(1024))
        window = initial[:32]
        for page in dict.fromkeys((1, 3, exec_page) if exec_page else (1, 3)):
            select(page)
            saved = g.read(address, len(initial))
            for source, target in ((0, 1), (1, 0), (0, 2)):
                for size in (1, 3, 4, 5, 31, 32, 33, 63, 255, 256, 257, 513):
                    select(page)
                    g.write(address, initial)
                    g.write(0xffc0, window)
                    far_copy(page, address + source, page, address + target, size)
                    expected = bytearray(initial)
                    expected[target:target + size] = initial[source:source + size]
                    select(page)
                    assert g.read(address, len(initial)) == expected, (page, source, target, size)
                    assert g.read(0xffc0, 32) == window
            g.write(address, saved)
        for size in (31, 32, 63, 95, 255):
            select(3)
            g.write(address, initial)
            select(4)
            g.write(address, bytes(len(initial)))
            far_copy(3, address, 4, address, size)
            select(4)
            assert g.read(address, len(initial)) == initial[:size] + bytes(len(initial) - size)
        select(0)
        print('C42Dh, screen rectangles MX/STD, DOS/DATA MOVE, CPM32 tail, warm recovery: PASS')
        if exec_page:
            print(f'EXEC MOVE: PASS (page {exec_page})')
