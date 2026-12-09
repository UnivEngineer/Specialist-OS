"""Проверка таблиц, выбора KEYMAP и всех контактов матрицы на 8080."""
import os
from pathlib import Path
import re
import shutil
import subprocess
from tempfile import TemporaryDirectory

ROOT = Path(__file__).resolve().parents[2]
BIN = ROOT / "bin"
TICKS = (os.environ.get("Z88DK_TICKS") or shutil.which("z88dk-ticks")
         or "D:/Projects/RetroPC/Specialist/MySoft/z88dk/bin/z88dk-ticks.exe")


def symbols(name):
    return {k: int(v, 16) for k, v in re.findall(
        r"^([\w.]+): EQU 0x([0-9A-Fa-f]+)", (BIN / (name + ".sym")).read_text(), re.M)}


def check(tmp):
    bios, app = symbols("BIOS"), symbols("KEYMAP")
    mem = bytearray(65536)
    for name, addr in (("BIOS.sys", 0xc000), ("IO.main.bin", 0xf000), ("KEYMAP.i80", 0)):
        data = (BIN / name).read_bytes()
        mem[addr:addr+len(data)] = data
    original = (ROOT / "source/monitor2/originals/Monitor2.mon").read_bytes()[0x4a0:0x500]
    assert mem[0xc4a0:0xc500] == original
    assert mem[0xc60e:0xc610] == bytes.fromhex("00 c6")
    rf = bytes(mem[0xc600:0xc66c])
    word = lambda n: n.to_bytes(2, "little")
    call = lambda n: b"\xcd" + word(bios[n])

    def execute(body):
        program = b"\x31\x00\x8f" + body + b"\xc3\x00\x60"
        mem[0x2000:0x2000+len(program)] = program
        inp, out = tmp / "in.bin", tmp / "out.bin"
        inp.write_bytes(mem)
        subprocess.run([TICKS, "-m8080", "-pc", "2000", "-end", "6000", "-counter",
                        "1000000", "-output", str(out), str(inp)], check=True, capture_output=True)
        snap = out.read_bytes()
        assert snap[65542:65544] == word(0x6000)
        mem[:] = snap[:65536]

    def select(mode, table, expected, error=False):
        execute(b"\x3e" + bytes([mode]) + b"\x21" + word(table) + call("biosKeymap")
                + bytes.fromhex("f5 e1 22 00 70"))
        assert bool(mem[0x7000] & 1) == error and mem[0x7001] == expected

    def scan(koi, locks, shift):
        mem[0xffe1] = 0 if shift else 2
        probe = bytearray()
        for row in range(6):
            for col in range(12):
                dst = 0x7100 + (row * 12 + col) * 4
                probe += (b"\x0e" + bytes([6-row]) + b"\x11" + word(0xc4a0+col)
                          + call("keybScan3") + b"\x11" + word(koi << 8 | locks)
                          + call("keyDecode") + b"\xf5\xe1\x22" + word(dst)
                          + b"\x60\x6b\x22" + word(dst+2))
        execute(probe)
        return [tuple(mem[i:i+4]) for i in range(0x7100, 0x7100+72*4, 4)]

    latin = (b"zxcvbnm,./=\x7f", b"asdfghjkl;'\\", b"qwertyuiop[]", b"`1234567890-")
    shifted = (b"ZXCVBNM<>?+\x7f", b'ASDFGHJKL:"|', b"QWERTYUIOP{}", b"~!@#$%^&*()_")
    qwerty = original[:16] + b"".join(row + bytes(4) for row in latin) + original[-16:]
    cases = [(k, l, s) for k in (0, 255) for l in (0x3a, 0xba, 0x3b, 0xbb) for s in (0, 1)]
    reference = {case: scan(*case) for case in cases}
    for mode in (1, 1, 0, 1, 0):
        select(mode, app["qwertyRows" if mode else "jcukenRows"], mode)
        select(255, 0, mode)
        select(2, 0, bios["DOS_ERR_ARGUMENT"], True)
        table = qwerty if mode else original
        assert mem[0xc4a0:0xc500] == table and mem[0xc600:0xc66c] == rf
        for case in cases:
            koi, locks, shift = case
            for i, (flags, code, newlocks, raw) in enumerate(scan(*case)):
                row, col = divmod(i, 12)
                expected_flags, expected_code, expected_locks, _ = reference[case][i]
                if mode and 1 <= row <= 4 and not locks & 1:
                    c = latin[row-1][col]
                    lower = bool(locks & 128) != bool(shift)
                    if 97 <= c <= 122:
                        expected_code = c if lower else c-32
                    else:
                        expected_code = shifted[row-1][col] if shift else c
                assert (raw, code, flags & 0x41, newlocks) == (
                    table[row*16+col], expected_code, expected_flags & 0x41, expected_locks
                ), (mode, case, row, col, code, expected_code)
    print("KEYMAP PASS: C4A0/C600, query/error, 5 switches, 5760 matrix events")


if __name__ == "__main__":
    with TemporaryDirectory() as directory:
        check(Path(directory))
