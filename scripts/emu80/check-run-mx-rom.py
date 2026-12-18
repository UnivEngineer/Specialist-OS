"""Проверка прямого запуска мониторов из системного ПЗУ исходного MX."""

import argparse
import hashlib
import json
from pathlib import Path
import runpy
import struct

from mcp_pool import ROOT, lease

suite = runpy.run_path(str(Path(__file__).with_name("check-run-monitor-adapters.py")))
get_file = runpy.run_path(str(Path(__file__).with_name("check-copy.py")))["get_file"]
Bench = suite["Bench"]
layout = suite["layout"]
stop_and_match = suite["stop_and_match"]

MONITORS = (
    ("MONITOR2", "Monitor2X"),
    ("RAMFOS", "RamfosX"),
    ("SP580", "SP580"),
)
KEYS = {" ": "space", ":": "colon", "/": "slash", ".": "period", "-": "minus"}
LOAD = 0xC000
NO_BOOT_MEDIA_HALT = 0xC038
COMPACT_NO_BOOT_MEDIA_HALT = 0xC035


def fixtures(rom):
    """Сверить файлы на C: и найти их физические диапазоны."""
    sector, cluster_sectors, reserved, fats, entries = struct.unpack_from("<HBHBH", rom, 11)
    fat_sectors, = struct.unpack_from("<H", rom, 22)
    data_lba = reserved + fats * fat_sectors + (entries * 32 + sector - 1) // sector
    for name, build in MONITORS:
        path = f"DOS/{name}.MON"
        directory, data = get_file(rom, path)
        raw = (ROOT / "bin" / f"{build}.mon").read_bytes()
        cluster, = struct.unpack_from("<H", directory, 26)
        offset = (data_lba + (cluster - 2) * cluster_sectors) * sector
        assert rom[offset:offset + len(data)] == data, (path, offset)
        assert data[-8:-5] == b"MXM" and data[-3] == 0xc3, path
        yield path, offset, data, raw


def boot_nc(machine, folder, halt_address=NO_BOOT_MEDIA_HALT):
    nc = layout("NC")
    loop = nc["mainLoop"]
    nc_body = (ROOT / "bin/NC.i80").read_bytes()
    for retries in range(2):
        # MCP читает область портов при установке BP. Подключаем BP перед Reset,
        # пока контроллер не начал новое чтение дискеты.
        machine.call("debug_break")
        machine.stop_at(loop)
        machine.call("bp_set", addr=halt_address, type="exec")
        machine.call("emu_reset")
        for _ in range(60):
            state = machine.call("cpu_state")
            pc = state["registers"]["pc"]["dec"]
            if state["breaked"] and pc == loop:
                if machine.read(loop, 16) == nc_body[loop:loop + 16]:
                    return nc, retries
                machine.call("debug_step", mode="into")
            if pc == halt_address and state["instruction"] == "HLT":
                break
            machine.call("emu_run_for", ms=500)
        else:
            raise AssertionError(("Не загружен NC", state))
        if retries == 0:
            machine.screenshot(folder / "boot-retry.png")
    raise AssertionError(("Загрузчик остановился после повторного Reset", state))


def enter_dispatch(machine, folder, command, halt_address=NO_BOOT_MEDIA_HALT):
    nc, boot_retries = boot_nc(machine, folder, halt_address)
    machine.call("bp_clear")
    machine.call("emu_speed", factor=32)
    machine.call("emu_run_for", ms=750)
    machine.tap("esc")
    machine.call("emu_run_for", ms=250)
    poll = nc["mainLoop"]
    suite["prepare_keyboard"](machine, nc["vars.cmdLine"], poll, (ROOT / "bin/NC.i80").read_bytes()[poll:poll+12])
    for char in command:
        machine.tap(KEYS.get(char, char.lower()))
    machine.screenshot(folder / "command.png")
    assert machine.read(nc["vars.cmdLine"], len(command)).upper() == command.upper().encode(), command

    dispatch = layout("banked/KERNEL")["keExternalRouted"]
    machine.stop_at(dispatch)
    # Дисковод при холодном старте и чтении RUN работает на обычной скорости.
    machine.call("emu_speed", factor=1)
    machine.tap("enter")
    machine.until(dispatch)
    return boot_retries


def check_launch(machine, folder, rom, path, offset, monitor, raw):
    command = f"A:/DOS/RUN.COM C:/{path}"
    boot_retries = enter_dispatch(machine, folder, command)
    run = layout("RUN")
    run_body = (ROOT / "bin/RUN.i80").read_bytes()
    launch = run["adapterLaunch"]
    worker = layout("MonLoad")
    worker_body = (ROOT / "bin/MonLoad.i80").read_bytes()
    stub = worker_body[worker["monRomWindowImage"]:worker["monRomWindowEnd"]]
    copy_entry = int.from_bytes(stub[-2:], "little")
    regs = stop_and_match(machine, copy_entry, copy_entry, rom[copy_entry:copy_entry + 16])
    copy = {key: regs[key]["dec"] for key in ("af", "bc", "hl")}
    assert copy["af"] >> 8 == 0 and copy["hl"] == offset and copy["bc"] == len(monitor), regs
    assert machine.read(worker["BANK_WINDOW"], len(stub)) == stub, "Ожидался прямой перенос из ПЗУ"
    assert machine.read(offset, len(monitor)) == monitor, path
    sector = layout("mx/rom-sector")
    copy_loop = sector["bootMonStageCopy"]
    loop_bytes = rom[copy_loop:copy_loop + 16]
    regs = stop_and_match(machine, copy_loop, copy_loop, loop_bytes)
    if regs["de"]["dec"] == sector["BOOT_MON_COPY"]:
        # Первый вызов готовит выход из ПЗУ в верхней памяти.
        return_pc = int.from_bytes(machine.read(regs["sp"]["dec"], 2), "little")
        stop_and_match(machine, return_pc, return_pc, rom[return_pc:return_pc + 16])
        regs = stop_and_match(machine, copy_loop, copy_loop, loop_bytes)
    assert regs["hl"]["dec"] == offset and regs["bc"]["dec"] == len(monitor), regs
    assert regs["de"]["dec"] == LOAD, regs
    footer = LOAD + len(monitor) - 3
    regs = stop_and_match(machine, footer, LOAD, monitor[:32])
    assert regs["af"]["dec"] >> 8 == 0, regs
    assert machine.read(LOAD, len(monitor)) == monitor, path
    assert machine.read(launch, 16) == run_body[launch:launch + 16], command
    machine.screenshot(folder / "footer.png")
    if monitor != raw:
        raw_entry = int.from_bytes(raw[-2:], "little")
        raw_regs = stop_and_match(machine, raw_entry, LOAD, raw[:32])
        assert raw_regs["af"]["dec"] >> 8 == 0, raw_regs
        assert machine.read(LOAD, len(raw)) == raw, path
    return {
        "command": command, "runAdapterEntry": launch, "profile": "MX",
        "bootRetries": boot_retries,
        "window": stub.hex(), "copyEntry": copy_entry, "sourceOffset": offset, "length": len(monitor),
        "copyRegisters": copy, "copyLoop": copy_loop,
        "footer": footer, "sha256": hashlib.sha256(monitor).hexdigest(),
        "unpackedLength": len(raw), "unpackedSha256": hashlib.sha256(raw).hexdigest(),
    }


def check_compact_launch(machine, folder):
    command = "A:/DOS/RUN.COM H:/MX/DIGGER.EXE -RF"
    boot_retries = enter_dispatch(machine, folder, command, COMPACT_NO_BOOT_MEDIA_HALT)
    monitor = (ROOT / "bin/RamfosX.mon").read_bytes()
    game = (ROOT / "assets/games/mx/DIGGER.I80").read_bytes()
    worker = layout("MonLoad")
    binary = (ROOT / "bin/MonLoad.i80").read_bytes()
    stub = binary[worker["monWindowImage"]:worker["monWindowEnd"]]
    footer = LOAD + len(monitor) - 3
    regs = stop_and_match(machine, footer, LOAD, monitor[:32])
    assert regs["af"]["dec"] >> 8 == 1, regs
    assert machine.read(LOAD, len(monitor)) == monitor, command
    assert machine.read(worker["BANK_WINDOW"], len(stub)) == stub, "Ожидался файловый перенос из DOS"
    stop_and_match(machine, 0, 0, game[:32])
    assert machine.read(0, len(game)) == game, command
    machine.call("bp_clear")
    machine.call("emu_run_for", ms=500)
    machine.screenshot(folder / "game.png")
    return {
        "command": command, "profile": "MX", "bootRetries": boot_retries, "source": "DOS",
        "footer": footer, "monitorSha256": hashlib.sha256(monitor).hexdigest(),
        "gameEntry": 0, "gameBytes": len(game), "gameSha256": hashlib.sha256(game).hexdigest(),
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--rom-kib", choices=(2, 32, 48), nargs="+", type=int, default=(32, 48))
    parser.add_argument("--floppy", type=Path, default=ROOT / "images/A-Floppy-720k-MX-System.img")
    parser.add_argument("--report", type=Path, default=ROOT / "docs/compat/run-mx-rom")
    parser.add_argument("--port", type=int)
    parser.add_argument("--hidden", action="store_true")
    args = parser.parse_args()
    results = []
    for size in args.rom_kib:
        if size == 2:
            rom_path = ROOT / "images/C-ROM-2k-MX-boot.bin"
            case = args.report / "2/DIGGER"
            case.mkdir(parents=True, exist_ok=True)
            with lease(mx_rom=rom_path, floppy=args.floppy, port=args.port,
                       artifact_root=case / "slots", hidden=args.hidden) as slot:
                assert (args.hidden or slot.hwnd) and slot.verify_owner()
                machine = Bench(slot.url)
                try:
                    result = check_compact_launch(machine, case)
                except (AssertionError, RuntimeError):
                    machine.screenshot(case / "failure.png")
                    raise
            results.append({"romKiB": size, **result})
            (args.report / "results.json").write_text(json.dumps(results, indent=2) + "\n", encoding="utf-8")
            print("MX 2 КиБ — H:/MX/DIGGER.EXE -RF, OK", flush=True)
            continue
        rom_path = ROOT / f"images/C-ROM-{size}k-MX-System.bin"
        rom = rom_path.read_bytes()
        candidates = list(fixtures(rom))
        if size == 48:
            assert all(data == raw for _, _, data, raw in candidates)
            assert any(offset >= 0x8000 for _, offset, _, _ in candidates)
            assert any(offset < 0x8000 < offset + len(data) for _, offset, data, _ in candidates)
        else:
            assert all(len(data) < len(raw) for _, _, data, raw in candidates)
        folder = args.report / str(size)
        for path, offset, data, raw in candidates:
            case = folder / Path(path).stem
            case.mkdir(parents=True, exist_ok=True)
            with lease(mx_rom=rom_path, floppy=args.floppy, port=args.port,
                       artifact_root=case / "slots", hidden=args.hidden) as slot:
                assert (args.hidden or slot.hwnd) and slot.verify_owner()
                machine = Bench(slot.url)
                try:
                    result = check_launch(machine, case, rom, path, offset, data, raw)
                except (AssertionError, RuntimeError):
                    machine.screenshot(case / "failure.png")
                    raise
                results.append({"romKiB": size, **result})
                (args.report / "results.json").write_text(json.dumps(results, indent=2) + "\n", encoding="utf-8")
                print(f"MX {size} КиБ — {path} {offset:04X}h, OK", flush=True)


if __name__ == "__main__":
    main()
