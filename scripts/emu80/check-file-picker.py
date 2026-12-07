"""Проверка FILEPICK, его клиента MAIN и файловых команд EDIT в видимом Emu80."""
from pathlib import Path
import base64
import re
import runpy
import struct
import sys
from tempfile import TemporaryDirectory

ROOT = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(ROOT / "scripts" / p) for p in ("emu80", "games", "images")]
from campaign_guest import Guest, symbols
from campaign_media import DISK, SYSTEM, read_tree
from mcp_pool import WorkerMachine, lease

BIN = ROOT / "bin"
OUT = ROOT / ".local/filepick"
MX_FLOPPY = ROOT / "images/A-Floppy-720k-MX-System.img"
TEST_FLOPPY = ROOT / "images/A-Floppy-720k-Programs.img"
STANDALONE = symbols(BIN, "FilePick")
BANKED = symbols(BIN, "PickGfx") if (BIN / "PickGfx.sym").exists() else None
P = STANDALONE
APP = symbols(BIN, "PickTest")
CORE = symbols(BIN, "EDITCORE")
ED = runpy.run_path(str(Path(__file__).with_name("check-edram-files.py")))
read_bank = runpy.run_path(str(Path(__file__).with_name("check-magie-page.py")))["read_bank"]
MAGIC = (BIN / "FilePick.i80").read_bytes()[P["sortLabel"]:P["sortLabel"]+16]
RAW = (BIN / "PickTest.i80").read_bytes()


def dos(g, addr, n):
    return read_bank(g, 0, addr, n)


def base(g, banked=False):
    global P
    P = BANKED if banked else STANDALONE
    table = dos(g, g.k["MODULE_TABLE"], P["MODULE_MAX"] * P["MODULE_RECORD_SIZE"])
    for i in range(0, len(table), P["MODULE_RECORD_SIZE"]):
        record = table[i:i+P["MODULE_RECORD_SIZE"]]
        if int.from_bytes(record[:2], "little") and record[3] == 1:
            entry = int.from_bytes(record[4:6], "little")
            if dos(g, entry + P["sortLabel"], len(MAGIC)) == MAGIC:
                return entry
    raise AssertionError("Модуль выбора файла не загружен")


def field(g, at, name, size=1):
    return int.from_bytes(dos(g, at + P[name], size), "little")


def screen(g):
    return read_bank(g, None, P["MX_SCREEN_BASE"], 0x3000)


def cstring(buf):
    return buf.split(bytes(1))[0].decode("koi8-r")


def run_command(g, command):
    g.line(command, "command")
    g.tap("enter")
    g.advance(5000)


def start_test(g, drive, option=""):
    g.line(f"{drive}:/TESTS/PICKTEST.COM" + (" " + option if option else ""), "command")
    at_entry = lambda: g.read(0, len(RAW)) == RAW
    g.points(0)
    g.tap("enter")
    assert (g.regs()["pc"] == 0 and at_entry()) or g.loader_stop({0: at_entry}, 18000) == 0
    g.points(APP["start.run"])
    assert g.advance(12000) == APP["start.run"]
    before = screen(g)
    g.points(APP["start.error"])
    g.advance(8000)
    assert g.regs()["pc"] != APP["start.error"], g.regs()
    return base(g), before


def key(g, name, settle=2800):
    return g.key(name, settle=settle)


def finish(g, before, keyname, result, restore=True):
    done = APP["start.print"]
    g.points(done, APP["start.error"])
    pc = key(g, keyname, 12000)
    assert pc == done, (keyname, hex(pc), g.regs())
    actual = cstring(g.read(g.regs()["hl"], 128))
    assert actual.upper() == result.upper(), (actual, result)
    assert (screen(g) == before) == restore, ("подложка", restore)
    assert g.shell()


def names(g, at):
    raw = dos(g, at + P["pageRows"], field(g, at, "rows") * 16)
    parent = field(g, at, "hasParent")
    if parent:
        raw = dos(g, at + P["panelRootParent"], 16) + raw[:-16]
    return [row[:8].rstrip().decode() + ("." + row[8:11].rstrip().decode() if row[8:11].strip() else "")
            for row in (raw[i:i+16] for i in range(0, len(raw), 16))]


def page_key(g, at, name):
    ready = at + P["keys"]
    g.points(ready)
    pc = key(g, name, 24000)
    assert pc == ready, (name, hex(pc), hex(ready))
    if P is BANKED:
        # Дождаться исполнения последнего графического пакета перед следующей клавишей.
        assert g.seek(CORE["filePickCall.key"])
    g.points()
    g.advance(100)


def large_disk(path):
    # Из штатного H берём геометрию, затем строим чистый FAT16 с одним каталогом.
    image = bytearray(DISK.read_bytes())
    word = lambda i: int.from_bytes(image[i:i+2], "little")
    sector = word(11)
    fat = word(14) * sector
    size = word(22) * sector
    header = image[fat:fat+4]
    image[fat:] = bytes(len(image) - fat)
    for i in range(image[16]):
        at = fat + i*size
        image[at:at+4] = header
    # У тестового H оставляем место для перелистывания самого корня.
    struct.pack_into("<H", image, 17, 48)
    files = [f"F{i:07}.{'TXT' if i % 2 else 'BIN'}" for i in reversed(range(260))]
    paths = ["MANY/" + n for n in files] + files[:32]
    records = b"".join(name.replace(".", "").encode() + bytes(21) for name in files + files[:32])
    nest = runpy.run_path(str(ROOT / "scripts/images/nest-fat-image.py"))["nest"]
    path.write_bytes(nest(image, paths, records)[0])


def choose_drive(g, at, letter):
    # Начинаем в произвольной папке и поднимаемся до виртуального корня.
    for _ in range(64):
        if field(g, at, "driveListActive"):
            break
        for _ in range(field(g, at, "choice")):
            page_key(g, at, "up")
        assert names(g, at)[0] == ".."
        page_key(g, at, "enter")
    assert field(g, at, "driveListActive"), "Не удалось подняться до списка дисков"
    disks = names(g, at)
    assert letter + ":" in disks and disks == sorted(disks), disks
    for _ in range(disks.index(letter + ":")):
        page_key(g, at, "down")
    assert cstring(dos(g, at + P["fullPath"], 128)) == letter + ":\\"
    page_key(g, at, "enter")
    assert names(g, at)[0] == ".."


def check_scroll(g, at, ordered):
    size = field(g, at, "pageSize")
    step = field(g, at, "visibleLines")
    top = cursor = 0
    for name, delta in (("right", step), ("right", step), ("down", 1), ("up", -1),
                        ("left", -step), ("left", -step)):
        cursor = min(max(0, cursor + delta), len(ordered)-1)
        top = max(cursor-size+1, min(top, cursor))
        page_key(g, at, name)
        assert field(g, at, "offset", 2) == top, (name, top)
        assert field(g, at, "choice") == cursor-top
        assert names(g, at) == ordered[top:top+size], (name, top, names(g, at))


def large_page(g, at, width):
    choose_drive(g, at, "H")
    count = field(g, at, "pageSize")
    root_files = [f"F{i:07}.{'TXT' if i % 2 else 'BIN'}" for i in range(228, 260)]
    for sort_key, ordered in (("f5", root_files[::-1]), ("f4", root_files[::2]+root_files[1::2]), ("f3", root_files)):
        page_key(g, at, sort_key)
        root = ["..", "MANY"] + ordered
        assert names(g, at) == root[:count], (sort_key, field(g, at, "offset", 2), names(g, at), root[:count])
        check_scroll(g, at, root)
    page_key(g, at, "f3")
    page_key(g, at, "down")
    page_key(g, at, "enter")
    assert field(g, at, "total", 2) == 261
    count = field(g, at, "pageSize")
    ordered = [".."] + [f"F{i:07}.{'TXT' if i % 2 else 'BIN'}" for i in range(260)]
    assert names(g, at) == ordered[:count], names(g, at)
    check_frame(g)
    check_scroll(g, at, ordered)
    page_key(g, at, "f4")
    assert names(g, at)[1:] == ordered[1::2][:count-1]
    page_key(g, at, "f5")
    assert names(g, at)[1:] == list(reversed(ordered[1:]))[:count-1]
    print("H", width, "261 entries forward/back", flush=True)


def button_pixels(g, at):
    raw = screen(g)
    x = (P["FILEPICK_VIDEO"] - P["MX_SCREEN_BASE"]) >> 8
    y = field(g, at, "frameTop") + field(g, at, "frameHeight") - 12
    return b"".join(raw[col*256+y:col*256+y+12] for col in range(x, x+P["FILEPICK_WIDTH"]))


def check_path_redraw(g, at):
    before = button_pixels(g, at)
    for name in ("down", "tab", "x", "backspace", "tab", "up"):
        key(g, name)
        assert button_pixels(g, at) == before, ("Путь затронул кнопки", name)


def check_folder_redraw(g, at):
    root = screen(g)
    for _ in range(names(g, at).index("DOS")):
        page_key(g, at, "down")
    for parent in (False, True):
        ready = at + P["keys"]
        g.points(ready, at + P["drawFrame"], at + P["drawPage"])
        assert key(g, "enter", 18000) == ready, "Полная перерисовка при смене каталога"
        g.points()
        g.advance(100)
        path = cstring(dos(g, at + P["dirPath"], 128))
        assert path.endswith(":\\" if parent else "\\DOS"), path
    assert screen(g) == root, "После возврата в корень остался растр старого каталога"


def check_frame(g):
    raw = screen(g)
    first = P["FILEPICK_VIDEO"] - P["MX_SCREEN_BASE"]
    height, width = P["FILEPICK_HEIGHT"], P["FILEPICK_WIDTH"]
    def pixel_byte(x, y):
        return raw[first + 256*x + y]
    for x, outer, side, inner in [(0, 0x7f, 0x40, 0x5f), (width-1, 0xfe, 2, 0xfa)]:
        assert [pixel_byte(x, y) for y in (13, 14, 15)] == [outer, side, inner]
        assert [pixel_byte(x, height-y) for y in (28, 27, 26)] == [inner, side, outer]
    assert all(pixel_byte(x, height-28) == 255 for x in range(1, width-1))
    for left, right in ((0, 10), (11, 24), (25, 35)):
        for y in (height-12, height-1):
            assert pixel_byte(left, y) == 0x1f and pixel_byte(right, y) == 0xf8
            assert all(pixel_byte(x, y) == 0xff for x in range(left+1, right))
        assert any(pixel_byte(x, y) for x in range(left+1, right) for y in range(height-11, height-2))
    assert all(pixel_byte(width//2-1, y) == 1 for y in range(20, height-28))


def check_text_grid(g, at, title, *, root=False):
    raw = screen(g)
    top = field(g, at, "frameTop")
    height = field(g, at, "frameHeight")
    width = 2 * field(g, at, "fontStep")
    text_x = 2 * field(g, at, "textX")
    left = P["FILEPICK_X_BYTE"] * 8
    step = P["FILEPICK_ROW_STEP"]
    baseline = top + P["FILEPICK_BASELINE"]
    assert (text_x-left) % width == 0

    def glyphs(x, y, count):
        return [bool(raw[col//8 * 256 + row] & (128 >> (col%8)))
                for row in range(y-7, y+1) for col in range(x, x+count*width)]

    # Сравнить одинаковое слово в заголовке и в основной кнопке по реальным битам VRAM.
    button_x = left + ((244 - 9*width//2) // width) * width
    word = glyphs(text_x, baseline, len(title))
    assert any(word) and word == glyphs(button_x, top+height-3, len(title)), (title, width)
    if root:
        # Префикс X:\ в рамке и под таблицей начинается в одной колонке.
        lines = field(g, at, "visibleLines")
        path = glyphs(text_x, baseline + step, 3)
        assert any(path) and path == glyphs(text_x, baseline+(lines+3)*step, 3), width


def widths(g, drive, sizes, default_sort):
    for width, font, count in sizes:
        if font:
            run_command(g, "FONT " + font)
            assert g.shell()
        at, before = start_test(g, drive)
        assert field(g, at, "fontStep") == width // 2, (width, field(g, at, "fontStep"))
        assert field(g, at, "sortMode") == default_sort, (drive, "DefaultSortMode")
        assert field(g, at, "pageSize") == count
        assert cstring(dos(g, at + P["dirPath"], 128)) == drive + ":\\"
        print(drive, width, count, "NC", field(g, at, "ncHandle", 2), flush=True)
        assert bool(field(g, at, "ncHandle", 2)) == (drive == "C")
        for i in range(1, 4):
            key(g, "f1")
            assert field(g, at, "sortMode") == (default_sort+i)%3
        key(g, "f4")
        assert field(g, at, "sortMode") == 2
        key(g, "f5")
        assert field(g, at, "sortMode") == 0
        key(g, "f3")
        assert field(g, at, "sortMode") == 1
        check_frame(g)
        check_text_grid(g, at, "Open", root=True)
        check_path_redraw(g, at)
        if width == 6:
            check_folder_redraw(g, at)
        g.frame(drive + "-picker-" + str(width))
        if width == 4 and drive == "C":
            large_page(g, at, width)
        elif width == 4:
            page_key(g, at, "down")
            page_key(g, at, "enter")
            first = names(g, at)
            assert len(first) == count and first[0] == ".."
            for _ in range(count // P["FILEPICK_LINES"]):
                page_key(g, at, "right")
            assert names(g, at)[:-1] == first[1:]
            page_key(g, at, "left")
            page_key(g, at, "left")
            assert names(g, at) == first
        finish(g, before, "clear" if width == 4 else "esc", "Cancelled")


def applications(g, drive):
    at, before = start_test(g, drive, "N")
    selected = cstring(dos(g, at + P["fullPath"], 128))
    key(g, "backspace")
    assert field(g, at, "editing") and cstring(dos(g, at + P["typed"], 128)) == selected[:-1]
    key(g, "backspace")
    assert cstring(dos(g, at + P["typed"], 128)) == selected[:-2]
    key(g, "tab")
    choose_drive(g, at, drive)
    key(g, "down")
    assert field(g, at, "choice") == 1
    key(g, "right")
    assert field(g, at, "choice") == min(1 + P["FILEPICK_LINES"], field(g, at, "rows")-1)
    ED["type_text"](g, drive + ":/README.TXT")
    finish(g, before, "enter", drive + ":\\README.TXT", False)
    at, before = start_test(g, drive, "S")
    check_text_grid(g, at, "Save")
    ED["type_text"](g, drive + ":/TOOLONGNAME.TXT")
    key(g, "enter")
    assert field(g, at, "editing") == 1
    key(g, "tab")
    ED["type_text"](g, drive + ":/README.TXT")
    key(g, "enter")
    finish(g, before, "y", drive + ":\\README.TXT")
    at, before = start_test(g, drive, "S")
    ED["type_text"](g, drive + ":/README.TXT")
    key(g, "enter")
    key(g, "n")
    assert field(g, at, "editing") == 1
    key(g, "tab")
    ED["type_text"](g, "A:/NEWNAME.TXT")
    finish(g, before, "enter", "A:\\NEWNAME.TXT")
    for cancel in ("clear", "esc"):
        at, before = start_test(g, drive, "S")
        ED["type_text"](g, drive + ":/README.TXT")
        key(g, "enter")
        finish(g, before, cancel, "Cancelled")
    at, before = start_test(g, drive)
    ED["type_text"](g, "TEMP")
    finish(g, before, "clear", "Cancelled")


def function(g, name):
    g.call("kbd_send", keys=["shift"], action="press")
    try:
        g.key(name, settle=100)
    finally:
        g.call("kbd_send", keys=["shift"], action="release")
    g.advance(8000)


def click_key(g, keyname, label):
    g.speed(1)
    try:
        g.call("mx_audio", action="start")
        g.key(keyname, duration=45, settle=160)
        audio = g.call("mx_audio", action="stop")
    finally:
        g.speed(32)
    pcm = struct.unpack(f"<{audio['samples']}h", base64.b64decode(audio["pcm_base64"]))
    edges = [i for i in range(1, len(pcm)) if abs(pcm[i]-pcm[i-1]) > 25]
    assert len(edges) > 20
    click_ms = 1000 * (edges[-1] - edges[0]) / audio["rate"]
    assert 14 < click_ms < 20, (label, click_ms)
    print(f"{label} {click_ms:.2f} ms", flush=True)


def finish_insert(g, drive, prefix, wrapped=False):
    """После Enter проверить байтовую позицию и верхний экранный ряд в редакторе."""
    banked = drive == "C"
    s = symbols(BIN, "EDITCORE" if banked else "EDIT")
    pc = s["keyInput"]
    signature = (BIN / ("EDITCORE.i80" if banked else "EDIT.i80")).read_bytes()
    offset = pc - (0x100 if banked else 0)
    in_editor = lambda: g.read(pc, 8) == signature[offset:offset+8]
    g.points(pc)
    stopped = key(g, "enter", 18000)
    assert (stopped == pc and in_editor()) or g.loader_stop({pc: in_editor}, 18000) == pc
    def value(name, size=2):
        return int.from_bytes(g.read(s[name], size), "little")
    start = value("v_textBeginLo")
    assert value("v_currentLine") + value("v_column") == start + len(prefix)
    assert bool(value("editorWrap", 1)) == wrapped
    width = value("v_columns", 1)
    tab = value("v_tabWidth", 1)
    rows = [(0, 0)]
    line = 0
    for sep in re.finditer(rb"\r\n|[\r\n]", prefix):
        if wrapped:
            length = len(prefix[line:sep.start()].expandtabs(tab))
            rows.extend((line, col) for col in range(width, length, width))
        line = sep.end()
        rows.append((line, 0))
    top, left = rows[max(0, len(rows) - s["EDITOR_ROWS"])]
    assert value("editorWrapTop" if wrapped else "v_topLine") == start + top
    if wrapped:
        assert value("editorWrapTopLeft", 3) == left
    y = s["EDITOR_FIRST_Y"] + 10 * min(len(rows)-1, s["EDITOR_ROWS"]-1)
    assert value("ebCursor" if banked else "mx_cursorY", 1) == y
    g.points()
    g.advance(400)


def check_mark_step(g, drive):
    s = symbols(BIN, "EDITCORE" if drive == "C" else "EDIT")
    stop = s["ebWaitReady" if drive == "C" else "keyInput"]
    key(g, "f4")
    times = []
    for lines in (0, 5):
        for _ in range(lines):
            key(g, "down")
        g.points(s["keyHandler_Right"])
        assert key(g, "right") == s["keyHandler_Right"]
        first = g.call("cpu_state")["cpu_ticks"]
        g.points(stop, s["drawTextLine"])
        assert g.advance(4000) == stop, "Отрисовка строки при выделении одного символа"
        times.append(g.call("cpu_state")["cpu_ticks"] - first)
        g.points()
        g.advance(500)
        key(g, "left")
    key(g, "f4")
    key(g, "f4")
    for _ in range(5):
        key(g, "up")
    print(drive, "EDIT mark +1 byte (0/5 lines selected):", *times, "ticks", flush=True)


def check_hex_mark_step(g, drive):
    s = symbols(BIN, "EDITCORE" if drive == "C" else "EDIT")
    stop = s["ebWaitReady"] if drive == "C" else s["hexWait"]
    g.call("kbd_send", keys=["rpt"], action="press")
    try:
        key(g, "home")
    finally:
        g.call("kbd_send", keys=["rpt"], action="release")
    key(g, "f4")
    frames, ticks = {}, []
    for direction, positions in (("right", range(1, 21)), ("left", range(19, -1, -1))):
        for position in positions:
            move = s["hexRight" if direction == "right" else "hexLeft"]
            g.points(move)
            assert key(g, direction) == move
            first = g.call("cpu_state")["cpu_ticks"]
            g.points(stop, s["hexDrawNext"])
            assert g.advance(4000) == stop, (drive, direction, position, "Перерисовка ряда HEX")
            ticks.append(g.call("cpu_state")["cpu_ticks"] - first)
            bitmap = screen(g)
            if position in frames:
                assert frames[position] == bitmap, (drive, direction, position, "Маска HEX")
            frames[position] = bitmap
            g.points()
            g.advance(300)
    key(g, "f4")
    print(drive, "HEX mark horizontal step:", min(ticks), "..", max(ticks), "ticks", flush=True)


def editor(g, slot, drive):
    editor_name = "EDIT" if drive == "C" else "EDIT_MN"
    run_command(g, f"{drive}:/DOS/{editor_name}.COM")
    ED["type_text"](g, "pickertest")
    key(g, "enter")
    ED["type_text"](g, "second")
    key(g, "f10")
    key(g, "s", 8000)
    at = base(g, drive == "C")
    assert field(g, at, "manual") == P["FILEPICK_SAVE"]
    key(g, "esc", 8000)
    function(g, "f5")
    at = base(g, drive == "C")
    assert field(g, at, "manual") == 2, ("EDIT Save", drive)
    assert field(g, at, "grayPanel") and field(g, at, "underlay", 2)
    check_path_redraw(g, at)
    g.frame("edit-picker")
    ED["type_text"](g, "A:/PICKEDIT.TXT")
    key(g, "enter", 9000)

    def contents(filename):
        files, _ = read_tree((slot.media_dir / "floppy720-test.img").read_bytes(), fat12=True)
        return next(v for k, v in files.items() if k.upper() == filename)

    g.frame("edit-after-save")
    function(g, "f4")
    at = base(g, drive == "C")
    assert field(g, at, "manual") == 0
    ED["type_text"](g, "A:/PICKEDIT.TXT")
    key(g, "enter", 8000)
    function(g, "f5")
    at = base(g, drive == "C")
    chosen = cstring(dos(g, at + P["typed"], 128))
    assert chosen.upper().endswith("PICKEDIT.TXT"), chosen
    key(g, "esc", 8000)
    function(g, "f5")
    ED["type_text"](g, "A:/PICKCOPY.TXT")
    key(g, "enter", 9000)
    function(g, "f4")
    ED["type_text"](g, "A:/PICKCOPY.TXT")
    key(g, "enter", 9000)
    g.frame("edit-reopened-copy")
    # Чтение файла заставляет контроллер завершить запись последнего сектора.

    original = contents("PICKEDIT.TXT")
    assert b"pickertest" in original.lower(), (drive, original[:40])
    assert contents("PICKCOPY.TXT") == original
    for _ in range(4):
        key(g, "right")
    function(g, "f6")
    key(g, "clear", 8000)
    function(g, "f6")
    at = base(g, drive == "C")
    assert field(g, at, "manual") == P["FILEPICK_INSERT"]
    ED["type_text"](g, "A:/PICKEDIT.TXT")
    finish_insert(g, drive, original[:4] + original)
    if drive == "C":
        click_key(g, "x", "EDIT click after Insert")
    else:
        ED["type_text"](g, "x")
    function(g, "f5")
    assert cstring(dos(g, base(g, drive == "C") + P["typed"], 128)).upper().endswith("PICKCOPY.TXT")
    ED["type_text"](g, "A:/INSERTED.TXT")
    key(g, "enter", 9000)
    function(g, "f4")
    ED["type_text"](g, drive + ":/README.TXT")
    key(g, "enter", 9000)
    assert contents("INSERTED.TXT") == original[:4] + original + b"x" + original[4:]
    check_mark_step(g, drive)

    help_text = (ROOT / "assets/system-rom/EDIT.HLP").read_bytes()
    for wrapped in (False, True):
        if wrapped:
            function(g, "f8")
        function(g, "f6")
        ED["type_text"](g, drive + ":/DOS/EDIT.HLP")
        finish_insert(g, drive, help_text * (2 if wrapped else 1), wrapped)
    function(g, "f8")
    function(g, "f9")
    check_hex_mark_step(g, drive)
    def covered_pixels():
        raw = screen(g)
        pos = P["FILEPICK_VIDEO"] - P["MX_SCREEN_BASE"]
        return b"".join(raw[pos+i*256:pos+i*256+P["FILEPICK_HEIGHT"]] for i in range(P["FILEPICK_WIDTH"]))
    before_hex = covered_pixels()
    key(g, "f5", 8000)
    at = base(g, drive == "C")
    assert field(g, at, "manual") == P["FILEPICK_SAVE"] and field(g, at, "underlay", 2)
    assert covered_pixels() != before_hex
    key(g, "clear", 8000)
    assert covered_pixels() == before_hex, ("HEX", drive)

    # Выход с правками в известном файле должен сразу записать выбранный путь.
    key(g, "f9")
    function(g, "f4")
    key(g, "d", 8000)
    ED["type_text"](g, "A:/PICKCOPY.TXT")
    key(g, "enter", 8000)
    ED["type_text"](g, "9")
    key(g, "f10", 2400)
    main, bank = g.main["mainLoop"], g.nc["ncBankInputPoll"]
    targets = {main: lambda: g.read(g.k["bankPage"], 1) == bytes(1) and g.read(0, 32) == g.main_code[:32],
               bank: lambda: g.read(g.k["bankPage"], 1)[0] > 1 and g.read(bank, 8) == g.core_code[bank-256:bank-248]}
    g.points(*targets)
    pc = key(g, "s", 18000)
    assert (pc in targets and targets[pc]()) or g.loader_stop(targets, 18000) in targets, (drive, g.regs())
    g.points()
    # Повторное открытие того же файла завершает отложенную запись дискеты Emu80.
    run_command(g, "TYPE A:/PICKCOPY.TXT")
    saved = contents("PICKCOPY.TXT")
    assert saved == b"9" + original, (drive, saved, original)
    print(drive, editor_name, "open/save/insert/HEX bitmap OK", flush=True)


def time_nc_editor(g):
    core = symbols(BIN, "EDITCORE")
    start = g.nc["ncBankEdit"]
    g.points(start)
    assert key(g, "f4", 18000) == start
    first = g.call("cpu_state")["cpu_ticks"]
    pc = core["keyInput"]
    code = (BIN / "EDITCORE.i80").read_bytes()[pc-256:pc-248]
    assert g.seek(pc, 18000, lambda: g.read(pc, 8) == code)
    elapsed = g.call("cpu_state")["cpu_ticks"] - first
    g.points()
    g.advance(400)
    return elapsed


def run(slot, drive, default_sort):
    folder = OUT / drive
    folder.mkdir(exist_ok=True)
    g = Guest(slot, folder, BIN, "MAIN", {}, {})
    if drive == "A":
        g.speed(1)
        runpy.run_path(str(Path(__file__).with_name("check-run-mx-rom.py")))["boot_nc"](g, folder)
        g.speed(32)
    else:
        assert g.shell(reset=True)
    ED["keyboard_for_test"](g)
    if drive == "C":
        # На штатном C: README.TXT — последняя из шести записей корня.
        g.points()
        g.advance(500)
        for _ in range(5):
            key(g, "down", 500)
        cold = time_nc_editor(g)
        key(g, "f10", 12000)
        assert g.shell()
        keys = dos(g, g.k["residentKeys"], P["MODULE_MAX"] * 2)
        assert b"CE" in [keys[i:i+2] for i in range(0, len(keys), 2)], keys.hex()
        warm = time_nc_editor(g)
        print(f"NC F4 -> EDIT input: {cold} / {warm} ticks", flush=True)
        assert warm < cold, (cold, warm)
        function(g, "f4")
        at = base(g, banked=True)
        assert field(g, at, "gfxSavedSP", 2) and not field(g, at, "gfxError")
        assert field(g, at, "manual") == P["FILEPICK_OPEN"]
        assert field(g, at, "sortMode") == default_sort
        check_folder_redraw(g, at)
        page_key(g, at, "down")
        page_key(g, at, "enter")
        assert field(g, at, "rows") == P["FILEPICK_ROWS"]
        check_frame(g)
        check_path_redraw(g, at)
        g.frame("edit-open-from-nc")
        click_key(g, "down", "EDIT click in picker")
        large_page(g, at, 6)
        ED["type_text"](g, "C:/README.TXT")
        key(g, "enter", 9000)
        key(g, "f10", 12000)
        assert g.shell()
    widths(g, drive, [(6, None, P["FILEPICK_ROWS"])], default_sort)
    applications(g, drive)
    widths(g, drive, [(4, "4x8/Compact", P["FILEPICK_ROWS"]), (8, "8x8/Rotate", P["FILEPICK_ROWS"])], default_sort)
    editor(g, slot, drive)


def configured_image(source, folder, mode):
    dest = Path(folder) / source.name
    data = source.read_bytes()
    key = b"DefaultSortMode 2"
    assert data.count(key) == 1, source
    dest.write_bytes(data.replace(key, key[:-1] + str(mode).encode("ascii")))
    return dest


if __name__ == "__main__":
    OUT.mkdir(exist_ok=True)
    if "mx" not in sys.argv:
        machine = WorkerMachine(16, None, OUT)
        try:
            with TemporaryDirectory(dir=OUT) as temp:
                disk = Path(temp) / "H.bin"
                large_disk(disk)
                system = configured_image(SYSTEM, temp, 1)
                run(machine.start(disk=disk, system=system, floppy=TEST_FLOPPY), "C", 1)
        finally:
            machine.close()
    if "mmx" not in sys.argv:
        with TemporaryDirectory(dir=OUT) as temp:
            floppy = configured_image(MX_FLOPPY, temp, 0)
            with lease(size=16, mx_rom=ROOT / "images/C-ROM-32k-MX-System.bin", floppy=floppy,
                       artifact_root=OUT) as slot:
                run(slot, "A", 0)
