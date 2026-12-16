"""Набор команды в NC и проверка игры в отдельной машине MX или MMX."""
import argparse
import json
import os
from pathlib import Path
import runpy
import sys
import struct

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "bin/blackhole"
LOG = OUT / "play"
sys.path.insert(0, str(ROOT / "scripts/emu80"))
from mcp_pool import lease

mx = runpy.run_path(str(ROOT / "scripts/emu80/check-run-mx-rom.py"))
sym = mx["layout"]("BLKHOLE")


def word(m, address):
    return int.from_bytes(m.read(address, 2), "little")


def at(m, address, timeout=1000):
    m.stop_at(address)
    m.call("emu_run_for", ms=timeout)
    state = m.call("cpu_state")
    assert state["registers"]["pc"]["dec"] == address, (hex(address), state)
    return state["cpu_ticks"]


def command_line(m, nc, length):
    if nc.get("banked"):
        m.stop_at(nc["mainLoop"])
        wait_nc(m, nc)
        m.call("bp_clear")
    return m.read(nc["vars.cmdLine"], length)


def start(m, nc, index, play=False):
    m.call("bp_clear")
    m.call("emu_speed", factor=32)
    m.call("emu_run_for", ms=500)
    m.tap("esc")
    m.call("emu_run_for", ms=250)
    cmd = "H:/BLKHOLE/BLKHOLE.EXE" if nc.get("banked") else "A:/BLKHOLE.EXE"
    # На MX загрузочная раскладка может отличаться от имён клавиш MCP.
    for ch in "lunxfz osglut":
        m.tap("space" if ch == " " else ch)
    probe = command_line(m, nc, 13).lower()
    if probe == b"keymap jcuken":
        m.screenshot(LOG / f"layout{index}.png")
        m.call("emu_speed", factor=1)
        m.stop_at(nc["mainLoop"])
        m.tap("enter")
        wait_nc(m, nc)
        m.call("bp_clear")
        m.call("emu_speed", factor=32)
    else:
        assert probe == b"lunxfz osglut", probe
        m.tap("esc")
    m.call("emu_run_for", ms=500)
    for ch in cmd:
        m.tap(mx["KEYS"].get(ch, ch.lower()))
    m.screenshot(LOG / f"command{index}.png")
    typed = command_line(m, nc, len(cmd))
    assert typed.upper() == cmd.encode(), typed
    m.call("emu_speed", factor=1)
    m.stop_at(sym["titleWait"])
    m.tap("enter")
    for _ in range(35):
        state = m.call("cpu_state")
        if state["registers"]["pc"]["dec"] == sym["titleWait"]:
            if m.read(0, 6) == (ROOT / "bin/BLKHOLE.i80").read_bytes()[:6]:
                print("START", index, "top", hex(word(m, sym["availableTop"])), flush=True)
                m.call("emu_speed", factor=32)
                m.screenshot(LOG / f"title{index}.png")
                if play:
                    return
                m.call("bp_clear")
                m.call("kbd_send", keys=["space"], action="press")
                m.call("emu_run_for", ms=600)
                at(m, sym["titleFrame"])
                assert not m.read(sym["released"], 1)[0]
                m.call("kbd_send", keys=["space"], action="release")
                m.call("bp_clear")
                m.call("emu_run_for", ms=420)
                at(m, sym["titleFrame"])
                m.screenshot(LOG / f"spiral{index}.png")
                m.call("bp_clear")
                m.call("emu_run_for", ms=1350)
                at(m, sym["titleFrame"])
                m.screenshot(LOG / f"spiralLate{index}.png")
                if index == 2:
                    m.call("bp_clear")
                    for _ in range(2):
                        m.call("emu_run_for", ms=5000)
                    at(m, sym["titleFrame"])
                    assert sum(map(bool, m.read(sym["TITLE_Y"]+256, sym["TITLE_COUNT"]))) > 69
                    m.screenshot(LOG / "disk.png")
                m.stop_at(sym["frame"])
                m.tap("a")
                m.until(sym["frame"], 20, page=0)
                m.screenshot(LOG / f"start{index}.png")
                return
            m.call("debug_step", mode="into")
        m.call("emu_run_for", ms=500)
    raise RuntimeError(state)


def wait_nc(m, nc):
    loop = nc["mainLoop"]
    path, offset = ("NC_CORE", loop-256) if nc.get("banked") else ("NC", loop)
    expected = (ROOT / f"bin/{path}.i80").read_bytes()[offset:offset+16]
    for _ in range(60):
        state = m.call("cpu_state")
        if state["registers"]["pc"]["dec"] == loop:
            if m.read(loop, 16) == expected:
                return
            m.call("debug_step", mode="into")
        m.call("emu_run_for", ms=500)
    raise RuntimeError(state)


def measure(m):
    ticks = m.call("cpu_state")["cpu_ticks"]
    times = {}
    for name in ("gravityStep", "afterGravity", "afterCollect", "drawField", "frameReady", "frame"):
        stamp = at(m, sym[name])
        times[name] = stamp-ticks
        ticks = stamp
    times["total"] = sum(times.values())
    print(times, flush=True)
    return times


def motion(m):
    return [word(m, sym[k]) for k in ("PLAYER_X", "PLAYER_Y")] + [
        m.read(sym["score"], 1)[0], word(m, sym["frames"])]


def live(m):
    m.call("bp_clear")
    m.call("emu_speed", factor=1)
    m.call("emu_run")


def test(m, nc):
    start(m, nc, 1)
    cpu = m.call("sys_info")["cpu"]
    print(cpu, flush=True)
    assert cpu["frequency_hz"] == 2000000 and not cpu["full_throttle"]
    result = dict(cpu=cpu, n=sym["BH_N"], top=word(m, sym["availableTop"]))
    opening = m.read(0x3000, 0x400)
    result["regular"] = measure(m)
    # Время нескольких сотен полных кадров без остановок внутри кадра.
    start_ticks = m.call("cpu_state")["cpu_ticks"]
    start_frames = word(m, sym["frames"])
    m.call("bp_clear")
    for _ in range(3):
        m.call("emu_run_for", ms=5000)
    stop_ticks = at(m, sym["frame"])
    count = word(m, sym["frames"]) - start_frames
    result["series"] = dict(frames=count, ticks=stop_ticks-start_ticks,
                            fps=count*2000000/(stop_ticks-start_ticks), score=motion(m)[2])
    print(result["series"], flush=True)
    m.screenshot(LOG / "orbit.png")
    m.call("bp_clear")
    start_pos = motion(m)
    m.call("kbd_send", keys=["left", "up"], action="press")
    m.call("emu_run_for", ms=350)
    diag = motion(m)
    m.call("kbd_send", keys=["left", "up"], action="release")
    m.call("emu_run_for", ms=150)
    drift = motion(m)
    print("movement", start_pos, diag, drift, flush=True)
    assert start_pos[0] > diag[0] > drift[0] and start_pos[1] > diag[1] > drift[1]
    result["motion"] = [start_pos, diag, drift]
    m.call("emu_run_for", ms=4500)
    m.screenshot(LOG / "flight.png")
    print("flight", motion(m), flush=True)
    m.stop_at(sym["frame"])
    m.call("emu_run_for", ms=500)
    n = sym["BH_N"]
    m.call("kbd_send", keys=["space"], action="press")
    at(m, sym["resetScene"])
    m.call("kbd_send", keys=["space"], action="release")
    at(m, sym["frame"])
    assert motion(m) == [744*64, 648*64, 0, 0]
    m.screenshot(LOG / "reset.png")
    if n == 40:
        assert m.read(0x3000, 0x400) != opening
    assert m.read(sym["score"], 3) == bytes([0, n, 0])
    # Передвигаем игрока к дальней границе через обычный опрос клавиатуры.
    m.call("bp_clear")
    m.call("kbd_send", keys=["right", "down"], action="press")
    m.call("emu_run_for", ms=2500)
    m.call("kbd_send", keys=["right", "down"], action="release")
    at(m, sym["frame"])
    m.screenshot(LOG / "arrows.png")
    assert m.read(sym["remaining"], 1)[0] == n
    assert m.read(sym["cameraY"], 1)[0] > 108
    # Для измерений положение и скорости задаём через MCP.
    def place(coords):
        for axis in range(2):
            data = [point[axis]*64 for point in coords+[(600, 560)]]
            m.write(0x3000+axis*256, struct.pack(f"<{n+1}H", *data))
            m.write(0x3200+axis*256, bytes(2*n))
        m.write(sym["speedX"], bytes(2))
    place([(597+i%7, 578+i//7) for i in range(n)])
    result["dense"] = measure(m)
    place([(600, 560)]*(n-2) + [(847, 635), (580, 600)])
    m.write(0x3200+2*(n-2), struct.pack("<h", 192))
    result["burst"] = measure(m)
    m.screenshot(LOG / "grown.png")
    assert m.read(sym["score"], 3) == bytes([n-2, 1, 1])
    result["last"] = measure(m)
    m.write(0x3000+2*(n-1), struct.pack("<H", 600*64))
    m.write(0x3100+2*(n-1), struct.pack("<H", 560*64))
    last = at(m, sym["finalFrame"])
    m.screenshot(LOG / "final.png")
    result["finalTicks"] = at(m, sym["roundOver"], 2500)-last
    print("final hold", result["finalTicks"], flush=True)
    # Первый отсчёт может прийти сразу после чтения ВИ53 (100 тактов на тик).
    assert 3000000-100 <= result["finalTicks"] < 3001000
    at(m, sym["slotKey"], 3000)
    m.screenshot(LOG / "choose.png")
    m.call("bp_clear")
    m.call("emu_run_for", ms=300)
    m.tap("up")
    assert m.read(sym["slot"], 1)[0] == 9
    m.tap("down")
    assert m.read(sym["slot"], 1)[0] == 0
    m.stop_at(sym["nameKey"])
    m.tap("enter")
    m.until(sym["nameKey"], 10, page=0)
    assert m.read(sym["score"], 3) == bytes([n-1, 0, 1])
    m.call("bp_clear")
    m.call("emu_run_for", ms=200)
    for ch in "nova":
        m.tap(ch)
    def stable_screen():
        before = m.read(0x9000, 0x3000)
        for _ in range(5):
            m.call("emu_run_for", ms=230)
            assert m.read(0x9000, 0x3000) == before
    stable_screen()
    m.screenshot(LOG / "name.png")
    print("entry", m.read(sym["entry"], 13), "ram", m.read(sym["writable"], 1), flush=True)
    m.stop_at(sym["scoreKey"])
    m.tap("enter")
    m.until(sym["scoreKey"], 40, page=0)
    assert any(m.read(0x9000+256*i+12, 19) != bytes(19) for i in range(48))
    m.call("bp_clear")
    m.call("emu_run_for", ms=200)
    stable_screen()
    m.screenshot(LOG / "table.png")
    first = m.read(sym["rows"], 13)
    print("table", first, "ram", m.read(sym["writable"], 1), flush=True)
    if nc.get("banked"):
        assert m.read(sym["writable"], 1)[0], m.read(sym["scorePath"], 16)
    assert first[0] == n and first[1:].strip().lower() == b"nova"
    m.call("bp_clear")
    m.call("emu_run_for", ms=350)
    m.stop_at(sym["flyFrame"])
    m.tap("enter")
    m.until(sym["flyFrame"], 30, page=0)
    dots = m.read(sym["flyMove.count"]+1, 1)[0] or 256
    print("fly", dots, flush=True)
    m.screenshot(LOG / "fly.png")
    m.call("bp_clear")
    m.call("emu_run_for", ms=650)
    at(m, sym["flyFrame"])
    m.screenshot(LOG / "fly2.png")
    at(m, sym["frame"], 5000)
    assert m.read(0x8000, 2048) == bytes(2048)
    assert motion(m) == [744*64, 648*64, 0, 0]
    def finish_round(points, expected):
        # Одна частица у ЧД. Реальный захват завершает раунд.
        place([(600, 560)]+[(0, 0)]*(n-1))
        m.write(sym["score"], bytes([points-1, 1, n-points]))
        at(m, sym["slotKey"], 3500)
        assert m.read(sym["slot"], 1)[0] == expected
        m.call("bp_clear")
        m.call("emu_run_for", ms=300)

    def save_and_replay(index, name):
        m.stop_at(sym["scoreKey"])
        m.tap("enter")
        m.until(sym["scoreKey"], 40, page=0)
        assert m.read(sym["slot"], 1)[0] == index
        assert m.read(sym["rows"]+13*index+1, 12).strip().lower() == name
        m.screenshot(LOG / f"slot{index}.png")
        m.call("bp_clear")
        m.call("emu_run_for", ms=300)
        m.stop_at(sym["frame"])
        m.tap("enter")
        m.until(sym["frame"], 60, page=0)

    def blocked(label):
        before = m.read(sym["board"], 134)
        view = m.read(0x9000, 0x3000)
        m.tap("enter")
        m.call("emu_run_for", ms=300)
        assert before == m.read(sym["board"], 134)
        assert view == m.read(0x9000, 0x3000)
        m.screenshot(LOG / f"{label}.png")
        return b"".join(view[i+233:i+241] for i in range(0, 0x3000, 256))

    finish_round(7, 0)
    protected = blocked("lower")
    m.tap("down")
    m.tap("enter")
    for ch in "io":
        m.tap(ch)
    save_and_replay(1, b"io")
    finish_round(7, 1)
    assert blocked("equal") == protected
    m.stop_at(sym["frame"])
    m.tap("space")
    m.until(sym["frame"], 60, page=0)
    finish_round(9, 1)
    m.screenshot(LOG / "overwrite.png")
    view = m.read(0x9000, 0x3000)
    hint = b"".join(view[i+233:i+241] for i in range(0, 0x3000, 256))
    assert hint != protected
    m.tap("up")
    assert blocked("protected") == protected
    m.tap("down")
    assert m.read(0x9000, 0x3000) == view
    save_and_replay(1, b"io")
    assert m.read(sym["rows"], 13) == first
    finish_round(n, 1)
    save_and_replay(0, b"io")
    saved = m.read(sym["rows"], 39)
    assert saved[0] == n+1 and saved[13:26] == first and saved[26] == 0
    print("overwrite", saved, flush=True)
    for run in (1, 2):
        m.call("emu_speed", factor=1)
        # Адрес mainLoop в NC также исполняется внутри gravityStep. Ставим
        # эту точку лишь после отпускания Esc, иначе она прервёт нажатие.
        if run == 2:
            m.call("emu_speed", factor=32)
            finish_round(3, 0)
            if m.read(sym["rows"], 1)[0]:
                blocked("restored")
            m.call("emu_speed", factor=1)
        leave = sym["gameRelease" if run == 1 else "gameReturn"]
        m.stop_at(leave)
        m.tap("esc")
        m.until(leave, 2)
        m.stop_at(nc["mainLoop"])
        wait_nc(m, nc)
        m.screenshot(LOG / f"return{run}.png")
        print("returned", run, flush=True)
        if run == 1:
            start(m, nc, 2)
            if nc.get("banked") or m.read(sym["writable"], 1)[0]:
                assert m.read(sym["rows"], 39) == saved
                print("table restored", flush=True)
    (LOG / "result.json").write_text(json.dumps(result, indent=2)+"\n")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    global LOG
    parser.add_argument("--flash", action="store_true", help="проверить MMX с основным игровым H:")
    parser.add_argument("--play", action="store_true", help="передать управление игроку после запуска")
    args = parser.parse_args()
    if args.flash:
        LOG = OUT / "flash"
    LOG.mkdir(parents=True, exist_ok=True)
    modules = Path(os.environ["SystemRoot"]) / "System32/WindowsPowerShell/v1.0/Modules"
    os.environ["PSModulePath"] = str(modules) + os.pathsep + os.environ.get("PSModulePath", "")
    media = (dict(system=ROOT / "images/C-Flash-512k-MMX-System-Emu80.bin",
                  disk=ROOT / "images/H-Flash-2M-Games.bin") if args.flash
             else dict(mx_rom=ROOT / "images/C-ROM-32k-MX-System.bin", floppy=OUT / "A-BlackHole.img"))
    with lease(size=8, artifact_root=LOG, **media) as slot:
        assert slot.verify_owner() and slot.hwnd
        m = mx["Bench"](slot.url)
        try:
            m.call("emu_speed", factor=1)
            if args.flash:
                nc = mx["layout"]("NC_CORE")
                nc.update(banked=True, mainLoop=nc["ncBankInputPoll"])
                m.call("debug_break")
                m.stop_at(nc["mainLoop"])
                m.call("emu_reset")
                wait_nc(m, nc)
            else:
                nc, _ = mx["boot_nc"](m, LOG)
            if args.play:
                start(m, nc, 1, play=True)
                live(m)
                slot.process.wait()
            else:
                test(m, nc)
        except Exception:
            m.screenshot(LOG / "failure.png")
            raise


if __name__ == "__main__":
    main()
