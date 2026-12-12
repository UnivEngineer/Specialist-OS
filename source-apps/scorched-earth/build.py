"""Сборка трёх вариантов и таблиц растровой геометрии."""
import math
import re
from pathlib import Path
import runpy
import subprocess
import sys
from landscape import landscape_tables

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
OUT = ROOT / "bin/scorched-earth"
DIST = ROOT / "assets/games/families/scorched-earth/builds"
PROFILES = {
    "mx":     ("ScorchMX.exe", 1),
    "ramfos": ("ShorchRF.exe", 4),
    "std":    ("ScorchMN.exe", 2),
}
TABLE_RADIUS = 8
sys.path.insert(0, str(ROOT / "scripts/images"))
from executable import Image, decode, encode


def read_symbols(path):
    return {name: int(value, 16) for name, value in re.findall(
        r"^([\w.]+): EQU 0x([0-9A-Fa-f]+)", path.read_text("utf-8-sig"), re.M)}


def barrel_stamp(dx, rise):
    """Маски байтов ствола относительно шарнира в бите 4. Оба конца входят."""
    x0, y0 = 3, 0
    x1, y1 = 3 + dx, -rise
    if x0 > x1:
        x0, y0, x1, y1 = x1, y1, x0, y0
    width, height = x1-x0, abs(y1-y0)
    major, minor = max(width, height), min(width, height)
    error = major // 2
    step_y = 1 if y0 < y1 else -1
    masks = {}
    for _ in range(major+1):
        # Старшая тетрада выбирает одну из трёх полос, младшая — высоту над шарниром.
        cell = ((1 + x0//8) << 4) | (-y0 & 15)
        masks[cell] = masks.get(cell, 0) | (128 >> (x0 % 8))
        error -= minor
        advance = error < 0
        if advance:
            error += major
        if width >= height or advance:
            x0 += 1
        if height > width or advance:
            y0 += step_y
    return [v for pair in masks.items() for v in pair] + [255]


def burst_stamp(frame):
    """Вспышка корпуса и разлетающиеся осколки. Y отсчитывается вверх от днища."""
    pixels = set()
    if frame == 0:
        pixels.update((x, y) for x in range(-3, 5) for y in range(4))
    if frame < 4:
        radius = (2, 4, 5, 3)[frame]
        for x in range(-radius, radius+1):
            for dy in range(-radius, radius+1):
                if abs(x)+abs(dy) <= radius:
                    pixels.add((x, 2+frame+dy))
    if frame:
        # Скорости в половинах пикселя за кадр. Более высокие осколки видны дольше.
        for vx, vy in ((-3, 3), (-2, 5), (-1, 6), (0, 4), (1, 5), (2, 4), (3, 2)):
            x = round(vx*frame/2)
            y = round(2 + vy*frame/2 - frame*frame/6)
            if frame < 7 or y >= 7:
                pixels.add((x, y))
                if frame < 5:
                    pixels.add((x, y+1))
    masks = {}
    for x, y in sorted(pixels):
        if y >= 0:
            page, bit = divmod(x+3, 8)
            assert -1 <= page <= 1 and y < 32
            cell = ((page+1) << 5) | y
            masks[cell] = masks.get(cell, 0) | (128 >> bit)
    return [v for pair in masks.items() for v in pair] + [255]


def tables():
    lines = []
    def data(label, values):
        lines.append(label + ":")
        for i in range(0, len(values), 20):
            lines.append("    DB " + ",".join(map(str, values[i:i + 20])))

    angles = [math.radians(degrees) for degrees in range(0, 91, 5)]
    aim = [math.radians(degrees) for degrees in range(-135, 136, 5)]
    barrels = [(round(5*math.sin(a)), round(5*math.cos(a))) for a in aim]
    data("barrelX", [x & 255 for x, _ in barrels])
    data("barrelY", [y & 255 for _, y in barrels])
    unique = list(dict.fromkeys(barrels))
    lines.append("barrelTable: DW " + ",".join(f"barrel{unique.index(v)}" for v in barrels))
    for i, (x, y) in enumerate(unique):
        data(f"barrel{i}", barrel_stamp(x, y))
    lines.append("burstFrames:")
    for frame, ink in enumerate(("WHITE", "YELLOW", "WHITE", "YELLOW", "RED", "YELLOW", "RED", "RED")):
        lines.extend((f"    DW burst{frame}", f"    DB SPARK_{ink}"))
    lines.append("    DW 0")
    for frame in range(8):
        data(f"burst{frame}", burst_stamp(frame))
    data("sineSpeed", [round((64 * power / 100 + max(0, power-60)*0.6) * math.sin(a))
                       for power in range(10, 101, 5) for a in angles])
    data("beamSlope", [min(255,round(256*math.tan(math.radians(i/2)))) for i in range(91)])
    data("degreeSine", [round(128*math.sin(math.radians(i))) for i in range(91)])
    data("powerSpeed", [round(64*p/100+max(0,p-60)*0.6) for p in range(10,101,5)])
    # Заголовок двойного размера в экранном порядке: восемь строк полосы, при выводе строки удваиваются.
    font = (ROOT / "assets/system-rom/fonts/6x8-KOI8.pf").read_bytes()
    packed = []
    for char in range(32, 127):
        value = 0
        for row in font[8*char:8*char+8]:
            assert row < 32
            value = (value << 5) | row
        packed.extend(value.to_bytes(5, "big"))
    data("packedFont", packed)
    title = "Srorched Earth"
    width = (len(title)*12 + 7)//8
    logo = bytearray(width*8)
    for i, char in enumerate(title):
        for y, row in enumerate(font[8*ord(char):8*(ord(char)+1)]):
            for x in range(5):
                if row & (16 >> x):
                    for px in (12*i+2*x, 12*i+2*x+1):
                        logo[8*(px//8)+y] |= 128 >> (px%8)
    lines.append(f"TITLE_COLS = {width}")
    lines.append("    MACRO TITLE_BITMAP")
    data("titleLogo", logo)
    lines.append("    ENDM")
    landscape_tables(lines, data)
    lines.append(f"TABLE_RADIUS = {TABLE_RADIUS}")
    lines.append("circleTable: DW " + ",".join(f"octant{r}" for r in range(TABLE_RADIUS + 1)))
    widths = []
    for radius in range(TABLE_RADIUS + 1):
        x, y, error = radius, 0, 1 - radius
        octant = []
        while y <= x:
            octant.append(x)
            y += 1
            if error < 0:
                error += 2 * y + 1
            else:
                x -= 1
                error += 2 * (y - x) + 1
        data(f"octant{radius}", [*octant, 255])
        extent = [0] * (radius + 1)
        for y, x in enumerate(octant):
            extent[y] = max(extent[y], x)
            extent[x] = max(extent[x], y)
        widths.append(extent)
    lines.append("rimTable: DW " + ",".join(f"rim{r}" for r in range(TABLE_RADIUS + 1)))
    for radius, extent in enumerate(widths):
        data(f"rim{radius}", [*extent, 255])
    small = [0]*73
    for radius in (3,6,9,12):
        for dy in range(radius+1):
            small[5*radius+dy] = round(math.sqrt(radius**2-dy**2))
    data("smallWidths", small)
    return "\n".join(lines) + "\n"


def build():
    OUT.mkdir(parents=True, exist_ok=True)
    DIST.mkdir(parents=True, exist_ok=True)
    (OUT / "tables.inc").write_text(tables(), encoding="ascii")
    for profile, (filename, mode) in PROFILES.items():
        name = f"sc-earth-{profile}"
        subprocess.run([ROOT / "tasm/sjasmplus.exe", "--i8080", "-Wno-rdlow",
                        f"--inc={OUT}", f"-DPROFILE={mode}", f"--raw={OUT / name}.i80",
                        f"--lst={OUT / name}.lst", f"--sym={OUT / name}.sym",
                        (HERE / "game.asm").as_posix()], check=True)
        body = (OUT / (name + ".i80")).read_bytes()
        layout = read_symbols(OUT / (name + ".sym"))
        image = Image(body, layout["APP_ORIGIN"], layout["start"], mode=0 if profile == "mx" else mode,
                      flags=layout["EXE_FLAGS"], memory_end=layout["workEnd"])
        packed = encode(image, "exe")
        loaded = decode(packed, "exe")
        assert loaded.data == body and loaded.memory_end == layout["workEnd"]
        (DIST / filename).write_bytes(packed)
        if profile in ("std", "ramfos"):
            tape = encode(image, "rks")
            loaded = decode(tape, "rks")
            assert (loaded.load, loaded.entry, loaded.data) == (image.load, image.entry, body)
            (DIST / filename).with_suffix(".rks").write_bytes(tape)
        if profile == "mx":
            (OUT / filename).write_bytes(packed)


if __name__ == "__main__":
    cached = runpy.run_path(str(ROOT / "scripts/build/build_cache.py"))["python_build"]
    outputs = [DIST / filename for filename, _ in PROFILES.values()]
    outputs += [(DIST / PROFILES[p][0]).with_suffix(".rks") for p in ("std", "ramfos")]
    outputs += [OUT / f"sc-earth-{p}.{ext}" for p in PROFILES for ext in ("i80", "lst", "sym")]
    sys.exit(cached(__file__, "Scorched Earth", build, asm=[HERE / "game.asm"],
                    inputs=[__file__, HERE / "landscape.py", ROOT / "assets/system-rom/fonts/6x8-KOI8.pf", ROOT / "scripts/images/executable.py", ROOT / "scripts/images/cpu.py"],
                    outputs=[*outputs, OUT / PROFILES["mx"][0], OUT / "tables.inc"]))
