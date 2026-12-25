"""Запуск своего экземпляра DipTrace на неактивном рабочем столе Win32."""

import _winapi
import ctypes as ct
import subprocess
from contextlib import ExitStack, contextmanager
from ctypes import wintypes as w
from uuid import uuid4

from .profile import WorkingPaths


class _StartupInfo(ct.Structure):
    # subprocess.STARTUPINFO не передаёт поле lpDesktop в CreateProcessW.
    _fields_ = [
        ("cb", w.DWORD), ("lpReserved", w.LPWSTR), ("lpDesktop", w.LPWSTR), ("lpTitle", w.LPWSTR),
        ("position_size_chars_fill_flags", w.DWORD * 8), ("wShowWindow", w.WORD),
        ("cbReserved2", w.WORD), ("lpReserved2", w.LPVOID), ("standard_handles", w.HANDLE * 3),
    ]


class _ProcessInfo(ct.Structure):
    _fields_ = [("handle", w.HANDLE), ("thread", w.HANDLE), ("pid", w.DWORD), ("tid", w.DWORD)]

    def wait(self, timeout):
        if _winapi.WaitForSingleObject(self.handle, int(timeout * 1000)) == _winapi.WAIT_TIMEOUT:
            raise subprocess.TimeoutExpired(f"DipTrace PID {self.pid}", timeout)
        return _winapi.GetExitCodeProcess(self.handle)

    def poll(self):
        if _winapi.WaitForSingleObject(self.handle, 0) == _winapi.WAIT_TIMEOUT:
            return None
        return _winapi.GetExitCodeProcess(self.handle)


user = ct.WinDLL("user32", use_last_error=True)
kernel = ct.WinDLL("kernel32", use_last_error=True)
user.CreateDesktopW.restype = user.GetThreadDesktop.restype = w.HANDLE
user.CreateDesktopW.argtypes = [w.LPCWSTR, w.LPCWSTR, w.LPVOID, w.DWORD, w.DWORD, w.LPVOID]
user.GetThreadDesktop.argtypes = [w.DWORD]
user.SetThreadDesktop.argtypes = user.CloseDesktop.argtypes = [w.HANDLE]
kernel.CreateProcessW.argtypes = [
    w.LPCWSTR, w.LPWSTR, w.LPVOID, w.LPVOID, w.BOOL, w.DWORD, w.LPVOID, w.LPCWSTR,
    ct.POINTER(_StartupInfo), ct.POINTER(_ProcessInfo),
]


def _check(ok):
    if not ok:
        raise ct.WinError(ct.get_last_error())
    return ok


def _release(fn, handle):
    _check(fn(handle))


@contextmanager
def isolated_process(exe, source=None):
    """Поток автоматизации и дочерний редактор работают на одном отдельном столе."""
    name = "DipTrace-" + uuid4().hex
    with ExitStack() as cleanup:
        paths = WorkingPaths(exe)
        paths.track(source)
        cleanup.callback(paths.restore)
        previous = _check(user.GetThreadDesktop(kernel.GetCurrentThreadId()))
        # DESKTOP_CREATEWINDOW, CREATEMENU, ENUMERATE, READOBJECTS и WRITEOBJECTS.
        desktop = _check(user.CreateDesktopW(name, None, None, 0, 0xC7, None))
        cleanup.callback(_release, user.CloseDesktop, desktop)
        _check(user.SetThreadDesktop(desktop))
        cleanup.callback(_release, user.SetThreadDesktop, previous)
        args = [str(exe)] + ([str(source)] if source else [])
        cmd = ct.create_unicode_buffer(subprocess.list2cmdline(args))
        start = _StartupInfo(cb=ct.sizeof(_StartupInfo), lpDesktop=name)
        proc = _ProcessInfo()
        proc.paths = paths
        _check(kernel.CreateProcessW(str(exe), cmd, None, None, False, 0, None, None,
                                     ct.byref(start), ct.byref(proc)))
        cleanup.callback(_winapi.CloseHandle, proc.handle)
        _winapi.CloseHandle(proc.thread)
        try:
            yield proc
        finally:
            # После попытки штатного закрытия не оставляем зависший редактор на скрытом столе.
            if proc.poll() is None:
                _winapi.TerminateProcess(proc.handle, 1)
                proc.wait(5)
