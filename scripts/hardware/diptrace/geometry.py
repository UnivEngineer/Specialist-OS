"""Геометрия двухслойных плат DipTrace. Расстояния и ширины в миллиметрах."""

import itertools
import math
from collections import Counter, defaultdict
from dataclasses import dataclass

from shapely import STRtree
from shapely.geometry import LineString, Point, box

from .design import BOARD, index


def xy(node):
    return float(node.attrib["X"]), float(node.attrib["Y"])


def turn(node):
    turns = float(node.get("Angle", "0")) / (math.pi / 2)
    if abs(turns - round(turns)) > 0.0001:
        raise ValueError("Поддержаны повороты, кратные 90°")
    return round(turns) % 4


def center(component, pad):
    x, y = xy(component)
    u, v = xy(pad)
    if component.get("Side") == "Bottom":
        u = -u
    for _ in range(turn(component)):
        u, v = -v, u
    return round(x + u, 6), round(y + v, 6)


@dataclass
class Copper:
    shape: object
    radius: float
    layer: int  # -1 проходит через оба слоя
    label: str
    net: int

    def gap(self, other):
        return self.shape.distance(other.shape) - self.radius - other.radius


def pad_copper(pin, component, pad, style):
    x, y = center(component, pad)
    stack = style.find("MainStack")
    if any(float(stack.get(a, 0)) for a in ("XOff", "YOff")) or pad.get("Side", "Top") != "Top":
        raise ValueError(f"{pin.label}: нестандартное смещение или сторона площадки")
    w, h = float(stack.attrib["Width"]), float(stack.attrib["Height"])
    if (turn(pad) + turn(component)) % 2:
        w, h = h, w
    shape = stack.get("Shape")
    if shape == "Obround" or (shape == "Ellipse" and w == h):
        radius = min(w, h) / 2
        a, b = w / 2 - radius, h / 2 - radius
        geom = Point(x, y) if not (a or b) else LineString([(x - a, y - b), (x + a, y + b)])
    elif shape == "Rectangle":
        radius = min(w, h) * float(stack.get("Corner", 0)) / 100
        geom = box(x - w / 2 + radius, y - h / 2 + radius, x + w / 2 - radius, y + h / 2 - radius)
    else:
        raise ValueError(f"{pin.label}: неподдержанная форма {shape}")
    layer = -1 if style.get("Type") == "Through" else int(component.get("Side") == "Bottom")
    return Copper(geom, radius, layer, pin.label, pin.net_id)


class Layout:
    def __init__(self, design):
        design.require(BOARD)
        board = design.body
        if design.root.get("Units") != "mm" or {e.get("Id") for e in board.find("CopperLayers")} != {
            "0",
            "1",
        }:
            raise ValueError("Нужна двухслойная плата в мм")
        self.design = design
        self.copper = []
        self.warnings = list(design.warnings)
        self.lengths = Counter()
        self.coords = {}
        self.holes = defaultdict(list)
        self.vias = index(board.findall("ViaStyles/ViaStyle"), "Id")
        self.via_count = 0
        if board.findall("CopperPours/*"):
            self.warnings.append("Заливки исключены из расчёта")
        for key, (pin, component, pad, style) in design.pads.items():
            self.copper.append(pad_copper(pin, component, pad, style))
            point = self.coords[key] = center(component, pad)
            diameter = float(style.get("Hole", 0))
            if diameter:
                if style.get("HoleType", "Round") != "Round":
                    raise ValueError(f"{pin.label}: требуется круглое отверстие")
                self.holes[point].append((diameter, pin.label))
        for obj in design.components.values():
            if obj.get("Type") == "Via":
                self._via(
                    xy(obj),
                    obj.attrib["ViaStyle"],
                    obj.findtext("RefDes"),
                    int(obj.find("Pads/Pad").attrib["NetId"]),
                )
        self._tracks()
        self.tree = STRtree([c.shape for c in self.copper])

    def _via(self, point, style, label, net):
        via = self.vias[style]
        self.copper.append(Copper(Point(point), float(via.attrib["Size"]) / 2, -1, label, net))
        self.holes[point].append((float(via.attrib["HoleSize"]), label))
        self.via_count += 1

    def _tracks(self):
        for net, node in self.design.nets.items():
            # На T-стыке отметка ViaStyle бывает в обеих трассах. Отдельные
            # вершины без смены слоя также могут сохранять старый ViaStyle.
            layers = defaultdict(set)
            candidates = {}
            for trace in node.findall("Traces/Trace"):
                pts = trace.findall("Points/Point")
                code = f"{self.design.net_names[net]}/{trace.attrib['Id']}"
                for side, point in (("1", pts[0]), ("2", pts[-1])):
                    if trace.get("Connected" + side) != "Pad":
                        continue
                    key = (trace.get("Object" + side), trace.get("SubObject" + side))
                    if key in self.coords and (
                        self.design.pads[key][0].net_id != net
                        or math.dist(xy(point), self.coords[key]) > 0.01
                    ):
                        self.warnings.append(
                            f"{code}: проверить конец {side} у {self.design.pads[key][0].label}"
                        )
                for i, p in enumerate(pts):
                    pos = xy(p)
                    layers[pos].add(p.get("Lay"))
                    if p.get("ViaStyle") is not None:
                        candidates[pos] = p.get("ViaStyle"), f"{code}v{i}"
                for i, (a, b) in enumerate(itertools.pairwise(pts), 1):
                    layers[xy(a)].add(b.get("Lay"))
                    if xy(a) == xy(b):
                        continue
                    if b.get("Arc", "N") != "N":
                        raise ValueError(f"{code}: дуга в трассе")
                    segment = LineString([xy(a), xy(b)])
                    self.lengths[net] += segment.length
                    self.copper.append(
                        Copper(
                            segment, float(b.attrib["Width"]) / 2, int(b.attrib["Lay"]), f"{code}.{i}", net
                        )
                    )
            for pos, (style, label) in candidates.items():
                if len(layers[pos]) > 1:
                    self._via(pos, style, label, net)

    def gaps(self, limit):
        if not math.isfinite(limit) or limit <= 0:
            raise ValueError("Нужен положительный порог зазора")
        largest = max(c.radius for c in self.copper)
        found = []
        for i, a in enumerate(self.copper):
            for j in self.tree.query(a.shape, predicate="dwithin", distance=a.radius + largest + limit):
                if j >= i:
                    continue
                b = self.copper[j]
                if (a.net == b.net and a.net != -1) or (
                    a.layer != b.layer and -1 not in (a.layer, b.layer)
                ):
                    continue
                gap = a.gap(b)
                if gap < limit - 1e-7:
                    found.append((round(gap, 6), a.label, b.label))
        return sorted(found)

    def probe(self, net, layer, width, points):
        if (
            not math.isfinite(width)
            or width <= 0
            or not points
            or not all(math.isfinite(v) for p in points for v in p)
        ):
            raise ValueError("Нужны координаты и положительная ширина")
        keys = [n for n, text in self.design.net_names.items() if text == net]
        if len(keys) != 1:
            raise ValueError(f"Укажите точное уникальное имя сети из XML: {net}")
        geom = Point(points[0]) if len(points) == 1 else LineString(points)
        probe = Copper(geom, width / 2, layer, "", keys[0])
        return sorted(
            (round(probe.gap(c), 6), c.label)
            for c in self.copper
            if c.net != probe.net and (c.layer == layer or -1 in (c.layer, layer))
        )

    def report(self, limit):
        holes = Counter(items[0][0] for items in self.holes.values())
        duplicates = [(xy, items) for xy, items in self.holes.items() if len(items) > 1]
        return {
            "warnings": self.warnings,
            "holes_mm": holes,
            "coincident": duplicates,
            "vias": self.via_count,
            "lengths_mm": [
                (self.design.net_names[n], round(v, 4)) for n, v in sorted(self.lengths.items())
            ],
            "limit_mm": limit,
            "gaps_mm": self.gaps(limit),
        }
