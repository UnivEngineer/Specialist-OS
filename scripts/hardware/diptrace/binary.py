"""Независимая сверка назначений в записях DTSCHEM 5.1. Двоичный файл только читается."""

import re
from collections import Counter
from hashlib import sha256
from pathlib import Path

from .design import SCHEMATIC


def _string(text):
    raw = text.encode("utf-16-be")
    return (len(raw) // 2).to_bytes(2, "big") + raw


def _read_text(raw, pos):
    length = int.from_bytes(raw[pos : pos + 2], "big")
    end = pos + 2 + 2 * length
    if length > 255 or end > len(raw):
        raise ValueError("Неизвестная запись вывода")
    return raw[pos + 2 : end].decode("utf-16-be"), end


def _read_section(raw, start, stop, count):
    # В 5.1 номер цепи хранится в трёх байтах со смещением 10^6.
    # Перед именем вывода идут три четырёхбайтовых поля геометрии.
    first = re.search(
        rb"\x0f[\x41-\x4f].\x3b.{3}\x3b.{3}\x3b.{3}\x00", raw[start : min(stop, start + 2048)], re.DOTALL
    )
    if not first:
        raise ValueError("Нет заголовка выводов")
    pos = start + first.start()
    size = int.from_bytes(raw[pos - 13 : pos - 10], "big") - 1_000_000
    if size != count:
        raise ValueError(f"В заголовке {size} выводов, в XML {count}")
    for _ in range(size):
        if pos + 19 > stop or raw[pos] != 15 or raw[pos + 3] != 59:
            raise ValueError("Неизвестный формат секции")
        n = int.from_bytes(raw[pos : pos + 3], "big") - 1_000_000
        name, offset = _read_text(raw, pos + 15)
        number, offset = _read_text(raw, offset)
        if offset > stop or not number:
            raise ValueError("Повреждён номер вывода")
        yield number, name, n
        # Дополнительное имя контакта модели SPICE, например N+ у L1.
        _, offset = _read_text(raw, offset + 23)
        pos = offset + 22


def check_dch(path, xml, *, topology=False):
    """Заголовки ищем по имени компонента и RefDes, контакты читаем из .dch."""
    xml.require(SCHEMATIC)
    raw = Path(path).read_bytes()
    if not raw.startswith(b"\x07DTSCHEM") or not xml.root.get("Version", "").startswith("5.1."):
        raise ValueError("Ожидаются DTSCHEM и соответствующий экспорт DipTrace 5.1")
    problems = {}
    matched = 0
    expected_nets, actual_nets = {}, {}
    for ref, component in xml.names.items():
        expected = Counter((p.number, p.signal, p.net_id) for p in xml.contacts if p.ref == ref)
        des = "" if ref.startswith("@") else ref
        sections = [
            len(p.findall("Pins/Pin"))
            for p in xml.components.values()
            if p.findtext("RefDes", "") == des and p.findtext("Name", "") == component
        ]
        marker = _string(component) + _string(des)
        starts = [m.end() for m in re.finditer(re.escape(marker), raw)]
        if not component and len(sections) == 1 and len(starts) > 1:
            # У безымянного символа (Q1 SCART) маркер встречается и в других записях.
            valid = []
            for offset, stop in zip(starts, starts[1:] + [len(raw)]):
                try:
                    list(_read_section(raw, offset, stop, sections[0]))
                except ValueError:
                    continue
                valid.append(offset)
            starts = valid
        if not sections or len(starts) != len(sections):
            problems[ref] = f"Секций в XML {len(sections)}, найдено в .dch {len(starts)}"
            continue
        actual = Counter()
        try:
            for offset, end, count in zip(starts, starts[1:] + [len(raw)], sections, strict=True):
                actual.update(_read_section(raw, offset, end, count))
        except ValueError as exc:
            problems[ref] = str(exc)
            continue
        if topology:
            # При экспорте DipTrace может заново пронумеровать цепи, в том числе
            # уплотнить номера после удаления цепи. Сравниваем целые группы ножек.
            for pins, nets in ((expected, expected_nets), (actual, actual_nets)):
                for number, name, net in pins.elements():
                    nets.setdefault(net, []).append((ref, number, name))
            continue
        if expected != actual:
            problems[ref] = {
                "xml": list((expected - actual).elements()),
                "dch": list((actual - expected).elements()),
            }
        matched += (expected & actual).total()
    if topology:
        def groups(nets):
            return Counter((net < 0, tuple(sorted(pins))) for net, pins in nets.items())

        wanted, found = groups(expected_nets), groups(actual_nets)
        matched = sum(len(pins) * n for (_, pins), n in (wanted & found).items())
        if wanted != found:
            problems["nets"] = {"xml": list((wanted - found).elements()),
                                "dch": list((found - wanted).elements())}
    return {
        "sha256": sha256(raw).hexdigest(),
        "matched": matched,
        "total": len(xml.contacts),
        "problems": problems,
        "warnings": xml.warnings,
    }
