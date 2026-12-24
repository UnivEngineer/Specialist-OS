"""Единый образ Scorch с переключаемыми палитрами и таблицами растра."""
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
EXE = "Scorch.exe"
TAPE = "Scorch.rks"
sys.path.insert(0, str(ROOT / "scripts/images"))
from executable import Image, decode, encode


def read_symbols(path):
    return {name: int(value, 16) for name, value in re.findall(
        r"^([\w.]+): EQU 0x([0-9A-Fa-f]+)", path.read_text("utf-8-sig"), re.M)}


TANK_HULL = (0x3c, 0xff, 0xff, 0x7e)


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
    # Ствол записывается целыми байтами поверх корпуса. Ниже шарнира
    # в центральной полосе сохраняем биты башни, бортов и гусениц.
    for y, row in enumerate(TANK_HULL, 1):
        cell = 0x10 | (-y & 15)
        if cell in masks:
            masks[cell] |= row
            if masks[cell] == row:
                del masks[cell]  # Корпус уже отрисован и проверяется при столкновении.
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


# Три лепестка сходятся в центре. Нижняя строка отделяет знак от подчёркивания.
NUKE_ICON = (
    0b01100110,
    0b11100111,
    0b11100111,
    0b11111111,
    0b00011000,
    0b00011000,
    0b00111100,
    0b00000000,
)

# Пять точек на строку для оружия 1..9 и четырёх видов снаряжения.
SMALL_ICONS = (
    ( 4, 14, 14, 14, 14,  0, 14, 0),  # Снаряд
    ( 4, 14, 31, 31, 31,  0, 31, 0),  # Тяжёлый снаряд
    (17,  4, 17,  0, 14, 31, 14, 0),  # Разброс при ударе
    ( 2,  6, 12, 13, 31, 27, 14, 0),  # Пламя
    ( 4, 14,  4,  0, 17,  4, 17, 0),  # Разделение в воздухе
    ( 0, 14, 17, 21, 17, 14, 31, 0),  # Каток
    ( 1,  5,  2,  5,  8, 24, 16, 0),  # Луч
    (21, 21, 21, 21,  0, 21,  0, 0),  # Залп
    (14, 31, 17, 10,  4, 14,  4, 0),  # Бомба на парашюте
    (14, 31, 21, 17, 10, 10,  4, 0),  # Парашют танка
    ( 0, 14, 31, 31, 31, 14,  0, 0),  # Поглощение
    ( 0, 14, 17, 17, 17, 14,  0, 0),  # Отражение
    (31, 17, 21, 17, 31,  4, 14, 0),  # Компьютер
)


ICONS = (bytes(NUKE_ICON), *(bytes(v*2 for v in rows) for rows in SMALL_ICONS))


def tables():
    lines = []
    def data(label, values):
        lines.append(label + ":")
        for i in range(0, len(values), 20):
            lines.append("    DB " + ",".join(map(str, values[i:i + 20])))

    aim = [math.radians(degrees) for degrees in range(-135, 136, 5)]
    barrels = [(round(5*math.sin(a)), round(5*math.cos(a))) for a in aim]
    # От вершины щита до нижнего края боковых полос. Ширина для физики
    # и обе половины рисунка строятся из одного профиля окружности.
    edges = [0,2,3,4,5,5,6,6,7,7,7]
    edges += edges[-2:0:-1]
    data("shieldEdges", edges)
    side = [1 << (x-1) for x in edges[1:]]
    side[0] = side[-1] = 3
    data("shieldWest", side)
    data("shieldEast", [int(f"{m:08b}"[::-1],2) for m in side])
    # Зеркальное отражение относительно касательной. На боках берём
    # середину пикселя контура, на плоской вершине различаем четыре пары.
    normals = [(x, -10) for x in range(4)]
    normals += [(3.5+edge, row-10) for row,edge in enumerate(edges[1:], 1)]
    reflection = []
    for x,y in normals:
        # Скорость после отражения падает в √2 раз, энергия — вдвое.
        scale = 64 / math.sqrt(2) / (x*x+y*y)
        reflection.extend((round((y*y-x*x)*scale) & 255, round(-2*x*y*scale) & 255))
    data("shieldReflection", reflection)
    # Форма сигнала по рисунку 2 первоначальной редакции ГОСТ Р 42.3.01-2021.
    # Подъём с замедлением и линейный спад, 12 и 8 шагов по 25,6 мс.
    tones = [600-300*(1-i/12)**2 for i in range(12)]
    tones += [600-300*i/7 for i in range(8)]
    data("alarmDividers", [round(2_000_000/(32*hz)) for hz in tones])
    # Один период PC5 занимает 30E+92 такта. Остаток переносим на следующий шаг.
    pulses = []
    budget = 0
    for hz in tones:
        delay = round((2_000_000/hz-92)/30)
        period = 30*delay+92
        budget += 51200-80
        count = round(budget/period)
        budget -= count*period
        pulses.extend((delay,count))
    data("alarmPulses", pulses)
    data("tankHull", TANK_HULL)
    unique = list(dict.fromkeys(barrels))
    # Относительно barrel0 + номер угла все смещения помещаются в байт.
    offsets = {}
    cursor = 0
    for v in unique:
        offsets[v] = cursor
        cursor += 2 + len(barrel_stamp(*v))
    deltas = [offsets[v] - i for i,v in enumerate(barrels)]
    assert min(deltas) >= 0 and max(deltas) < 256
    data("barrelTable", deltas)
    for i, (x, y) in enumerate(unique):
        lines.append(f"    DB {x & 255},{y & 255}")
        data(f"barrel{i}", barrel_stamp(x, y))
    lines.append("burstFrames:")
    for frame, ink in enumerate(("WHITE", "YELLOW", "WHITE", "YELLOW", "RED", "YELLOW", "RED", "RED")):
        lines.extend((f"    DW burst{frame}", f"    DB SPARK_{ink}"))
    lines.append("    DW 0")
    for frame in range(8):
        data(f"burst{frame}", burst_stamp(frame))
    # Синус с делителем шкалы мощности. Выбираем ближайший коэффициент,
    # дающий точное округление Q10.6 при каждом целом проценте от 10 до 100.
    speeds = [16*p + 15*max(0,p-60) for p in range(10,101)]
    sine = []
    for angle in range(91):
        scale = math.sin(math.radians(angle))/25
        best = round(scale*(1<<20))
        k = next(k for k in (best,best-1,best+1)
                 if all((k*v+(1<<19)) >> 20 == round(scale*v) for v in speeds))
        sine.extend(k.to_bytes(2, "little"))
    data("degreeSine", sine)
    data("beamSlope", [min(255,round(256*math.tan(math.radians(i/2)))) for i in range(91)])
    # Четыре пары строк в четырёх байтах. Пятый бит каждой строки
    # подаётся через перенос слева в чётную строку, справа в нечётную.
    font = (ROOT / "assets/system-rom/fonts/6x8-KOI8.pf").read_bytes()
    packed = []
    lines.append("ICON_BASE = 127")
    lines.append(f"ICON_END = ICON_BASE+{len(ICONS)}")
    glyphs = [font[8*char:8*char+8] for char in range(33, 127)]
    for rows in [*glyphs, *SMALL_ICONS]:
        assert len(rows) == 8 and max(rows) < 32
        pairs = list(zip(rows[::2], rows[1::2]))
        packed.append(sum(((a >> 4)*2 + (b & 1)) << (6-2*i) for i, (a,b) in enumerate(pairs)))
        packed.extend(((a & 15) << 4) | (b >> 1) for a,b in pairs)
    data("packedFont", packed)
    data("nukeIcon", NUKE_ICON)
    # Заголовок двойного размера в экранном порядке: восемь строк полосы, при выводе строки удваиваются.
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
    # Второй проход даёт разности операндов, без второго игрового тела в EXE.
    images = {}
    layouts = {}
    for colors in (16,8):
        name = "sc-earth" if colors == 16 else "palette8"
        subprocess.run([ROOT / "tasm/sjasmplus.exe", "--i8080", "-Wno-rdlow",
                        f"--inc={OUT}", f"-DCOLORS={colors}", f"--raw={OUT / name}.i80",
                        f"--lst={OUT / name}.lst", f"--sym={OUT / name}.sym",
                        (HERE / "game.asm").as_posix()], check=True)
        images[colors] = (OUT / (name + ".i80")).read_bytes()
        layouts[colors] = read_symbols(OUT / (name + ".sym"))
    layout = layouts[16]
    base = layout["APP_ORIGIN"]
    body = bytearray(images[16])
    assert len(body) == len(images[8])
    # С ORG 0000h номера красок попадают в тот же диапазон, что и адреса.
    # Исключаем только константы палитры, проверяем и метки нулевой страницы.
    palette_constants = {
        "COLORS", "HAS_COLOR_BG", "FIELD_COLOR", "P1_COLOR", "P2_COLOR", "EXIT_COLOR",
        "HINT_INK", "HUD_COLOR", "INACTIVE_INK", "SHOP_INK", "SHOT_INK",
        "SPARK_GREEN", "SPARK_RED", "SPARK_WHITE", "SPARK_YELLOW",
    }
    for key in (layout.keys() | layouts[8].keys()) - palette_constants:
        assert layouts[8].get(key) == layout.get(key), key
    pages = {}
    for addr,(a,b) in enumerate(zip(body,images[8]), base):
        if a != b:
            assert addr < layout["colorPatch"]
            pages.setdefault(addr >> 8, []).extend((addr & 255, a ^ b))
    patch = bytearray()
    terminator = layout["PATCH_END_PAGE"]
    for page, pairs in pages.items():
        assert page != terminator and len(pairs)//2 <= 255
        patch.extend((page,len(pairs)//2))
        patch.extend(pairs)
    patch.append(terminator)
    offset = layout["colorPatch"]-base
    assert offset+len(patch) <= len(body), len(patch)
    body[offset:offset+len(patch)] = patch
    print(f"Palette: {len(patch)} bytes, workEnd={layout['workEnd']:04X}h")
    (OUT / "sc-earth.i80").write_bytes(body)
    image = Image(bytes(body), base, layout["start"], mode=0, flags=0, memory_end=layout["workEnd"])
    for filename,fmt in ((EXE,"exe"), (TAPE,"rks")):
        packed = encode(image, fmt)
        loaded = decode(packed, fmt)
        assert (loaded.load, loaded.entry, loaded.data) == (base, image.entry, image.data)
        if fmt == "exe":
            assert loaded.memory_end == layout["workEnd"]
        (DIST / filename).write_bytes(packed)
        (OUT / filename).write_bytes(packed)


if __name__ == "__main__":
    cached = runpy.run_path(str(ROOT / "scripts/build/build_cache.py"))["python_build"]
    outputs = [folder / name for folder in (DIST,OUT) for name in (EXE,TAPE)]
    outputs += [OUT / f"{stem}.{ext}" for stem in ("sc-earth","palette8") for ext in ("i80","lst","sym")]
    sys.exit(cached(__file__, "Scorched Earth", build, asm=[HERE / "game.asm"],
                    inputs=[__file__, HERE / "landscape.py", ROOT / "assets/system-rom/fonts/6x8-KOI8.pf", ROOT / "scripts/images/executable.py", ROOT / "scripts/images/cpu.py"],
                    outputs=[*outputs, OUT / "tables.inc"]))
