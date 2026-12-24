"""Проверка EXE из NC и RKS под исходными ПЗУ Монитора-2 и RAMFOS."""
import os
from pathlib import Path
import runpy
import shutil
import struct
import sys
import tempfile

from game import LEGACY, OUT, RAM_DISK, ROOT, decode

SCRIPTS = ROOT / "scripts"
sys.path[:0] = [str(SCRIPTS / "games"), str(SCRIPTS / "emu80")]
from campaign_guest import Guest, symbols
from campaign_media import DISK, SYSTEM, read_tree
from mcp_pool import INSTALL, WorkerMachine, lease
from PIL import Image

LOG = OUT / "legacy"
TEMPLATE = Path(os.environ.get("SPECIALIST_EMU80_POOL_TEMPLATE", INSTALL / "pool-template"))


def exercise(g, profile, native):
    switch, mode = LEGACY[profile]
    s = symbols(ROOT / "bin", "BlkHole")
    def value(key, count=1):
        return int.from_bytes(g.read(s[key], count), "little")

    def wait(key):
        assert g.seek(s[key]), (key, g.regs())

    def tap(key, settle=180):
        g.points()
        g.key(key, settle=settle)

    def shot(label):
        g.frame(label)
        with Image.open(g.out / (label+".png")) as picture:
            return {color for _, color in picture.convert("RGB").getcolors()}

    if not native:
        assert g.shell(reset=True)
        runpy.run_path(str(SCRIPTS / "emu80/check-edram-files.py"))["keyboard_for_test"](g)
        g.line(f"RUN H:/BlkHole/BlkHole.exe -{switch}", "command")
        g.points(s["gameStart"])
        g.key("enter", settle=0)
        code = (ROOT / "bin/BlkHole.i80").read_bytes()
        def start():
            return g.regs()["pc"] == s["gameStart"] and g.read(s["gameStart"], 32) == code[:32]
        assert start() or g.seek(s["gameStart"], check=start), g.regs()
        assert g.read(s["gameStart"], len(code)) == code
    wait("titleWait")
    g.points()
    g.advance(250)
    shot("title")
    tap("space", 550)
    wait("titleFrame")
    shot("disk")
    tap("a", 480)
    wait("frame")
    assert value("mapIndex") == 0 and value("remaining") == 40
    assert value("machineMode") == mode
    assert bool(value("gamePitActive")) == (mode == 4)
    assert g.read(s["solarField"], 800) == (OUT / "solar.bin").read_bytes()
    colors = shot("galaxy")
    print(g.out.name, "palette", colors, flush=True)
    level = 192 if mode == 2 and not native else 255
    assert {(0, 0, 0), (0, 0, level), (level,)*3, (level, level, 0),
            (0, level, level), (level, 0, level), (0, level, 0)} <= colors
    # Внутри игры проверяем реальные стрелки и прохождение пяти карт.
    before = value("frames", 2)
    ticks = g.call("cpu_state")["cpu_ticks"]
    g.points()
    g.advance(2500)
    wait("frame")
    steps = value("frames", 2)-before
    elapsed = g.call("cpu_state")["cpu_ticks"]-ticks
    print(g.out.name, "fps", round(steps*2000000/elapsed, 3), "bonus", value("timeBonus"), flush=True)
    assert 43 <= steps <= 55 and value("timeBonus") == 49
    tap("left")
    tap("up")
    wait("frame")
    assert value("PLAYER_X", 2) < 744*64 and value("PLAYER_Y", 2) < 648*64
    if profile == "std":
        g.points()
        g.call("kbd_send", keys=["right", "down"], action="press")
        g.advance(2500)
        g.call("kbd_send", keys=["right", "down"], action="release")
        wait("frame")
        assert (level, 0, 0) in shot("arrows")
    for i, label in enumerate(("cluster", "solar", "twin", "binary"), 1):
        tap("space", 500)
        wait("frame")
        assert value("mapIndex") == i and value("remaining") == 40, (i, value("mapIndex"))
        assert value("holeMass", 2) == (1000 if i in (2, 4) else 25)
        shot(label)
    # Последнее тело ставим в центр захвата в ОЗУ арендованной машины.
    for axis, pos in enumerate((600, 560)):
        g.write(0x3000+axis*256, struct.pack("<41H", pos*64, *([0]*39), pos*64))
        g.write(0x3200+axis*256, bytes(80))
    g.write(s["eaten"], bytes([0, 1, 39, 0]))
    wait("finalFrame")
    assert value("holeMass", 2) == 2000
    ticks = g.call("cpu_state")["cpu_ticks"]
    wait("roundOver")
    delay = g.call("cpu_state")["cpu_ticks"]-ticks
    assert 2950000 <= delay <= 3050000, delay
    wait("legacyMenuKey.wait")
    shot("scores")
    tap("down")
    assert value("slot") == 1
    tap("up")
    assert value("slot") == 0
    tap("x")
    assert value("length") == 1
    tap("clear")
    assert value("length") == 0 and value("slot") == 0
    for letter in "nova":
        tap(letter)
    assert value("length") == 4, g.read(s["entry"], 13)
    typed = g.read(s["entry"]+1, 12)
    assert typed.lower() == b"nova        "
    print(g.out.name, "name", typed, "final ticks", delay, flush=True)
    shot("name")
    tap("enter", 800)
    wait("flyFrame")
    assert g.read(s["rows"]+1, 12) == typed
    shot("flight")
    tap("space", 600)
    wait("frame")
    assert value("mapIndex") == 0 and g.read(s["rows"]+1, 12) == typed
    shot("next")
    g.points(0xc800 if mode == 2 else 0xf800)
    g.key("esc" if native else "clear", settle=0)
    exit_pc = 0xc800 if mode == 2 else 0xf800
    assert g.regs()["pc"] == exit_pc or g.seek(exit_pc), g.regs()
    if native:
        g.points()
        g.advance(1000)
    else:
        assert g.shell(), g.regs()
    shot("return")
    print(g.out.name, "OK", flush=True)


def play(g, profile, native):
    try:
        exercise(g, profile, native)
    except Exception:
        g.frame("failure")
        print(g.out.name, g.regs(), flush=True)
        raise

def original(profile):
    """Загрузка с ленты Монитором-2 или через файловый менеджер RAMFOS."""
    native = runpy.run_path(str(SCRIPTS / "games/check-monitor-pilot.py"))["Native"]
    out = LOG / (profile+"-rom")
    out.mkdir(parents=True, exist_ok=True)
    tape = ROOT / "bin/BlkHole.rks"
    image = decode(tape.read_bytes(), "rks")
    with tempfile.TemporaryDirectory(prefix="blkhole-") as tmp, lease(size=8, artifact_root=LOG / "slots") as slot:
        if profile == "ramfos":
            rf = runpy.run_path(str(SCRIPTS / "games/check-lafan-ramfos.py"))
            disk = Path(tmp) / RAM_DISK.name
            shutil.copyfile(RAM_DISK, disk)
            data = disk.read_bytes()
            header = data[:30]
            assert header[3:15] == b"BLKHOLE  COM"
            assert data[30:30+len(image.data)] == image.data
            rf["prepare_platform"](slot, TEMPLATE / "specmx", f'ramDisk.fileName = "{disk.as_posix()}"')
            machine = rf["switch_to_native"](slot)
            machine.call("emu_reset")
            machine.call("emu_run_for", ms=1000)
            rf["list_name"](machine, header)
            assert rf["launch"](machine, {}, image.data, image.load) == "entry_and_payload_verified"
            play(native(slot, out, {}), profile, True)
            return
        platform = slot.runtime / "spec"
        platform.mkdir(exist_ok=True)
        for file in ("spec_m2.rom", "spec.html"):
            shutil.copyfile(TEMPLATE / "spec" / file, platform / file)
        config = platform / "spec.conf"
        previous = config.read_bytes() if config.exists() else None
        try:
            config.write_text((TEMPLATE / "spec/spec.conf").read_text("utf-8-sig")
                              + "\nbeepSoundSource.muted = yes\ntapeSoundSource.muted = yes\n"
                              + "kbdLayout.layout = smart\n", encoding="utf-8")
            g = native(slot, out, {})
            g.call("debug_break")
            assert g.call("switch_platform", platform="spec")["current"] == "spec" and slot.verify_owner()
            g.call("debug_break")
            g.call("emu_speed", factor=32)
            g.call("emu_reset")
            g.advance(1500)
            g.key("f1")
            g.key("enter")
            result = g.call("emu_load", file=tape.as_posix(), autorun=True, break_after_load=True)
            assert result["loaded"] and g.regs()["pc"] == image.entry
            assert g.read(image.load, len(image.data)) == image.data
            play(g, profile, True)
        finally:
            if previous is None:
                config.unlink(missing_ok=True)
            else:
                config.write_bytes(previous)


def run_exe(profile):
    out = LOG / profile
    out.mkdir(parents=True, exist_ok=True)
    fixture = {k.upper(): v for k, v in read_tree(SYSTEM.read_bytes())[0].items()}
    machine = WorkerMachine(8, None, LOG / "slots")
    try:
        slot = machine.start(disk=DISK, system=SYSTEM, floppy=ROOT / "images/A-Floppy-720k-Programs.img")
        g = Guest(slot, out, ROOT / "bin", "MX", fixture, {})
        with g.keep_alive():
            play(g, profile, False)
    finally:
        machine.close()


if __name__ == "__main__":
    for route in sys.argv[1:] or ("std", "ramfos", "std-rom", "ramfos-rom"):
        if route.endswith("-rom"):
            original(route.removesuffix("-rom"))
        else:
            run_exe(route)
