"""Правки только в новом XML. Нативные проекты создаются в редакторе."""

import os
from copy import deepcopy
from pathlib import Path, PureWindowsPath
from xml.etree import ElementTree as ET
from xml.sax.saxutils import escape

from .design import BOARD, COMPONENTS, PATTERNS, SCHEMATIC, index


def write_xml(root, output):
    path = Path(output)
    suffix = {SCHEMATIC: ".dchxml", BOARD: ".dipxml", COMPONENTS: ".elixml", PATTERNS: ".libxml"}
    if path.suffix.lower() != suffix[root.attrib["Type"]]:
        raise ValueError(f"Требуется расширение {suffix[root.attrib['Type']]}")
    data = ET.tostring(root, encoding="utf-8", xml_declaration=True)
    ET.fromstring(data)
    with path.open("xb") as stream:
        stream.write(data)
    return str(path)


def relocate(design, directory, output, project_dir=None):
    """Ищем только местные одноимённые файлы. База пути — будущий каталог проекта."""
    directory = Path(directory).resolve(strict=True)
    files = {
        f.name.casefold(): f.name
        for f in directory.iterdir()
        if f.is_file() and f.suffix.lower() in (".eli", ".lib")
    }
    project = Path(project_dir).resolve(strict=True) if project_dir else Path(output).resolve().parent
    base = PureWindowsPath(os.path.relpath(directory, project))
    root = deepcopy(design.root)
    changes = []
    replacements = {}
    if project_dir:
        for node in root.findall(".//Settings/ProjectDir"):
            if node.text != str(project):
                replacements[node.tag, node.text] = node.text = str(project)
    for item in [*root.iter("LibPath"), *root.findall(".//ProjectLibs/Libs/Lib"),
                 *root.findall(".//ProjectLibs/Folders/Folder")]:
        paths = [f for f in item if f.tag in ("Path", "Var")]
        sources = {PureWindowsPath(f.text).name.casefold() for f in paths if f.text}
        if len(sources) != 1 or any((f.text or "").lower().startswith("%standardlibs%") for f in paths):
            continue
        name = sources.pop()
        if item.tag == "Folder":
            if name != directory.name.casefold():
                continue
            new = str(PureWindowsPath("%projectdir%") / base)
        else:
            target = files.get(name)
            if not target:
                continue
            new = str(PureWindowsPath("%projectdir%") / base / target)
        if any(f.text != new for f in paths):
            changes.append(new)
            for f in paths:
                if f.text and f.text != new:
                    replacements[f.tag, f.text] = f.text = new
    if not replacements:
        raise ValueError("Подходящих ссылок для замены нет")
    # Сохраняем форматирование DipTrace и проверяем границы всех замен по дереву.
    data = design.path.read_bytes()
    for (tag, old), new in replacements.items():
        before = f"<{tag}>{escape(old)}</{tag}>".encode()
        after = f"<{tag}>{escape(new)}</{tag}>".encode()
        data = data.replace(before, after)
    if ET.tostring(ET.fromstring(data)) != ET.tostring(root):
        raise ValueError("Замена вышла за пределы выбранных полей XML")
    if Path(output).suffix.lower() != design.path.suffix.lower():
        raise ValueError("Сохраните расширение XML исходного файла")
    with Path(output).open("xb") as stream:
        stream.write(data)
    return {"output": str(output), "changed": len(changes), "targets": sorted(set(changes))}


def used_only(design, output):
    """Создать рабочий XML для обхода слияния схожих символов при импорте."""
    design.require(SCHEMATIC)
    root = deepcopy(design.root)
    styles = root.find("Library/Components")
    used = {part.attrib["ComponentStyle"] for part in design.components.values()}
    total = len(styles)
    styles[:] = [s for s in styles if s.attrib["ComponentStyle"] in used]
    cache = root.find("Schematic/DesignCache")
    if cache is not None:
        cache.set("Count", str(len(styles)))
    return {"output": write_xml(root, output), "retained": len(styles), "removed": total - len(styles)}


def extract(design, ref, output):
    """Отобрать определение со всеми секциями, связанным корпусом и стилями."""
    if design.kind not in (SCHEMATIC, BOARD):
        raise ValueError("Нужна схема или плата")
    items = [c for c in design.components.values() if c.findtext("RefDes") == ref]
    if not items:
        raise ValueError(f"Нет компонента {ref}")
    schematic = design.kind == SCHEMATIC
    library = deepcopy(design.library if schematic else design.library.find("Library"))
    if schematic:
        contents = library.find("Components")
        keys = {c.attrib["ComponentStyle"] for c in items}
        if len(keys) != 1:
            raise ValueError(f"Разные стили секций {ref}")
        component = index(contents, "ComponentStyle")[keys.pop()]
        if component.findtext("Part/Name", "") != items[0].findtext("Name", ""):
            raise ValueError(f"У {ref} подмена символа при экспорте")
        contents[:] = [component]
        patterns = {v.attrib["Style"] for v in component.findall("Part/Pattern") if v.get("Style")}
        footprints = library.find("Library")
    else:
        patterns = {c.attrib["PatternStyle"] for c in items}
        footprints = library
    pool = footprints.find("Patterns")
    lookup = index(pool, "PatternStyle")
    pool[:] = [lookup[k] for k in sorted(patterns)]
    styles = {p.attrib["Style"] for p in pool.iter() if p.tag in ("Pad", "DefPad") and p.get("Style")}
    pads = footprints.find("PadStyles")
    lookup = index(pads, "Name")
    pads[:] = [lookup[k] for k in sorted(styles)]
    return {
        "output": write_xml(library, output),
        "ref": ref,
        "patterns": len(pool),
        "pad_styles": len(pads),
    }
