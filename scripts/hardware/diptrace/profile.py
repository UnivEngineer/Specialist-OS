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
            markers = folders if path.name.startswith("libgroups") else self.paths
            if any(str(f).encode("utf-16be") in after for f in markers) and path.read_bytes() == after:
                path.write_bytes(before)
