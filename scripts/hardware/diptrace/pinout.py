"""Распиновка символов по таблице проекта и нумерация дюймовых корпусов DIP."""

import json
import math
from collections import Counter
from pathlib import Path

from .design import BOARD, SCHEMATIC


def check_pinout(xml, pcb=None, table=None):
    xml.require(SCHEMATIC)
    catalog = json.loads(Path(table or Path(__file__).with_name("pinouts.json")).read_text("utf-8"))
    if pcb:
        pcb.require(BOARD)
        if pcb.root.get("Units") != "mm":
            raise ValueError("Ожидается плата в мм")
    checked = {}
    errors = {}
    for ref, name in xml.names.items():
        if name not in catalog:
            continue
        expected = catalog[name].split()
        actual = Counter((p.number, p.signal) for p in xml.contacts if p.ref == ref)
        reference = Counter((str(i), s) for i, s in enumerate(expected, 1))
        checked[ref] = len(expected)
        if actual != reference:
            errors[ref] = {
                "missing": list((reference - actual).elements()),
                "unexpected": list((actual - reference).elements()),
            }
        if not pcb:
            continue
        if pcb.names.get(ref) != name:
            errors[ref + ".type"] = pcb.names.get(ref)
            continue
        half = len(expected) // 2
        width = 15.24 if len(expected) == 40 else 7.62
        for n in range(1, len(expected) + 1):
            pads = [pad for p, _, pad, _ in pcb.pads.values() if p.ref == ref and p.number == str(n)]
            x = (-1 if n <= half else 1) * width / 2
            y = 2.54 * ((half + 1) / 2 - min(n, 2 * half + 1 - n))
            if (
                len(pads) != 1
                or math.dist((float(pads[0].get("X")), float(pads[0].get("Y"))), (x, y)) > 0.001
            ):
                errors[f"{ref}.{n}"] = f"Ожидается площадка DIP в ({x:g}, {y:g})"
    return {
        "checked": checked,
        "pins": sum(checked.values()),
        "errors": errors,
        "unknown_ic": {r: k for r, k in xml.names.items() if r.startswith("DD") and r not in checked},
    }
