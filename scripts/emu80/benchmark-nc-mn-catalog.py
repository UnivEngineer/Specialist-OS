"""Замер DIR_OP_LIST и времени loadFiles в NC_MN через клавиатуру Emu80."""
import argparse
import hashlib
import json
from pathlib import Path
import runpy
import subprocess
from tempfile import TemporaryDirectory
from PIL import Image

picker = runpy.run_path(str(Path(__file__).with_name("check-file-picker.py")))
ROOT = picker["ROOT"]


def startup_image(system, target, artifact):
    image = system.read_bytes()
    files, _ = picker["read_tree"](image)
    original = files["AUTOEXEC.BAT"]
    lines = original.split(b"\r\n")
    for old, new in ((b"FONT.COM -P=MXOS", b"FONT 6x8/Rotate"),
                     (b"KEYMAP.COM QWERTY", b"KEYMAP.COM JCUKEN"),
                     (b"C:\\DOS\\NC.COM -AUTO", target)):
        assert lines.count(old) == 1 and len(new) <= len(old), (old, lines)
        lines[lines.index(old)] = new.ljust(len(old))
    assert image.count(original) == 1
    artifact.write_bytes(image.replace(original, b"\r\n".join(lines), 1))


def boot(g, build):
    g.main = picker["symbols"](build, "NC")
    g.main_code = (build / "NC.i80").read_bytes()
    pc = g.main["ncReadKey"]
    g.points(pc)
    g.call("emu_reset")
    assert ready(g), g.regs()


def memory(g):
    s = g.main
    return dict(mem_top=int.from_bytes(g.read(s["ncMemoryTop"], 2), "little"),
                pool=int.from_bytes(g.read(s["ncCatalogPoolSize"], 2), "little"),
                pool_start=s["FILE_CACHE_A"], image_bytes=len(g.main_code),
                descriptor_count=s["NC_CATALOG_SLOTS"])


def ready(g):
    s = g.main
    def main_input():
        return (g.read(g.k["bankPage"], 1) == b"\0" and
                g.read(0, 32) == g.main_code[:32] and
                g.read(s["vars.cmdLineEnd"], 2) == s["vars.cmdLine"].to_bytes(2, "little"))
    pc = s["ncReadKey"]
    return g.regs()["pc"] == pc and main_input() or g.seek(pc, 12000, main_input)


def measure(g, command):
    s = g.main
    g.line(command, "command")
    start = s["loadFiles"]
    g.points(start)
    g.tap("enter")
    if g.regs()["pc"] != start:
        assert g.advance(12000) == start, command
    assert g.read(g.k["bankPage"], 1) == b"\0"
    ticks = g.call("cpu_state")["cpu_ticks"]
    hit, listing = s["lf_Cached"], s["lf_ListFirstReady"]
    g.points(hit, listing)
    pc = g.advance(12000)
    assert pc in (hit, listing), (command, hex(pc))
    read = pc == listing
    if read:
        g.points(hit)
        assert g.advance(24000) == hit, command
    elapsed = g.call("cpu_state")["cpu_ticks"] - ticks
    panel = "B" if g.read(s["state.activePanel"], 1)[0] else "A"
    count = g.read(s[f"state.panel{panel}_filesCnt"], 1)[0]
    wait, warning = s["ncReadKey"], s["ncCatalogWarningKey"]
    g.points(wait, warning)
    if g.advance(12000) == warning:
        g.points(wait)
        g.tap("esc")
    assert ready(g), command
    return dict(command=command, listed=read, count=count, ticks=elapsed)


def run(system, build, out, workload):
    out.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(dir=out) as temp:
        image = Path(temp) / "C.bin"
        startup_image(system, b"C:\\DOS\\NC_MN.COM", image)
        disk = picker["DISK"]
        if workload != "games":
            disk = Path(temp) / "H.bin"
            picker["large_disk"](disk, count=220 if workload == "large" else 105,
                                 sibling_count=105 if workload == "siblings" else 0)
        with picker["lease"](size=16, artifact_root=out, system=image, disk=disk) as slot:
            g = picker["Guest"](slot, out, picker["BIN"], "MAIN", {}, {})
            boot(g, build)
            layout = memory(g)
            commands = {
                "games": ("CD H:/", "CD GAMES2", "CD MON2", "CD ..", "CD RAMFOS",
                          "CD ..", "CD MON2", "CD ..", "CD .."),
                "large": ("CD H:/", "CD MANY", "CD ..", "CD MANY", "CD .."),
                "siblings": ("CD H:/", "CD MANY", "CD ..", "CD MORE", "CD ..",
                             "CD MANY", "CD ..", "CD MORE"),
            }[workload]
            rows = []
            for command in commands:
                row = measure(g, command)
                print(row, flush=True)
                rows.append(row)
            return dict(layout, steps=rows)


def toolbar_variant(system, out, snapshots):
    out.mkdir(parents=True, exist_ok=True)
    subprocess.run([str(ROOT / "tasm/sjasmplus.exe"), "--i8080", f"--inc={picker['BIN']}",
                    f"-DNC_TOOLBAR_SNAPSHOTS={snapshots}", f"--raw={out/'NC.i80'}",
                    f"--sym={out/'NC.sym'}", "-Wno-rdlow", "NC.asm"],
                   cwd=ROOT / "source/nc", check=True)
    build = runpy.run_path(str(ROOT / "scripts/build/build-nc.py"))
    cpu = out / "NC.cpu"
    cpu.write_text(build["cpu_format"](0, flags=4, fields=build["cpu_fields"](out/"NC.sym")),
                   encoding="ascii")
    packed = build["exe"]["encode"](build["exe"]["decode"](cpu.read_bytes(), "cpu", path=cpu), "com")
    trial_disk = runpy.run_path(str(ROOT / "scripts/games/campaign_media.py"))["trial_disk"]
    with TemporaryDirectory(dir=out) as temp:
        disk = Path(temp) / "H.bin"
        disk.write_bytes(trial_disk(packed, "com")[0])
        image = Path(temp) / "C.bin"
        startup_image(system, b"H:/PROBE.COM", image)
        with picker["lease"](size=16, artifact_root=out, system=image, disk=disk) as slot:
            g = picker["Guest"](slot, out, picker["BIN"], "MAIN", {}, {})
            boot(g, out)
            layout = memory(g)
            times = dict(shift=[], normal=[])
            images = {}
            for step in range(10):
                pressed = step % 2 == 0
                name = "shift" if pressed else "normal"
                entry = g.main["drawToolbar"]
                g.points(entry)
                g.call("kbd_send", keys=["shift"], action="press" if pressed else "release")
                assert g.advance(4000) == entry, name
                start = g.call("cpu_state")["cpu_ticks"]
                return_pc = int.from_bytes(g.read(g.regs()["sp"], 2), "little")
                g.points(return_pc)
                assert g.advance(4000) == return_pc, name
                times[name].append(g.call("cpu_state")["cpu_ticks"] - start)
                g.frame(f"toolbar-{step}")
                with Image.open(out / f"toolbar-{step}.png") as frame:
                    digest = hashlib.sha256(frame.convert("RGB").crop((0, 247, 384, 256)).tobytes()).hexdigest()
                assert images.setdefault(name, digest) == digest, name
            if snapshots == 1:
                check_toolbar_overlay(g)
            print(snapshots, times, layout, flush=True)
            return dict(layout, ticks=times, bitmaps=images)


def check_toolbar_overlay(g):
    s = g.main
    valid = s["ncToolbarValid"]
    address = s["NC_DIALOG_PIXELS"]
    size = s["FILE_CACHE_A"] - address
    assert g.read(valid, 1) == bytes([1])
    g.points(s["but_F7"])
    assert g.key("f7", duration=300, settle=8000) == s["but_F7"]
    g.points(s["ncDialogOpenDone"])
    assert g.advance(4000) == s["ncDialogOpenDone"]
    assert g.read(s["ncDialogActive"], 1) == bytes([1])
    assert g.read(valid, 1) == bytes(1)
    background = g.read(address, size)
    for action in ("press", "release"):
        g.points(s["drawToolbar"])
        g.call("kbd_send", keys=["shift"], action=action)
        assert g.advance(4000) == s["drawToolbar"]
        return_pc = int.from_bytes(g.read(g.regs()["sp"], 2), "little")
        g.points(return_pc)
        assert g.advance(4000) == return_pc
        assert g.read(valid, 1) == bytes(1)
        assert g.read(address, size) == background
    g.points(s["ncReadKey"])
    g.tap("esc")
    assert ready(g)
    assert g.read(s["ncDialogActive"], 1) == bytes(1)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--system", type=Path, default=picker["SYSTEM"])
    parser.add_argument("--build", type=Path, default=picker["BIN"])
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--toolbar", action="store_true")
    args = parser.parse_args()
    if args.toolbar:
        result = {n: toolbar_variant(args.system, args.out.resolve() / str(n), n) for n in (2, 1, 0)}
        assert result[0]["bitmaps"] == result[1]["bitmaps"] == result[2]["bitmaps"]
    else:
        result = {name: run(args.system, args.build, args.out / name, name)
                  for name in ("games", "large", "siblings")}
    (args.out / "results.json").write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
