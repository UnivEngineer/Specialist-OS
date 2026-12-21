"""Контакты DipTrace XML. Различаем ID внутри проекта и маркировку на корпусе."""

from collections import Counter, defaultdict
from dataclasses import dataclass
from hashlib import sha256
from pathlib import Path
from xml.etree import ElementTree as ET

SCHEMATIC = "DipTrace-Schematic"
BOARD = "DipTrace-PCB"
COMPONENTS = "DipTrace-ComponentLibrary"
PATTERNS = "DipTrace-PatternLibrary"


def index(items, key):
    result = {}
    for item in items:
        code = item.attrib[key]
        if code in result:
            raise ValueError(f"Повтор {item.tag} {key}={code}")
        result[code] = item
    return result


@dataclass(frozen=True)
class Contact:
    ref: str
    number: str
    net_id: int
    net: str | None
    section: str = ""
    signal: str = ""
    electrical: str = ""

    @property
    def label(self):
        return f"{self.ref}.{self.number}"


class Design:
    def __init__(self, filename):
        self.path = Path(filename)
        data = self.path.read_bytes()
        self.sha256 = sha256(data).hexdigest()
        self.root = ET.fromstring(data)
        self.kind = self.root.get("Type")
        self.warnings = []
        self.names = {}
        self.contacts = []
        self.components = {}
        self.net_names = {-1: None}
        if self.kind in (COMPONENTS, PATTERNS):
            self.library = self.root
            return
        if self.kind not in (SCHEMATIC, BOARD):
            raise ValueError(f"Неизвестный формат XML {self.kind}")
        self.library = self.root.find("Library")
        self.body = self.root.find("Schematic" if self.kind == SCHEMATIC else "Board")
        if self.body is None or self.library is None:
            raise ValueError("Нет проекта или встроенной библиотеки")
        self.nets = {}
        for n in self.body.findall("Nets/Net"):
            key = int(n.attrib["Id"])
            if key in self.net_names:
                raise ValueError(f"Некорректный номер цепи {key}")
            self.nets[key] = n
            self.net_names[key] = n.findtext("Name", "")
        self.components = index(self.body.find("Components"), "Id")
        self._pins = {}
        if self.kind == SCHEMATIC:
            self._schematic()
        else:
            self._board()
        self._check_net_items()
        counts = Counter(pin.label for pin in self.contacts)
        self.ambiguous = sorted(k for k, v in counts.items() if v > 1)
        if self.ambiguous:
            self.warnings.append("Повтор номера площадки: " + ", ".join(self.ambiguous))
        self.warnings = list(dict.fromkeys(self.warnings))

    def _add(self, obj, number, pin, section="", symbol=None):
        ref = obj.findtext("RefDes")
        if not number:
            raise ValueError(f"Нет номера площадки, Id={obj.get('Id')}")
        if not ref:
            ref = "@" + obj.attrib["Id"]
            if ref not in self.names:
                self.warnings.append(f"Нет позиционного обозначения, временное имя {ref}")
        name = obj.findtext("Name", "")
        if self.names.setdefault(ref, name) != name:
            self.warnings.append(f"{ref}: разные имена секций")
        net = int(pin.attrib["NetId"])
        self.contacts.append(
            Contact(
                ref,
                number,
                net,
                self.net_names[net],
                section,
                symbol.findtext("Name", "") if symbol is not None else "",
                symbol.get("ElectricType", "") if symbol is not None else "",
            )
        )

    def _schematic(self):
        styles = index(self.library.findall("Components/Component"), "ComponentStyle")
        for key, part in self.components.items():
            style = styles[part.attrib["ComponentStyle"]]
            section = style.findall("Part")[int(part.attrib["ComponentPart"])]
            virtual = section.get("PartType") == "Net Port" or (
                section.get("PartType") == "Power"
                and not style.findall("Part/Pattern")
                and all(p.get("PadId") == "-1" for p in section.findall("Pins/Pin"))
            )
            if not virtual and style.findtext("Part/Name", "") != part.findtext("Name", ""):
                self.warnings.append(
                    f"{part.findtext('RefDes')}: символ {style.findtext('Part/Name')} вместо {part.findtext('Name')}"
                )
            symbols = section.findall("Pins/Pin")
            for i, (symbol, pin) in enumerate(zip(symbols, part.findall("Pins/Pin"), strict=True)):
                self._pins[key, str(i)] = int(pin.attrib["NetId"])
                if not virtual:
                    self._add(
                        part,
                        symbol.findtext("PadNumber"),
                        pin,
                        part.findtext("PartRefDes") or "power",
                        symbol,
                    )

    def _board(self):
        lib = self.library.find("Library")
        self.patterns = index(lib.findall("Patterns/Pattern"), "PatternStyle")
        self.styles = index(lib.findall("PadStyles/PadStyle"), "Name")
        self.pads = {}
        for key, obj in self.components.items():
            pins = index(obj.findall("Pads/Pad"), "Id")
            for pid, pin in pins.items():
                self._pins[key, pid] = int(pin.attrib["NetId"])
            if obj.get("Type") == "Via":
                continue
            pattern = self.patterns[obj.attrib["PatternStyle"]]
            pads = index(pattern.findall("Pads/Pad"), "Id")
            if pins.keys() != pads.keys():
                raise ValueError(f"{obj.findtext('RefDes')}: набор Pad.Id не совпадает с корпусом")
            for pid, pin in pins.items():
                pad = pads[pid]
                self._add(obj, pad.findtext("Number"), pin)
                self.pads[key, pid] = (self.contacts[-1], obj, pad, self.styles[pad.attrib["Style"]])

    def _check_net_items(self):
        path, obj, pin = (
            ("Pins/Item", "Part", "Pin") if self.kind == SCHEMATIC else ("Pads/Item", "Comp", "Pad")
        )
        listed = Counter(
            (e.attrib[obj], e.attrib[pin], n) for n, net in self.nets.items() for e in net.findall(path)
        )
        assigned = Counter((key, idx, n) for (key, idx), n in self._pins.items() if n != -1)
        if listed != assigned:
            self.warnings.append(
                f"Таблица цепей расходится с назначениями контактов: лишних {(listed - assigned).total()}, пропущено {(assigned - listed).total()}"
            )

    def require(self, kind):
        if self.kind != kind:
            raise ValueError(f"Ожидался {kind}, получен {self.kind}")

    def info(self):
        data = dict(path=str(self.path), sha256=self.sha256, **self.root.attrib)
        if self.kind in (PATTERNS, COMPONENTS):
            path = "Patterns/Pattern/Name" if self.kind == PATTERNS else "Components/Component/Part[1]/Name"
            return dict(data, names=[v.text for v in self.root.findall(path)])
        rules = self.body.find("ERC" if self.kind == SCHEMATIC else "DRC")
        return dict(
            data,
            components=len(self.names),
            contacts=len(self.contacts),
            checks={} if rules is None else rules.attrib,
            nets=len(self.nets),
            unconnected=[p.label for p in self.contacts if p.net_id == -1],
            warnings=self.warnings,
        )


def compare(a, b):
    """Эквивалентность по множествам выводов. NetId локален для каждого файла."""

    def groups(d):
        if d.kind not in (SCHEMATIC, BOARD) or not d.contacts:
            raise ValueError("Нужны два проекта с контактами")
        if d.ambiguous:
            raise ValueError("Неоднозначные номера: " + ", ".join(d.ambiguous))
        nets = defaultdict(set)
        for pin in d.contacts:
            if pin.net_id >= 0:
                nets[pin.net_id].add(pin.label)
        return {p.label: (p.net, nets[p.net_id]) for p in d.contacts}

    left, right = groups(a), groups(b)
    rewired, renamed = [], set()
    for key in sorted(left.keys() & right.keys()):
        na, ga = left[key]
        nb, gb = right[key]
        if ga != gb:
            rewired.append(
                {
                    "pin": key,
                    "before": na,
                    "after": nb,
                    "removed": sorted(ga - gb),
                    "added": sorted(gb - ga),
                }
            )
        elif na != nb:
            renamed.add((na, nb))
    types = {
        r: (a.names[r], b.names[r])
        for r in sorted(a.names.keys() & b.names.keys())
        if a.names[r] != b.names[r]
    }
    signals = {}
    if a.kind == b.kind == SCHEMATIC:
        old = {p.label: (p.signal, p.electrical) for p in a.contacts}
        for p in b.contacts:
            actual = (p.signal, p.electrical)
            if p.label in old and old[p.label] != actual:
                signals[p.label] = (old[p.label], actual)
    result = {
        "removed": sorted(left.keys() - right.keys()),
        "added": sorted(right.keys() - left.keys()),
        "rewired": rewired,
        "renamed": sorted(renamed),
        "changed_types": types,
        "changed_symbols": signals,
        "warnings": a.warnings + b.warnings,
    }
    return dict(equal=not any(result.values()), **result)
