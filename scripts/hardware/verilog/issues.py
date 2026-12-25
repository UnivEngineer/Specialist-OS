"""Проверки случаев rev0 и ошибок проектирования SD на копиях моделей."""

from copy import copy
from dataclasses import replace


def rewire(design, links):
    """Отражаем все изменения одновременно, включая перестановку линий шины."""
    pins = {p.label: p for p in design.contacts}
    changes = {}
    for dest, source in links.items():
        pin = pins[dest]
        net = pins[source] if source else None
        changes[dest] = replace(pin, net_id=net.net_id if net else -1, net=net.net if net else None)
        if changes[dest].net_id == pin.net_id:
            raise ValueError(f"{dest}: исходное соединение уже соответствует ошибочному")
    modified = copy(design)
    modified.contacts = [changes.get(p.label, p) for p in design.contacts]
    return modified


def cases(variant, design):
    """После штатного прогона требуем конкретный симптом для каждой подмены."""
    if variant == "crossboard":
        reverse = {f"DD2.{i}": f"DD2.{9-i}" for i in range(1, 9)}
        yield "HW-005", rewire(design, reverse), "VI53 data errors 240/256"
    if variant == "ram-slots-rev2":
        yield "HW-020", rewire(design, {"DD3.1": "DD3.20"}), "DD3 disabled 256/256"
    if variant == "sd":
        yield "SD-D7", rewire(design, {"DD6.6": "DD6.5"}), "MOSI errors 128/256"
        yield "SD-XP2", rewire(design, {"XP2.1": None}), "XP2.1 не подключён"
