"""Проверка быстрых нажатий и удержания стрелок в банковом EDIT."""
import runpy
from pathlib import Path


picker = runpy.run_path(str(Path(__file__).with_name("check-file-picker.py")))
GFX = picker["symbols"](picker["BIN"], "UI_GFX")
HARDWARE = picker["ROOT"] / "images/C-Flash-512k-MMX-System.bin"


def check_editor(g, edit, body):
    def matrix(key, action):
        g.call("kbd_send", keys=[key], action=action)

    def ticks():
        return g.call("cpu_state")["cpu_ticks"]

    entry = edit["keyInput"]
    g.line("C:/DOS/EDIT.COM C:/README.TXT", "edit-repeat")
    g.points(entry)
    assert g.key("enter", settle=15000) == entry
    assert g.read(entry, 8) == body[entry-0x100:entry-0x100+8]
    page = g.read(g.k["bankPage"], 1)[0] - 1

    def value(name, size=1):
        return int.from_bytes(picker["read_bank"](g, page, edit[name], size), "little")

    stride = g.k["MODULE_RECORD_SIZE"]
    records = picker["dos"](g, g.k["MODULE_TABLE"], stride * g.k["MODULE_MAX"])
    handle = value("ebGfxHandle", 2).to_bytes(2, "little")
    record = next(records[i:i+stride] for i in range(0, len(records), stride)
                  if records[i:i+2] == handle and records[i+3] == 0)
    base = int.from_bytes(record[10:12], "little") - GFX["entry"]
    sample = base + GFX["ngSampleKey"]
    event = edit["ebInputReady"]
    scroll = edit["editorScrollDown"]

    g.points()
    g.advance(400)
    for row in range(1, edit["EDITOR_ROWS"]):
        g.key("down", duration=55, settle=100)
        assert value("ebCursor") == edit["EDITOR_FIRST_Y"] + 10 * row
    start_line = value("v_lineNumber", 2)

    g.speed(1)
    try:
        matrix("down", "press")
        for step in range(1, 4):
            g.points(scroll)
            assert g.advance(180) == scroll
            g.points(sample)
            assert g.advance(180) == sample
            assert g.read(g.k["bankPage"], 1) == b"\0"
            assert g.read(base + GFX["ngKeyRow"], 1) != b"\0", "UI_GFX не проверяет стрелку"
            matrix("down", "release")
            return_to = int.from_bytes(g.read(g.regs()["sp"], 2), "little")
            g.points(return_to)
            assert g.advance(50) == return_to
            assert g.read(base + GFX["ngKeyReleased"], 1) == b"\x01"
            matrix("down", "press")
            g.points(event)
            assert g.advance(180) == event, "Отдельное нажатие слилось с удержанием"
            assert g.regs()["af"] >> 8 == 0x1A
            assert value("v_lineNumber", 2) == start_line + step
            assert value("ebKeyState.repeatCount") == edit["KEY_REPEAT_FIRST"]

        matrix("down", "release")
        g.call("debug_step", mode="into")
        assert g.advance(550) != event
        assert value("v_lineNumber", 2) == start_line + 4
        print("PASS четыре Down, из них три между опросами EXEC при прокрутке", flush=True)

        g.points()
        matrix("rpt", "press")
        try:
            g.key("home", duration=70, settle=400)
        finally:
            matrix("rpt", "release")
        g.advance(100)
        assert value("v_lineNumber", 2) == 1 and value("v_column", 2) == 0
        for column in range(1, 5):
            g.key("right", duration=40, settle=45)
            assert value("v_column", 2) == column
        g.key("home", duration=70, settle=90)
        matrix("right", "press")
        g.points(event)
        assert g.advance(100) == event
        samples = [ticks()]
        poll = edit["ebPollKey"]
        g.points(poll)
        assert g.advance(400) == poll
        ready = ticks()
        g.points(event)
        assert g.advance(460) == event
        samples.append(ticks())
        for _ in range(3):
            g.call("debug_step", mode="into")
            assert g.advance(150) == event
            assert g.regs()["af"] >> 8 == 0x18
            samples.append(ticks())
        intervals = [(b - a) / 2000 for a, b in zip(samples, samples[1:])]
        first_wait = (samples[1] - ready) / 2000
        assert 350 < first_wait < 405, (first_wait, intervals)
        assert all(60 < interval < 76 for interval in intervals[1:]), intervals
        assert value("v_column", 2) == 4
        print(f"PASS быстрые Right и удержание, от начала опроса {first_wait:.1f} мс, между событиями:",
              *[round(t, 1) for t in intervals], flush=True)
    finally:
        matrix("down", "release")
        matrix("right", "release")


def main():
    out = picker["OUT"] / "edit-input"
    out.mkdir(parents=True, exist_ok=True)
    with picker["lease"](size=16, system=HARDWARE, artifact_root=out) as slot:
        g = picker["Guest"](slot, out, picker["BIN"], "MAIN", {}, {})
        assert g.shell(reset=True) == "NC EXEC"
        picker["ED"]["keyboard_for_test"](g)
        check_editor(g, picker["CORE"], picker["CORE_CODE"])


if __name__ == "__main__":
    main()
