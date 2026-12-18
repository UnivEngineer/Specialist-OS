"""Запуск сменных мониторов и тестовых RKS через клавиатуру NC в Emu80."""

import argparse
import hashlib
import json
from pathlib import Path
import re
import runpy
import struct
import sys

from mcp_pool import ROOT, lease

sys.path.insert(0, str(ROOT / "scripts/images"))
from executable import Image, decode, encode

adapter_test = runpy.run_path(str(Path(__file__).with_name("check-monitor-adapters.py")))
Bench = adapter_test["Bench"]
PROFILES = adapter_test["PROFILES"]
LOAD = adapter_test["LOAD"]
VIDEO = adapter_test["VIDEO"]
DISK = ROOT / "images/H-Flash-2M-Games.bin"
SYSTEM = ROOT / "images/C-Flash-512k-MMX-System-Emu80.bin"
SMALL_LOAD = 0x3000
SMALL = b"\xc3\x00\x30" + bytes((i * 13 + 19) & 255 for i in range(1021))
FULL = b"\xc3\x00\x00" + bytes((i * 17 + (i >> 8) * 29 + 23) & 255 for i in range(LOAD - 3))


def build_fixture(path):
    """Использовать геометрию штатного H:, заменить каталог и цепочки в копии."""
    raw = bytearray(DISK.read_bytes())
    word = lambda offset: struct.unpack_from("<H", raw, offset)[0]
    sector = word(11)
    cluster_size = sector * raw[13]
    fat = word(14) * sector
    directory = fat + raw[16] * word(22) * sector
    data = directory + ((word(17) * 32 + sector - 1) // sector) * sector
    assert raw[16] == 1
    raw[fat + 4:] = bytes(len(raw) - fat - 4)
    files = (
        (b"SMALL   RKS", encode(Image(SMALL, SMALL_LOAD, SMALL_LOAD), "RKS")),
        (b"FULL    RKS", encode(Image(FULL, 0, 0), "RKS")),
        (b"RAW     MON", (ROOT / "bin/Monitor2.mon").read_bytes()),
        (b"ADAPT   MON", (ROOT / "bin/Monitor2X.mon").read_bytes()),
    )
    cluster = 2
    for index, (name, payload) in enumerate(files):
        entry = directory + 32 * index
        raw[entry:entry + 11] = name
        struct.pack_into("<HI", raw, entry + 26, cluster, len(payload))
        for offset in range(0, len(payload), cluster_size):
            position = data + (cluster - 2) * cluster_size
            chunk = payload[offset:offset + cluster_size]
            raw[position:position + len(chunk)] = chunk
            link = cluster + 1 if offset + cluster_size < len(payload) else 0xFFFF
            struct.pack_into("<H", raw, fat + cluster * 2, link)
            cluster += 1
    path.write_bytes(raw)


def layout(name):
    return {key: int(value, 16) for key, value in re.findall(
        r"^([\w.]+): EQU 0x([0-9A-Fa-f]+)", (ROOT / "bin" / f"{name}.sym").read_text(), re.M)}


def prepare_keyboard(machine, line, poll, poll_code):
    """Привести ввод MCP в тестовом сеансе NC к именам клавиш JCUKEN."""
    for key in "lunxfz osglut":
        machine.tap("space" if key == " " else key)
    typed = machine.read(line, 13).lower()
    if typed == b"keymap jcuken":
        machine.tap("enter")
        stop_and_match(machine, poll, poll, poll_code)
        machine.call("bp_clear")
        machine.call("emu_run_for", ms=500)
    else:
        assert typed == b"lunxfz osglut", typed
    machine.tap("esc")
    machine.call("emu_run_for", ms=250)


def enter_command(machine, command, report, case):
    machine.call("debug_break")
    machine.call("bp_clear")
    machine.call("kbd_reset")
    machine.call("emu_reset")
    banked = layout("NC_CORE")
    target = banked["ncBankInputPoll"]
    bank_page = layout("banked/KERNEL")["bankPage"]
    core = (ROOT / "bin/NC_CORE.i80").read_bytes()
    machine.call("bp_set", addr=target, type="exec")
    for _ in range(60):
        state = machine.until(target, 60)
        if machine.read(bank_page, 1)[0] > 1 and machine.read(target, 12) == core[target-0x100:target-0x100+12]:
            break
        machine.call("debug_step", mode="into")
    else:
        raise AssertionError(("NC не загрузился", state))
    line = banked["vars.cmdLine"]
    machine.call("bp_clear")
    machine.call("emu_run_for", ms=500)
    machine.tap("esc")
    machine.call("emu_run_for", ms=250)
    prepare_keyboard(machine, line, target, core[target-0x100:target-0x100+12])
    keys = {" ": "space", ":": "colon", ".": "period", "-": "minus", "/": "slash"}
    for char in command:
        machine.tap(keys.get(char, char.lower()))
    machine.screenshot(report / f"{case}-command.png")
    typed = machine.read(line, len(command))
    assert typed.upper() == command.upper().encode(), (command, typed, machine.call("cpu_state"))


def stop_and_match(machine, target, addr, expected):
    machine.stop_at(target)
    for _ in range(60):
        state = machine.call("cpu_state")
        pc = state["registers"]["pc"]["dec"]
        if pc == target and state["breaked"]:
            if machine.read(addr, len(expected)) == expected:
                return state["registers"]
            machine.call("debug_step", mode="into")
        machine.call("emu_run_for", ms=500)
    raise AssertionError(("Не достигнут вход", hex(target), state))


def worker_windows():
    worker = layout("MonLoad")
    binary = (ROOT / "bin/MonLoad.i80").read_bytes()
    variants = {
        binary[worker["monRomWindowImage"]:worker["monRomWindowEnd"]]: "ROM",
        binary[worker["monWindowImage"]:worker["monWindowEnd"]]: "DOS",
    }
    return worker, variants


def enter_worker_window(machine, image, expected_source, mode):
    worker, variants = worker_windows()
    address = worker["BANK_WINDOW"]
    if mode:
        stop_and_match(machine, worker["MON_LOAD_STAGE"], LOAD, image[:32])
        code = machine.read(address, max(map(len, variants)))
        assert any(code.startswith(stub) and source == expected_source
                   for stub, source in variants.items()), (expected_source, code.hex())
        return {"source": expected_source}

    for _ in range(90):
        state = machine.until(address, 60)
        code = machine.read(address, max(map(len, variants)))
        for stub, source in variants.items():
            if code.startswith(stub):
                break
        else:
            machine.call("debug_step", mode="into")
            continue
        assert source == expected_source, (source, expected_source, state)
        registers = state["registers"]
        bank = registers["af"]["dec"] >> 8
        pointer = registers["hl"]["dec"]
        if source == "ROM":
            assert registers["bc"]["dec"] == len(image)
            bootstrap = layout("bootstrap/sector")
            magic = b"MXR\x01"
            entry = stop_and_match(machine, bootstrap["BOOT_MON_ENTRY"], bootstrap["BOOT_MON_SIGNATURE"], magic)
            assert entry["af"]["dec"] >> 8 == bank and entry["hl"]["dec"] == pointer
            assert entry["bc"]["dec"] == len(image)
            copy = stop_and_match(machine, bootstrap["bootMonCopy"], pointer, image[:32])
            assert copy["hl"]["dec"] == pointer and copy["de"]["dec"] == LOAD
        else:
            # Файловый путь уже записал все порции в MAIN до смены страницы.
            stop_and_match(machine, worker["MON_LOAD_STAGE"], LOAD, image[:32])
            pointer = LOAD
        assert machine.read(pointer, len(image)) == image, (source, bank, hex(pointer))
        return {"source": source, "bank": bank if source == "ROM" else 0, "sourceAddress": pointer}
    raise AssertionError(("Не достигнут переходник MonLoad", state))


def check_case(machine, report, name, adapter, shell, file, option, mode, *, exclusive=False):
    external = file.startswith("H:")
    label = f"{name}-{mode}" + ("-exclusive" if exclusive else "") + ("-external" if external else "")
    command = f"C:/DOS/RUN.COM {file}"
    full = mode == 2 and not exclusive
    if mode:
        fixture = "FULL" if full else "SMALL"
        key = " -EXCLUSIVE" if exclusive else ""
        command = f"C:/DOS/RUN.COM H:/{fixture}.RKS {option}{key} HELLO"
    image = (ROOT / "bin" / f"{name}.mon").read_bytes()
    symbols = layout(name)
    enter_command(machine, command, report, label)
    initial = LOAD + len(image) - 3 if adapter else symbols[shell]
    breakpoint = initial
    if adapter:
        breakpoint = layout("MonLoad")["MON_LOAD_STAGE" if mode else "BANK_WINDOW"]
    machine.stop_at(breakpoint)
    machine.tap("enter")
    try:
        transfer = enter_worker_window(machine, image, "DOS" if external else "ROM", mode) if adapter else {}
    except (AssertionError, RuntimeError):
        machine.screenshot(report / f"{label}-failure.png")
        raise
    registers = stop_and_match(machine, initial, LOAD, image[:32])
    if adapter:
        assert registers["af"]["dec"] >> 8 == mode, (command, registers)
    if mode == 0:
        if adapter:
            target = symbols[shell]
            high_source = {"RamfosX": "ramfosHighStage", "SP580": "sp580HighImage"}.get(name)
            if high_source:
                probe_address = 0xF800
                offset = symbols[high_source] - LOAD
            else:
                probe_address = LOAD
                offset = 0
            stop_and_match(machine, target, probe_address, image[offset:offset + 32])
        machine.call("bp_clear")
        machine.call("emu_run_for", ms=500)
        machine.screenshot(report / f"{label}-shell.png")
        return {"command": command, "mode": mode, "shell": symbols[shell], "raw": not adapter, **transfer}

    if exclusive:
        before = machine.read(0, LOAD)
    start, body = (0, FULL) if full else (SMALL_LOAD, SMALL)
    registers = stop_and_match(machine, start, start, body[:32])
    assert machine.read(start, len(body)) == body, (command, "тело до первой инструкции")
    arguments = registers["de"]["dec"]
    assert machine.read(arguments, 6).upper() == b"HELLO\0", (command, arguments)
    raster = machine.read(VIDEO, LOAD - VIDEO)
    if mode == 1:
        assert raster.count(0) > len(raster) * 4 // 5, (command, "экран")
    elif full:
        assert raster == body[VIDEO:], (command, "видеопамять")
    else:
        assert machine.read(0, LOAD) == before, (command, "нижнее ОЗУ и видеопамять")
    machine.call("bp_clear")
    machine.call("emu_run_for", ms=300)
    machine.screenshot(report / f"{label}-game.png")
    return {
        "command": command, "mode": mode, "exclusiveFlag": exclusive, "entry": start, "gameBytes": len(body),
        "args": arguments, "gameSha256": hashlib.sha256(body).hexdigest(),
        "videoSha256": hashlib.sha256(raster).hexdigest(), "videoZeroBytes": raster.count(0),
        **transfer,
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", type=int)
    parser.add_argument("--hidden", action="store_true")
    parser.add_argument("--system", type=Path, default=SYSTEM)
    parser.add_argument("--report", type=Path, default=ROOT / "docs/compat/run-monitor-adapters")
    parser.add_argument("--profile", choices=["Monitor2X", "RamfosX", "SP580", "raw"])
    args = parser.parse_args()
    report = args.report.resolve()
    report.mkdir(parents=True, exist_ok=True)
    disk = report / "fixtures.bin"
    build_fixture(disk)
    worker = layout("MonLoad")
    binary = (ROOT / "bin/MonLoad.i80").read_bytes()
    system = args.system.read_bytes()
    get_file = runpy.run_path(str(Path(__file__).with_name("check-copy.py")))["get_file"]
    installed = decode(get_file(system, "DOS/MONLOAD.DLL")[1], "dll")
    assert installed.memory_end == worker["IMAGE_MEM_END"] and installed.data == binary[:worker["IMAGE_BODY_SIZE"]], (
        "Установленный MONLOAD.DLL расходится с bin/MonLoad", installed.memory_end, worker["IMAGE_MEM_END"])
    run = (ROOT / "bin/RUN.i80").read_bytes()
    assert decode(get_file(system, "DOS/RUN.COM")[1], "com").data == run, "Установленный RUN.COM расходится с bin/RUN"
    (report / "inputs.json").write_text(json.dumps({
        "systemSha256": hashlib.sha256(system).hexdigest(),
        "bootstrapSha256": hashlib.sha256(system[:256]).hexdigest(),
        "fixtureSha256": hashlib.sha256(disk.read_bytes()).hexdigest(),
        "monLoadSha256": hashlib.sha256(binary).hexdigest(),
        "runSha256": hashlib.sha256(run).hexdigest(),
    }, indent=2) + "\n", encoding="utf-8")
    results_file = report / "results.json"
    results_file.write_text("[]\n", encoding="utf-8")
    profiles = [
        (*profile, f"C:/DOS/{file}.MON", option)
        for profile, (file, option) in zip(PROFILES, (
            ("MONITOR2", "-MON"), ("RAMFOS", "-RF"), ("SP580", "-MON:SP580"),
        ))
    ]
    results = []
    with lease(port=args.port, disk=disk, system=args.system, artifact_root=report / "slots", hidden=args.hidden) as slot:
        machine = Bench(slot.url)
        assert (args.hidden or slot.hwnd) and slot.verify_owner()
        machine.call("emu_speed", factor=32)
        for profile in profiles + [("Monitor2", None, "monitor2_command", "H:/RAW.MON", "")]:
            name, adapter, shell, file, option = profile
            if args.profile and args.profile != (name if adapter else "raw"):
                continue
            for mode in range(3 if adapter else 1):
                result = check_case(machine, report, *profile, mode)
                results.append(result)
                print(f"{name} A={mode}: OK", flush=True)
                results_file.write_text(json.dumps(results, indent=2) + "\n", encoding="utf-8")
            if name == "Monitor2X":
                results.append(check_case(machine, report, *profile, 2, exclusive=True))
                print(f"{name} A=2 -EXCLUSIVE: OK", flush=True)
                # После загрузки игры вплоть до BFFFh тот же буфер принимает
                # монитор с H: и посылает его порциями в MAIN с C000h.
                for mode in (0, 2):
                    results.append(check_case(machine, report, name, adapter, shell,
                                              "H:/ADAPT.MON", "-MON:H:/ADAPT.MON", mode))
                    print(f"{name} H:/ADAPT.MON A={mode}: OK", flush=True)
                results_file.write_text(json.dumps(results, indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
