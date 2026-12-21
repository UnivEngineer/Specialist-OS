"""Сверка простого N/C Drill DipTrace без пазов и подавления координат."""

import re
from collections import Counter
from math import dist
from pathlib import Path


def read_drill(path, digits=None):
    tools = {}
    unit = tool = None
    hits = []
    for lineno, line in enumerate(Path(path).read_text(encoding="ascii").splitlines(), 1):
        line = line.strip()
        if not line or line.startswith(";") or line in {"M48", "%", "M30", "T00"}:
            continue
        if line in ("INCH", "METRIC"):
            unit = 25.4 if line == "INCH" else 1.0
            precision = digits if digits is not None else (4 if unit == 25.4 else 3)
            continue
        if unit and (m := re.fullmatch(r"T(\d+)C(\d+(?:\.\d+)?)", line)):
            tools[int(m[1])] = float(m[2]) * unit
        elif unit and (m := re.fullmatch(r"T(\d+)", line)):
            tool = tools[int(m[1])]
        elif tool and (m := re.fullmatch(r"X([+-]?\d+(?:\.\d+)?)Y([+-]?\d+(?:\.\d+)?)", line)):
            pt = tuple(float(v) * unit / (1 if "." in v else 10**precision) for v in m.groups())
            hits.append((pt, tool))
        else:
            raise ValueError(f"Неподдержанная строка сверловки {lineno}: {line}")
    if not hits:
        raise ValueError("Нет координат сверления")
    return hits


def check(layout, path, digits=None, offset=None, tolerance=0.005):
    hits = read_drill(path, digits)
    if not layout.holes or not 0 < tolerance < 1:
        raise ValueError("Нужны отверстия платы и допуск от 0 до 1 мм")

    def low(points):
        return tuple(map(min, zip(*points)))

    auto = offset is None
    if auto:
        offset = tuple(d - b for d, b in zip(low(p for p, _ in hits), low(layout.holes)))
    pending = dict(layout.holes)
    extra = []
    wrong = []
    for pt, size in hits:
        shifted = tuple(round(x - y, 6) for x, y in zip(pt, offset))
        match = min(pending, key=lambda p: dist(shifted, p), default=None)
        if match is None or dist(shifted, match) > tolerance:
            extra.append(shifted)
            continue
        expected = pending.pop(match)
        if any(abs(size - diameter) > tolerance for diameter, _ in expected):
            wrong.append((match, round(size, 6), expected))
    return {
        "hits": len(hits),
        "diameters_mm": Counter(round(h, 6) for _, h in hits),
        "offset_mm": offset,
        "auto_offset": auto,
        "missing": list(pending),
        "extra": extra,
        "wrong": wrong,
        "coincident": [(p, items) for p, items in layout.holes.items() if len(items) > 1],
    }
