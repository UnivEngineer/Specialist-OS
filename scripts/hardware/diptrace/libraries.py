"""Сверка символов, привязок к площадкам и корпусов библиотек DipTrace 5.1."""

from collections import Counter
import json
import math
from pathlib import Path
import re
import shutil
import time

from .design import COMPONENTS, PATTERNS, Design, index


def export_library(source, folder, install):
    """Только копия на неактивном рабочем столе. Фильтр диалога проверяет Editor.file."""
    from .desktop import isolated_process
    from .windows import Editor, capture, check_version, user

    component = source.suffix.lower() == ".eli"
    exe = install / ("CompEdit.exe" if component else "PattEdit.exe")
    check_version(exe)
    src = folder / source.name
    shutil.copyfile(source, src)
    target = folder / (src.name + "xml")
    with isolated_process(exe, src) as process:
        editor = Editor(process, False)
        try:
            def main():
                return next((h for h in editor.handles() if user.GetMenu(h)), None)

            h = editor.wait(lambda: editor.find("TFMyMessage") or main(), "редактора библиотек")
            if editor.info(h)[0] == "TFMyMessage":
                time.sleep(0.5)
                capture(h, folder / (src.name + ".png"))
                if [editor.info(k) for k in editor.handles(h) if editor.info(k)[0] == "TButton"] != [
                    ("TButton", "OK")
                ]:
                    raise RuntimeError(f"Неизвестный диалог {src.name}")
                editor.click(h, "OK")
            editor.main = editor.wait(main, "окна библиотеки")
            editor.ready(src)
            editor.file(25 if component else 171, target, True)
        finally:
            editor.close()
    Design(target).require(COMPONENTS if component else PATTERNS)
    if src.read_bytes() != source.read_bytes():
        raise ValueError(f"{source.name} изменилась во время экспорта")


def duplicate(values):
    return [k for k, count in Counter(values).items() if count > 1]


# Molex SD-104031-001. Координаты эталона KiCad в мм, четыре площадки экрана отдельно.
MICRO_SD = {
    **{str(i): (-3.105 + 1.1*(i-1), -5.45, 0.85, 1.1) for i in range(1, 8)},
    "8": (4.545, -5.45, 0.75, 1.1), "9": (-5.74, 0.7, 1.2, 1), "10": (-5.74, 4.4, 1.2, 1),
    "G1": (-5.565, -5.325, 1.55, 1.35), "G2": (5.755, -5.1, 1.17, 1.8),
    "G3": (3.73, 5.375, 1.9, 1.35), "G4": (-2.24, 5.375, 1.9, 1.35),
}


# Hirose DM1, стандартный вариант, лист 3. Ось X отсчитывается от центра карты.
HIROSE_SD = {
    **{str(i): (6.875 - 2.5 * (i-1), 14.95, 1.1, 2.0) for i in range(1, 7)},
    "7": (-8.05, 14.95, 1.1, 2.0), "8": (-9.75, 14.95, 1.1, 2.0), "9": (9.375, 14.95, 1.1, 2.0),
    "10": (-13.3, 3.55, 2.0, 1.0), "11": (-13.3, -5.4, 2.0, 1.0), "12": (-13.3, -8.0, 2.0, 1.0),
    "G1": (-13.7, 8.2, 2.0, 2.0), "G2": (15.3, 8.2, 2.0, 2.0),
    "G3": (15.3, -10.45, 2.0, 2.0), "G4": (-13.7, -10.45, 2.0, 2.0),
}


def geometry(pattern, scale, styles=None):
    """Координаты по видимому номеру, в миллиметрах, вид сверху."""
    pads = pattern.findall("Pads/Pad")
    xy = {pad.findtext("Number"): (float(pad.get("X")) * scale, float(pad.get("Y")) * scale)
          for pad in pads}
    errors = []
    if len(xy) != len(pads) or not all(xy):
        errors.append("Повтор или отсутствие номера площадки")
    if len(pads) != len({pad.get("Id") for pad in pads}):
        errors.append("Повтор Pad.Id")
    if not pads:
        errors.append("Нет площадок")
    if duplicate((pad.get("Side"), pad.get("X"), pad.get("Y")) for pad in pads):
        errors.append("Совпадение центров площадок на одной стороне")
    if styles is not None:
        for pad in pads:
            style = styles.get(pad.get("Style"))
            if style is None:
                errors.append(f"Нет стиля у площадки {pad.findtext('Number')}")
            elif style.get("Type") == "Through" and float(style.get("Hole", 0)) <= 0:
                errors.append(f"Нет отверстия у площадки {pad.findtext('Number')}")
    name = pattern.findtext("Name")
    if name == "Hirose DM1AA-SF-PEJ(82)":
        origin = pattern.find("Origin")

        def coords(item):
            return tuple((float(item.get(k)) - float(origin.get(k))) * scale for k in ("X", "Y"))

        if set(xy) != HIROSE_SD.keys() or pattern.get("Mounting") != "SMD":
            errors.append("Состав площадок Hirose")
        for pad in pads:
            num = pad.findtext("Number")
            if num not in HIROSE_SD:
                continue
            x, y, w, h = HIROSE_SD[num]
            if math.dist(coords(pad), (x, y)) > 0.01 or pad.get("Side") != "Top":
                errors.append(f"Положение площадки Hirose {num}")
            if styles is not None and (style := styles.get(pad.get("Style"))) is not None:
                stack = style.find("MainStack")
                if (style.get("Type") != "Surface" or stack is None or stack.get("Shape") != "Rectangle"
                        or abs(math.sin(float(pad.get("Angle", 0)))) > 0.001
                        or abs(float(stack.get("Width"))*scale-w) > 0.01
                        or abs(float(stack.get("Height"))*scale-h) > 0.01):
                    errors.append(f"Размер площадки Hirose {num}")
        holes = sorted((*coords(q), float(q.get("HoleDiam")) * scale) for q in pattern.findall("Holes/Hole"))
        expected = [(-11.1, 12.75, 1.3), (11.3, 12.75, 1.3)]
        if len(holes) != 2 or any(math.dist(a, b) > 0.01 for a, b in zip(holes, expected)):
            errors.append("Установочные отверстия Hirose")
    if name == "Molex 104031-0811" and styles is not None:
        if set(xy) != MICRO_SD.keys():
            errors.append("Состав площадок microSD")
        else:
            for pad in pads:
                num = pad.findtext("Number")
                x, y, w, h = MICRO_SD[num]
                style = styles.get(pad.get("Style"))
                if style is None:
                    continue
                stack = style.find("MainStack")
                # У KiCad ось Y направлена вниз, корпус в проекте повёрнут на 180°.
                if (style.get("Type") != "Surface" or pad.get("Side") != "Top"
                        or math.dist(xy[num], (-x, y+1.575)) > 0.01
                        or stack is None or abs(math.sin(float(pad.get("Angle", 0)))) > 0.001
                        or abs(float(stack.get("Width"))*scale-w) > 0.01
                        or abs(float(stack.get("Height"))*scale-h) > 0.01):
                    errors.append(f"Геометрия microSD у {num}")
    if re.match(r"DIP[-_]?\d+", name) and "half" not in name:
        # Произвольные поворот и начало координат. Ориентация должна оставаться правой.
        count = len(pads)
        if set(xy) != {str(i) for i in range(1, count+1)} or count < 4 or count % 2:
            errors.append("Нумерация DIP")
        else:
            pitch = 2.5 if "_MM" in name else 2.54
            x, y = xy["1"]
            dx, dy = ((v-u)/pitch for u, v in zip(xy["1"], xy["2"]))
            # W24257A в узком DIP-28. У корпуса IPC первое число задаёт ширину, Q — число ножек.
            ipc = re.fullmatch(r"DIP(\d+)W\d+P254L\d+H\d+Q(\d+)", name)
            width = pitch * (6 if count >= 24 and name != "DIP-28" else 3)
            if mil := re.fullmatch(r"DIP-\d+-(300|600)", name):
                width = int(mil[1]) * 0.0254
            if ipc:
                width = int(ipc[1])/100
            if count != int(ipc[2] if ipc else re.match(r"DIP[-_]?(\d+)", name)[1]):
                errors.append("Число выводов DIP не соответствует названию")
            for i in range(1, count+1):
                along = (min(i, count+1-i)-1) * pitch
                across = width if i > count//2 else 0
                expected = (x + along*dx - across*dy, y + along*dy + across*dx)
                if math.dist(xy[str(i)], expected) > 0.02 or abs(math.hypot(dx, dy)-1) > 0.001:
                    errors.append(f"DIP, проверь шаг и ориентацию у {i}")
                    break
    if match := re.fullmatch(r"C_WIRE_(\d+)MIL", name):
        if set(xy) != {"1", "2"} or abs(math.dist(xy["1"], xy["2"]) - int(match[1])*0.0254) > 0.01:
            errors.append("Шаг блокировочного конденсатора")
    if match := re.fullmatch(r"(BH(S)?(2)?-|DS1013_|PLD_|IDC_)(\d+)(?:R|_Female_fake)?", name):
        pitch = 2 if match[3] else 2.54
        count = int(match[4])
        if set(xy) != {str(i) for i in range(1, count+1)}:
            errors.append("Нумерация двухрядного разъёма")
        else:
            x, y = xy["1"]
            dx, dy = (b-a for a, b in zip(xy["1"], xy["3"]))
            span = math.dist(xy["1"], xy["2"]) if match[2] else pitch
            if name.startswith("IDC_"):
                span = -span  # Ответная половина разъёма.
            for i in range(count):
                offset = (i % 2) * span / pitch
                expected = x + (i//2)*dx - offset*dy, y + (i//2)*dy + offset*dx
                if abs(math.hypot(dx, dy)-pitch) > 0.01 or math.dist(xy[str(i+1)], expected) > 0.02:
                    errors.append(f"Шаг или порядок контактов разъёма у {i+1}")
                    break
    return xy, errors


# IDT7006 G68-1, вид сверху, INDEX у A1. Строки 11..1, столбцы A..L без I.
# Контакты сопоставляются с функциями по координатам, независимо от нумерации панельки.
PGA = """- A5L A4L A2L A0L BUSYL M/S INTR A1R A3R -
A7L A6L A3L A1L INTL GND BUSYR A0R A2R A4R A5R
A9L A8L - - - - - - - A7R A6R
A11L A10L - - - - - - - A9R A8R
VCC A12L - - - - - - - A11R A10R
NC A13L - - - - - - - GND A12R
SEML CEL - - - - - - - NC A13R
OEL R/WL - - - - - - - SEMR CER
D0L NC - - - - - - - OER R/WR
D1L D2L D4L GND D7L GND D1R VCC D4R D7R NC
- D3L D5L D6L VCC D0R D2R D3R D5R D6R -"""


def pga_errors(xy, signals):
    positions = {(round(x/2.54)+5, round(y/2.54)+5): num for num, (x, y) in xy.items()}
    if len(positions) != 68 or any(
        math.dist(xy[num], ((x-5)*2.54, (y-5)*2.54)) > 0.01 for (x, y), num in positions.items()
    ):
        return ["Сетка PGA68"]
    errors = []
    for y, row in enumerate(reversed(PGA.splitlines())):
        for x, expected in enumerate(row.split()):
            num = positions.get((x, y))
            actual = signals.get(num, "NC").replace("~", "") if num else "-"
            if actual != expected:
                errors.append(f"{'ABCDEFGHJKL'[x]}{y+1} ({num}): {actual} вместо {expected}")
    return errors


def check_sections(parts, labels):
    """Ловим обмен одноимёнными выводами разных вентилей, допуская перестановку секций."""
    groups = {
        (14, 6): [(1, 2), (3, 4), (5, 6), (8, 9), (10, 11), (12, 13)],
        (14, 4): [(1, 2, 3), (4, 5, 6), (8, 9, 10), (11, 12, 13)],
        (14, 3): [(1, 2, 12, 13), (3, 4, 5, 6), (8, 9, 10, 11)],
        (14, 2): [range(1, 7), range(8, 14)],
        (16, 2): [range(1, 8), range(9, 16)],
    }
    active = {str(i) for i, label in enumerate(labels, 1) if label not in ("-", "GND", "VCC")}
    actual = [frozenset(q.findtext("PadNumber") for q in part.findall("Pins/Pin")) & active
              for part in parts]
    actual = [s for s in actual if s]
    layout = groups.get((len(labels), len(actual)))
    if layout and set(actual) != {frozenset(map(str, g)) & active for g in layout}:
        return ["Состав выводов по секциям"]
    return []


SPECIAL = {
    "ECS-100AX-040": {"1": "NC", "7": "GND", "8": "OUT", "14": "VCC"},
    "microSD + CD": {
        "1": "DAT2", "2": "DAT3 / CS", "3": "CMD / MOSI", "4": "VDD", "5": "CLK",
        "6": "VSS", "7": "DAT0 / MISO", "8": "DAT1", "9": "CD", "10": "CD COM",
        **{f"G{i}": "SH" for i in range(1, 5)},
    },
    "SD DM1AA-SF-PEJ(82)": {
        "1": "DAT3 / CS", "2": "CMD / MOSI", "3": "VSS1", "4": "VDD", "5": "CLK", "6": "VSS2",
        "7": "MISO", "8": "DAT1", "9": "DAT2", "10": "CD", "11": "WP", "12": "COM",
        **{f"G{i}": "SH" for i in range(1, 5)},
    },
}

# Здесь зафиксированы соглашения проекта. Для закупленной детали требуется её чертёж.
CONVENTIONS = {
    "KT315": ("E", "C", "B"), "KT3102": ("C", "B", "E"),
    "LED": ("A", "K"), "10LED_SCALE": ("A",)*10 + ("K",)*10, "BAT": ("-", "+"),
    "Switch 2x2": ("NC1", "NO1", "COMM1", "NC2", "NO2", "COMM2"),
    "DB15F_VGA": tuple("R G B NC GND RGND GGND BGND +5V SGND ID0 SDA HSYNC VSYNC SCL".split()),
    "JUMPER_3": ("",)*3, "РК169МА": ("",)*2,
}


def symbol(component, patterns, catalog):
    name = component.findtext("Part/Name")
    parts = component.findall("Part")
    pins = component.findall("Part/Pins/Pin")
    actual = {q.findtext("PadNumber"): q.findtext("Name", "") for q in pins}
    errors = []
    result = {"pins": len(pins), "parts": len(parts), "errors": errors, "warnings": []}
    if len(actual) != len(pins):
        errors.append("Повтор номера вывода")
    for section in parts:
        if duplicate((q.get("X"), q.get("Y")) for q in section.findall("Pins/Pin")):
            errors.append(f"Наложение выводов в секции {section.get('Id')}")
    pattern = component.find("Part/Pattern")
    if pattern is None:
        ports = {k: k for k in ("GND", "VSS", "+5V", "-5V", "+12V", "+3.3V")}
        ports.update(GND_ANALOG="GNDA", GND_DIGITAL="GND", Arrow="P")
        if name not in ports or actual != {"1": ports[name]} or pins[0].get("PadId") != "-1":
            errors.append("Неизвестный порт или отсутствует корпус")
        elif pins[0].get("ElectricType") != ("Bidirectional" if name == "Arrow" else "Power"):
            errors.append("Тип порта")
        result["pattern"] = None
        return result
    key = pattern.get("Style")
    pat, xy = patterns[key]
    result["pattern"] = pat.findtext("Name")
    nums = {q.get("Id"): q.findtext("Number") for q in pat.findall("Pads/Pad")}
    for q in pins:
        num = q.findtext("PadNumber")
        if not num or nums.get(q.get("PadId")) != num:
            errors.append(f"PadId и PadNumber расходятся у {num}")
    spare = sorted(set(xy) - actual.keys())
    if spare:
        result["unused_pads"] = spare
    if name == "IDT7006":
        errors.extend(pga_errors(xy, actual))
        result["reference"] = "PGA68"
    elif name in SPECIAL:
        result["reference"] = "pinout"
        if actual != SPECIAL[name] or spare:
            errors.append("Неверное назначение контактов")
    elif name in catalog:
        labels = catalog[name].split()
        errors.extend(check_sections(parts, labels))
        result["reference"] = "pinout"
        if len(xy) != len(labels):
            errors.append(f"Площадок {len(xy)}, ожидалось {len(labels)}")
        for i, label in enumerate(labels, 1):
            value = actual.get(str(i), "-")
            if value != label:
                errors.append(f"{i}: {value} вместо {label}")
    elif set(actual) != {str(i) for i in range(1, len(xy)+1)}:
        errors.append("Неполная последовательность номеров")
    elif name in CONVENTIONS:
        if actual != {str(i): s for i, s in enumerate(CONVENTIONS[name], 1)}:
            errors.append("Назначения расходятся с соглашением проекта")
    elif name.startswith("СНП34-90"):
        if actual != {str(j*45+i): f"{row}{i}" for j, row in enumerate("AC") for i in range(1, 46)}:
            errors.append("Нумерация рядов A и C")
    elif name.startswith(("PLS-", "SCART")) and set(actual.values()) <= {"A", "K"}:
        result["warnings"].append("Имена выводов от светодиодной шкалы")
    else:
        prefix = "P" if name.startswith(("SL-", "DB25")) else ""
        if any(s != ("Mount hole" if name in ("DB25M", "DB25F") and i in ("26", "27") else prefix+i)
               for i, s in actual.items()):
            errors.append("Имя контакта не соответствует номеру")
    if name in ("DB25M", "DB25F") and result["pattern"] in ("DB25M", "DB25F") and name != result["pattern"]:
        result["warnings"].append("Проверить исполнение и сторону разъёма")
    if name == "К555АП6":
        for q in pins:
            if q.findtext("Name")[:1] in ("A", "B") and q.findtext("PadNumber") != "1":
                if q.get("ElectricType") != "Bidirectional":
                    errors.append(f"{q.findtext('PadNumber')}: {q.get('ElectricType')} вместо Bidirectional")
    if name == "К580ВМ80" and any(q.findtext("PadNumber") == "23" and q.get("Type") == "Dot" for q in pins):
        errors.append("Инверсия входа READY")
    return result


def audit(files):
    here = Path(__file__).parent
    catalog = json.loads((here / "pinouts.json").read_text("utf-8"))
    extra = json.loads((here / "library-pins.json").read_text("utf-8"))
    for names, sig in extra.items():
        for name in names.split():
            if name in catalog:
                raise ValueError(f"Две распиновки {name}")
            catalog[name] = sig
    result = {}
    for filename in files:
        doc = Design(filename)
        if doc.kind not in (COMPONENTS, PATTERNS):
            raise ValueError(f"{filename}: ожидается экспорт библиотеки")
        lib = doc.root if doc.kind == PATTERNS else doc.root.find("Library")
        scale = {"mil": 0.0254, "mm": 1.0}[lib.get("Units")]
        patterns = {}
        rows = []
        field = "Id" if doc.kind == PATTERNS else "PatternStyle"
        styles = index(lib.findall("PadStyles/PadStyle"), "Name")
        for key, pat in index(lib.findall("Patterns/Pattern"), field).items():
            xy, errors = geometry(pat, scale, styles)
            patterns[key] = (pat, xy)
            types = {styles[p.get("Style")].get("Type") for p in pat.findall("Pads/Pad")
                     if p.get("Style") in styles}
            warnings = []
            if (pat.get("Mounting"), types) in (("SMD", {"Through"}), ("Through", {"Surface"})):
                warnings.append("Тип монтажа не соответствует площадкам")
            rows.append({"name": pat.findtext("Name"), "pads": len(xy), "errors": errors, "warnings": warnings})
        components = {}
        for c in doc.root.findall("Components/Component"):
            name = c.findtext("Part/Name")
            if name in components:
                raise ValueError(f"{filename}: повтор компонента {name}")
            components[name] = symbol(c, patterns, catalog)
            if c.find("Part").get("RefDes") in ("DD", "DA") and not components[name].get("reference"):
                components[name]["errors"].append("Нет эталона микросхемы")
        result[Path(filename).name] = {
            "sha256": doc.sha256, "symbols": components, "patterns": rows,
            "errors": sum(bool(r["errors"]) for r in [*rows, *components.values()]),
        }
    return result


def project(folder, export=False):
    """Проверяем все файлы DipTraceLib и исключаем устаревшие копии при повторном запуске."""
    import os

    root = Path(__file__).resolve().parents[3] / "hardware" / "boards" / "DipTraceLib"
    sources = sorted(f for f in root.iterdir() if f.suffix.lower() in (".eli", ".lib"))
    folder = Path(folder).resolve()
    if not sources:
        raise ValueError("Нет библиотек проекта")
    if export:
        folder.mkdir(parents=True, exist_ok=False)
        for src in sources:
            export_library(src, folder, Path(os.environ["ProgramFiles"]) / "DipTrace")
    for src in sources:
        if src.read_bytes() != (folder / src.name).read_bytes():
            raise ValueError(f"{src.name}: нужен свежий экспорт")
    return audit([folder / (src.name + "xml") for src in sources])
