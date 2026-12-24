"""Материалы игры и отдельная загрузочная дискета MX."""
import math
from pathlib import Path
import random
import re
import runpy
import struct
import subprocess
import sys

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
OUT = ROOT / "bin/blackhole"
DIST = ROOT / "assets/games/families/blackhole/builds"
DOWNLOADS = (DIST / "BlkHole.exe", DIST / "BlkHole.rks")
sys.path.insert(0, str(ROOT / "scripts/images"))
from executable import Image, decode, encode

LEGACY = {"std": ("STD", 2), "ramfos": ("RF", 4)}
SCORE_FONT = ROOT / "assets/system-rom/fonts/6x8-KOI8.pf"
RAMFOS_BUILDER = ROOT / "scripts/images/build-ramfos.py"
RAM_DISK = OUT / "BLKHOLE.ramdisk"

FONT = {
    "F": "1f10101e101010", "G": "0f10101711110e",
    "A": "0e11111f111111", "B": "1e11111e11111e", "C": "0f10101010100f",
    "D": "1e11111111111e", "E": "1f10101e10101f", "H": "1111111f111111",
    "K": "11121418141211", "L": "1010101010101f", "N": "11191513111111",
    "O": "0e11111111110e", "P": "1e11111e101010", "Q": "0e11111115120d",
    "R": "1e11111e141211", "S": "0f10100e01011e", "T": "1f040404040404",
    "U": "1111111111110e", "W": "1111111515150a", "X": "11110a040a1111",
    "I": "0e04040404040e", "Y": "11110a04040404", "V": "11111111110a04",
    "M": "111b1515111111",
    "0": "0e11131519110e", "1": "040c040404040e", "2": "0e11010204081f",
    "3": "1e01010e01011e", "4": "02060a121f0202", "5": "1f10101e01011e",
    "6": "0e10101e11110e", "7": "1f010204080808", "8": "0e11110e11110e",
    "9": "0e11110f01010e", " ": "00000000000000",
}


DISK_MU = 896
DISK_SOFT = 10
DISK_SPEEDS = (.10, .30, .55, .85, .82, .40, .73, .85)


def artwork():
    def glyph(ch):
        return bytes(b << 2 for b in bytes.fromhex(FONT[ch]))
    maps = ("GALAXY", "CLUSTER", "SOLAR SYSTEM", "TWIN GALAXY", "BINARY STAR")
    header = "".join(name.center(12) for name in maps) + " LEFT    EATEN    LOST    SCORE    "
    assert len(header) == 5*12+35
    (OUT / "header.bin").write_bytes(b"".join(glyph(ch) for ch in header))
    (OUT / "start.bin").write_bytes(b"".join(glyph(ch) for ch in "PRESS ANY KEY TO START"))
    (OUT / "digits.bin").write_bytes(b"".join(glyph(ch)+bytes(1) for ch in "0123456789"))
    # Встроенный шрифт рекордов в обеих версиях без служб MXOS2.
    font = SCORE_FONT.read_bytes()
    (OUT / "font.bin").write_bytes(bytes(
        sum(((font[8*ch+y] >> bit) & 1) << (7-y) for y in range(8))
        for ch in range(32, 127) for bit in range(4, -1, -1)))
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
    # Каждый блик начинается на существующем пикселе. Дополнительные
    # биты остаются в том же байте с общим атрибутом цвета.
    glints = bytearray()
    for radius in range(3, 9):
        def nearest(x, y):
            return min(rim, key=lambda p: (p[0]-x)**2+(p[1]-y)**2)
        rim = [(x, y) for x in range(-radius, radius+1) for y in range(-radius, radius+1)
               if radius-.65-radius*.06 <= math.hypot(x, y) <= radius+.5]
        for phase in range(8):
            angle = phase*math.tau/8
            # Две дуги разной длины и сгусток на наклонной полосе диска.
            for delta in (0, -.95/radius, -1.9/radius, math.pi):
                a = angle+delta
                x, y = nearest(radius*math.cos(a), radius*math.sin(a))
                glints.extend((x+11, y+8))
            # На радиусе 6 небольшой сдвиг разделяет две фазы при X mod 8 = 2.
            x = round((radius+3)*math.cos(angle+(.6 if radius == 6 else .4)))
            glints.extend((x+11, 8-round(x*.23)))
    (OUT / "glints.bin").write_bytes(glints)
    (OUT / "compact-ring.bin").write_bytes(b"".join(data[i*576:i*576+54] for i in range(6)))
    (OUT / "q.bin").write_bytes(bytes(round(64*x/(x*x+y*y+9)**1.5)
                                       for y in range(12) for x in range(1, 12)))
    # Четверть поля Солнца. В таблице соседствуют проекции на обе оси.
    field = bytearray()
    for j in range(20):
        for i in range(20):
            x, y = i+.5, j+.5
            scale = 2048/(x*x+y*y+36)**1.5
            field.extend((round(scale*x), round(scale*y)))
    assert max(field) == 22
    (OUT / "solar.bin").write_bytes(field)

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
    # Часть букв стартует с малым угловым моментом и падает первой.
    speeds = bytearray()
    for i, (x, y) in enumerate(title):
        dx, dy = x-128, y-128
        omega = DISK_SPEEDS[i % 8]*math.sqrt(DISK_MU/(dx*dx+dy*dy+DISK_SOFT**2)**1.5)
        speeds.extend(struct.pack("<hh", round(-256*dy*omega), round(256*dx*omega)))
    (OUT / "velocity.bin").write_bytes(b"".join(speeds[i::4] for i in range(4)))
    # Знак и корень из модуля проекции. Для массы 64 ускорение равно коду²/4.
    projection = bytearray()
    for y in range(126, 0, -4):
        for x in range(126, 0, -4):
            r2 = x*x+y*y
            code = round(math.sqrt(1024*DISK_MU*x/(r2+DISK_SOFT**2)**1.5))
            assert code <= 64
            projection.append(128 if r2 <= 40 else code)
    (OUT / "projection.bin").write_bytes(projection)
    rates = bytes(round(.94*256*math.sqrt(DISK_MU/(r*r+DISK_SOFT**2)**1.5)) for r in range(160))
    (OUT / "rates.bin").write_bytes(rates)
    rng = random.Random(580)
    (OUT / "stars.bin").write_bytes(b"".join(
        struct.pack("<H", 0x9000 + rng.randrange(48)*256 + rng.randrange(18, 254)) for _ in range(64)))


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
    return balance(points)


def balance(points):
    for axis in (2, 3):
        drift = sum(p[axis] for p in points)
        for i, p in enumerate(points):
            correction = int(drift/(len(points)-i))
            p[axis] -= correction
            drift -= correction
    return points


def cluster(seed):
    # Проекция сферического гауссова облака. Угол скорости не зависит от
    # положения, дисперсия падает к краям. Убираем остаточное вращение.
    rng = random.Random(seed)
    points = []
    while len(points) < 40:
        x, y = (32*rng.randrange(-119, 120)+16 for _ in range(2))
        r2 = (x*x+y*y)/64**2
        if r2 > 58**2 or rng.random() > math.exp(-r2/(2*23**2)):
            continue
        if any((x-u)**2+(y-v)**2 < (4*64)**2 for u, v, *_ in points):
            continue
        angle = rng.random()*math.tau
        speed = (45+70*rng.random())/(1+r2/34**2)**.25
        points.append([x, y, speed*math.cos(angle), speed*math.sin(angle)])
    omega = sum(x*vy-y*vx for x, y, vx, vy in points)/sum(x*x+y*y for x, y, *_ in points)
    quantized = balance([[x, y, round(vx+omega*y), round(vy-omega*x)] for x, y, vx, vy in points])
    # Увеличиваем разброс уже квантованных скоростей, сохраняя нулевой импульс.
    return balance([[x, y, round(1.3*vx), round(1.3*vy)] for x, y, vx, vy in quantized])


STAR_MASS = 1000
PLANET_MASS = BELT_MASS = 1
SOLAR_SCALE = 125  # Единица поля 64, G = 64/125 в пикселях и кадрах.


def solar():
    # Смещения в полупикселях, скорости в 1/64. Наборы подобраны для
    # поля с шагом 4. Внутренний пояс лежит между Марсом и Юпитером.
    planets = [
        (24, 9, -42, 114), (19, 30, -118, 102), (-19, 42, -158, -76),
        (-44, 31, -118, -140), (-76, -27, 52, -174), (-24, -85, 168, -50),
        (18, -95, 174, 36), (81, -62, 108, 136),
    ]
    asteroids = [
        (62, 15, -42, 170), (56, 41, -96, 162), (32, 55, -156, 98),
        (14, 68, -178, 54), (-13, 62, -178, -22), (-45, 54, -148, -116),
        (-59, 26, -74, -166), (-70, -1, -14, -184), (-62, -19, 34, -176),
        (-47, -53, 134, -122), (-29, -58, 170, -74), (1, -70, 188, -12),
        (26, -59, 162, 68), (53, -45, 124, 132), (60, -22, 70, 168),
    ]
    kuiper = [
        (109, 23, -26, 166), (103, 57, -72, 154), (66, 90, -134, 102),
        (31, 113, -162, 54), (-23, 109, -168, -34), (-61, 101, -150, -80),
        (-89, 68, -104, -136), (-112, 38, -54, -162), (-110, -26, 38, -166),
        (-95, -71, 96, -138), (-68, -90, 130, -108), (-29, -115, 164, -50),
        (13, -112, 170, 12), (66, -98, 142, 92), (91, -66, 110, 126),
        (114, -31, 44, 162),
    ]
    return [[16, 16, 0, 0]] + [[16+32*x, 16+32*y, vx, vy]
                              for x, y, vx, vy in planets+asteroids+kuiper]


def twin():
    # Каждая группа содержит четыре звезды одной спирали и их отражения
    # в другой. У центров противоположные скорости, суммарный импульс нулевой.
    points = []
    for group in range(5):
        arm = []
        for j in range(4):
            k = group+5*(j//2)
            radius = 4+1.6*k
            angle = .52*k+(j % 2)*math.pi
            speed = 64*.63*radius*math.sqrt(256/(radius*radius+24**2)**1.5)
            c, s = math.cos(angle), math.sin(angle)
            x, y = (round(2*(offset+radius*u)-.5)*32+16 for offset, u in ((23, c), (7, s)))
            arm.append([x, y, round(-speed*s), round(speed*c)-40])
        points.extend(arm)
        points.extend([[-v for v in point] for point in arm])
    return points


def binary():
    # Смещения в полупикселях, скорости в 1/64. Две звезды вращаются
    # вокруг барицентра, затем идут восемь планет и два пояса по 15 тел.
    orbits = [
        (  17,    0,    6,  110), ( -18,   -1,   -6, -110), (  84,   -2,    2,  236),
        (  50,   49, -174,  178), (  18,   79, -234,   54), ( -51,   60, -208, -174),
        ( -79,   -4,   12, -250), ( -62,  -91,  196, -132), (   7,  -94,  254,   20),
        (  78,  -77,  166,  170), (  99,   25,  -56,  226), (  67,   47, -144,  208),
        (  43,   64, -214,  144), (  11,  106, -238,   24), ( -31,   58, -246, -132),
        ( -56,   50, -178, -198), ( -70,   29, -100, -240), ( -72,  -30,  102, -246),
        ( -60,  -49,  170, -212), ( -46,  -62,  206, -152), ( -26,  -64,  246,  -98),
        (  48,  -76,  220,  142), (  45,  -67,  218,  150), (  60,  -61,  168,  166),
        (  81,  -12,   36,  250), (  93,   61, -136,  204), (  70,   95, -192,  140),
        (  41,  113, -222,   82), ( -27,  121, -226,  -50), ( -57,  108, -214, -112),
        (-108,   64, -114, -190), (-120,   -1,    2, -234), (-119,  -25,   48, -232),
        ( -97,  -79,  146, -182), ( -52, -110,  216, -102), (  -7, -115,  238,  -12),
        (  38, -107,  232,   84), (  58,  -96,  212,  130), ( 102,  -52,  108,  216),
        ( 118,   19,  -38,  230),
    ]
    return [[16+32*x, 16+32*y, vx, vy] for x, y, vx, vy in orbits]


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
        variants.append(cluster(53))
        seeds = variants[0]

        def packed(points, step=1):
            assert len(points) == n
            assert all(vx % step == vy % step == 0 for x, y, vx, vy in points)
            return b"".join(struct.pack("<BBbb", 128+x//32, 128+y//32, vx//step, vy//step)
                            for x, y, vx, vy in points)

        (OUT / "phases.bin").write_bytes(
            b"".join(map(packed, variants))+packed(solar(), step=2)+packed(twin())+packed(binary(), step=2))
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
        b"".join(data[i*256:i*256+2*n+2] for i in range(4)) if n != 40 else b"")
    (OUT / "config.inc").write_text(
        f"    DEFINE BH_COUNT {n}\n    DEFINE BH_PERIOD {period}\n"
        f"STAR_MASS   = {STAR_MASS}\nPLANET_MASS = {PLANET_MASS}\n"
        f"BELT_MASS   = {BELT_MASS}\nSOLAR_SCALE = {SOLAR_SCALE}\n", encoding="ascii")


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
    assert "BlkHole.exe".casefold() not in {name.casefold() for name in original}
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
    disk[slot:slot+32] = b"BlkHole exe" + bytes(21)
    struct.pack_into("<HI", disk, slot+26, chain[0], len(exe))
    assert read(disk, fat12=True)[0] == original | {"BlkHole.exe": exe}
    (OUT / "A-BlackHole.img").write_bytes(disk)


def symbols(path):
    return {key: int(value, 16) for key, value in re.findall(
        r"^([\w.]+): EQU 0x([\da-fA-F]+)", path.read_text("utf-8-sig"), re.M)}


def assemble(path, *defines):
    subprocess.run([ROOT / "tasm/sjasmplus.exe", "--i8080", "-Wno-rdlow", *defines,
                    f"--raw={path}.i80", f"--lst={path}.lst", f"--sym={path}.sym",
                    "BLACKHOLE.asm"], cwd=HERE, check=True)
    return path.with_suffix(".i80").read_bytes(), symbols(path.with_suffix(".sym"))


def build_exe(n):
    artwork()
    cloud(n)
    path = ROOT / "bin/BlkHole"
    mx, layout = assemble(path)
    std, alt = assemble(OUT / "std", "-DSTD_PALETTE")
    assert len(mx) == len(std) == layout["patchTable"] == alt["patchTable"]
    assert layout["APP_ORIGIN"] == layout["gameStart"] == 0
    # Меняются только непосредственные операнды и данные. Вторая копия
    # программы в файл не попадает. Адреса относятся к образу до переноса.
    table = bytearray()
    for addr, (a, b) in enumerate(zip(mx, std)):
        if a != b:
            table.extend(struct.pack("<HB", addr, b))
    body = mx + table + b"\xff\xff"
    path.with_suffix(".i80").write_bytes(body)
    image = Image(body, mode=layout["IMAGE_MODE_MXOS"], memory_end=layout["IMAGE_MEM_END"])
    assert len(body) <= image.memory_end <= 0x8c00
    for kind in ("exe", "rks"):
        data = encode(image, kind)
        actual = decode(data, kind)
        assert actual.load == actual.entry == 0 and actual.data == body
        if kind == "exe":
            assert actual.mode == image.mode and actual.flags == 0 and actual.memory_end == image.memory_end
            exe = data
        path.with_suffix("."+kind).write_bytes(data)
        print(f"BlkHole.{kind}: {len(data)} B, start 0000h, {len(table)//3} STD patches")
    # Отдельный диск для родного файлового менеджера «Специалиста-МХ».
    record = runpy.run_path(str(RAMFOS_BUILDER))["record"]
    entry = record("BLKHOLE", "COM", image.load, body, 0)
    assert len(entry)+1 <= 0xffbb
    RAM_DISK.write_bytes((entry+b"\x08").ljust(8*65536, b"\0"))
    # Экспериментальные сборки с другим числом тел остаются в bin.
    if n == 40:
        DIST.mkdir(parents=True, exist_ok=True)
        for target in DOWNLOADS:
            data = path.with_suffix(target.suffix).read_bytes()
            if not target.exists() or target.read_bytes() != data:
                target.write_bytes(data)
    return exe


def build(n):
    exe = build_exe(n)
    diskette(exe)
    print(f"BlkHole.exe: {len(exe)} B, N={n}, {OUT / 'A-BlackHole.img'}")


def build_flash():
    """Штатный H: собирается независимо от наличия дискеты MX."""
    OUT.mkdir(parents=True, exist_ok=True)
    build_exe(40)


if __name__ == "__main__":
    cached = runpy.run_path(str(ROOT / "scripts/build/build_cache.py"))["python_build"]
    inputs = [SCORE_FONT, RAMFOS_BUILDER, ROOT / "scripts/images/executable.py"]
    outputs = [ROOT / "bin" / f"BlkHole.{ext}" for ext in ("i80", "exe", "rks", "sym", "lst")]
    outputs += [OUT / f"std.{ext}" for ext in ("i80", "sym", "lst")]
    outputs.append(RAM_DISK)
    outputs.extend(DOWNLOADS)
    sys.exit(cached(__file__, "Black Hole", build_flash, inputs=inputs, asm=[HERE / "BLACKHOLE.asm"],
                    outputs=outputs, exclude=[OUT]))
