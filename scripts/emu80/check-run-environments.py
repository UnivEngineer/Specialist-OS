"""Проверить запуск через RUN из NC после F5 и возврат из резидентных и сменных сред."""
import argparse
import json
from pathlib import Path
import struct
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(ROOT / "scripts/games"), str(ROOT / "scripts/images"), str(ROOT / "scripts/emu80")]
from campaign_guest import Guest, game_monitor_image
from campaign_media import DISK, SYSTEM, read_tree, trial_disk
from executable import Image, decode, encode
from mcp_pool import WorkerMachine

OUT = ROOT / "docs/compat/run-environments"
ENTRY = 0x2000
# Приложение читает строку аргументов по DE и возвращается через RET.
BODY = bytes.fromhex("1A FE 58 C2 09 20 3E 01 C9 3E 00 C9") + bytes(range(256)) * 6


def trial(machine, files, disk, kind, option, profile, core, *, hardware=None, direct=False, monitor=""):
    name = (f"{core}-{hardware:02x}" + ("-override" if option else "") if hardware is not None
            else option.strip("-") or "default")
    if monitor:
        name += "-named"
    folder = OUT / name
    folder.mkdir(parents=True, exist_ok=True)
    observation = {}
    slot = machine.start(disk=disk, system=SYSTEM, floppy=ROOT / "images/A-Floppy-720k-Programs.img")
    guest = Guest(slot, folder, ROOT / "bin", "NATIVE", files, observation)
    assert guest.shell(reset=True), name
    if not core:
        # F5 с правой панели частного H: на C: прогревает FILEOPS, как в NC пользователя.
        right = guest.read(guest.nc["state.activePanel"], 1)[0]
        guest.points()
        guest.advance(500)
        if not right:
            guest.tap("tab")
        guest.tap("home")
        guest.tap("f5")
        guest.advance(500)
        guest.tap("enter")
        guest.advance(5000)
        assert guest.shell(), name
        copied, _ = read_tree((slot.media_dir / "system-flash.bin").read_bytes())
        source, _ = read_tree(disk.read_bytes())
        added = [path for path in copied if path.upper() not in files]
        assert len(added) == 1, (name, added)
        path, = added
        assert copied[path] == source[path], path
    command = ("" if direct else "C:/DOS/RUN.COM ") + "H:/PROBE." + kind
    if option:
        command += " " + option
    command += " X"
    guest.line(command, "command")
    run_code = decode(files["DOS/RUN.COM"], "com").data
    def in_run():
        return guest.read(0, 32) == run_code[:32]
    guest.points(0)
    guest.tap("enter")
    assert (guest.regs()["pc"] == 0 and in_run()) or guest.seek(0, 16000, in_run), command
    guest.points(ENTRY)
    def at_entry():
        return guest.read(ENTRY, len(BODY)) == BODY
    if not ((guest.regs()["pc"] == ENTRY and at_entry()) or guest.seek(ENTRY, 16000, at_entry)):
        guest.frame("entry-failed")
        raise AssertionError((command, guest.regs(), guest.read(ENTRY, len(BODY)).hex()))
    regs = guest.regs()
    args = guest.read(regs["de"], 2)
    assert args[:1].upper() == b"X" and args[1] in (0, 13), (command, args)
    if core:
        raw = game_monitor_image(ROOT / "bin", files["DOS/" + core])
        assert guest.read(0xc800, 0x36) == raw[0x800:0x836], command
        if hardware is not None:
            upper = guest.read(0xf800, 8)
            if hardware == 0x20:
                assert upper == b"\0\xff" * 4, (command, upper.hex())
            else:
                assert upper[0] == 0xc3, (command, upper.hex())
            observation["hardware"] = "STD" if hardware == 0x20 else "MX"
    else:
        assert guest.read(guest.bios["biosProfile"], 1)[0] == guest.bios[profile], command
        monitor = profile == "BIOS_PROFILE_MON2"
        top = 0x8eff if monitor else 0x8fff
        assert regs["sp"] == (guest.bios["MON2_STACK"] if monitor else guest.bios["STACK_ADDR"])-2
        # Вызвать публичные функции прямо со стеком запущенной программы.
        stub = 0x4000
        get_top = 0xc833 if monitor else 0xc830
        cursor = guest.bios["mon2_vars.cursorY" if monitor else "mx_cursorY"]
        pattern = bytes(range(256))*2
        if not monitor:
            guest.write(0x8e00, pattern)
        guest.write(cursor, bytes((8, 0)))
        code = b'\xcd'+struct.pack('<H',get_top)+bytes.fromhex('22 00 41 0e 41 cd 09 c8')
        guest.write(stub, code)
        guest.call("regs_set", pc=stub)
        guest.points(stub+len(code))
        assert guest.advance(3000) == stub+len(code)
        published, = struct.unpack('<H', guest.read(0x4100, 2))
        assert published == top, (command, hex(published))
        assert guest.read(cursor, 2)[1] > 0
        if not monitor:
            assert guest.read(0x8e00, len(pattern)) == pattern
        observation["memTop"] = hex(published)
        guest.call("regs_set", pc=ENTRY, de=regs["de"])
    guest.points()
    observation.update(command=command, entry=ENTRY, sp=regs["sp"], args=args.hex(), core=core,
                       profile=profile, named_monitor=monitor or None)
    guest.call("debug_step", mode="into")
    observation["return_path"] = "ret"
    observation["returned_shell"] = guest.shell()
    assert observation["returned_shell"], (command, guest.regs())
    (folder / "result.json").write_text(json.dumps(observation, ensure_ascii=False, indent=2), encoding="utf8")
    print(command, observation["returned_shell"], flush=True)


def main():
    global OUT
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--hidden", action="store_true")
    parser.add_argument("--report", type=Path, default=OUT)
    args = parser.parse_args()
    OUT = args.report
    files = {name.upper(): body for name, body in read_tree(SYSTEM.read_bytes())[0].items()}
    machine = WorkerMachine(16, None, OUT / "slots", hidden=args.hidden)
    try:
        with tempfile.TemporaryDirectory() as tmp:
            # Частный чистый H: с геометрией штатного диска. Все записи и файлы
            # испытания создаются здесь, независимо от заполненности игрового H:.
            empty = Path(tmp) / "seed.bin"
            seed = bytearray(DISK.read_bytes())
            sector = struct.unpack_from("<H", seed, 11)[0]
            fat = sector * struct.unpack_from("<H", seed, 14)[0]
            assert seed[16] == 1
            seed[fat+4:] = bytes(len(seed)-fat-4)
            root = fat + sector * struct.unpack_from("<H", seed, 22)[0]
            entries = struct.unpack_from("<H", seed, 17)[0]
            for index in range(entries):
                seed[root+32*index] = 0xe5
            empty.write_bytes(seed)
            for kind, option, profile, core in (("EXE", "", "BIOS_PROFILE_MXOS", None),
                    ("EXE", "-MXRF", "BIOS_PROFILE_RAMFOS", None), ("RKS", "-STD", "BIOS_PROFILE_MON2", None),
                    ("RKS", "-MON", None, "MONITOR2.MON"), ("RKS", "-RF", None, "RAMFOS.MON")):
                data = encode(Image(BODY, ENTRY, ENTRY), kind.lower())
                image, _ = trial_disk(data, kind, empty)
                disk = Path(tmp) / "H.bin"
                disk.write_bytes(image)
                trial(machine, files, disk, kind, option, profile, core)
            for core, mode, monitor in (("RAMFOS.MON", 4, ""), ("RAMFOS.MON", 3, "C:/DOS/RAMFOS.MON"),
                                        ("MONITOR2.MON", 3, ""),
                                        ("SP580.MON", 3, "C:/DOS/SP580.MON")):
                for hardware in (0x10, 0x20):
                    kind = "COM" if core == "SP580.MON" and hardware == 0x20 else "EXE"
                    data = encode(Image(BODY, ENTRY, ENTRY, flags=4, mode=mode,
                                        options=hardware, monitor=monitor), kind)
                    image, _ = trial_disk(data, kind, empty)
                    disk = Path(tmp) / "H.bin"
                    disk.write_bytes(image)
                    trial(machine, files, disk, kind, "", None, core,
                          hardware=hardware, direct=kind == "EXE", monitor=monitor)
            data = encode(Image(BODY, ENTRY, ENTRY, mode=3, options=0x20,
                                monitor="C:/DOS/MONITOR2.MON"), "exe")
            image, _ = trial_disk(data, "EXE", empty)
            disk.write_bytes(image)
            trial(machine, files, disk, "EXE", "-MON:C:/DOS/SP580.MON", None,
                  "SP580.MON", hardware=0x10)
            trial(machine, files, disk, "EXE", "-RF", None, "RAMFOS.MON", hardware=0x10)
            trial(machine, files, disk, "EXE", "-MX", "BIOS_PROFILE_MXOS", None)
    finally:
        machine.close()


if __name__ == "__main__":
    main()
