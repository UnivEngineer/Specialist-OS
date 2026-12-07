"""Проверить обычный RUN с телом до BFFFh на MMX и на исходном MX с одним банком DOS."""
import argparse
import hashlib
import json
from pathlib import Path
import runpy
import struct

from mcp_pool import ROOT, lease


suite = runpy.run_path(str(Path(__file__).with_name("check-run-monitor-adapters.py")))
original = runpy.run_path(str(Path(__file__).with_name("check-run-mx-rom.py")))
media_tools = runpy.run_path(str(ROOT / "scripts/games/campaign_media.py"))


def mx_floppy(folder):
    """Добавить BARBAR в свободные кластеры копии системной дискеты FAT12."""
    data = bytearray((ROOT / "images/A-Floppy-720k-MX-System.img").read_bytes())
    read_tree = runpy.run_path(str(ROOT / "scripts/tests/check-nested-image.py"))["read_tree"]
    files = read_tree(data, fat12=True)[0]
    packed = original["get_file"](suite["DISK"].read_bytes(), "Games2/M2_D400/BARBAR.EXE")[1]
    sector, spc, reserved, copies, entries = struct.unpack_from("<HBHBH", data, 11)
    size = spc * sector
    fat = reserved * sector
    fat_size = sector * struct.unpack_from("<H", data, 22)[0]
    root = fat + copies * fat_size
    start = root + ((32 * entries + sector - 1) // sector) * sector
    slot = next(i for i in range(root, root + 32 * entries, 32) if data[i] in (0, 0xe5))
    count = (len(packed) + size - 1) // size
    chain = []
    for cluster in range(2, 2 + (len(data) - start) // size):
        offset = cluster * 3 // 2
        shift = 4 if cluster & 1 else 0
        if (struct.unpack_from("<H", data, fat + offset)[0] >> shift) & 0xfff == 0:
            chain.append(cluster)
            if len(chain) == count:
                break
    assert len(chain) == count and "BARBAR.EXE" not in files
    for i, (cluster, following) in enumerate(zip(chain, chain[1:] + [0xfff])):
        shift = 4 if cluster & 1 else 0
        for copy in range(copies):
            offset = fat + copy * fat_size + cluster * 3 // 2
            pair = struct.unpack_from("<H", data, offset)[0]
            struct.pack_into("<H", data, offset, (pair & ~(0xfff << shift)) | following << shift)
        at = start + (cluster-2)*size
        data[at:at+size] = packed[i*size:(i+1)*size].ljust(size, b"\0")
    data[slot:slot+32] = b"BARBAR  EXE" + bytes(21)
    struct.pack_into("<HI", data, slot+26, chain[0], len(packed))
    assert read_tree(data, fat12=True)[0] == files | {"BARBAR.EXE": packed}
    path = folder / "A.img"
    path.write_bytes(data)
    return path


def check(machine, case, system, target, symbols):
    profile, filename = target
    small = filename == "SMALL"
    body = suite["SMALL"] if small else suite["FULL"]
    load = suite["SMALL_LOAD"] if small else 0
    if system == "MX":
        body = (ROOT / "assets/games/mx/barbar.i80").read_bytes()
        command = "A:/DOS/RUN.COM A:/BARBAR.EXE CHECK ONE"
        original["enter_dispatch"](machine, case, command, original["COMPACT_NO_BOOT_MEDIA_HALT"])
    else:
        game = "C:/PROBE.RKS" if filename == "PROBE" else f"H:/{filename}.RKS"
        command = f"C:/DOS/RUN.COM {game} -{profile} CHECK ONE"
        suite["enter_command"](machine, command, case, "run")
        machine.stop_at(symbols["RUN_LOAD_STAGE"])
        machine.tap("enter")
    stage = symbols["RUN_LOAD_STAGE"]
    offset = symbols["loadStage"]
    run = (ROOT / "bin/RUN.i80").read_bytes()
    suite["stop_and_match"](machine, stage, stage, run[offset:offset+10])
    regs = suite["stop_and_match"](machine, load, load, body[:32])
    assert machine.read(load, len(body)) == body, (command, "тело игры")
    args = regs["de"]["dec"]
    assert args == symbols["MAIN_COMMAND_ADDR"] and machine.read(args, 10).upper() == b"CHECK ONE\0", command
    stack = regs["sp"]["dec"]
    if small:
        assert machine.read(stack, 2) == b"\x00\xc0", command
    else:
        assert stack >= 0xc000 and (stack < 0xf000 or profile == "MX"), (command, hex(stack))
    return dict(command=command, machine=system, entry=load, stack=stack, argumentAddress=args,
                stage=stage, verifiedBytes=len(body), sha256=hashlib.sha256(body).hexdigest())


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--machine", choices=("MMX", "MX"), nargs="+", default=("MMX", "MX"))
    parser.add_argument("--hidden", "-hidden", action="store_true", help="запустить Emu80 без видимого окна")
    parser.add_argument("--out", type=Path, default=ROOT / "docs/compat/run-resident")
    args = parser.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    fixture = args.out / "H.bin"
    system = args.out / "C.bin"
    if "MMX" in args.machine:
        suite["build_fixture"](fixture)
        full = media_tools["read_tree"](fixture.read_bytes())[0]["FULL.RKS"]
        disk, _ = media_tools["trial_disk"](full, "rks", suite["SYSTEM"])
        system.write_bytes(disk)
    rows = []
    for model in args.machine:
        media = (dict(mx_rom=ROOT / "images/C-ROM-2k-MX-boot.bin", floppy=mx_floppy(args.out))
                 if model == "MX" else dict(disk=fixture, system=system))
        cases = [("MX", "BARBAR")] if model == "MX" else [
            ("MX", "SMALL"), ("STD", "SMALL"), ("MX", "FULL"), ("STD", "FULL"), ("MX", "PROBE")]
        with lease(artifact_root=args.out / "slots", hidden=args.hidden, **media) as slot:
            assert slot.verify_owner() and (args.hidden or slot.hwnd)
            machine = suite["Bench"](slot.url)
            for target in cases:
                machine.call("emu_speed", factor=32 if model == "MMX" else 1)
                case = args.out / "-".join((model, *target))
                case.mkdir(exist_ok=True)
                rows.append(check(machine, case, model, target, suite["layout"]("RUN")))
                (args.out / "results.json").write_text(json.dumps(rows, indent=2) + "\n", encoding="utf-8")
                print(rows[-1]["command"], model, "OK", flush=True)


if __name__ == "__main__":
    main()
