"""Проверка быстрых нажатий при прокрутке NC и обновления каталога после EDIT."""
import runpy
from pathlib import Path


picker = runpy.run_path(str(Path(__file__).with_name("check-file-picker.py")))
NC = picker["NC"]
EDIT = picker["CORE"]
GFX = picker["symbols"](picker["BIN"], "UI_GFX")


def check_scroll(g, core, panel):
    def index():
        return core(f"state.panel{panel}_curFile")

    def matrix(action, key="down"):
        g.call("kbd_send", keys=[key], action=action)

    g.points()
    g.key("home")
    g.key("right")
    for _ in range(core("ncVisibleCount") - 1 - index()):
        g.key("down", settle=200)
    assert g.shell() == "NC EXEC"
    initial = index()
    base = core("ncGfxBase", 2) - GFX["entry"]
    sample = base + GFX["ngSampleKey"]
    g.speed(1)
    try:
        matrix("press")
        for i in range(1, 4):
            g.points(NC["scrollBitmapPanel"])
            assert g.advance(200) == NC["scrollBitmapPanel"]
            g.points(sample)
            assert g.advance(200) == sample
            assert g.read(g.k["bankPage"], 1) == b"\0"
            assert g.read(base + GFX["ngKeyRow"], 1) != b"\0"
            matrix("release")
            return_to = int.from_bytes(g.read(g.regs()["sp"], 2), "little")
            g.points(return_to)
            assert g.advance(50) == return_to
            assert g.read(base + GFX["ngKeyReleased"], 1) == b"\x01"
            matrix("press")
            # Новое замыкание происходит до возвращения управления в EXEC.
            g.points(NC["ncBankInputKey"])
            assert g.advance(200) == NC["ncBankInputKey"]
            assert g.regs()["af"] >> 8 == 0x1A and index() == initial + i
            repeat_count = core("ncInputState", 2) >> 8
            assert repeat_count == NC["KEY_REPEAT_FIRST"]

        start = g.call("cpu_state")["cpu_ticks"]
        g.call("debug_step", mode="into")
        assert g.advance(270) != NC["ncBankInputKey"]
        assert g.advance(300) == NC["ncBankInputKey"]
        delay = (g.call("cpu_state")["cpu_ticks"] - start) / 2000
        assert 350 < delay < 570, delay
        print(f"PASS Down during bitmap scroll, held arrow repeats after {delay:.1f} ms",
              flush=True)
    finally:
        matrix("release")
        g.speed(32)


def check_editor_return(g, core, panel, page):
    count = core(f"state.panel{panel}_filesCnt")
    assert g.shell() == "NC EXEC"
    g.points(NC["ncBankEdit"])
    g.call("kbd_send", keys=["shift"], action="press")
    try:
        assert g.key("f4", settle=15000) == NC["ncBankEdit"]
    finally:
        g.call("kbd_send", keys=["shift"], action="release")
    assert g.seek(EDIT["keyInput"], 18000)
    g.points()
    g.advance(400)
    picker["ED"]["type_text"](g, "test")
    picker["function"](g, "f5")
    picker["base"](g, True)
    picker["ED"]["type_text"](g, "H:/GAMES2/MON2/ZEDIT2.TXT")
    g.points(EDIT["keyInput"])
    assert g.key("enter", settle=12000) == EDIT["keyInput"]
    assert picker["cstring"](g.read(EDIT["FILE_NAME_HISTORY"], 128)).upper() == (
        r"H:\GAMES2\MON2\ZEDIT2.TXT"
    )
    g.points()
    g.advance(400)
    g.points(EDIT["editorExitNow"])
    g.call("kbd_send", keys=["f10"], action="press")
    try:
        assert g.advance(8000) == EDIT["editorExitNow"]
    finally:
        g.call("kbd_send", keys=["f10"], action="release")

    assert g.shell() == "NC EXEC"
    new_count = core(f"state.panel{panel}_filesCnt")
    assert new_count == count + 1, (count, new_count)
    slot = core("vars.cacheSlot" + panel)
    read = picker["read_bank"]
    base = int.from_bytes(read(g, page, NC["ncCatalogBases"] + 2 * slot, 2), "little")
    size = NC["FILE_INFO"]
    rows = read(g, page, base, size * new_count)
    expected = b"ZEDIT2  TXT"
    saved = next(rows[i:i + size] for i in range(0, len(rows), size)
                 if rows[i:i + len(expected)].upper() == expected)
    assert int.from_bytes(saved[NC["FILE_INFO.size"]:], "little") == 4, saved
    print("PASS EDIT Save immediately refreshes the resident H:/Games2/MON2 catalog",
          flush=True)


def main():
    out = picker["OUT"] / "nc-panel-input"
    out.mkdir(parents=True, exist_ok=True)
    with picker["lease"](size=16, artifact_root=out) as slot:
        g = picker["Guest"](slot, out, picker["BIN"], "MAIN", {}, {})
        assert g.shell(reset=True) == "NC EXEC"
        picker["ED"]["keyboard_for_test"](g)
        picker["run_command"](g, "CD H:/GAMES2/MON2")
        assert g.shell() == "NC EXEC"
        page = g.read(g.k["bankPage"], 1)[0] - 1

        def core(name, size=1):
            return int.from_bytes(picker["read_bank"](g, page, NC[name], size), "little")

        panel = "B" if core("state.activePanel") else "A"
        assert core(f"state.panel{panel}_filesCnt") > core("ncVisibleCount") + 4
        check_scroll(g, core, panel)
        check_editor_return(g, core, panel, page)


if __name__ == "__main__":
    main()
