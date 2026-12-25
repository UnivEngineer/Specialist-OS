"""python -m scripts.hardware.diptrace"""

import argparse
import json
import sys
from dataclasses import asdict
from xml.etree.ElementTree import ParseError

from . import Design, compare
from .binary import check_dch
from .editing import extract, relocate, used_only
from .pinout import check_pinout


def parser():
    command = argparse.ArgumentParser(description="Проверка и экспорт DipTrace. Результат в JSON.")
    subs = command.add_subparsers(dest="cmd", required=True)

    def sub(name, help_text, *args):
        item = subs.add_parser(name, help=help_text, description=help_text)
        for key in args:
            item.add_argument(key)
        return item

    sub("info", "Состав проекта, свободные контакты или содержимое библиотеки", "xml")
    libs = sub("libraries", "Проверить все библиотеки проекта", "folder")
    libs.add_argument("--export", action="store_true", help="Экспортировать копии в новую папку")
    pins = sub("pins", "Контакты по обозначению и/или имени сети", "xml")
    pins.add_argument("--ref")
    pins.add_argument("--net", help="Как в XML, например ~U2")
    sub("compare", "Сравнить назначения по физическим номерам выводов", "xml", "other")
    pinout = sub("pinout", "Проверить символы по таблице и дюймовые корпуса DIP", "xml")
    pinout.add_argument("--board", metavar="DIPXML")
    pinout.add_argument("--table", metavar="JSON")
    binary = sub("check-dch", "Сверить выводы с двоичной схемой DipTrace 5.1", "dch", "xml")
    binary.add_argument("--topology", action="store_true", help="Сравнить группы выводов независимо от NetId")
    sub("extract", "Извлечь компонент схемы или корпус платы в библиотеку XML", "xml", "ref", "output")
    sub("used-only", "Убрать неиспользуемые символы из копии схемы для импорта", "xml", "output")
    paths = sub(
        "paths", "Заменить локальные ссылки на относительные в новом файле", "xml", "library", "output"
    )
    paths.add_argument("--project-dir", help="Папка назначения проекта, по умолчанию каталог результата")
    geo = sub("geometry", "Длины, отверстия и зазоры меньше порога в мм", "xml")
    geo.add_argument("--gap", type=float, default=0.3)
    probe = sub("probe", "Зазор для линии или одной круглой площадки в мм", "xml", "net")
    probe.add_argument("--layer", choices=["top", "bottom", "both"], required=True)
    probe.add_argument("--width", type=float, required=True, help="Ширина линии или диаметр")
    probe.add_argument("--point", type=float, nargs=2, action="append", required=True, metavar=("X", "Y"))
    drl = sub("drill", "Сверить отверстия платы с N/C Drill", "xml", "drl")
    drl.add_argument("--digits", type=int, choices=range(1, 8), help="Знаков после запятой")
    drl.add_argument(
        "--offset", nargs=2, type=float, metavar=("DX", "DY"), help="Смещение DRL относительно платы, мм"
    )
    drl.add_argument("--tolerance", type=float, default=0.005)
    run = sub(
        "native", "Изолированный экспорт или импорт в DipTrace 5.1.0.3 RU, Windows", "source", "folder"
    )
    run.add_argument("--checks", action="store_true", help="ERC схемы или DRC и целостность платы")
    run.add_argument("--against", metavar="DCH", help="Штатное сравнение платы со схемой")
    run.add_argument("--drill", action="store_true", help="N/C Drill для платы")
    run.add_argument("--pdf", action="store_true", help="PDF для схемы")
    run.add_argument("--install", metavar="DIR", help="Каталог DipTrace")
    return command


def run(args):
    cmd = args.cmd
    if cmd == "libraries":
        from .libraries import project

        report = project(args.folder, args.export)
        return report, int(any(row["errors"] for row in report.values()))
    if cmd == "native":
        from .native import snapshot

        result = snapshot(
            args.source,
            args.folder,
            checks=args.checks,
            against=args.against,
            drill=args.drill,
            pdf=args.pdf,
            install=args.install,
        )
        if not result.get("roundtrip", {}).get("equal", True) or any(
            r["errors"] for r in result["checks"].values()
        ):
            return result, 1
        return result, 3 if result["checks"] else 0
    doc = Design(args.xml)
    if cmd == "info":
        return doc.info(), 0
    if cmd == "pins":
        contacts = [
            asdict(p)
            for p in doc.contacts
            if (args.ref is None or p.ref == args.ref) and (args.net is None or p.net == args.net)
        ]
        return {"contacts": contacts, "warnings": doc.warnings}, int(not contacts)
    if cmd == "compare":
        result = compare(doc, Design(args.other))
        return result, int(not result["equal"])
    if cmd == "pinout":
        result = check_pinout(doc, Design(args.board) if args.board else None, args.table)
        return result, int(bool(result["errors"]) or not result["checked"])
    if cmd == "check-dch":
        result = check_dch(args.dch, doc, topology=args.topology)
        return result, int(not result["total"] or bool(result["problems"]))
    if cmd == "extract":
        return extract(doc, args.ref, args.output), 0
    if cmd == "used-only":
        return used_only(doc, args.output), 0
    if cmd == "paths":
        return relocate(doc, args.library, args.output, args.project_dir), 0
    from .geometry import Layout

    layout = Layout(doc)
    if cmd == "geometry":
        result = layout.report(args.gap)
        return result, int(bool(result["gaps_mm"] or result["coincident"] or result["warnings"]))
    if cmd == "probe":
        layer = {"top": 0, "bottom": 1, "both": -1}[args.layer]
        gaps = layout.probe(args.net, layer, args.width, args.point)
        return {"nearest_mm": gaps[:10], "warnings": layout.warnings}, int(bool(gaps and gaps[0][0] < 0))
    if cmd == "drill":
        from .drill import check

        result = check(layout, args.drl, args.digits, args.offset, args.tolerance)
        return result, int(any(result[key] for key in ("missing", "extra", "wrong", "coincident")))
    raise ValueError(cmd)


def main():
    args = parser().parse_args()
    try:
        result, status = run(args)
    except ModuleNotFoundError as exc:
        print(f"Не установлен {exc.name}. См. scripts/hardware/diptrace/requirements.txt", file=sys.stderr)
        return 2
    except (OSError, ValueError, RuntimeError, KeyError, IndexError, ParseError) as exc:
        print(f"Ошибка {args.cmd}: {exc}", file=sys.stderr)
        return 2
    print(json.dumps(result, ensure_ascii=False, indent=2))
    return status


if __name__ == "__main__":
    sys.exit(main())
