"""Материалы игры и отдельная загрузочная дискета MX."""
import math
from pathlib import Path
import random
import runpy
import struct
import subprocess
import sys

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
OUT = ROOT / "bin/blackhole"
sys.path.insert(0, str(ROOT / "scripts/images"))
from executable import decode

FONT = {
    "F": "1f10101e101010", "G": "0f10101711110e",
    "A": "0e11111f111111", "B": "1e11111e11111e", "C": "0f10101010100f",
    "D": "1e11111111111e", "E": "1f10101e10101f", "H": "1111111f111111",
    "K": "11121418141211", "L": "1010101010101f", "N": "11191513111111",
    "O": "0e11111111110e", "P": "1e11111e101010", "Q": "0e11111115120d",
    "R": "1e11111e141211", "S": "0f10100e01011e", "T": "1f040404040404",
    "U": "1111111111110e", "W": "1111111515150a", "X": "11110a040a1111",
    "I": "0e04040404040e", "Y": "11110a04040404", "V": "11111111110a04",
    "0": "0e11131519110e", "1": "040c040404040e", "2": "0e11010204081f",
    "3": "1e01010e01011e", "4": "02060a121f0202", "5": "1f10101e01011e",
    "6": "0e10101e11110e", "7": "1f010204080808", "8": "0e11110e11110e",
    "9": "0e11110f01010e", " ": "00000000000000",
}


def artwork():
    def glyph(ch):
        return bytes(b << 2 for b in bytes.fromhex(FONT[ch]))
    header = " BLACK HOLE     LEFT     EATEN     LOST         "
    assert len(header) == 48
    (OUT / "header.bin").write_bytes(b"".join(bytes(3)+glyph(ch)+bytes(3) for ch in header))
    (OUT / "digits.bin").write_bytes(b"".join(glyph(ch)+bytes(1) for ch in "0123456789"))
    # Шесть размеров, восемь сдвигов. Четыре столбца по 18 байтов для POP.
    data = bytearray()
    for radius in range(3, 9):
        for shift in range(8):
            for col in range(4):
                for y in range(-8, 10):
                    ink = 0
                    for bit in range(8):
                        x = col*8 + bit - shift - 11
                        distance = math.hypot(x, y)
                        rim = radius - .65 - radius*.06 <= distance <= radius + .5
                        disk = abs(x) <= radius+3 and abs(y + x*.23) < .58
                        if rim or disk:
                            ink |= 128 >> bit
                    data.append(ink)
    (OUT / "ring.bin").write_bytes(data)
    (OUT / "compact-ring.bin").write_bytes(b"".join(data[i*576:i*576+54] for i in range(6)))
    (OUT / "q.bin").write_bytes(bytes(round(64*x/(x*x+y*y+9)**1.5)
                                       for y in range(12) for x in range(1, 12)))
    def lettering(name, text, top):
        points = [(128+3*(6*i+x-(3*len(text)-1)), top+3*y)
                  for i, ch in enumerate(text)
                  for y, row in enumerate(bytes.fromhex(FONT[ch]))
                  for x in range(5) if row & (16 >> x)]
        assert len(points) < 256
        (OUT / name).write_bytes(bytes(x for x, y in points)+bytes(y for x, y in points))
        return points

    title = lettering("title.bin", "BLACK HOLE", 58)
    lettering("scores.bin", "HIGH SCORES", 12)
    # Пробные частицы в центральном поле с мягким ядром радиуса 4.
    mu = 1600
    speeds = bytearray()
    for x, y in title:
        dx, dy = x-128, y-128
        omega = .85*math.sqrt(mu/(dx*dx+dy*dy+16)**1.5)
        speeds.extend(struct.pack("<hh", round(-256*dy*omega), round(256*dx*omega)))
    (OUT / "velocity.bin").write_bytes(b"".join(speeds[i::4] for i in range(4)))
    # Только модуль проекции X в четверти поля. У ядра нужны два байта.
    projection = bytearray()
    for y in range(2, 128, 4):
        for x in range(2, 128, 4):
            r2 = x*x+y*y
            a = 0x8000 if r2 <= 64 else round(256*mu*x/(r2+16)**1.5)
            projection.append(min(a, 255))
            if a >= 255:
                projection.extend(struct.pack("<H", a))
    (OUT / "projection.bin").write_bytes(projection)
    # Граница круга по строкам для перехода из таблицы рекордов.
    (OUT / "radius.bin").write_bytes(bytes(115+math.isqrt(127**2-y*y) for y in range(125)))
    rng = random.Random(580)
    lines = []
    for bit in range(8):
        lines.append(f"    ld b,{128 >> bit}")
        for _ in range(8):
            addr = 0x9000 + rng.randrange(48)*256 + rng.randrange(18, 254)
            lines.extend((f"    ld hl,0{addr:04X}h", "    ld a,(hl)", "    or b", "    ld (hl),a"))
    (OUT / "stars.inc").write_text("\n".join(lines)+"\n", encoding="ascii")


def irregular(seed):
    # У каждой частицы своё положение в секторе и смещение радиуса ±3,5 пикселя.
    radii = [880, 1230, 1470, 1800, 2150, 2460, 2800, 3030, 3420, 3830]
    speeds = [47, 69, 76, 89, 101, 111, 129, 139, 145, 145]

    def draw():
        nonlocal seed
        seed = (1664525*seed+1013904223) & 0xffffffff
        return seed >> 29

    points = []
    for group in range(5):
        phase = draw()
        for j in range(8):
            k = 2*group+j%2
            angle = (phase+8*j+draw()+.25)*math.pi/32
            dr = 64*draw()-224
            radius = (radii[k]+dr)*9//10
            speed = int(.78*(speeds[k]+int(dr/24)))
            c, s = math.cos(angle), math.sin(angle)
            # Один байт на ось с шагом в полпикселя. Начало в середине ячейки.
            x, y = (round(radius*u-.5)//32*32+16 for u in (c, s))
            points.append([x, y, round(-speed*s), round(speed*c)])
    for axis in (2, 3):
        drift = sum(p[axis] for p in points)
        for i, p in enumerate(points):
            correction = int(drift/(len(points)-i))
            p[axis] -= correction
            drift -= correction
    return points


def cloud(n):
    # Точки первой четверти кольца, остальные получены поворотами на 90°.
    # Центр между квантами координаты, чтобы сетка сохраняла симметрию.
    seeds = [(1230, 269, -12, 57), (679, 1060, -57, 37),
             (1493, 1392, -72, 77), (71, 2040, -104, 4),
             (2803, 710, -29, 116), (1480, 2484, -110, 65),
             (3528, 506, -20, 141), (2136, 2852, -103, 77)]
    if n == 40:
        # В каждой из этих конфигураций облако проверено на 1200 шагах.
        variants = [irregular(seed) for seed in (5984, 6906, 10423, 10915, 10935, 15597, 23053, 26370)]
        seeds = variants[0]
        (OUT / "phases.bin").write_bytes(b"".join(
            struct.pack("<BBbb", 128+x//32, 128+y//32, vx, vy)
            for points in variants for x, y, vx, vy in points))
    else:
        (OUT / "phases.bin").write_bytes(bytes(1))
    if n == 48:
        seeds = [(1128, 469, -29, 69), (742, 971, -55, 42), (157, 1212, -76, 10),
                 (1945, 1038, -62, 117), (1166, 1871, -111, 69), (73, 2204, -132, 4),
                 (2455, 150, -9, 140), (2051, 1357, -79, 119), (1097, 2201, -126, 63),
                 (3229, 1702, -74, 140), (1945, 3089, -133, 84), (140, 3648, -164, 6)]
    data = bytearray(1024)
    period = 5 if n == 40 else 4
    for i in range(n):
        group, j = divmod(i, n//period)
        if n == 40:
            x, y, vx, vy = seeds[i]
        elif n in (32, 48):
            quarter = n//period//4
            x, y, vx, vy = seeds[quarter*group+j%quarter]
            for _ in range(j//quarter):
                x, y, vx, vy = -1-y, x, -vy, vx
        else:
            angle = 2*math.pi*j/(n//4) + group*.54
            c, s = math.cos(angle), math.sin(angle)
            r, speed = (20+12*group)*64, (60+26*group)*math.sqrt(n/32)
            x, y, vx, vy = map(round, (r*c, r*s, -speed*s, speed*c))
        for axis, value in enumerate((32768+x, 32768+y, vx, vy)):
            struct.pack_into("<H", data, axis*256+i*2, value & 65535)
    struct.pack_into("<H", data, n*2, 744*64)
    struct.pack_into("<H", data, 256+n*2, 648*64)
    (OUT / "cloud.bin").write_bytes(data)
    (OUT / "compact-cloud.bin").write_bytes(
        b"".join(data[i*256:i*256+2*n+2] for i in range(4)))
    (OUT / "config.inc").write_text(f"    DEFINE BH_COUNT {n}\n    DEFINE BH_PERIOD {period}\n", encoding="ascii")


def diskette(exe):
    """Добавить файл в копию FAT12 с проверкой обеих FAT и всего дерева."""
    read = runpy.run_path(str(ROOT / "scripts/tests/check-nested-image.py"))["read_tree"]
    disk = bytearray((ROOT / "images/A-Floppy-720k-MX-System.img").read_bytes())
    original = read(disk, fat12=True)[0]
    sector, spc, reserved, copies, entries = struct.unpack_from("<HBHBH", disk, 11)
    fat = reserved*sector
    size = spc*sector
    length = sector*struct.unpack_from("<H", disk, 22)[0]
    root = fat + copies*length
    start = root + ((32*entries+sector-1)//sector)*sector
    assert copies == 2 and disk[fat:fat+length] == disk[fat+length:root]
    assert "BLKHOLE.EXE" not in original
    slot = next(i for i in range(root, root+32*entries, 32) if disk[i] in (0, 0xe5))
    count = (len(exe)+size-1)//size
    chain = []
    for cl in range(2, 2+(len(disk)-start)//size):
        pair = struct.unpack_from("<H", disk, fat+cl*3//2)[0]
        if (pair >> (4*(cl & 1))) & 0xfff == 0:
            chain.append(cl)
            if len(chain) == count:
                break
    assert len(chain) == count
    for i, (cl, following) in enumerate(zip(chain, chain[1:]+[0xfff])):
        shift = 4*(cl & 1)
        offset = fat+cl*3//2
        value = struct.unpack_from("<H", disk, offset)[0] & ~(0xfff << shift)
        struct.pack_into("<H", disk, offset, value | (following << shift))
        at = start+(cl-2)*size
        disk[at:at+size] = exe[i*size:(i+1)*size].ljust(size, b"\0")
    disk[fat+length:root] = disk[fat:fat+length]
    disk[slot:slot+32] = b"BLKHOLE EXE" + bytes(21)
    struct.pack_into("<HI", disk, slot+26, chain[0], len(exe))
    assert read(disk, fat12=True)[0] == original | {"BLKHOLE.EXE": exe}
    (OUT / "A-BlackHole.img").write_bytes(disk)


def build_exe(n):
    artwork()
    cloud(n)
    subprocess.run(["powershell.exe", "-NoProfile", "-File", HERE / "game.ps1"], cwd=HERE, check=True)
    exe = (ROOT / "bin/BLKHOLE.EXE").read_bytes()
    image = decode(exe, "exe")
    assert image.flags == 4 and image.load == image.entry == 0 and image.memory_end == 0x8a00
    assert image.bss == 0x8800-len(image.data)
    assert image.data == (ROOT / "bin/BLKHOLE.i80").read_bytes()
    return exe


def build(n):
    exe = build_exe(n)
    diskette(exe)
    print(f"BLKHOLE.EXE: {len(exe)} B, N={n}, {OUT / 'A-BlackHole.img'}")


def build_flash():
    """Штатный H: собирается независимо от наличия дискеты MX."""
    OUT.mkdir(parents=True, exist_ok=True)
    build_exe(40)


if __name__ == "__main__":
    cached = runpy.run_path(str(ROOT / "scripts/build/build_cache.py"))["python_build"]
    inputs = [HERE / "game.ps1", ROOT / "scripts/build/build-if-needed.ps1"]
    inputs += [ROOT / "scripts/images" / name for name in ("cpu.ps1", "cpu.py", "executable.ps1", "executable.py")]
    outputs = [ROOT / "bin" / f"BLKHOLE.{ext}" for ext in ("cpu", "i80", "EXE", "sym", "lst")]
    sys.exit(cached(__file__, "Black Hole", build_flash, inputs=inputs, asm=[HERE / "BLACKHOLE.asm"],
                    outputs=outputs, exclude=[OUT]))
