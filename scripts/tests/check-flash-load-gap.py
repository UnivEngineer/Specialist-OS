"""Интервал от команды A0h до данных AT29 для системной и внешней flash."""
from pathlib import Path
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
BIN = ROOT / 'bin'
TICKS = Path('D:/Projects/RetroPC/Specialist/MySoft/z88dk/bin/z88dk-ticks.exe')


def symbols(path):
    return {k: int(v, 16) for k, v in re.findall(
        r'^([\w.]+): EQU 0x([\da-fA-F]+)', path.with_suffix('.sym').read_text(), re.M)}


def word(value):
    return value.to_bytes(2, 'little')


def system():
    # AT512KS после A0h использует собственный цикл, одинаковый для 128 и 256 байт.
    path = BIN / 'FlashSys.i80'
    data, s = path.read_bytes(), symbols(path)
    data = data[s['resident_file']:]
    loop = s['ProgramLength']
    assert data[loop-9:loop] == bytes.fromhex('3e a0 32 55 55 3a') + word(s['v_chunkEnd']) + b'\x4f'
    assert data[loop:s['ProgramEnd']] == bytes.fromhex('7e 12 23 13') * 4 + bytes.fromhex('7b b9 c2') + word(loop)
    first = 13 + 5 + 7 + 7
    repeat = 5 + 5 + 5 + 4 + 10 + 7 + 7
    assert max(first, repeat) < 300
    print(f'AT512KS: {first} / {repeat} ticks')


def external(kind, image):
    path = BIN / f'banked/LOCALDRV{kind}.bin'
    data, s = path.read_bytes(), symbols(path)
    base = s['Driver']
    mem = bytearray(65536)
    mem[base:base+len(data)] = data

    # Стек сразу после фронта /WE последнего байта SDP. Измеряем от RET
    # до завершения первой записи WRITE_0, включая настройку портов и адреса.
    def after_call(name):
        return base + data.rindex(b'\xcd' + word(s[name])) + 3

    release = b'\x3e\x0d\x32' + word(s['IO_PROG_MODE']) + b'\xc9'
    start = mem.index(release, s['WriteByteToChip']) + len(release) - 1
    stack = word(after_call('WriteByteToChip')) + word(0x1534) + word(after_call('DisableWriteProtection'))
    mem[0x8000:0x8006] = stack
    for loop, src in [('WriteAlignedLoop', 0x4000), ('WriteLoop', 0x4001)]:
        end = mem.index(b'\x36\x0c', s[loop]) + 2
        stub = b'\x31\x00\x80\x21' + word(src) + b'\xc3' + word(start)
        mem[0x8100:0x8100+len(stub)] = stub
        image.write_bytes(mem)
        result = subprocess.check_output([TICKS, '-m8080', '-pc', '8100', '-start', f'{start:x}',
                                          '-end', f'{end:x}', '-counter', '2000', image], timeout=10)
        ticks = int(result)
        print(f'LOCALDRV{kind} {loop}: {ticks} ticks')
        assert 0 < ticks < 300  # tBLC = 150 мкс на 2 МГц.


if __name__ == '__main__':
    system()
    with tempfile.TemporaryDirectory() as temp:
        for index in (1, 2):
            external(index, Path(temp) / 'flash.bin')
