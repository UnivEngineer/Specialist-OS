"""Проверка точек входа Monitor2X, RAMFOS X и SP-580 в своём видимом Emu80."""

import argparse
import hashlib
import json
from pathlib import Path
import runpy

from mcp_pool import ROOT, lease

helpers = runpy.run_path(str(ROOT / "source-apps/diskbench/check-emulator.py"))
Bench, symbols = helpers["Bench"], helpers["symbols"]

LOAD = 0xC000
GAME = 0x3000
IDLE = 0x3010
ARGS = 0x8200
STACK = 0xE200
VIDEO = 0x9000
KEY_MX = 0xFFE0
KEY_STD = 0xFF00
PROFILES = (
    ("Monitor2X", "monitor2_mxosStart", "monitor2_command"),
    ("RamfosX", "ramfosMxAdapter", "dlg_main"),
    ("SP580", "sp580Enter", "sp580CommandLoop"),
)
LOW_PATTERN = bytes((i * 11 + (i >> 8) * 17 + 0x55) & 255 for i in range(VIDEO))
VIDEO_PATTERN = bytes((i * 13 + (i >> 8) * 29 + 0x31) & 255 for i in range(LOAD - VIDEO))


def key_matrix(machine, address):
    """Прочитать ряд F1…ВК при отпущенной и нажатой клавише ВК."""
    machine.write(address, b"\xfe")
    machine.write(address + 2, b"\x0f")
    released = machine.read(address + 1, 1)[0]
    machine.call("kbd_send", keys=["enter"], action="press")
    try:
        pressed = machine.read(address + 1, 1)[0]
    finally:
        machine.call("kbd_send", keys=["enter"], action="release")
    return released ^ pressed


def check_case(machine, report, name, profile, image, layout, shell, mode):
    target = shell if mode == 0 else GAME
    entry = LOAD + len(image) - 3
    keyboard = KEY_STD if profile == 1 else KEY_MX
    other_keyboard = KEY_MX if profile == 1 else KEY_STD
    args = b"HELLO ONE\0"
    machine.call("debug_break")
    machine.call("bp_clear")
    machine.call("emu_reset")
    machine.call("kbd_reset")
    machine.write(0xFFFC, b"\0")
    machine.write(0, LOW_PATTERN)
    machine.write(ARGS, args)
    machine.write(GAME, b"\xc9")
    machine.write(IDLE, b"\xc3" + IDLE.to_bytes(2, "little"))
    machine.write(0xFFF8, b"\xf0")
    machine.write(VIDEO, VIDEO_PATTERN)
    machine.write(LOAD, image)
    assert machine.read(LOAD, len(image)) == image
    low_before = machine.read(0, VIDEO)
    raster_before = machine.read(VIDEO, len(VIDEO_PATTERN))
    assert raster_before == VIDEO_PATTERN

    machine.stop_at(target)
    machine.call("regs_set", pc=entry, sp=STACK, af=(mode << 8) | 2, hl=GAME, de=ARGS)
    registers = machine.until(target, 10)["registers"]
    raster = machine.read(VIDEO, len(VIDEO_PATTERN))
    low = machine.read(0, VIDEO)
    if mode == 2:
        assert low == low_before, (name, mode, "нижнее ОЗУ")
        assert raster == raster_before, (name, mode, "видеопамять")
    elif profile in (1, 3):
        assert raster == bytes(len(raster)), (name, mode, "очистка экрана", raster[:32].hex())
    else:
        assert raster.count(0) > len(raster) * 4 // 5, (name, mode, "очистка экрана")
    if mode != 2 and profile == 1:
        assert machine.read(layout["MON2_ERROR"], 2) == b"\x00\xc8"
        assert machine.read(layout["MON2_CURSOR"], 2) == b"\x08\x00"
    if mode:
        assert registers["hl"]["dec"] == GAME and registers["de"]["dec"] == ARGS
        assert machine.read(ARGS, len(args)) == args
        expected_sp = layout["STACK_TOP"] - 2 if profile == 2 else STACK
        assert registers["sp"]["dec"] == expected_sp
    if profile in (2, 3):
        high_source = layout["ramfosHighStage" if profile == 2 else "sp580HighImage"] - LOAD
        high = machine.read(0xF800, 32)
        expected_high = image[high_source:high_source + 32]
        assert high == expected_high, (name, mode, high.hex(), expected_high.hex())
    if profile == 2:
        assert int.from_bytes(machine.read(layout["v_memTop"], 2), "little") == layout["RAM_TOP"]

    active_key = key_matrix(machine, keyboard)
    alias_key = key_matrix(machine, other_keyboard)
    # В STD ВВ55 видна и через зеркало FFE0h, а в MX FF00h занимает ОЗУ.
    assert active_key == 4 and alias_key == (4 if profile == 1 else 0), (name, mode, active_key, alias_key)

    # Дождаться кадра. Игровый вход уже проверен, тестовое RET не исполняем.
    machine.call("bp_clear")
    if mode:
        machine.call("regs_set", pc=IDLE)
    machine.call("emu_run_for", ms=300)
    machine.screenshot(report / f"{name}-{mode}.png")
    return {
        "image": name,
        "imageSha256": hashlib.sha256(image).hexdigest(),
        "mode": mode,
        "entry": target,
        "keyboardMapping": "STD" if profile == 1 else "MX",
        "lowPreserved": low == low_before,
        "lowChangedBytes": sum(a != b for a, b in zip(low, low_before)),
        "videoPreserved": raster == raster_before,
        "videoZeroBytes": raster.count(0),
        "videoSha256": hashlib.sha256(raster).hexdigest(),
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", type=int)
    parser.add_argument("--report", type=Path, default=ROOT / "docs/compat/monitor-adapters")
    args = parser.parse_args()
    report = args.report.resolve()
    report.mkdir(parents=True, exist_ok=True)
    inputs = []
    for profile, (name, adapter, shell) in enumerate(PROFILES, 1):
        image = (ROOT / "bin" / f"{name}.mon").read_bytes()
        layout = symbols(ROOT / "bin" / f"{name}.sym")
        assert image[-8:-3] == b"MXM" + bytes((1, profile)) and image[-3] == 0xC3, name
        assert int.from_bytes(image[-2:], "little") == layout[adapter]
        inputs.append((name, profile, image, layout, layout[shell]))

    results = []
    with lease(port=args.port, artifact_root=report / "slots") as slot:
        machine = Bench(slot.url)
        assert slot.hwnd and slot.verify_owner()
        for fixture in inputs:
            for mode in range(3):
                result = check_case(machine, report, *fixture, mode)
                results.append(result)
                print(f"{result['image']} A={mode}: {result['keyboardMapping']} OK", flush=True)
                (report / "results.json").write_text(json.dumps(results, indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
