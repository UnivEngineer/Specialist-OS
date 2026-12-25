"""Ограниченная автоматизация окон собственного процесса DipTrace 5.1.0.3 (RU)."""

import ctypes as ct
import struct
import subprocess
import time
import zlib
from contextlib import contextmanager
from ctypes import wintypes as w
from pathlib import Path

from .desktop import isolated_process

H = ct.c_void_p
user = ct.WinDLL("user32", use_last_error=True)
gdi = ct.WinDLL("gdi32")
user.SetProcessDPIAware()
user.GetMenu.restype = user.GetSubMenu.restype = H
user.GetMenu.argtypes = [H]
user.GetSubMenu.argtypes = [H, ct.c_int]
user.GetMenuItemID.argtypes = [H, ct.c_int]
user.GetMenuItemCount.argtypes = [H]
user.SendMessageTimeoutW.argtypes = [H, w.UINT, H, H, w.UINT, w.UINT, ct.POINTER(ct.c_size_t)]


def check_version(exe):
    version = ct.WinDLL("version")
    size = version.GetFileVersionInfoSizeW(str(exe), None)
    buf = ct.create_string_buffer(size)
    info = ct.POINTER(w.DWORD)()
    length = w.UINT()
    if not (
        size
        and version.GetFileVersionInfoW(str(exe), 0, size, buf)
        and version.VerQueryValueW(buf, "\\", ct.byref(info), ct.byref(length))
        and length.value >= 16
        and info[0] == 0xFEEF04BD
        and info[2] == 0x50001
        and info[3] == 3
    ):
        raise ValueError(f"Для автоматизации нужен DipTrace 5.1.0.3: {exe}")


def capture(hwnd, path):
    """Снимок окна с рисуемым текстом Delphi. Результат читает оператор."""
    rect = w.RECT()
    user.GetWindowRect(hwnd, ct.byref(rect))
    width, height = rect.right - rect.left, rect.bottom - rect.top
    if not 0 < width * height < 32_000_000:
        raise RuntimeError("Не удалось определить размер окна")
    user.GetWindowDC.restype = gdi.CreateCompatibleDC.restype = H
    gdi.CreateCompatibleBitmap.restype = gdi.SelectObject.restype = H
    dc = H(user.GetWindowDC(hwnd))
    mem = H(gdi.CreateCompatibleDC(dc))
    bmp = H(gdi.CreateCompatibleBitmap(dc, width, height))
    old = H(gdi.SelectObject(mem, bmp))
    try:
        raw = ct.create_string_buffer(width * height * 4)
        if not user.PrintWindow(hwnd, mem, 2) or gdi.GetBitmapBits(bmp, len(raw), raw) != len(raw):
            raise RuntimeError("Не удалось снять окно результата")
    finally:
        gdi.SelectObject(mem, old)
        gdi.DeleteObject(bmp)
        gdi.DeleteDC(mem)
        user.ReleaseDC(hwnd, dc)
    # DDB экрана Windows с глубиной 32 бита, порядок каналов BGRX.
    pixels = raw.raw
    rgb = bytearray(width * height * 3)
    for i in range(3):
        rgb[i::3] = pixels[2 - i :: 4]

    def chunk(tag, body):
        return struct.pack(">I", len(body)) + tag + body + struct.pack(">I", zlib.crc32(tag + body))

    rows = b"".join(b"\0" + rgb[pos : pos + width * 3] for pos in range(0, len(rgb), width * 3))
    data = chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
    with path.open("xb") as stream:
        stream.write(
            b"\x89PNG\r\n\x1a\n" + data + chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b"")
        )


@contextmanager
def isolated_editor(folder, pcb, source=None):
    exe = Path(folder) / ("Pcb.exe" if pcb else "Schematic.exe")
    check_version(exe)
    with isolated_process(exe, source) as process:
        yield Editor(process, pcb)


class Editor:
    def __init__(self, process, pcb):
        self.pcb = pcb
        self.process = process
        self.main = None

    def owns(self, h):
        pid = w.DWORD()
        user.GetWindowThreadProcessId(h, ct.byref(pid))
        return pid.value == self.process.pid and self.process.poll() is None

    def send(self, h, msg, a=0, b=0):
        result = ct.c_size_t()
        if not self.owns(h) or not user.SendMessageTimeoutW(h, msg, a, b, 2, 3000, ct.byref(result)):
            raise RuntimeError("Чужое или недоступное окно")
        return ct.c_ssize_t(result.value).value

    def post(self, h, msg, a=0):
        if not self.owns(h) or not user.PostMessageW(h, msg, a, 0):
            raise RuntimeError("Не удалось передать команду своему экземпляру")

    def handles(self, parent=None):
        result = []

        @ct.WINFUNCTYPE(w.BOOL, H, H)
        def add(h, _):
            if user.IsWindowVisible(h) and self.owns(h):
                result.append(h)
            return True

        if parent:
            user.EnumChildWindows(parent, add, 0)
        else:
            user.EnumWindows(add, 0)
        return result

    def info(self, h):
        buf = ct.create_unicode_buffer(1024)
        user.GetClassNameW(h, buf, len(buf))
        cls = buf.value
        user.GetWindowTextW(h, buf, len(buf))
        if cls in ("Button", "TButton", "Edit", "TCheckBox"):
            self.send(h, 13, len(buf), buf)
        return cls, buf.value

    def find(self, cls, title=None, parent=None):
        for h in self.handles(parent):
            c, t = self.info(h)
            if c == cls and (title is None or t == title):
                return h
        return None

    def wait(self, probe, why, seconds=25):
        deadline = time.monotonic() + seconds
        while time.monotonic() < deadline:
            if self.process.poll() is not None:
                raise RuntimeError(f"Редактор завершился при ожидании {why}")
            value = probe()
            if value:
                return value
            time.sleep(0.12)
        raise RuntimeError(
            f"Тайм-аут при ожидании {why}, PID {self.process.pid}: {[self.info(h) for h in self.handles()]}"
        )

    def start(self, source, folder):
        # На отдельном столе DipTrace может сообщить об инициализации Direct3D.
        # Сохраняем сообщение. Диалоги с выбором действия не подтверждаем.
        first = self.wait(lambda: self.find("TFMyMessage") or self.find("TForm1"), "запуска", 45)
        if self.info(first)[0] == "TFMyMessage":
            time.sleep(0.5)
            capture(first, folder / "startup.png")
            buttons = [self.info(h) for h in self.handles(first) if self.info(h)[0] in ("Button", "TButton")]
            if buttons != [("TButton", "OK")]:
                raise RuntimeError("Неизвестный диалог запуска, см. startup.png")
            self.click(first, "OK")
        self.main = self.wait(lambda: self.find("TForm1"), "редактора", 45)
        self.ready(source)
        # У внутренних пунктов Delphi заголовки рисуются вручную.
        # Проверяем локаль и дерево команд перед использованием ID.
        menu = user.GetMenu(self.main)
        word = ct.create_unicode_buffer(100)
        user.GetMenuStringW(H(menu), 0, word, 100, 0x400)
        files = user.GetSubMenu(menu, 0)
        exports = user.GetSubMenu(files, 8)
        export_ids = [user.GetMenuItemID(exports, i) for i in range(user.GetMenuItemCount(exports))]
        checks = user.GetSubMenu(menu, 7 if self.pcb else 4)
        codes = [user.GetMenuItemID(checks, i) for i in range(user.GetMenuItemCount(checks))]
        if (
            word.value != "Файл"
            or user.GetMenuItemID(files, 4) != 11
            or user.GetMenuItemID(user.GetSubMenu(files, 7), 0) != 15
            or not ({46, 51} if self.pcb else {26, 43}).issubset(export_ids)
            or codes != ([418, 419, 420, 421, 422, 423] if self.pcb else [280, 281, 282])
        ):
            raise RuntimeError("Неизвестная локализация или структура меню DipTrace")

    def ready(self, source=None):
        def idle():
            if not user.IsWindowEnabled(self.main) or self.find("TFProgress"):
                return False
            if source and str(source).casefold() not in self.info(self.main)[1].casefold():
                return False
            return not self.find("TFMyMessage") and not self.find("#32770")

        self.wait(idle, "завершения операции")

    def click(self, form, label, cls="TButton"):
        button = self.find(cls, label, form)
        if not button or not user.IsWindowEnabled(button):
            raise RuntimeError(f"Кнопка «{label}» недоступна")
        self.post(button, 245)

    def file(self, command, path, save=False):
        self.process.paths.track(path)
        if save and path.exists():
            raise FileExistsError(path)
        if not save and not path.is_file():
            raise FileNotFoundError(path)
        if command:
            self.post(self.main, 0x111, command)
        dialog = self.wait(
            lambda: self.find("#32770", "Сохранение" if save else "Открыть"), "файлового диалога"
        )
        controls = self.handles(dialog)
        edits = [h for h in controls if self.info(h)[0] == "Edit"]
        if len(edits) != 1:
            raise RuntimeError("Не найдено единственное поле имени файла")
        if save and path.suffix == ".drl":
            if not self.info(edits[0])[1].lower().endswith(".drl"):
                raise RuntimeError("Ожидался экспорт N/C Drill")
        elif command != 423:
            filters = []
            for h in controls:
                if self.info(h)[0] == "ComboBox" and self.send(h, 0x146) == 1:
                    buf = ct.create_unicode_buffer(2048)
                    if 0 < self.send(h, 0x149, 0) < len(buf):
                        self.send(h, 0x148, 0, buf)
                        filters.append(buf.value)
            if not any("*" + path.suffix in f for f in filters):
                raise RuntimeError(f"Расширение не соответствует фильтру {filters}")
        self.send(edits[0], 12, 0, ct.create_unicode_buffer(str(path)))
        if self.info(edits[0])[1] != str(path):
            raise RuntimeError("Редактор изменил путь")
        self.click(dialog, "Со&хранить" if save else "&Открыть", "Button")
        self.wait(lambda: not user.IsWindowVisible(dialog), "закрытия диалога")
        if command == 423:
            return
        time.sleep(0.4)
        if save:
            self.wait(lambda: path.exists() and path.stat().st_size, "создания файла")
        if command is not None:
            self.ready(path if command == 11 else None)

    def pdf(self, path):
        self.post(self.main, 0x111, 43)
        preview = self.wait(lambda: self.find("TForm_Preview", "PDF Export Preview"), "предпросмотра PDF")
        # На отдельном столе исходный масштаб может обрезать края большого листа.
        fit = self.find("TCheckBox", "Масштаб на страницу", preview)
        if not fit:
            raise RuntimeError("Не найдено масштабирование листа PDF")
        old = self.send(fit, 240)
        if not old:
            self.post(fit, 245)
            self.wait(lambda: self.send(fit, 240) == 1, "масштабирования PDF")
        try:
            self.click(preview, "Export PDF...")
            form = self.wait(lambda: self.find("TFExportPDF", "PDF Export"), "настроек PDF")
            self.click(form, "Export")
            self.file(None, path, True)
            self.wait(lambda: not user.IsWindowVisible(form), "записи PDF")
        finally:
            if not old and user.IsWindowEnabled(preview):
                self.post(fit, 245)
                self.wait(lambda: self.send(fit, 240) == 0, "восстановления масштаба PDF")
        self.click(preview, "Закрыть")
        self.ready()

    def drill(self, path):
        self.post(self.main, 0x111, 51)
        form = self.wait(lambda: self.find("TDrillForm", "Экспорт N/C Drill"), "экспорта сверловки")
        boxes = {
            self.info(k)[1]: self.send(k, 240) for k in self.handles(form) if self.info(k)[0] == "TCheckBox"
        }
        for key in ("Переходы", "Выводы", "Сверловка (Круглые отверстия)", "Металлизированные"):
            if boxes.get(key) != 1:
                raise RuntimeError(f"В диалоге сверловки выключено «{key}»")
        if boxes.get("Зеркало") != 0:
            raise RuntimeError("Включено зеркалирование сверловки")
        self.click(form, "Авто")
        time.sleep(0.25)
        self.click(form, "Экспорт")
        self.file(None, path, True)
        self.click(form, "Закрыть")
        self.ready()

    def check(self, kind, folder, against=None):
        if kind == "compare":
            self.file(423, against)
        else:
            self.post(self.main, 0x111, {"drc": 418, "connectivity": 422, "erc": 280}[kind])
        if kind == "connectivity":
            form = self.wait(lambda: self.find("TForm66", "Проверка целостности сетей"), "проверки сетей")
            if [self.send(k, 240) for k in self.handles(form) if self.info(k)[0] == "TCheckBox"] != [
                1,
                1,
                1,
            ]:
                raise RuntimeError("Включены не все проверки соединителей")
            self.click(form, "ОК")

        def result():
            return next(
                (
                    k
                    for k in self.handles()
                    if self.info(k)[0]
                    not in ("TApplication", "TForm1", "TForm66", "TFProgress", "THintWindow", "SysShadow",
                            "UAC_InputIndicatorOverlayWnd", "UAC Input Indicator")
                    and not self.info(k)[1].startswith("Начало работы")
                ),
                None,
            )

        time.sleep(0.4)
        h = self.wait(result, kind, 60)
        cls, title = self.info(h)
        if cls == "TFMyMessage":
            # В первом кадре Delphi иногда рисует только заголовок сообщения.
            def painted():
                rect = w.RECT()
                user.GetWindowRect(h, ct.byref(rect))
                return rect.bottom - rect.top > 95 and self.find("TButton", "OK", h)

            self.wait(painted, "текста результата")
        time.sleep(0.45)
        shot = folder / (kind + ".png")
        capture(h, shot)
        errors = []
        if cls == "TFMyMessage":
            self.click(h, "OK")
        elif (lst := self.find("TListBox", parent=h)) and self.find("TButton", "Закрыть", h):
            for i in range(self.send(lst, 0x18B)):
                size = self.send(lst, 0x18A, i)
                if not 0 <= size < 65536:
                    raise RuntimeError("Неизвестный формат списка ошибок")
                buf = ct.create_unicode_buffer(size + 1)
                self.send(lst, 0x189, i, buf)
                errors.append(buf.value)
            self.click(h, "Закрыть")
        else:
            raise RuntimeError(f"Незнакомый результат {title}, см. {shot}")
        self.ready()
        return {"image": shot.name, "errors": errors, "review": True}

    def close(self):
        if self.process.poll() is not None:
            return
        if self.main and self.owns(self.main) and user.IsWindowEnabled(self.main):
            self.post(self.main, 16)
            time.sleep(0.5)
            if (
                self.process.poll() is None
                and (form := self.find("TFMyMessage", "Confirm"))
                and self.find("TButton", "&Yes", form)
                and self.find("TButton", "Cancel", form)
            ):
                self.click(form, "&No")
            try:
                self.process.wait(timeout=6)
                return
            except subprocess.TimeoutExpired:
                pass
        raise RuntimeError(f"Не удалось штатно закрыть изолированный редактор PID {self.process.pid}")
