"""Общая служба двух приводов ВГ93 в 8080 с раздельной механикой и общим регистром дорожки."""
from pathlib import Path
import re
import runpy
import struct

ROOT = Path(__file__).resolve().parents[2]
CPU = runpy.run_path(str(ROOT/'scripts/games/check-almaz-source.py'))['CPU']
exe = runpy.run_path(str(ROOT/'scripts/images/executable.py'))
raw = (ROOT/'bin/FLOPPYSVC.bin').read_bytes()
size, entry, fixes = struct.unpack_from('<3H', raw)
base, buffer = 0x2000, 0x4567
image = exe['Image'](raw[6:6+size], reloc_kind=exe['WORD16'],
                     relocations=exe['relocation_table'](raw[6+size:]))
code = exe['relocated_body'](image, base)
sym = {k:int(v,16) for k,v in re.findall(r'^(\w+): EQU 0x([\da-fA-F]+)',
       (ROOT/'bin/FLOPPY.sym').read_text(), re.M)}
cmd, track, sector, data, req, drive, side = (
    sym['IO_FDD_'+n] for n in ('CMD','TRACK','SECTOR','DATA','REQ','DRIVE','SIDE'))


class Controller(CPU):
    def __init__(self):
        super().__init__(bytes(0x3100-0x1efd))
        self.mem[base:base+size] = code
        self.heads = [17, 66]
        self.media = {}

    def transfer(self, unit, lba, op=2, error=0, status=None, delay=70):
        self.command = self.acks = self.holds = 0
        self.commands = []
        self.status = status
        self.delay = delay
        self.unit, self.lba = unit, lba
        self.mem[buffer-1:buffer+513] = b'\xa5'*514
        if op == 1:
            self.mem[buffer:buffer+512] = bytes((i*73+unit+lba+(i>>8))&255 for i in range(512))
        self.put_pair(2, buffer)
        self.put_pair(1, lba)
        self.r[0], self.r[7] = op, unit
        self.push(0)
        self.pc = base + entry
        self.until(0)
        assert self.sp == 0x7f00 and (self.cy, self.r[7]) == (bool(error), error)
        assert self.mem[buffer-1] == self.mem[buffer+512] == 0xa5
        if error or op == 4:
            assert self.holds == self.acks == 0
        else:
            assert self.acks == 512 and self.holds == (511 if op == 2 else 512)
            assert self.mem[buffer:buffer+512] == self.media[unit, lba]
        return self.commands

    def ready(self):
        return self.start + self.delay + self.acks*64

    def write_mem(self, addr, value):
        value &= 255
        if addr < 0xc000:
            return super().write_mem(addr, value)
        if addr == cmd:
            self.command = value
            self.commands.append(value)
            assert self.mem[drive] == self.unit
            if value == 9:
                self.heads[self.unit] = self.mem[track] = 0
            elif value == 0x19:
                assert self.mem[track] == self.heads[self.unit]
                self.heads[self.unit] = self.mem[track] = self.mem[data]
            elif value in (0x84, 0xa4):
                assert self.heads[self.unit] == self.mem[track] == self.lba//18
                assert self.mem[sector] == self.lba%9+1 and self.mem[side] == self.lba//9%2
                self.start = self.ticks + (10 if value == 0x84 else 13)
                self.payload = self.media.setdefault((self.unit, self.lba), bytearray(512))
        elif addr == req:
            assert self.command in (0x84, 0xa4) and self.acks < 512
            self.holds += 1
            self.ticks = max(self.ticks, self.ready()-13)
        elif addr == data and self.command == 0xa4 and self.acks < 512:
            self.payload[self.acks] = value
            self.acks += 1
        else:
            self.mem[addr] = value

    def step(self):
        op = self.mem[self.pc]
        if self.command in (0x84, 0xa4) and self.acks < 512:
            at = self.ticks + (13 if op == 0x3a else 7)
            self.mem[cmd] = self.status if self.status is not None else (3 if at >= self.ready() else 1)
        else:
            self.mem[cmd] = 0
        if op == 0x1a and self.pair(1) == data:
            assert self.command == 0x84 and 0 <= self.ticks+7-self.ready() <= 54
            self.r[7] = self.payload[self.acks]
            self.acks += 1
            self.pc += 1
            self.ticks += 7
        elif op == 0x37:
            self.cy = True
            self.pc += 1
            self.ticks += 4
        else:
            super().step()


def main():
    fdc = Controller()
    assert fdc.transfer(0, 18, 1) == [9, 0x19, 0xa4]
    assert fdc.transfer(1, 1439, 1) == [9, 0x19, 0xa4]
    assert fdc.transfer(0, 18) == [0x84]
    assert fdc.transfer(1, 1439) == [0x84]
    assert fdc.transfer(1, 18, 1) == [0x19, 0xa4]
    assert fdc.media[0, 18] != fdc.media[1, 18]
    for delay in range(80):
        fdc.transfer(delay%2, 18, delay=delay+0.001)
    for status, error in [(0x80,14), (0x10,1), (8,1), (1,1)]:
        fdc.transfer(1, 18, error=error, status=status)
        assert fdc.transfer(0, 18) == [0x84]
        assert fdc.transfer(1, 18) == [9, 0x19, 0x84]
    for lba in (0, 8, 9, 17, 18, 1439):
        for unit in (0, 1):
            fdc.transfer(unit, lba, 1)
            fdc.transfer(unit, lba)
    for unit, lba, op in [(2,0,2), (0,1440,1), (1,65535,2), (0,0,3)]:
        assert not fdc.transfer(unit, lba, op, error=7)
    assert not fdc.transfer(1, 0, 4)
    print(f'PASS: {size} bytes, two heads, 80 DRQ phases, read/write, bounds, timeout and independent recovery')


if __name__ == '__main__':
    main()
