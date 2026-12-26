"""Защита рабочих путей DipTrace при открытии копий на отдельном столе."""

import os
from pathlib import Path
import winreg


_KEY = r"Software\Novarm\DipTrace"
_EDITORS = {
    "compedit": ("CompEdit", "otherlibs.dat"),
    "pattedit": ("PattEdit", "otherlibs.dat"),
    "schematic": (r"Schematic\Files", "sch_recent.dat"),
    "pcb": (r"Dip\Files", "pcb_recent.dat"),
}


def _read(key, names):
    values = {}
    with winreg.OpenKey(winreg.HKEY_CURRENT_USER, _KEY + "\\" + key) as handle:
        for name in names:
            try:
                value, kind = winreg.QueryValueEx(handle, name)
            except FileNotFoundError:
                continue
            if kind == winreg.REG_SZ:
                values[name] = value
    return values


def _restore(key, current, previous):
    with winreg.OpenKey(winreg.HKEY_CURRENT_USER, _KEY + "\\" + key, 0,
                        winreg.KEY_QUERY_VALUE | winreg.KEY_SET_VALUE) as handle:
        for name, value in current.items():
            if previous.get(name) == value or winreg.QueryValueEx(handle, name)[0] != value:
                continue
            if name in previous:
                winreg.SetValueEx(handle, name, 0, winreg.REG_SZ, previous[name])
            else:
                winreg.DeleteValue(handle, name)


def _project_group_cleared(before, after, interleaved):
    """DipTrace 5.1 при закрытии редактора без проекта может записать пустую группу."""
    # Сравниваем файлы целиком, разрешая только исчезновение списка проекта.
    # В libgroups_var пары идут подряд, в libgroups пути с переменными в конце.
    title = "Библиотеки проекта".encode("utf-16be")
    start = before.rfind(title)
    if start < 0:
        return False
    # Счётчики DipTrace имеют смещение 1 000 000. За заголовком группы
    # расположены строки UTF-16BE с двухбайтной длиной в кодовых единицах.
    tag = start + len(title) + (9 if interleaved else 10)
    empty = (1_000_000).to_bytes(3, "big")
    count = int.from_bytes(before[tag:tag+3], "big") - 1_000_000
    if count <= 0 or not after.startswith(before[:tag] + empty):
        return False
    pos = tag + 3
    relative = bytearray()
    suffix = "\\..\\DipTraceLib\\".encode("utf-16be")
    for _ in range(count):
        size = int.from_bytes(before[pos:pos+2], "big") * 2
        end = pos + 2 + size
        if not size or end > len(before):
            return False
        path = before[pos+2:end]
        offset = path.rfind(suffix)
        if offset < 0:
            return False
        value = "%projectdir%".encode("utf-16be") + path[offset:]
        record = (len(value) // 2).to_bytes(2, "big") + value
        pos = end
        if interleaved:
            if not before.startswith(record, pos):
                return False
            pos += len(record)
        else:
            relative.extend(record)
    return before[pos:] == after[tag+3:] + relative


class WorkingPaths:
    """Десктоп изолирует окна, но списки библиотек и недавних файлов общие."""

    def __init__(self, exe):
        self.paths = set()
        self.key, recent = _EDITORS[Path(exe).stem.lower()]
        self.names = [f"file{i}" for i in range(6)]
        self.folders = ["projectfolder", "libfolder", "gerberfolder", "pdffolder"]
        self.common = _read("Common", self.folders)
        self.files = _read(self.key, self.names)
        folder = Path(os.environ["ProgramData"]) / "DipTrace" / "Data_Unicode"
        self.data = {}
        for name in (recent, "libgroups.dat", "libgroups_var.dat"):
            path = folder / name
            if path.is_file():
                self.data[path] = path.read_bytes()

    def track(self, path):
        if path:
            self.paths.add(Path(path).resolve())

    def restore(self):
        if not self.paths:
            return
        folders = {f.parent for f in self.paths}
        changes = {k: v for k, v in _read("Common", self.folders).items() if Path(v) in folders}
        _restore("Common", changes, self.common)
        files = _read(self.key, self.names)
        # Не откатываем историю, если параллельно появился чужой файл.
        known = self.paths | {Path(v) for v in self.files.values()}
        if Path(files.get("file0", "")) in self.paths and all(Path(v) in known for v in files.values()):
            _restore(self.key, files, self.files)
        for path, before in self.data.items():
            after = path.read_bytes()
            if before == after:
                continue
            # В группах хранится каталог проекта, в истории и otherlibs — полное имя.
            groups = path.name.startswith("libgroups")
            markers = folders if groups else self.paths
            own = any(str(f).encode("utf-16be") in after for f in markers)
            if groups and not own:
                own = _project_group_cleared(before, after, path.name == "libgroups_var.dat")
            if own and path.read_bytes() == after:
                path.write_bytes(before)
