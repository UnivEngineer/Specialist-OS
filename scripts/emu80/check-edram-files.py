"""Проверка EdRAM_MX в MXRF через RUN, клавиатуру и фактическую запись FAT."""
from pathlib import Path
import runpy
import sys
from tempfile import TemporaryDirectory
from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(ROOT / "scripts/games"), str(ROOT / "scripts/images")]
from campaign_guest import Guest, symbols
from campaign_media import SYSTEM, read_tree, trial_disk
from executable import decode
from mcp_pool import WorkerMachine, lease

FLOPPY = ROOT / "images/A-Floppy-720k-Programs.img"
OUT = ROOT / ".local/edram-files"
OPEN, SAVE = 0xF824, 0xF827


def keyboard_for_test(g):
    """В тестовой копии включить раскладку, соответствующую именам клавиш MCP."""
    g.points()
    g.advance(500)
    g.tap("esc")
    g.advance(400)
    for ch in "lunxfz osglut":
        g.tap("space" if ch == " " else ch)
    command = g.read(g.bios["CMD_LINE"], 13).lower()
    if command == b"keymap jcuken":
        g.tap("enter")
        assert g.shell()
    else:
        assert command == b"lunxfz osglut", command
        g.tap("esc")


def type_text(g, text):
    keys = {":": "colon", "/": "slash", ".": "period"}
    for char in text.lower():
        g.tap(keys.get(char, char))


def begin(g, vector, first=0, last=0, *, manual=True):
    g.points(vector)
    if vector == SAVE:
        g.tap("s")
        for value in (first, last):
            type_text(g, f"{value:04x}")
            g.tap("enter")
    else:
        g.tap("f")
    assert g.regs()["pc"] == vector, (hex(vector), g.regs())
    regs = g.regs()
    if vector == SAVE:
        assert (regs["hl"], regs["de"]) == (first, last), regs
    before = b"".join(g.read(addr, 512) for addr in range(0x9000, 0xc000, 512))
    caller = int.from_bytes(g.read(regs["sp"], 2), "little")
    g.points(caller)
    g.advance(6000)
    g.frame("picker" if vector == OPEN else "save-picker")
    if manual:
        g.tap("tab")
        g.advance(4500)
    assert g.regs()["pc"] != caller, "Диалог сразу закрылся"
    return caller, before


def finish(g, pending, key, expected=None):
    caller, before = pending
    g.tap(key)
    if g.regs()["pc"] != caller:
        if g.advance(6000) != caller:
            g.frame("unexpected-dialog")
            raise AssertionError((key, g.regs()))
    regs = g.regs()
    assert regs["af"] & 0x41 == (0x40 if expected is None else 0), regs
    if expected is not None:
        assert (regs["hl"], regs["de"]) == expected, regs
    after = b"".join(g.read(addr, 512) for addr in range(0x9000, 0xc000, 512))
    changed = [hex(0x9000+i) for i, (old, new) in enumerate(zip(before, after)) if old != new]
    assert not changed, ("Диалог изменил растр редактора", len(changed), changed[:20])
    g.points()
    g.advance(400)


def enter_address(g, start):
    g.tap("tab")
    type_text(g, f"{start:04x}")


def check_path_edit(g, pending):
    def screen():
        return g.read(0x9000, 0x3000)

    empty = screen()
    text_output = g.bios["bankText.printWindow"]
    g.points(pending[0], text_output)
    for key in ("x", "backspace", "tab", "0", "tab"):
        g.tap(key)
        assert g.regs()["pc"] != text_output, key
    actual = screen()
    assert actual == empty, ("Стирание или Tab оставили след в форме", [(hex(0x9000+i), a, b) for i,(a,b) in enumerate(zip(empty,actual)) if a!=b][:16])
    type_text(g, "1234567890" * 3 + "abc")
    edge = screen()
    g.tap("d")
    assert g.regs()["pc"] == text_output, "Прокрутка не вывела новую часть пути"
    g.points(pending[0])
    g.advance(400)
    assert screen() != edge
    g.tap("backspace")
    assert screen() == edge, "Стирание не вернуло прежнюю видимую часть пути"
    finish(g, pending, "esc")


def check_picker_layout(g):
    with Image.open(g.out / "picker.png") as frame:
        bitmap = frame.convert("RGB")
    background = bitmap.getpixel((296, 159))
    path_fill = bitmap.crop((296, 148, 328, 158)).getcolors()
    assert len(path_fill) == 1 and path_fill[0][1] != background, path_fill
    for left in (128, 224):
        gap = bitmap.crop((left, 161, left + 16, 175)).getcolors()
        assert gap == [(16 * 14, background)], gap
    border = bitmap.getpixel((52, 79))
    assert border != background
    assert bitmap.crop((52, 79, 332, 80)).getcolors() == [(280, border)]
    for divider in (143, 239):
        assert bitmap.crop((divider, 93, divider+1, 147)).getcolors() == [(54, border)]


def check_dump_bars(g):
    def bars():
        screen = g.read(0x9000, 0x3000)
        return b"".join(screen[at:at+10] + screen[at+240:at+256]
                        for at in range(0, len(screen), 256))

    before = bars()
    assert any(before), "В меню отсутствуют служебные полосы"
    g.key("d", settle=1500)
    assert bars() == before, "Вход в редактор памяти стёр служебные полосы"
    screen = g.read(0x9000, 0x3000)
    for row in (10, 20):
        assert any(any(screen[at+row:at+row+10]) for at in range(0, len(screen), 256)), (
            "Заголовок и запрос адреса должны оставаться над соседними строками", row
        )
    g.frame("dump-prompt")
    type_text(g, "0000")
    g.key("enter", settle=1500)
    assert bars() == before, "Вывод дампа стёр служебные полосы"
    g.frame("dump")


def check_third_column(g):
    pending = begin(g, OPEN, manual=False)
    with Image.open(g.out / "picker.png") as frame:
        before = frame.crop((248, 93, 328, 102)).tobytes()
    g.tap("right")
    g.tap("right")
    g.frame("picker-third-column")
    with Image.open(g.out / "picker-third-column.png") as frame:
        after = frame.crop((248, 93, 328, 102)).tobytes()
    assert before != after, "Две стрелки вправо не выделили запись третьего столбца"
    finish(g, pending, "clear")


def start_editor(g, original, system_drive, editor):
    keyboard_for_test(g)
    g.line(f"{system_drive}:/DOS/RUN.COM {editor}", "command")
    g.points(0)
    g.tap("enter")
    def at_entry():
        return g.read(0, len(original)) == original
    assert (g.regs()["pc"] == 0 and at_entry()) or g.loader_stop({0: at_entry}, 18000) == 0
    g.points()
    g.advance(950)


def check_save_picker(g, slot, original, system_drive, editor):
    g.line("MKDIR A:/RFSAVE/NEST", "save-mkdir")
    g.tap("enter")
    assert g.shell()
    g.line("CD A:/RFSAVE", "save-catalog")
    g.tap("enter")
    # NC_MN после CD может сразу ждать клавишу, минуя mainLoop.
    g.points()
    g.advance(1500)
    start_editor(g, original, system_drive, editor)

    def in_nested(first, last):
        pending = begin(g, SAVE, first, last, manual=False)
        g.tap("down")
        g.tap("enter")
        g.advance(4500)
        return pending

    def check_saved(expected):
        pending = begin(g, OPEN)
        type_text(g, "A:/RFSAVE/NEST/PICK.BIN")
        enter_address(g, 0x2000)
        finish(g, pending, "enter", (0x2000, 0x2000 + len(expected) - 1))
        assert g.read(0x2000, len(expected)) == expected

    before = g.read(0x20, 3)
    pending = in_nested(0x20, 0x22)
    g.frame("save-browse")
    g.tap("tab")
    g.advance(4500)
    g.frame("save-focus")
    with Image.open(g.out / "save-browse.png") as browse, Image.open(g.out / "save-focus.png") as focus:
        border = (48, 77, 336, 91)
        assert browse.crop(border).tobytes() == focus.crop(border).tobytes(), "Tab закрыл Save File"
    type_text(g, "PIK.BIN")
    g.tap("home")
    g.tap("right")
    g.tap("right")
    g.tap("c")
    g.tap("tab")
    g.tap("tab")
    finish(g, pending, "enter", (0x20, 0x22))
    check_saved(before)

    pending = in_nested(0x22, 0x22)
    g.tap("down")
    g.tap("enter")
    g.advance(4500)
    g.frame("replace")
    g.tap("n")
    g.advance(1000)
    finish(g, pending, "esc")
    check_saved(before)

    pending = in_nested(0x22, 0x22)
    g.tap("down")
    g.tap("enter")
    g.advance(4500)
    finish(g, pending, "y", (0x22, 0x22))
    check_saved(before[-1:])
    g.tap("esc")
    assert g.shell()
    files, _ = read_tree((slot.media_dir / "floppy720-test.img").read_bytes(), fat12=True)
    assert next(v for k, v in files.items() if k.upper() == "RFSAVE/NEST/PICK.BIN") == before[-1:]
    print("RFPICK Save: new relative name and decline/confirm replacement PASS", flush=True)


def run(g, slot, original, payload, source, system_drive, editor):
    start_editor(g, original, system_drive, editor)
    g.frame("editor")
    pending = begin(g, OPEN)
    check_picker_layout(g)
    check_path_edit(g, pending)
    finish(g, begin(g, OPEN, manual=False), "clear")
    top = int.from_bytes(g.read(g.bios["ramfos_memTop"], 2), "little")
    pending = begin(g, OPEN)
    type_text(g, "A:/MISSING.BIN")
    g.tap("enter")
    assert g.regs()["pc"] != pending[0]
    finish(g, pending, "clear")

    pending = begin(g, OPEN)
    type_text(g, source)
    over = top + 2 - len(payload)
    enter_address(g, over)
    protected = g.read(over, len(payload))
    g.tap("enter")
    assert g.regs()["pc"] != pending[0] and g.read(over, len(payload)) == protected
    type_text(g, "2000")
    g.frame("open")
    end = 0x2000 + len(payload) - 1
    finish(g, pending, "enter", (0x2000, end))
    assert g.read(0x2000, len(payload)) == payload

    # Выбрать реальную запись клавишами панели и проверить тот же путь и блок.
    pending = begin(g, OPEN, manual=False)
    read_bank = runpy.run_path(str(Path(__file__).with_name("check-magie-page.py")))["read_bank"]
    sym = symbols(ROOT / "bin", "RfPick")
    arena = sym["DOS_ARENA_START"]
    raw = read_bank(g, 0, arena, sym["DOS_BANK_DRIVER_END"] - arena)
    bar = sym["sortLabel"]
    signature = (ROOT / "bin/RfPick.i80").read_bytes()[bar:bar+16]
    base = arena + raw.index(signature) - bar
    for _ in range(64):
        if read_bank(g, 0, base + sym["driveListActive"], 1)[0]:
            break
        g.key("enter", settle=4500)
    else:
        raise AssertionError("Не удалось подняться до списка дисков")
    for _ in range(8):
        if read_bank(g, 0, base + sym["fullPath"], 2).decode() == source[:2]:
            break
        g.key("down", settle=1700)
    else:
        raise AssertionError(("Нет диска", source))
    g.key("enter", settle=4500)
    target = source.upper().replace("/", chr(92)).encode()
    for _ in range(128):
        current = read_bank(g, 0, base + sym["fullPath"], 128).split(bytes(1))[0]
        if current.upper() == target:
            break
        g.key("down", settle=1700)
    else:
        raise AssertionError((source, current))
    g.key("enter", settle=5000)
    enter_address(g, 0x2000)
    finish(g, pending, "enter", (0x2000, end))
    assert g.read(0x2000, len(payload)) == payload

    pending = begin(g, OPEN)
    type_text(g, source)
    last_start = top + 1 - len(payload)
    enter_address(g, last_start)
    finish(g, pending, "enter", (last_start, top))
    assert g.read(last_start, len(payload)) == payload

    pending = begin(g, OPEN)
    type_text(g, source)
    finish(g, pending, "enter", (0, len(payload) - 1))
    assert g.read(0, len(payload)) == payload

    name = "A:/RFTEST.BIN"
    pending = begin(g, SAVE, 0x2000, end)
    type_text(g, name)
    g.frame("save")
    finish(g, pending, "enter", (0x2000, end))

    pending = begin(g, SAVE, end, end)
    type_text(g, name)
    g.tap("enter")
    g.advance(4500)
    g.tap("n")
    g.advance(1000)
    finish(g, pending, "esc")
    pending = begin(g, SAVE, end, end)
    type_text(g, name)
    g.tap("enter")
    g.advance(4500)
    finish(g, pending, "clear")
    pending = begin(g, OPEN)
    type_text(g, name)
    enter_address(g, 0x3000)
    finish(g, pending, "enter", (0x3000, 0x3000 + len(payload)-1))
    assert g.read(0x3000, len(payload)) == payload
    def disk_file():
        files, _ = read_tree((slot.media_dir / "floppy720-test.img").read_bytes(), fat12=True)
        return next(v for k, v in files.items() if k.upper() == "RFTEST.BIN")
    assert disk_file() == payload

    pending = begin(g, SAVE, end, end)
    type_text(g, name)
    g.tap("enter")
    g.advance(4500)
    finish(g, pending, "y", (end, end))
    pending = begin(g, OPEN)
    type_text(g, name)
    finish(g, pending, "enter", (0, 0))
    assert g.read(0, 1) == disk_file() == payload[-1:]
    g.tap("esc")
    assert g.shell()
    check_save_picker(g, slot, original, system_drive, editor)
    g.line(f"CD {system_drive}:/DOS", "picker-directory")
    g.tap("enter")
    g.points()
    g.advance(1500)
    start_editor(g, original, system_drive, editor)
    check_third_column(g)
    check_dump_bars(g)


if __name__ == "__main__":
    OUT.mkdir(parents=True, exist_ok=True)
    floppy_files, _ = read_tree(FLOPPY.read_bytes(), fat12=True)
    installed = decode(floppy_files["LAFAN/EDRAM_MX.EXE"], "exe")
    archive = (ROOT / "assets/programs/mx/EdRAM_MX.COM").read_bytes()
    program = runpy.run_path(str(ROOT / "scripts/build/build-edram-mx.py"))["mxrf_body"](archive)
    assert installed.mode == 5 and installed.load == installed.entry == 0 and installed.data == program
    payload = bytes((i*73+11) & 255 for i in range(len(program) + 2))
    with TemporaryDirectory(dir=OUT) as folder:
        disk = Path(folder) / "H.bin"
        disk.write_bytes(trial_disk(payload, "bin")[0])
        machine = WorkerMachine(16, None, OUT)
        try:
            slot = machine.start(disk=disk, system=SYSTEM, floppy=FLOPPY)
            guest = Guest(slot, OUT, ROOT / "bin", "MAIN", {}, {})
            assert guest.shell(reset=True)
            run(guest, slot, program, payload, "H:/PROBE.BIN", "C", "H:/Programs/EDRAM_MX.EXE")
        finally:
            machine.close()
    print("MMX: FAT16 → MAIN → FAT12, отмена, границы, замена и возврат в NC проверены.", flush=True)

    folder = OUT / "mx"
    folder.mkdir(exist_ok=True)
    mx_floppy = ROOT / "images/A-Floppy-720k-MX-System.img"
    files, _ = read_tree(mx_floppy.read_bytes(), fat12=True)
    boot_nc = runpy.run_path(str(Path(__file__).with_name("check-run-mx-rom.py")))["boot_nc"]
    with lease(size=16, mx_rom=ROOT / "images/C-ROM-32k-MX-System.bin", floppy=mx_floppy,
               artifact_root=folder) as slot:
        guest = Guest(slot, folder, ROOT / "bin", "MAIN", {}, {})
        guest.speed(1)
        boot_nc(guest, folder)
        guest.speed(32)
        run(guest, slot, program, files["README.TXT"], "A:/README.TXT", "A", "A:/LAFAN/EDRAM_MX.EXE")
    print("MX: открытие и сохранение на загрузочной дискете и возврат в NC_MN проверены.")
