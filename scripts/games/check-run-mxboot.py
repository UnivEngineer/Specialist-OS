"""Проверить неизменённый BARBAR через обычный RUN или -MXBOOT в видимом Emu80."""

import argparse
import json
from pathlib import Path
import runpy
import struct
from types import SimpleNamespace
import uuid

from campaign_media import DISK, ROOT, SYSTEM, read_tree, sha, trial_disk

runner = runpy.run_path(str(Path(__file__).with_name("run-campaign.py")))
from mcp_pool import WorkerMachine


GAME = "Games2/M2_D400/BARBAR.EXE"


def damage_last_byte(disk):
    """Повредить один байт тела на копии FAT16 с оригинальным заголовком."""
    entries = {}
    files, _ = read_tree(disk, entries)
    entry = entries[GAME]
    cluster = struct.unpack_from("<H", entry, 26)[0]
    sector = struct.unpack_from("<H", disk, 11)[0]
    reserved, copies, root_entries = struct.unpack_from("<HBH", disk, 14)
    sectors_per_fat = struct.unpack_from("<H", disk, 22)[0]
    fat = reserved * sector
    cluster_bytes = disk[13] * sector
    root_sectors = (root_entries * 32 + sector - 1) // sector
    data = (reserved + copies * sectors_per_fat + root_sectors) * sector
    skip, offset = divmod(len(files[GAME]) - 1, cluster_bytes)
    for _ in range(skip):
        cluster = struct.unpack_from("<H", disk, fat + 2 * cluster)[0]
    damaged = bytearray(disk)
    damaged[data + (cluster - 2) * cluster_bytes + offset] ^= 1
    modified = read_tree(damaged)[0][GAME]
    assert modified[:-1] == files[GAME][:-1] and modified[-1] == files[GAME][-1] ^ 1
    return damaged, modified


def check(args, files, context, body, packed, worker, folder, *, bad_sum):
    folder.mkdir(parents=True)
    disk, marker = trial_disk(packed, "exe", args.games, installed=GAME)
    if bad_sum:
        disk, packed = damage_last_byte(disk)
    command = f"run H:{GAME}" + ("" if args.ordinary else " -MXBOOT")
    path = folder / "H.bin"
    path.write_bytes(disk)
    result = dict(context=context, command=command, payload_sha256=sha(body),
                  container_sha256=sha(packed),
                  disk_sha256=sha(disk))
    try:
        slot = worker.start(disk=path, system=args.system, floppy=args.floppy)
        guest = runner["Guest"](slot, folder, args.build, "MXOS", files, result)
        result["cold_shell"] = guest.shell(reset=True)
        assert result["cold_shell"], "Холодный старт не дошёл до NC"
        guest.line(command, "command")
        start = guest.run_syms["start"]
        guest.points(start)
        guest.tap("enter")
        run_body = (args.build / "RUN.i80").read_bytes()

        def in_run():
            return guest.read(0, 32) == run_body[:32]

        assert (guest.regs()["pc"] == start and in_run()) or guest.seek(start, check=in_run)
        guest.snapshot_mx_vectors()
        syms = guest.run_syms
        if args.ordinary:
            stage = syms["RUN_LOAD_STAGE"]
            signature = run_body[syms["loadStage"]:syms["loadStage"] + 10]
            assert guest.seek(stage, 12000, lambda: guest.read(stage, len(signature)) == signature)
            result["resident_pc"] = stage
            checksum = stage + syms["loadStageChecksum"] - syms["loadStage"]
            assert guest.seek(checksum, 12000), guest.regs()
            assert guest.read(0, len(body)) == packed[-len(body):]
            result["checksum_registers"] = guest.regs()
            commit_reset = stage + syms["loadStageError"] - syms["loadStage"]
            if not bad_sum:
                finish = syms["RUN_RESIDENT_FINISH"]
                result["finish_code"] = guest.read(finish, syms["residentFinishEnd"]-finish).hex()
                assert guest.seek(finish, 2000), guest.regs()
                assert guest.seek(syms["residentEntry"], 2000), guest.regs()
        else:
            commit_reset = syms["mxBootCommitReset"]

        def exact_entry():
            return guest.read(0, len(body)) == body

        def checksum_rejection():
            return guest.read(commit_reset, 7) == bytes.fromhex("af32feffc30000")

        stop = guest.loader_stop({0: exact_entry, commit_reset: checksum_rejection}, 12000)
        assert stop == (commit_reset if bad_sum else 0), (stop, guest.regs())
        if bad_sum:
            result["loader"] = "rejected_body_checksum"
            result["loader_pc"] = stop
            guest.points()
            guest.call("debug_step", mode="into")
            result["reset_source"] = "loader_rom_jump"
        else:
            result["loader"] = "entry_and_payload_verified"
            result["entry"] = guest.regs()
            result["actual_payload_sha256"] = sha(guest.read(0, len(body)))
            if args.ordinary:
                assert result["entry"]["sp"] == syms["RUN_FILE_SP"], result["entry"]
            else:
                assert result["entry"]["sp"] == guest.run_syms["MX_BOOT_STACK"]
            assert guest.seek(0x7F72, 60000), "BARBAR не дошёл до меню"
            before = sha(guest.read(0x9000, 0x3000))
            guest.frame("menu")
            guest.points()
            guest.key("0", duration=350, settle=8000)
            after = sha(guest.read(0x9000, 0x3000))
            guest.frame("demo")
            assert before != after, "Растр не изменился после запуска демонстрации"
            assert all(result["frames"][name]["colors"] > 1 for name in ("menu", "demo"))
            result["raster_sha256"] = [before, after]
            result["reset_source"] = "hardware_reset"
        guest.recovery(marker)
        assert result.get("returned_shell"), "После Reset оболочка не ответила"
        assert result.get("control_file"), "Контрольный файл не прочитан после восстановления"
        assert result["recovery"] == ("game_exit" if bad_sum else "reset"), result["recovery"]
        if bad_sum:
            result["recovery"] = "rom_reset"
        differences = [address for name in ("recovered", "dos_after")
                       for span in result["integrity"][name] for address in span["differences"]]
        assert not differences, differences
        return result
    finally:
        runner["write"](folder / "result.json", result)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--system", type=Path, default=SYSTEM)
    parser.add_argument("--build", type=Path, default=ROOT / "bin")
    parser.add_argument("--games", type=Path, default=DISK)
    parser.add_argument("--ordinary", action="store_true", help="ввести RUN без ключей в NC")
    parser.add_argument("--hidden", "-hidden", action="store_true", help="запустить Emu80 без видимого окна")
    parser.add_argument("--floppy", type=Path, default=ROOT / "images/A-Floppy-720k-Programs.img")
    parser.add_argument("--out", type=Path, default=ROOT / "docs/compat/run-mxboot")
    parser.add_argument("--reference", type=Path, help="result.json архивной пробы BARBAR с клавишей 0")
    options = parser.parse_args()
    out = options.out.resolve() / ("attempt-" + uuid.uuid4().hex[:8])
    out.mkdir(parents=True)
    args = SimpleNamespace(out=out, system=options.system, build=options.build,
                           games=options.games, floppy=options.floppy, ordinary=options.ordinary)
    files, context = runner["build_context"](args)
    if files["DOS/RUN.COM"][32:] != (args.build / "RUN.i80").read_bytes():
        raise ValueError("RUN.COM в системном образе расходится с каталогом сборки")
    body = (ROOT / "assets/games/mx/barbar.i80").read_bytes()
    packed = read_tree(args.games.read_bytes())[0][GAME]
    worker = WorkerMachine(8, None, out / "slots", hidden=options.hidden)
    try:
        valid = check(args, files, context, body, packed, worker, out / "original", bad_sum=False)
        invalid = check(args, files, context, body, packed, worker, out / "bad-sum", bad_sum=True)
    finally:
        worker.close()
    summary = dict(original=valid["loader"], bad_sum=invalid["loader"],
                   reset_control_file=valid["control_file"], bad_sum_control_file=invalid["control_file"])
    if options.reference:
        reference = json.loads(options.reference.read_bytes())
        assert reference["outcome"] == "descriptor_verified"
        assert reference["actual_i80_sha256"] == valid["actual_payload_sha256"]
        assert [event.get("key") for event in reference["input"]] == [None, "0"]
        assert [event["raster_sha256"] for event in reference["input"]] == valid["raster_sha256"]
        summary["archive_raster_matches"] = True
    runner["write"](out / "summary.json", summary)
    print(out)


if __name__ == "__main__":
    main()
