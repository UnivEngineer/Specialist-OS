"""Проверить RET и переходы игры в векторы ядра из NC, без аппаратного Reset после входа."""
import argparse
import json
from pathlib import Path
import runpy
import struct
import sys
import tempfile

from mcp_pool import ROOT, WorkerMachine

sys.path[:0] = [str(ROOT / "scripts/games"), str(ROOT / "scripts/images")]
from campaign_guest import Guest
from campaign_media import DISK, SYSTEM, sha, trial_disk
from executable import Image, encode


PROFILES = {
    "native": "",
    "mx": "-MX", "std": "-STD", "mxrf": "-MXRF",
    "mon": "-MON", "rf": "-RF", "sp580": "-MON:SP580",
    "mon-exclusive": "-MON -EXCLUSIVE", "rf-exclusive": "-RF -EXCLUSIVE",
    "sp580-exclusive": "-MON:SP580 -EXCLUSIVE", "rf-upper": "-RF",
    "mx-exclusive": "-MX -EXCLUSIVE", "std-exclusive": "-STD -EXCLUSIVE",
    "mxrf-exclusive": "-MXRF -EXCLUSIVE",
}


def probe(action):
    if action == "ret":
        return b"\xc9"
    # Игра меняет стек. Верхнее слово 0000h заведомо не является адресом возврата.
    prefix = bytes.fromhex("31 F0 77 21 00 00 E5")
    if action == "call":
        # После CALL и взятого условного CALL управление должно вернуться в игру.
        return prefix + bytes.fromhex("CD 00 C8 AF CC 00 C8 C3 00 C0")
    return prefix + b"\xc3" + struct.pack("<H", int(action, 16))


def run_case(machine, inputs, files, disk, out, name, action):
    out.mkdir(parents=True, exist_ok=True)
    entry = 0xd300 if name == "rf-upper" else 0x3000
    body = probe(action)
    packed = encode(Image(body, entry, entry, flags=4 if name == "native" else 0), "exe")
    media, marker = trial_disk(packed, "exe", inputs.games)
    disk.write_bytes(media)
    slot = machine.start(disk=disk, system=inputs.system, floppy=inputs.floppy)
    command = "C:/DOS/RUN.COM H:/PROBE.EXE " + PROFILES[name] if PROFILES[name] else "H:/PROBE.EXE"
    kernel = {"mon": "MONITOR2.MON", "sp580": "SP580.MON", "rf": "RAMFOS.MON"}.get(name.split("-")[0], "BIOS.SYS")
    result = dict(inputs.context, command=command, action=action, entry=entry, body=body.hex(),
                  bios_sha256=sha(files["DOS/BIOS.SYS"]), kernel=kernel, kernel_sha256=sha(files["DOS/" + kernel]))
    guest = Guest(slot, out, inputs.build, "NATIVE", files, result)
    try:
        assert guest.shell(reset=True), "Холодный старт не достиг NC"
        guest.line(result["command"], "command")
        guest.points(entry)
        guest.tap("enter")
        def loaded():
            return guest.read(entry, len(body)) == body
        if not (guest.regs()["pc"] == entry and loaded()):
            assert guest.loader_stop({entry: loaded}, 16000) == entry, "Нет входа в пробу"
        regs = guest.regs()
        result.update(entry_sp=regs["sp"], c000=guest.read(0xc000, 3).hex(), c800=guest.read(0xc800, 3).hex())
        if action == "ret":
            target = int.from_bytes(guest.read(regs["sp"], 2), "little")
            guest.exit_seen = "stack_return"
        else:
            last = entry + len(body) - 3
            assert guest.seek(last, 5000, lambda: guest.read(last, 3) == body[-3:]), "Не достигнут выход из пробы"
            target = int.from_bytes(body[-2:], "little")
            guest.exit_seen = f"vector_{target:04X}"
            if action == "call":
                result["after_calls_pc"] = last
                assert guest.regs()["sp"] == 0x77ee, "CALL C800h изменил стек вызывающей программы"
        guest.call("debug_step", mode="into")
        observed = guest.regs()
        assert observed["pc"] == target
        if action == "ret":
            assert observed["sp"] == (regs["sp"] + 2) & 0xffff
        result.update(exit_pc=target, exit_sp=observed["sp"])
        guest.recovery(marker, allow_reset=False)
        assert result["recovery"] == "game_exit" and result.get("control_file"), "Нет NC или чтения CHECK.TXT"
        assert all(b["sha256"] == b["expected_sha256"] for phase in result["integrity"].values() for b in phase)
    finally:
        (out / "result.json").write_text(json.dumps(result, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")


def run_almaz(machine, inputs, files, disk, out, source, profile):
    game = Image(source.read_bytes(), 0, 0, mode=1)
    assert game.data[0x3b:0x40] == bytes.fromhex("FE 1F CA 00 C8"), source
    original = encode(game, "exe")
    image, marker = trial_disk(original, "exe", inputs.games)
    disk.write_bytes(image)
    out.mkdir(parents=True, exist_ok=True)
    slot = machine.start(disk=disk, system=inputs.system, floppy=inputs.floppy)
    result = dict(inputs.context, bios_sha256=sha(files["DOS/BIOS.SYS"]), payload_sha256=sha(game.data))
    guest = Guest(slot, out, inputs.build, profile, files, result)
    record = dict(entry=game.entry, load=game.load, payload_bytes=len(game.data), payload_sha256=sha(game.data))
    command = f"RUN H:/PROBE.EXE -{profile}"
    try:
        guest.launch({"record": record, "route": {"kind": "exe"}}, original, command=command)
        assert guest.seek(0x0038, 32000), "Не достигнут опрос клавиатуры игры"
        guest.frame("before-clear")
        guest.points(0xc800)
        guest.call("kbd_send", keys=["clear"], action="press")
        try:
            assert guest.advance(10000) == 0xc800, "СТР не привела к C800h"
        finally:
            guest.call("kbd_send", keys=["clear"], action="release")
        regs = guest.regs()
        assert regs["af"] & 0x40 and regs["sp"] == 0x7fff, regs
        result.update(vector=guest.read(0xc800, 3).hex(), exit_sp=regs["sp"],
                      stack_word=guest.read(regs["sp"], 2).hex(), key="clear")
        guest.exit_seen = "vector_C800"
        guest.recovery(marker, allow_reset=False)
        assert result["recovery"] == "game_exit" and result.get("control_file"), command
        assert all(b["sha256"] == b["expected_sha256"] for phase in result["integrity"].values() for b in phase)
    finally:
        (out / "result.json").write_text(json.dumps(result, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    select = parser.add_mutually_exclusive_group()
    select.add_argument("--profiles", choices=PROFILES, nargs="+", default=list(PROFILES))
    select.add_argument("--almaz", action="store_true", help="проверить СТР у двух проектных вариантов Алмаза-2")
    parser.add_argument("--hidden", action="store_true")
    parser.add_argument("--report", type=Path, default=ROOT / "docs/compat/game-returns")
    args = parser.parse_args()
    inputs = argparse.Namespace(system=SYSTEM, games=(ROOT/"images/H-Flash-2M-Games-Extra.bin") if args.almaz else DISK,
                                floppy=ROOT/"images/A-Floppy-720k-Programs.img", build=ROOT/"bin", out=args.report)
    campaign = runpy.run_path(str(ROOT / "scripts/games/run-campaign.py"))
    files, context = campaign["build_context"](inputs)
    inputs.context = {key: context[key] for key in ("fixture", "system_sha256", "disk_seed_sha256")}
    machine = WorkerMachine(16, None, args.report / "slots", hidden=args.hidden)
    failures = []
    try:
        with tempfile.TemporaryDirectory() as tmp:
            if args.almaz:
                family = ROOT / "assets/games/families/almaz-2"
                for version, source in ((2, family/"patched/Almaz2-mxos-custom-palette.cpu"),
                                        (3, family/"repaired/Almaz2-mxos-repaired.bin")):
                    for profile in ("MX", "STD", "MXRF"):
                        case = f"almaz2-{version}-{profile.lower()}"
                        run_almaz(machine, inputs, files, Path(tmp) / "H.bin", args.report / case,
                                  source, profile)
                        print(case, "OK", flush=True)
                return
            for name in args.profiles:
                actions = ["ret", "c000", "c800"]
                if name in ("mx-exclusive", "std-exclusive", "mxrf-exclusive"):
                    actions.remove("ret")  # Вершину стека целиком получает игра.
                if name in ("rf", "rf-upper", "mxrf", "mx", "native"):
                    actions.append("call")
                for action in actions:
                    case = f"{name}-{action}"
                    try:
                        run_case(machine, inputs, files, Path(tmp) / "H.bin", args.report / case, name, action)
                        print(case, "OK", flush=True)
                    except (AssertionError, RuntimeError) as error:
                        print(case, repr(error), flush=True)
                        failures.append(case)
    finally:
        machine.close()
    if failures:
        sys.exit("Ошибки: " + ", ".join(failures))


if __name__ == "__main__":
    main()
