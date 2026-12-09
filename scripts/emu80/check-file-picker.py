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
NC = symbols(BIN, "NC_CORE")
RESIDENT = {**NC, **{name.removeprefix("NcFilePick."): value
                                for name, value in NC.items() if name.startswith("NcFilePick.")}}
P = STANDALONE
PICK_PAGE = 1
EDITOR_CLIENT = False
APP = symbols(BIN, "PickTest")
CORE = symbols(BIN, "EDITCORE")
CORE_CODE = (BIN / "EDITCORE.i80").read_bytes()
ED = runpy.run_path(str(Path(__file__).with_name("check-edram-files.py")))
read_bank = runpy.run_path(str(Path(__file__).with_name("check-magie-page.py")))["read_bank"]
MAGIC = (BIN / "FilePick.i80").read_bytes()[P["sortLabel"]:P["sortLabel"]+16]
RAW = (BIN / "PickTest.i80").read_bytes()


def dos(g, addr, n):
    return read_bank(g, 0, addr, n)


def base(g, banked=False):
    global P, PICK_PAGE, EDITOR_CLIENT
    size = STANDALONE["MODULE_RECORD_SIZE"]
    table = dos(g, g.k["MODULE_TABLE"], STANDALONE["MODULE_MAX"] * size)
    keys = dos(g, g.k["residentKeys"], STANDALONE["MODULE_MAX"] * 2)
    for index in range(STANDALONE["MODULE_MAX"]):
        record = table[index*size:(index+1)*size]
        page = record[3]
        if int.from_bytes(record[:2], "little") and page:
            entry = int.from_bytes(record[4:6], "little")
            if keys[index*2:index*2+2] == b"NC" and "NcFilePick.entry" in NC:
                ready = read_bank(g, page-1, RESIDENT["gfxSavedSP"], 2)
                if any(ready) and read_bank(g, page-1, RESIDENT["sortLabel"], len(MAGIC)) == MAGIC:
                    P, PICK_PAGE, EDITOR_CLIENT = RESIDENT, page, banked
                    return 0
            symbols = STANDALONE if page == 1 else BANKED
            if read_bank(g, page-1, entry + symbols["sortLabel"], len(MAGIC)) == MAGIC:
                P, PICK_PAGE, EDITOR_CLIENT = symbols, page, banked
                return entry
    raise AssertionError("Модуль выбора файла не загружен")


def field(g, at, name, size=1):
    return int.from_bytes(pick_data(g, at + P[name], size), "little")


def pick_data(g, address, size):
    return read_bank(g, PICK_PAGE-1, address, size)


def screen(g):
    return read_bank(g, None, P["MX_SCREEN_BASE"], 0x3000)


def cstring(buf):
    return buf.split(bytes(1))[0].decode("koi8-r")


def run_command(g, command):
    g.line(command, "command")
    g.tap("enter")
    g.advance(5000)


def start_test(g, drive, option="", before_open=None):
    g.line(f"{drive}:/TESTS/PICKTEST.COM" + (" " + option if option else ""), "command")
    at_entry = lambda: g.read(0, len(RAW)) == RAW
    g.points(0)
    g.tap("enter")
    assert (g.regs()["pc"] == 0 and at_entry()) or g.loader_stop({0: at_entry}, 18000) == 0
    g.points(APP["start.run"])
    assert g.advance(12000) == APP["start.run"]
    before = screen(g)
    if before_open:
        before_open()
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
    raw = pick_data(g, at + P["pageRows"], field(g, at, "rows") * 16)
    parent = field(g, at, "hasParent")
    if parent:
        raw = pick_data(g, at + P["panelRootParent"], 16) + raw[:-16]
    return [row[:8].rstrip().decode() + ("." + row[8:11].rstrip().decode() if row[8:11].strip() else "")
            for row in (raw[i:i+16] for i in range(0, len(raw), 16))]


def page_key(g, at, name):
    ready = at + P["keys"]
    pc = picker_key(g, name, (ready,), 24000)
    assert pc == ready, (name, hex(pc), hex(ready))
    if P is BANKED or P is RESIDENT:
        # Дождаться исполнения последнего графического пакета перед следующей клавишей.
        assert wait_picker_client(g)
    g.points()
    g.advance(100)


def picker_key(g, name, stops, settle):
    correct_page = lambda: g.read(g.k["bankPage"], 1)[0] == PICK_PAGE
    g.points(*stops)
    pc = key(g, name, settle)
    if pc in stops and not correct_page():
        return g.loader_stop({stop: correct_page for stop in stops}, settle)
    return pc


def wait_picker_client(g):
    pc = (CORE if EDITOR_CLIENT else APP)["filePickCall.key"]
    return g.seek(pc, check=lambda: (
        g.read(g.k["bankPage"], 1)[0] > 1 and g.read(pc, 8) == CORE_CODE[pc-256:pc-248]
        if EDITOR_CLIENT else g.read(g.k["bankPage"], 1)[0] == 0 and g.read(pc, 8) == RAW[pc:pc+8]
    ))


def large_disk(path, count=260, sibling_count=0, directories=()):
    # Из штатного H берём геометрию и строим FAT16 с тестовыми каталогами.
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
    files = [f"F{i:07}.{'TXT' if i % 2 else 'BIN'}" for i in reversed(range(count))]
    siblings = files[:sibling_count]
    paths = ["MANY/" + n for n in files] + ["MORE/" + n for n in siblings] + files[:32]
    records = b"".join(name.replace(".", "").encode() + bytes(21)
                       for name in files + siblings + files[:32])
    nest = runpy.run_path(str(ROOT / "scripts/images/nest-fat-image.py"))["nest"]
    path.write_bytes(nest(image, paths, records, directories=directories)[0])


def choose_drive(g, at, letter):
    # Начинаем в произвольной папке и поднимаемся до виртуального корня.
    for _ in range(64):
        if field(g, at, "driveListActive"):
            break
        page_key(g, at, "home")
        assert names(g, at)[0] == ".."
        page_key(g, at, "enter")
    assert field(g, at, "driveListActive"), "Не удалось подняться до списка дисков"
    disks = names(g, at)
    assert letter + ":" in disks and disks == sorted(disks), disks
    for _ in range(disks.index(letter + ":")):
        page_key(g, at, "down")
    assert cstring(pick_data(g, at + P["fullPath"], 128)) == letter + ":\\"
    page_key(g, at, "enter")
    assert names(g, at)[0] == ".."


def check_scroll(g, at, ordered):
    size = field(g, at, "pageSize")
    step = field(g, at, "visibleLines")
    top = cursor = 0
    columns = size // step
    for name, delta in [("right", step)]*columns + [("down", 1), ("up", -1)] + [("left", -step)]*columns:
        old_top = top
        cursor = min(max(0, cursor + delta), len(ordered)-1)
        top = max(cursor-size+1, min(top, cursor))
        if top != old_top and P in (BANKED, RESIDENT):
            before = screen(g)
        page_key(g, at, name)
        assert field(g, at, "offset", 2) == top, (name, top)
        assert field(g, at, "choice") == cursor-top
        assert names(g, at) == ordered[top:top+size], (name, top, names(g, at))
        if top != old_top and P in (BANKED, RESIDENT):
            check_scroll_bitmap(g, at, before, top-old_top)
    for keyname, index in (("lf", len(ordered)-1), ("home", 0)):
        page_key(g, at, keyname)
        offset = field(g, at, "offset", 2)
        assert offset + field(g, at, "choice") == index
        assert names(g, at) == ordered[offset:offset+size]


def check_scroll_bitmap(g, at, before, delta):
    after = screen(g)
    lines = field(g, at, "visibleLines")
    pitch = field(g, at, "columnStep") // 4
    width = field(g, at, "fontStep") * 3
    sx = field(g, at, "textX") // 4
    sy = field(g, at, "frameTop") + P["FILEPICK_TABLE_Y"] + 1
    def glyphs(bitmap, index):
        x = sx + (index // lines)*pitch
        y = sy + (index % lines)*P["FILEPICK_ROW_STEP"]
        return b"".join(bitmap[col*256+y:col*256+y+8] for col in range(x,x+width))
    for index in range(field(g, at, "rows")):
        previous = index + delta
        if 0 <= previous < field(g, at, "pageSize"):
            assert glyphs(before, previous) == glyphs(after, index), (index, previous)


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
    assert field(g, at, "total", 2) == 255 and field(g, at, "pickTruncated") == 1
    assert field(g, at, "frameTruncated") == 1
    if P is RESIDENT:
        assert field(g, at, "cacheRequest") == 0
    count = field(g, at, "pageSize")
    # На диске первые 254 файла идут от 259 до 6. Запись ".." тоже входит
    # в предел списка, как в NC. Сортируется ровно этот набор.
    ordered = [".."] + [f"F{i:07}.{'TXT' if i % 2 else 'BIN'}" for i in range(6, 260)]
    assert names(g, at) == ordered[:count], names(g, at)
    check_frame(g, at)
    g.frame(f"many-{width}")
    check_scroll(g, at, ordered)
    page_key(g, at, "f4")
    assert names(g, at)[1:] == ordered[1::2][:count-1]
    page_key(g, at, "f5")
    assert names(g, at)[1:] == list(reversed(ordered[1:]))[:count-1]
    assert field(g, at, "pickTruncated") == 1
    page_key(g, at, "enter")
    assert field(g, at, "pickTruncated") == 0 and field(g, at, "frameTruncated") == 0
    print("H", width, "255 entries out of 261, sort and limit marker OK", flush=True)


def button_pixels(g, at):
    raw = screen(g)
    x = (field(g, at, "pickVideo", 2) - P["MX_SCREEN_BASE"]) >> 8
    y = field(g, at, "frameTop") + field(g, at, "frameHeight") - P["FILEPICK_BUTTON_END"] - 11
    bottom = y+14
    return b"".join(raw[col*256+y:col*256+bottom] for col in range(x, x+field(g, at, "pickWidth")))


def check_path_redraw(g, at):
    before = button_pixels(g, at)
    from_table = field(g, at, "pickFocus") == 0
    width = field(g, at, "fontStep") * 2
    left = field(g, at, "textX") * 2
    end = left + (field(g, at, "pickWidth")-2)*8
    table_rule = field(g, at, "frameTop") + P["PICK_TABLE_Y"] + P["PICK_TABLE_HEIGHT"]
    caret_y = table_rule + P["FILEPICK_PATH_BASELINE"] + 1
    button_rule = table_rule + P["FILEPICK_PATH_STRIP"]
    # Последнее знакоместо здесь пустое. Проверяем реальные границы фона.
    column = (end-1)//8 * 256
    samples = screen(g)[column+table_rule+1:column+button_rule]
    ink = [i for i, pixel in enumerate(samples) if pixel == 255]
    assert len(ink) == 10 and ink == list(range(ink[0], ink[0]+10)), ink
    assert abs(ink[0] - (len(samples)-1-ink[-1])) <= 1, ink
    def caret_pixels():
        bitmap = screen(g)
        return [x-left for x in range(left, end)
                if not bitmap[x//8 * 256 + caret_y] & (128 >> (x % 8))]
    if from_table:
        assert not caret_pixels()
        key(g, "tab")
    assert read_bank(g, None, P["bios_upper.cursorCfg"], 1)[0] & 0x80
    for name, position in (("home", 0), ("right", 1), ("left", 0), ("lf", None)):
        key(g, name)
        assert button_pixels(g, at) == before, ("Путь затронул кнопки", name)
        if position is not None and field(g, at, "lineEditLength"):
            actual = caret_pixels()
            assert actual == list(range(position*width, (position+1)*width)), (name, actual[:40])
    if from_table:
        key(g, "tab")
        assert field(g, at, "pickFocus") == 2 and not caret_pixels()
        key(g, "tab")
        assert field(g, at, "pickFocus") == 0 and not caret_pixels()


def check_folder_redraw(g, at):
    for _ in range(names(g, at).index("DOS")):
        page_key(g, at, "down")
    root = screen(g)
    for parent in (False, True):
        ready = at + P["keys"]
        stops = (ready, at + P["drawFrame"], at + P["drawPage"])
        hit = picker_key(g, "enter", stops, 18000)
        assert hit == ready, ("Полная перерисовка при смене каталога", hit, stops, g.regs())
        g.points()
        g.advance(100)
        path = cstring(pick_data(g, at + P["dirPath"], 128))
        assert path.endswith(":\\" if parent else "\\DOS"), path
    assert screen(g) == root, "После возврата в корень остался растр старого каталога"


def check_frame(g, at):
    raw = screen(g)
    first = field(g, at, "pickVideo", 2) - P["MX_SCREEN_BASE"]
    height, width = field(g, at, "frameHeight"), field(g, at, "pickWidth")
    font = read_bank(g, None, P["FONT_ENGINE_HEADER"]+5, 1)[0]
    assert width == {4: 29, 6: 34, 8: 32}[font]
    assert height == 172 - (10-P["PICK_LINES"])*10
    def pixel_byte(x, y):
        return raw[first + 256*x + y]
    for y in (2, 4, height-5, height-3):
        assert all(pixel_byte(x, y) == 255 for x in range(1, width-1)), y
    for y in (3, height-4):
        assert pixel_byte(0, y) == 0x40 and pixel_byte(width-1, y) == 2
    table_end = P["PICK_TABLE_Y"] + P["PICK_TABLE_HEIGHT"]
    track_height = P["PICK_TABLE_HEIGHT"]
    total, page = field(g, at, "total", 2), field(g, at, "pageSize")
    track = bytearray([0x0A])*track_height
    if total > page:
        pos = field(g, at, "offset", 2)*(track_height-6)//(total-page)
        track[pos:pos+6] = bytes([0x1F])*6
    track_start = first + (width-1)*256 + P["PICK_TABLE_Y"]
    assert raw[track_start:track_start+track_height] == track, (font, total, page)
    button_top = height - P["UI_MODAL_BOTTOM_GAP"] - P["UI_MODAL_BUTTON_HEIGHT"]
    for y in (21, table_end, button_top-P["UI_MODAL_RULE_GAP"]):
        assert all(pixel_byte(x, y) == 255 for x in range(1, width-1)), y
    bounds = {4: [(8,56,0), (72,136,0), (152,216,0)],
              6: [(8,72,0), (88,168,0), (184,264,0)],
              8: [(16,80,0), (96,160,0), (176,240,0)]}[font]
    def dot(x, y):
        return bool(pixel_byte(x//8, y) & (128 >> (x % 8)))
    columns = field(g, at, "pageSize") // field(g, at, "visibleLines")
    pitch = field(g, at, "columnStep") * 2
    for col in range(1, columns):
        x = col*pitch+(3 if columns == 4 else -1)
        assert all(dot(x, y) for y in range(P["UI_MODAL_TITLE_RULE"], table_end+1)), (font, x)
        assert all(pixel_byte(x//8, y) == (128 >> (x % 8)) for y in range(P["UI_MODAL_TITLE_RULE"]+1, table_end))
    assert field(g, at, "textX") * 2 == (first >> 8) * 8 + 8
    for left, end, row in bounds:
        top = button_top + row * P["UI_MODAL_BUTTON_STEP"]
        for y in range(top, top+14):
            assert dot(left, y) and dot(end-1, y), (font, left, end, y)
            assert not dot(end, y), (font, end, y)
        assert all(dot(x, top) and dot(x, top+13) for x in range(left, end))


def check_text_grid(g, at, title, *, root=False):
    raw = screen(g)
    top = field(g, at, "frameTop")
    height = field(g, at, "frameHeight")
    width = 2 * field(g, at, "fontStep")
    text_x = 2 * field(g, at, "textX")
    left = ((field(g, at, "pickVideo", 2) - P["MX_SCREEN_BASE"]) >> 8) * 8
    pixels = field(g, at, "pickWidth") * 8
    baseline = top + P["FILEPICK_BASELINE"]
    assert text_x % 8 == 0

    def glyphs(x, y, count):
        return [bool(raw[col//8 * 256 + row] & (128 >> (col%8)))
                for row in range(y-7, y+1) for col in range(x, x+count*width)]

    # Сравнить одинаковое слово в заголовке и в основной кнопке по реальным битам VRAM.
    cells = field(g, at, "pathCells")
    field_x = left + 8 + ((pixels - 16 - cells*width)//4)*2
    title_x = field_x + ((cells - len(title + " File")) // 2) * width
    button_left, button_width = {4: (152,64), 6: (184,80), 8: (176,64)}[width]
    button_cells = len(title) if width == 8 else 12
    button_x = left + button_left + ((button_width-button_cells*width)//4)*2
    word = glyphs(title_x, baseline, len(title))
    assert any(word) and word == glyphs(button_x, top+height-P["FILEPICK_BUTTON_END"], len(title)), (title, width)
    if root:
        # Пробелы после выбранного пути должны закрашивать всю высоту глифа.
        path_y = top+P["PICK_TABLE_Y"]+P["PICK_TABLE_HEIGHT"]+P["FILEPICK_PATH_BASELINE"]
        assert all(glyphs(text_x+(cells-4)*width, path_y, 3)), width
        assert all(raw[x*256+path_y-8] == 255 for x in range(text_x//8, (left+pixels)//8-1))


def widths(g, drive, sizes, default_sort):
    for width, font, count in sizes:
        if font:
            run_command(g, "FONT " + font)
            assert g.shell()
        at, before = start_test(g, drive)
        assert field(g, at, "fontStep") == width // 2, (width, field(g, at, "fontStep"))
        assert field(g, at, "sortMode") == default_sort, (drive, "DefaultSortMode")
        assert field(g, at, "pageSize") == count
        assert P is (RESIDENT if drive == "C" else STANDALONE)
        assert cstring(pick_data(g, at + P["dirPath"], 128)) == drive + ":\\"
        print(drive, width, count, "resident" if P is RESIDENT else "compact", flush=True)
        for i in range(1, 4):
            key(g, "f1")
            assert field(g, at, "sortMode") == (default_sort+i)%3
        key(g, "f4")
        assert field(g, at, "sortMode") == 2
        key(g, "f5")
        assert field(g, at, "sortMode") == 0
        key(g, "f3")
        assert field(g, at, "sortMode") == 1
        check_frame(g, at)
        check_text_grid(g, at, "Open", root=True)
        check_path_redraw(g, at)
        if width == 6:
            check_folder_redraw(g, at)
        g.frame(drive + "-picker-" + str(width))
        if width == 4 and drive == "C":
            large_page(g, at, width)
        elif drive == "A" and width in (4, 8):
            for _ in range(names(g, at).index("DOS")):
                page_key(g, at, "down")
            page_key(g, at, "enter")
            first = names(g, at)
            total = field(g, at, "total", 2)
            assert len(first) == min(count, total) and first[0] == ".."
            columns = count // P["PICK_LINES"]
            for _ in range(columns):
                page_key(g, at, "right")
            if total > count:
                assert names(g, at)[:-1] == first[1:]
                assert field(g, at, "offset", 2) == 1
            else:
                assert names(g, at) == first and field(g, at, "choice") == total-1
            for _ in range(columns):
                page_key(g, at, "left")
            assert names(g, at) == first
        finish(g, before, "clear" if width == 4 else "esc", "Cancelled")


def check_save_seed(g, drive):
    # Проверяем путь со своим диском и путь относительно каталога запуска.
    for seed, folder, replacement in (
        ("A:/LAFAN/ORIG.TXT", "A:\\LAFAN", "ELITE2.TXT"),
        ("DOS/ORIG.TXT", drive + ":\\DOS", None),
    ):
        def seed_path():
            g.write(APP["filename"], seed.encode() + bytes(1))
        at, before = start_test(g, drive, "S", before_open=seed_path)
        actual = cstring(pick_data(g, at + P["dirPath"], 128)).upper()
        assert actual == folder, (seed, actual)
        if replacement:
            ED["type_text"](g, replacement)
        finish(g, before, "enter", folder + "\\" + (replacement or "ORIG.TXT"))


def typed_directories(g, drive):
    def directories():
        return (dos(g, g.k["v_drive"], 1), dos(g, g.k["v_directories"], 16))

    before_open = []
    at, before = start_test(g, drive, "S", before_open=lambda: before_open.append(directories()))

    def enter(path, directory, entry):
        ED["type_text"](g, path)
        page_key(g, at, "enter")
        assert cstring(pick_data(g, at + P["dirPath"], 128)) == directory
        assert entry in names(g, at), names(g, at)
        assert field(g, at, "drive") == ord(directory[0]) - ord("A")
        assert not field(g, at, "pickFocus") and not field(g, at, "editing")
        assert field(g, at, "pickCaretCell") == 255 and not field(g, at, "driveListActive")

    root = drive + ":\\"
    enter("/TESTS/", root + "TESTS", "PICKTEST.COM")
    enter("..", root, "TESTS")
    enter("TESTS", root + "TESTS", "PICKTEST.COM")
    if drive == "C":
        enter("H:/MANY", "H:\\MANY", "F0000006.BIN")
        ED["type_text"](g, "C:/ABSENT/")
        key(g, "enter", 8000)
        assert cstring(pick_data(g, at + P["dirPath"], 128)) == "H:\\MANY"
        assert field(g, at, "drive") == 7 and field(g, at, "pickFocus") == 1
        assert dos(g, g.k["v_drive"], 1) == b"\x07"
    else:
        enter("C:/DOS", "C:\\DOS", "MONITOR2.MON")
    finish(g, before, "esc", "Cancelled")
    after = directories()
    assert after == before_open[0], (before_open[0], after)
    print(drive, "typed directories and caller context restore OK", flush=True)


def applications(g, drive):
    at, before = start_test(g, drive, "N")
    selected = cstring(pick_data(g, at + P["fullPath"], 128))
    key(g, "backspace")
    assert field(g, at, "editing") and cstring(pick_data(g, at + P["typed"], 128)) == selected[:-1]
    key(g, "backspace")
    assert cstring(pick_data(g, at + P["typed"], 128)) == selected[:-2]
    key(g, "home")
    key(g, "x")
    assert cstring(pick_data(g, at + P["typed"], 128)).upper() == ("X" + selected[:-2]).upper()
    key(g, "right")
    key(g, "backspace")
    changed = "X" + selected[1:-2]
    assert cstring(pick_data(g, at + P["typed"], 128)).upper() == changed.upper()
    key(g, "tab")
    assert field(g, at, "pickFocus") == 2 and field(g, at, "uiModalFocusIndex") == 2
    key(g, "left")
    assert field(g, at, "uiModalFocusIndex") == 1
    key(g, "left")
    mode = field(g, at, "sortMode")
    key(g, "enter")
    assert field(g, at, "sortMode") == (mode+1)%3
    key(g, "tab")
    key(g, "tab")
    assert field(g, at, "pickFocus") == 1 and field(g, at, "lineEditPosition") == 1
    assert cstring(pick_data(g, at + P["typed"], 128)).upper() == changed.upper()
    key(g, "tab")
    key(g, "tab")
    choose_drive(g, at, drive)
    key(g, "down")
    assert field(g, at, "choice") == 1
    key(g, "right")
    assert field(g, at, "choice") == min(1 + P["PICK_LINES"], field(g, at, "rows")-1)
    ED["type_text"](g, drive + ":/README.TXT")
    key(g, "tab")
    finish(g, before, "enter", drive + ":\\README.TXT", False)
    at, before = start_test(g, drive, "S")
    check_text_grid(g, at, "Save")
    ED["type_text"](g, drive + ":/TOOLONGNAME.TXT")
    key(g, "enter")
    assert field(g, at, "editing") == 1
    key(g, "tab")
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
    def toolbar():
        bitmap = screen(g)
        return b"".join(bitmap[column*256+246:column*256+256] for column in range(48))
    before = toolbar()
    click_key(g, "f5", f"{editor_name} F5 without selection")
    assert toolbar() == before
    check_editor_mode_labels(g)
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
    chosen = cstring(pick_data(g, at + P["typed"], 128))
    assert chosen.upper().endswith("PICKEDIT.TXT"), chosen
    key(g, "esc", 8000)
    function(g, "f5")
    ED["type_text"](g, "A:/PICKCOPY.TXT")
    key(g, "enter", 9000)
    function(g, "f4")
    ED["type_text"](g, "A:/PICKCOPY.TXT")
    key(g, "enter", 9000)
    g.frame("edit-reopened-copy")
    # На MMX повторное открытие читает каталог из кэша. Перед проверкой
    # образа надо штатно уйти с A:, чтобы DOS записала изменённый каталог.
    if drive == "C":
        function(g, "f4")
        ED["type_text"](g, "C:/")
        key(g, "enter", 8000)
        at = base(g, banked=True)
        assert cstring(pick_data(g, at + P["dirPath"], 128)) == "C:\\"
        key(g, "esc", 8000)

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
    assert cstring(pick_data(g, base(g, drive == "C") + P["typed"], 128)).upper().endswith("PICKCOPY.TXT")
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


def check_editor_mode_labels(g):
    def fields():
        bitmap = screen(g)
        column = lambda x: bitmap[x*256+1:x*256+9]
        assert all(column(x) == b"\xff"*8 for x in (31, 35, 36))
        assert all(column(x) != b"\xff"*8 for x in (32, 33, 34, 37, 38, 39))
        return tuple(column(x) for x in (32, 33, 34))
    insert = fields()
    g.frame("status-ins-8")
    key(g, "f1")
    assert fields() != insert
    g.frame("status-ovr-8")
    key(g, "f1")
    assert fields() == insert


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


def time_editor_picker(g):
    # От входа FilePick до запроса клавиши после первого кадра. Точки
    # останова берём из текущей сборки и проверяем страницу EDITCORE.
    start, ready = CORE["filePick"], CORE["filePickCall.key"]
    g.points(start)
    g.call("kbd_send", keys=["shift"], action="press")
    try:
        assert key(g, "f4", 12000) == start
    finally:
        g.call("kbd_send", keys=["shift"], action="release")
    ticks = g.call("cpu_state")["cpu_ticks"]
    assert g.seek(ready, 18000, lambda: (
        g.read(g.k["bankPage"], 1)[0] > 1 and g.read(ready, 8) == CORE_CODE[ready-256:ready-248]
    ))
    print(f"EDIT FilePick first frame: {g.call('cpu_state')['cpu_ticks'] - ticks} ticks", flush=True)
    g.points()
    g.advance(250)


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
        nc_page = g.read(g.k["bankPage"], 1)[0] - 1
        catalogs = read_bank(g, nc_page, g.nc["ncCatalogs"], g.nc["NC_CATALOG_SLOTS"] * 8)
        root_slot = next(i for i in range(g.nc["NC_CATALOG_SLOTS"])
                         if catalogs[8*i] and catalogs[8*i+1:8*i+4] == b"\x02\0\0")
        root_data = int.from_bytes(read_bank(g, nc_page, g.nc["ncCatalogBases"] + 2*root_slot, 2), "little")
        root_size = 16 * catalogs[8*root_slot+4]
        root_records = read_bank(g, nc_page, root_data, root_size)
        tail = read_bank(g, nc_page, g.nc["ncArenaTail"], 2)
        warm = time_nc_editor(g)
        print(f"NC F4 -> EDIT input: {cold} / {warm} ticks", flush=True)
        assert warm < cold, (cold, warm)
        time_editor_picker(g)
        at = base(g, banked=True)
        assert P is RESIDENT and PICK_PAGE == nc_page+1
        assert field(g, at, "gfxSavedSP", 2) and not field(g, at, "gfxError")
        assert field(g, at, "manual") == P["FILEPICK_OPEN"]
        assert field(g, at, "sortMode") == default_sort
        assert cstring(pick_data(g, at + P["dirPath"], 128)) == "C:\\"
        assert field(g, at, "cacheRequest") == 0
        assert read_bank(g, nc_page, g.nc["ncPickSlot"], 1) == bytes([root_slot])
        assert read_bank(g, nc_page, g.nc["ncArenaTail"], 2) == tail
        assert read_bank(g, nc_page, root_data, root_size) == root_records
        print("EDIT -> FilePick: first open reused the NC catalog", flush=True)
        check_folder_redraw(g, at)
        page_key(g, at, "enter")
        assert field(g, at, "rows") == min(3*P["FILEPICK_LINES"], field(g, at, "total", 2))
        check_frame(g, at)
        check_path_redraw(g, at)
        g.frame("edit-open-from-nc")
        click_key(g, "down", "EDIT click in picker")
        large_page(g, at, 6)
        ED["type_text"](g, "C:/README.TXT")
        key(g, "enter", 9000)
        key(g, "f10", 12000)
        assert g.shell()
    sizes = {4: 40, 6: 30, 8: 20} if drive == "C" else {4: 12, 6: 12, 8: 12}
    widths(g, drive, [(6, None, sizes[6])], default_sort)
    typed_directories(g, drive)
    check_save_seed(g, drive)
    applications(g, drive)
    widths(g, drive, [(4, "4x8/Compact", sizes[4]), (8, "8x8/Rotate", sizes[8])], default_sort)
    editor(g, slot, drive)


def configured_image(source, folder, mode):
    dest = Path(folder) / source.name
    data = source.read_bytes()
    key = b"DefaultSortMode 2"
    assert data.count(key) == 1, source
    dest.write_bytes(data.replace(key, key[:-1] + str(mode).encode("ascii")))
    return dest


def measure_scroll(banked, compact):
    profile = "editor" if banked else "main-client"
    if compact:
        profile += "-4"
    folder = OUT / ("scroll-" + profile)
    folder.mkdir(exist_ok=True)
    with lease(size=16, artifact_root=folder) as slot:
        g = Guest(slot, folder, BIN, "MAIN", {}, {})
        assert g.shell(reset=True)
        ED["keyboard_for_test"](g)
        if compact:
            run_command(g, "FONT 4x8/Compact")
            assert g.shell()
        if banked:
            g.points()
            g.advance(500)
            for _ in range(5):
                key(g, "down", 500)
            key(g, "f4", 12000)
            function(g, "f4")
            at = base(g, banked=True)
        else:
            at, _ = start_test(g, "C")
        choose_drive(g, at, "H")
        for directory in ("GAMES2", "MON2"):
            for _ in range([name.upper() for name in names(g, at)].index(directory)):
                page_key(g, at, "down")
            page_key(g, at, "enter")
        assert cstring(pick_data(g, at + P["dirPath"], 128)).upper() == r"H:\GAMES2\MON2"
        for _ in range(field(g, at, "pageSize") // field(g, at, "visibleLines")):
            page_key(g, at, "right")
        assert field(g, at, "offset", 2) == 1 and field(g, at, "cacheRequest") == 0
        assert field(g, at, "fontStep") == (2 if compact else 3)
        check_frame(g, at)
        g.frame("MON2")
        before = screen(g)
        g.points(at + P["keys.forwardShift"])
        assert key(g, "down", 12000) == at + P["keys.forwardShift"]
        shift = g.call("cpu_state")["cpu_ticks"]
        assert g.seek(at + P["loadPage"])
        start = g.call("cpu_state")["cpu_ticks"]
        assert g.seek(at + P["refreshPage"])
        loaded = g.call("cpu_state")["cpu_ticks"]
        assert screen(g) == before, "Выделение изменилось до переноса растра"
        if P is BANKED or P is RESIDENT:
            assert wait_picker_client(g)
        else:
            assert g.seek(at + P["keys"])
        painted = g.call("cpu_state")["cpu_ticks"]
        assert field(g, at, "offset", 2) == 2 and field(g, at, "cacheRequest") == 0
        g.frame("MON2-after")
        check_scroll_bitmap(g, at, before, 1)
        print(f"{profile}, H:\\Games2\\MON2, {field(g, at, 'rows')} visible, "
              f"{loaded-start} ticks for catalog, {painted-start} ticks including redraw, "
              f"{painted-shift} ticks for the complete shift", flush=True)
        g.points()
        g.advance(150)
        lines = field(g, at, "visibleLines")
        for _ in range(field(g, at, "pageSize") // lines - 1):
            page_key(g, at, "left")
        for _ in range(lines - 1):
            page_key(g, at, "up")
        assert field(g, at, "choice") == 0 and field(g, at, "offset", 2) == 2
        before = screen(g)
        ready = at + P["refreshPage"]
        assert picker_key(g, "up", (ready,), 12000) == ready
        assert screen(g) == before, "Выделение изменилось до обратного переноса растра"
        assert wait_picker_client(g)
        assert field(g, at, "offset", 2) == 1
        check_scroll_bitmap(g, at, before, -1)
        print(profile, "highlight during forward and backward scroll OK", flush=True)


def check_routing(without_nc):
    profile = "without-nc" if without_nc else "exhausted-banks"
    folder = OUT / profile
    folder.mkdir(exist_ok=True)
    with lease(size=16, artifact_root=folder) as slot:
        g = Guest(slot, folder, BIN, "MAIN", {}, {})
        assert g.shell(reset=True)
        ED["keyboard_for_test"](g)
        if without_nc:
            g.points()
            g.call("kbd_send", keys=["rpt"], action="press")
            try:
                key(g, "f10", 12000)
            finally:
                g.call("kbd_send", keys=["rpt"], action="release")
        # У тестового экземпляра пометить незанятые банки как выделенные.
        # Приложение при этом идёт обычным путём загрузки через DOS.
        injected = {}
        table = g.k["MEM_ALLOC_TABLE"]
        def reserve_banks():
            raw = dos(g, table, g.k["MEM_ALLOC_RECORDS"]*6)
            records = [raw[i:i+6] for i in range(0, len(raw), 6)]
            occupied = {record[0] for record in records if record[0] != 255}
            slots = (i for i, record in enumerate(records) if record[0] == 255)
            limit = g.read(g.k["bankPageCount"], 1)[0]
            try:
                g.write(g.bios["IO_PAGE_RAMD"], b"\0")
                for bank in range(2, limit+1):
                    if bank not in occupied:
                        index = next(slots)
                        address = table+index*6
                        injected[address] = records[index]
                        g.write(address, bytes((bank,0,0,0,0xfe,1)))
            finally:
                g.write(g.bios["IO_PAGE_RAM"], b"\0")
            assert injected
        at, before = start_test(g, "C", before_open=None if without_nc else reserve_banks)
        assert P is (BANKED if without_nc else RESIDENT)
        assert field(g, at, "pageSize") == 30
        check_frame(g, at)
        g.frame(profile)
        g.points(APP["start.print"])
        assert key(g, "esc", 12000) == APP["start.print"]
        assert screen(g) == before
        if injected:
            try:
                g.write(g.bios["IO_PAGE_RAMD"], b"\0")
                for address, record in injected.items():
                    g.write(address, record)
            finally:
                g.write(g.bios["IO_PAGE_RAM"], b"\0")
        print(profile, "routing and background restore OK", flush=True)


def check_parent_view():
    folder = OUT / "parent-view"
    folder.mkdir(exist_ok=True)
    with TemporaryDirectory(dir=folder) as temp:
        disk = Path(temp) / "H.bin"
        folders = [f"NAV/D{i:02}" for i in range(52)]
        folders += [f"NAV/D48/S{i:02}" for i in range(49)]
        large_disk(disk, count=0, directories=folders)
        with lease(size=16, disk=disk, artifact_root=folder) as slot:
            g = Guest(slot, folder, BIN, "MAIN", {}, {})
            assert g.shell(reset=True)
            ED["keyboard_for_test"](g)
            at, before = start_test(g, "C")
            ED["type_text"](g, "H:/NAV")
            page_key(g, at, "enter")
            page_key(g, at, "f3")
            def snapshot():
                return (field(g, at, "offset", 2), field(g, at, "choice"), names(g, at), screen(g))
            parents = []
            for steps, leaf in ((3, "D48"), (2, "S46")):
                page_key(g, at, "lf")
                for _ in range(steps):
                    page_key(g, at, "up")
                view = snapshot()
                assert view[0] > 0 and view[2][view[1]] == leaf
                parents.append(view)
                page_key(g, at, "enter")
            page_key(g, at, "enter")
            assert snapshot() == parents[1]
            ED["type_text"](g, "..")
            page_key(g, at, "enter")
            assert snapshot() == parents[0]
            finish(g, before, "esc", "Cancelled")
            print("FilePick: both parent pages and their selection restored", flush=True)


def check_catalog_chain():
    folder = OUT / "catalog-chain"
    folder.mkdir(exist_ok=True)
    with lease(size=16, artifact_root=folder) as slot:
        g = Guest(slot, folder, BIN, "MAIN", {}, {})
        assert g.shell(reset=True)
        ED["keyboard_for_test"](g)
        nc_page = g.read(g.k["bankPage"], 1)[0] - 1

        def core(name, size):
            return read_bank(g, nc_page, g.nc[name], size)

        def visit(path):
            run_command(g, "CD " + path)
            assert g.shell(), path
            panel = "B" if core("state.activePanel", 1)[0] else "A"
            nc_slot = core("vars.cacheSlot" + panel, 1)[0]
            catalogs = core("ncCatalogs", g.nc["NC_CATALOG_SLOTS"] * 8)
            record = catalogs[8*nc_slot:8*nc_slot+8]
            assert record[0] and record[1] == 7, (path, panel, nc_slot, record)
            return core("ncArenaTail", 2), nc_slot

        _, root_slot = visit("H:/")
        _, games_slot = visit("GAMES2")
        tail, mon2_slot = visit("MON2")
        assert len({root_slot, games_slot, mon2_slot}) == 3
        assert visit("..") == (tail, games_slot)
        assert visit("..") == (tail, root_slot)
        print("NC catalog chain: Games2 and H: reused their cached lists", flush=True)


if __name__ == "__main__":
    OUT.mkdir(exist_ok=True)
    if "--routing" in sys.argv:
        for without_nc in (True, False):
            check_routing(without_nc)
        sys.exit(0)
    if "--parent-view" in sys.argv:
        check_parent_view()
        sys.exit(0)
    if "--catalog-chain" in sys.argv:
        check_catalog_chain()
        sys.exit(0)
    if "--scroll" in sys.argv:
        for banked in (True, False):
            measure_scroll(banked, "--compact" in sys.argv)
        sys.exit(0)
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
