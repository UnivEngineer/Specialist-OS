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
sym = mx["layout"]("BlkHole")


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
    cmd = "H:/BlkHole/BlkHole.exe" if nc.get("banked") else "A:/BlkHole.exe"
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
    assert typed.upper() == cmd.upper().encode(), typed
    m.call("emu_speed", factor=1)
    m.stop_at(sym["titleWait"])
    m.tap("enter")
    for _ in range(35):
        state = m.call("cpu_state")
        if state["registers"]["pc"]["dec"] == sym["titleWait"]:
            if m.read(0, 6) == (ROOT / "bin/BlkHole.i80").read_bytes()[:6]:
                print("START", index, "top", hex(word(m, sym["availableTop"])), flush=True)
                assert word(m, sym["screenX"]) == 192*128
                assert word(m, sym["screenY"]) == 128*128
                assert m.read(0x9de9, 7) == (OUT / "start.bin").read_bytes()[:7]
                m.call("emu_speed", factor=32)
                m.screenshot(LOG / f"title{index}.png")
                if play:
                    return
                assert m.read(sym["solarField"], 800) == (OUT / "solar.bin").read_bytes()
                if index == 1:
                    frames = set()
                    for phase in range(8):
                        m.call("bp_clear")
                        m.call("emu_run_for", ms=8)
                        at(m, sym["ringGlints.restore"])
                        assert m.read(sym["ringPhase"], 1)[0] == phase
                        frames.add(m.read(0xa678, 3*256+18))
                        m.screenshot(LOG / f"ring-{phase}.png")
                    assert len(frames) == 8
                m.call("bp_clear")
                m.call("kbd_send", keys=["space"], action="press")
                m.call("emu_run_for", ms=600)
                at(m, sym["titleFrame"])
                assert not m.read(sym["released"], 1)[0]
                assert m.read(0x9de9, 7) == bytes(7)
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
                    alive = sum(map(bool, m.read(sym["TITLE_Y"]+256, sym["TITLE_COUNT"])))
                    taken = word(m, sym["diskMass"])-sym["DISK_MASS"]
                    assert 0 < taken <= sym["TITLE_COUNT"]-alive and alive > 40
                    print("title", alive, "active", taken, "captured", flush=True)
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
    assert m.read(sym["machineMode"], 1)[0] == sym["IMAGE_MODE_MXOS"]
    assert m.read(sym["gamePitActive"], 1)[0] == 1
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
    assert m.read(sym["eaten"], 3) == bytes([0, n, 0])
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
    place([(600, 560)]*(n-5) + [(847, 635), (550, 525), (560, 530), (635, 600), (580, 600)])
    m.write(0x3200+2*(n-5), struct.pack("<h", 192))
    result["burst"] = measure(m)
    m.screenshot(LOG / "grown.png")
    for alive in (4, 3, 2, 1):
        assert m.read(sym["eaten"], 3) == bytes([n-alive-1, alive, 1])
        result[f"left{alive}"] = measure(m)
        assert m.read(sym["fineCount"], 1)[0] == (alive if alive <= 3 else 0)
        i = 2*(n-alive)
        m.write(0x3000+i, struct.pack("<H", 600*64))
        m.write(0x3100+i, struct.pack("<H", 560*64))
        if alive > 1:
            measure(m)
    m.call("emu_speed", factor=1)
    last = at(m, sym["finalFrame"])
    m.screenshot(LOG / "final.png")
    result["finalTicks"] = at(m, sym["roundOver"], 2500)-last
    m.call("emu_speed", factor=32)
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
    assert m.read(sym["eaten"], 3) == bytes([n-1, 0, 1])
    m.tap("x")
    assert m.read(sym["length"], 1) == b"\1"
    m.tap("left")
    assert not m.read(sym["length"], 1)[0]
    for key in ("esc", "clear"):
        m.tap("x")
        m.tap("y")
        assert m.read(sym["length"], 1)[0] == 2
        m.tap(key)
        assert m.read(sym["length"], 1)[0] == 0
        assert m.read(sym["entry"]+1, 12) == b" "*12
    for ch in "nova":
        m.tap(ch)
    m.screenshot(LOG / "name.png")
    assert m.read(sym["entry"]+1, 12).strip().lower() == b"nova"
    if nc.get("banked"):
        assert m.read(sym["writable"], 1)[0], m.read(sym["scorePath"], 16)

    def replay(label, key="a"):
        before = m.read(0x9000, 0x3000)
        m.stop_at(sym["flyFrame"])
        m.tap("enter")
        m.until(sym["flyFrame"], 40, page=0)
        dots = m.read(sym["stream.last"]+1, 1)[0]+1
        assert word(m, sym["diskMass"]) == sym["DISK_MASS"]
        print("fly", label, dots, flush=True)
        m.screenshot(LOG / f"{label}-fly.png")
        first_frame = m.read(0x9000, 0x3000)
        expected = sum(b.bit_count() for i in range(17, 48) for b in first_frame[256*i+47:256*i+200])
        original = expected+sym["SCORE_DOTS"]
        assert dots == min(original, sym["FLOW_LIMIT"])
        for i in range(0, 0x3000, 256):
            assert not any(first_frame[i+216:i+256])
            # Заголовок остаётся целиком, в имени снимается подчёркивание.
            assert first_frame[i:i+40] == before[i:i+40]
        m.call("bp_clear")
        if label == "full":
            assert original > 2000 and dots == 256
            stamp = m.call("cpu_state")["cpu_ticks"]
            m.call("emu_run_for", ms=50)
            sweep_ticks = at(m, sym["flyFrame"], 4500)-stamp
            print("full sweep", sweep_ticks, flush=True)
            assert not m.read(sym["trimPending"], 1)[0]
            m.screenshot(LOG / "full-first.png")
            m.call("bp_clear")
            m.call("emu_run_for", ms=30)
            m.screenshot(LOG / "full-progress.png")
            steady_ticks = at(m, sym["flyFrame"])-stamp-sweep_ticks
            print("full steady", steady_ticks, flush=True)
            assert 0 < steady_ticks < sweep_ticks
            m.call("bp_clear")
            m.call("emu_run_for", ms=1800)
            m.screenshot(LOG / "full-early.png")
            for _ in range(2):
                m.call("emu_run_for", ms=5000)
            at(m, sym["stream.poll"])
            started = at(m, sym["stream"])
        else:
            m.call("emu_run_for", ms=2400)
            at(m, sym["flyFrame"])
        assert m.read(0x9000, 0x3000) != first_frame
        m.screenshot(LOG / f"{label}-disk.png")
        if label == "full":
            taken = word(m, sym["diskMass"])-sym["DISK_MASS"]
            active = sum(map(bool, m.read(sym["TITLE_Y"]+256, dots)))
            assert 0 < taken <= dots-active and active > 0
            print("full", active, "active", taken, "captured", flush=True)
            # Нажатие сразу после опроса. Ждать конца прохода не требуется.
            m.call("kbd_send", keys=[key], action="press")
            delay = at(m, sym["resumeGame"], 100)-started
            m.call("kbd_send", keys=[key], action="release")
            print("full key", delay, flush=True)
            assert 0 < delay < 100000
            result["full"] = dict(original=original, dots=dots, sweep_ticks=sweep_ticks,
                                  steady_ticks=steady_ticks, key_ticks=delay, taken=taken, active=active)
            m.stop_at(sym["frame"])
        else:
            m.stop_at(sym["frame"])
            m.tap(key)
        m.until(sym["frame"], 30, page=0)
        assert not any(m.read(0x8000, sym["ringBits"]-0x8000))
        assert motion(m) == [744*64, 648*64, 0, 0]

    previous = m.read(sym["score"], 1)[0]
    assert previous == 2*(n-1)+m.read(sym["timeBonus"], 1)[0]
    replay("nova")
    first = m.read(sym["rows"], 13)
    assert first[0] == previous+1 and first[1:].strip().lower() == b"nova"
    if n == 40:
        assert m.read(sym["mapIndex"], 1)[0] == 2
        assert word(m, sym["holeMass"]) == 1000
        assert m.read(sym["collect.limit"]+1, 1)[0] == 26
        m.screenshot(LOG / "solar.png")
        result["solar"] = measure(m)
        m.call("bp_clear")
        m.call("emu_run_for", ms=3500)
        at(m, sym["frame"])
        m.screenshot(LOG / "solar-late.png")
        assert m.read(sym["remaining"], 1)[0] == 40
        # Звезда, планета и астероид одновременно у ЧД.
        place([(600, 560)]*2+[(490, 480)]*7+[(600, 560)]+[(490, 480)]*(n-10))
        at(m, sym["frameReady"])
        assert word(m, sym["holeMass"]) == 2002
        assert m.read(sym["eaten"], 3) == bytes([3, n-3, 0])
        at(m, sym["frame"])

    def finish_round(points, expected):
        # Одна частица у ЧД. Реальный захват завершает раунд.
        place([(600, 560)]+[(0, 0)]*(n-1))
        m.write(sym["eaten"], bytes([0, 1, n-1, points-2]))
        m.write(sym["timeBonus"], bytes(1))
        at(m, sym["slotKey"], 3500)
        assert m.read(sym["slot"], 1)[0] == expected
        m.call("bp_clear")
        m.call("emu_run_for", ms=300)

    def hint(label):
        m.screenshot(LOG / f"{label}.png")
        view = m.read(0x9000, 0x3000)
        return b"".join(view[i+233:i+241] for i in range(0, 0x3000, 256))

    finish_round(7, 0)
    protected = hint("lower")
    replay("lower", "space")
    if n == 40:
        assert m.read(sym["mapIndex"], 1)[0] == 3
        assert word(m, sym["holeMass"]) == 25
        m.screenshot(LOG / "twin.png")
        result["twin"] = measure(m)
        m.call("bp_clear")
        m.call("emu_run_for", ms=3500)
        at(m, sym["frame"])
        m.screenshot(LOG / "twin-late.png")
        assert m.read(sym["remaining"], 1)[0] == 40
    assert m.read(sym["rows"], 13) == first
    finish_round(7, 0)
    m.tap("down")
    assert hint("empty") != protected
    for ch in "io":
        m.tap(ch)
    replay("io", "esc")
    if n == 40:
        assert m.read(sym["mapIndex"], 1)[0] == 4
        assert word(m, sym["holeMass"]) == 1000
        m.screenshot(LOG / "binary.png")
        result["binary"] = measure(m)
        m.call("bp_clear")
        m.call("emu_run_for", ms=3500)
        at(m, sym["frame"])
        m.screenshot(LOG / "binary-late.png")
        assert m.read(sym["remaining"], 1)[0] == 40
        place([(490, 480), (600, 560)]+[(465, 500)]*(n-2))
        at(m, sym["frameReady"])
        assert word(m, sym["holeMass"]) == 2000
        assert m.read(sym["eaten"], 3) == bytes([1, 39, 0])
        m.screenshot(LOG / "binary-white.png")
        at(m, sym["frame"])
        for label in ("peak", "cyan", "fade", "normal"):
            measure(m)
            m.screenshot(LOG / f"binary-{label}.png")
    finish_round(7, 1)
    assert hint("equal") == protected
    two = m.read(sym["board"], 134)
    replay("equal", "right")
    assert m.read(sym["mapIndex"], 1)[0] == 0
    assert two == m.read(sym["board"], 134)
    finish_round(7, 1)
    m.stop_at(sym["frame"])
    m.tap("space")
    m.until(sym["frame"], 60, page=0)
    assert two == m.read(sym["board"], 134)
    finish_round(9, 1)
    assert hint("overwrite") != protected
    view = m.read(0x9000, 0x3000)
    m.tap("up")
    assert hint("protected") == protected
    m.tap("down")
    assert m.read(0x9000, 0x3000) == view
    replay("overwrite")
    assert m.read(sym["rows"], 13) == first
    assert m.read(sym["rows"]+13, 1)[0] == 10
    # Полная зачистка в дальней зоне. Оба бонуса и все захваты считает игра.
    place([(720, 624)]*n)
    for address, coord in (("PLAYER_X", 720), ("PLAYER_Y", 624)):
        m.write(sym[address], struct.pack("<H", coord*64))
    at(m, sym["slotKey"], 3500)
    top = min(254, 4*n+90)
    assert m.read(sym["score"], 1)[0] == top and m.read(sym["slot"], 1)[0] == 1
    m.screenshot(LOG / "perfect.png")
    m.call("bp_clear")
    m.call("emu_run_for", ms=300)
    replay("top")
    saved = m.read(sym["rows"], 39)
    assert saved[0] == top+1 and saved[1:13].strip().lower() == b"io"
    assert saved[13:26] == first and saved[26] == 0
    print("overwrite", saved, flush=True)
    for run in (1, 2):
        m.call("emu_speed", factor=1)
        # Адрес mainLoop в NC также исполняется внутри gravityStep. Ставим
        # эту точку лишь после отпускания клавиши выхода.
        if run == 2:
            m.call("emu_speed", factor=32)
            finish_round(3, 0)
            if m.read(sym["rows"], 1)[0]:
                assert hint("restored") == protected
            m.stop_at(sym["frame"])
            m.tap("space")
            m.until(sym["frame"], 60, page=0)
            # Временные записи только в MAIN. Все десять результатов защищены.
            full = b"".join(bytes([201-i])+b"MMMMMMMMMMMM" for i in range(10))
            m.write(sym["rows"], full)
            finish_round(3, 0)
            replay("full")
            assert m.read(sym["rows"], len(full)) == full
            m.call("emu_speed", factor=1)
        leave = sym["gameRelease" if run == 1 else "gameReturn"]
        m.stop_at(leave)
        key = "esc" if run == 1 else "clear"
        m.tap(key)
        m.until(leave, 2)
        m.stop_at(nc["mainLoop"])
        wait_nc(m, nc)
        m.screenshot(LOG / f"return{run}.png")
        print("returned", run, key, flush=True)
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
