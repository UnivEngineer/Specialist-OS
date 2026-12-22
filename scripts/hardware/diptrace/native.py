"""Отдельный запуск редактора на копии проекта с сохранением результатов."""

import json
import os
import shutil
from hashlib import sha256
from pathlib import Path

from .design import BOARD, SCHEMATIC, Design, compare


def snapshot(source, folder, *, checks=False, against=None, drill=False, pdf=False, install=None):
    if os.name != "nt":
        raise ValueError("Для штатных операций DipTrace нужна Windows")
    from .windows import isolated_editor

    source = Path(source).resolve(strict=True)
    ext = source.suffix.lower()
    if ext not in (".dip", ".dch", ".dipxml", ".dchxml"):
        raise ValueError("Ожидается проект .dip/.dch либо .dipxml/.dchxml")
    pcb = ext.startswith(".dip")
    importing = ext.endswith("xml")
    if not pcb and (drill or against):
        raise ValueError("Сверловка и сравнение со схемой доступны только для платы")
    if pcb and pdf:
        raise ValueError("PDF поддержан для схем")
    if against and Path(against).suffix.lower() != ".dch":
        raise ValueError("Для сравнения нужна схема .dch")
    install = install or Path(os.environ["ProgramFiles"]) / "DipTrace"
    folder = Path(folder).resolve()
    folder.mkdir(parents=True, exist_ok=False)
    src = folder / source.name
    if src.name.lower() in ("export.dipxml", "export.dchxml"):
        src = folder / ("source" + ext)
    report = {"folder": str(folder), "inputs": {}, "checks": {}}

    def copy(path, target):
        original = Path(path).resolve(strict=True)
        shutil.copyfile(original, target)
        digest = sha256(target.read_bytes()).hexdigest()
        if sha256(original.read_bytes()).hexdigest() != digest:
            raise ValueError(f"Файл изменился при копировании {original}")
        report["inputs"][str(original)] = digest

    copy(source, src)
    if against:
        copy(against, folder / "against.dch")
    if importing:
        original = Design(src)
        original.require(BOARD if pcb else SCHEMATIC)
    with isolated_editor(install, pcb, None if importing else src) as editor:
        try:
            editor.start(None if importing else src, folder)
            if importing:
                editor.file(15, src)
                editor.file(11, folder / ("imported" + ext[:-3]), True)
            target = folder / ("export.dipxml" if pcb else "export.dchxml")
            editor.file(46 if pcb else 26, target, True)
            exported = Design(target)
            exported.require(BOARD if pcb else SCHEMATIC)
            report["export"] = exported.info()
            if importing:
                report["roundtrip"] = compare(original, exported)
            if checks:
                for name in ("drc", "connectivity") if pcb else ("erc",):
                    report["checks"][name] = editor.check(name, folder)
            if against:
                report["checks"]["compare"] = editor.check("compare", folder, folder / "against.dch")
            if drill:
                editor.drill(folder / "through.drl")
            if pdf:
                editor.pdf(folder / "export.pdf")
        except Exception as exc:
            report["failure"] = str(exc)
            raise
        finally:
            try:
                editor.close()
            except RuntimeError as exc:
                report["close_error"] = str(exc)
                if "failure" not in report:
                    raise
            finally:
                if (folder / "startup.png").exists():
                    report["startup"] = "startup.png"
                (folder / "result.json").write_text(
                    json.dumps(report, ensure_ascii=False, indent=2), encoding="utf-8"
                )
    return report
