"""Check the MKEXE wizard through NC and verify committed files on the test H:."""
import argparse
import json
from pathlib import Path
import struct
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(ROOT / "scripts/games"), str(ROOT / "scripts/images")]
from campaign_guest import Guest, symbols
from campaign_media import DISK, SYSTEM, read_tree, trial_disk
from executable import decode
from mcp_pool import WorkerMachine

OUT = ROOT / "docs/compat/mkexe-wizard"
SOURCE = b"1200\r\n1201\r\nSP580.MON\r\n"


def rename_root(image, previous, new):
    sector = struct.unpack_from("<H", image, 11)[0]
    reserved = struct.unpack_from("<H", image, 14)[0]
    sectors_per_fat = struct.unpack_from("<H", image, 22)[0]
    root = (reserved + image[16] * sectors_per_fat) * sector
    end = root + 32 * struct.unpack_from("<H", image, 17)[0]
    for offset in range(root, end, 32):
        if image[offset:offset + 11] == previous:
            image[offset:offset + 11] = new
            return
    raise AssertionError(f"Missing root entry {previous!r}")


def make_disk(path):
    """Создать пустой тестовый H: с геометрией MMX и местом под временные имена."""
    template = DISK.read_bytes()
    sector = struct.unpack_from("<H", template, 11)[0]
    reserved = struct.unpack_from("<H", template, 14)[0]
    fat_size = struct.unpack_from("<H", template, 22)[0]
    blank = bytearray(len(template))
    blank[:reserved * sector] = template[:reserved * sector]
    struct.pack_into("<H", blank, 17, 64)
    for copy in range(template[16]):
        start = (reserved + copy * fat_size) * sector
        blank[start:start + 4] = template[start:start + 4]
    path.write_bytes(blank)
    image, body = trial_disk(SOURCE, "cpu", path)
    rename_root(image, b"CHECK   TXT", b"PROBE   I80")
    path.write_bytes(image)
    image, _ = trial_disk(body, "bin", path)
    rename_root(image, b"PROBE   BIN", b"RAW     BIN")
    path.write_bytes(image)
    return body


def fill_free_clusters(image):
    """Моделируем заполненный том, оставляя исходные цепочки и каталог на месте."""
    full = bytearray(image)
    sector, spc = struct.unpack_from("<H", full, 11)[0], full[13]
    reserved = struct.unpack_from("<H", full, 14)[0]
    entries, sectors = struct.unpack_from("<HH", full, 17)
    fat_size = struct.unpack_from("<H", full, 22)[0]
    data = reserved + full[16] * fat_size + (entries * 32 + sector - 1) // sector
    for cluster in range(2, 2 + (sectors - data) // spc):
        if struct.unpack_from("<H", full, reserved * sector + cluster * 2)[0] == 0:
            for copy in range(full[16]):
                offset = (reserved + copy * fat_size) * sector + cluster * 2
                struct.pack_into("<H", full, offset, 0xFFF7)
    return full

def names(files):
    return {path.upper(): data for path, data in files.items()}


def capture(guest, name, sequence=()):
    for key in sequence:
        guest.key(key, 100, 350)
    guest.advance(350)
    guest.frame(name)


def begin(guest, command, name):
    assert guest.shell(), "NC did not reach keyboard input"
    guest.line(command, name)
    guest.key("enter", 100, 4000)
    guest.points()


def finish(guest, screenshot):
    assert guest.shell(), "MKEXE did not return to NC"
    guest.frame(screenshot)


def run(args, folder):
    fixture = {k.upper(): v for k, v in read_tree(args.system.read_bytes())[0].items()}
    assert fixture["DOS/MKEXE.COM"][32:] == (ROOT / "bin/MKEXE.i80").read_bytes(), "Rebuild C: for the current MKEXE"
    converter = symbols(ROOT / "bin", "MKEXE")
    restore = converter["exeRestoreEncoding"]
    machine = WorkerMachine(16, args.port, folder / "slots", hidden=args.hidden)
    report = {}
    try:
        with tempfile.TemporaryDirectory() as temporary:
            seed = Path(temporary) / "H.bin"
            body = make_disk(seed)
            slot = machine.start(disk=seed, system=args.system, floppy=ROOT / "images/A-Floppy-720k-Programs.img")
            guest = Guest(slot, folder, ROOT / "bin", "MX", fixture, report)
            begin(guest, "mkexe", "empty-command")
            capture(guest, "source-prompt")
            capture(guest, "source-cancelled", ["esc"])
            finish(guest, "source-cancel-nc")

            begin(guest, "mkexe h:/probe.cpu", "cpu-command")
            capture(guest, "choose-container")
            capture(guest, "load-prefill", ["1", "enter"])
            capture(guest, "entry-prefill", ["1", "3", "0", "0", "enter"])
            capture(guest, "choose-profile", ["1", "3", "0", "1", "enter"])
            capture(guest, "choose-core", ["4", "enter"])
            capture(guest, "choose-hardware", ["4", "enter"])
            capture(guest, "choose-memory", ["2", "enter"])
            capture(guest, "choose-type", ["y", "enter"])
            capture(guest, "choose-bss", ["enter"])
            capture(guest, "choose-policy", ["0", "enter"])
            capture(guest, "choose-begin", ["enter"])
            capture(guest, "choose-end", ["enter"])
            capture(guest, "choose-heap", ["enter"])
            capture(guest, "choose-stack", ["enter"])
            capture(guest, "choose-target", ["enter"])
            capture(guest, "choose-system", ["enter"])
            capture(guest, "save-new", ["1", "enter"])
            finish(guest, "new-nc")
            file_entries = {}
            disk = slot.media_dir / "flash-disk.bin"
            files = names(read_tree(disk.read_bytes(), file_entries)[0])
            assert files["PROBE.CPU"] == SOURCE and files["PROBE.I80"] == body, "Source pair changed"
            created = decode(files["PROBE.EXE"], "exe")
            assert (created.data, created.load, created.entry) == (body, 0x1300, 0x1301)
            assert (created.monitor, created.mode, created.options, created.bss) == ("SP580.MON", 3, 0x20, 0)
            attrs = names(file_entries)
            assert attrs["PROBE.EXE"][11] & 5 == 4, "System attribute was not set"

            begin(guest, "mkexe h:/probe.exe", "edit-command")
            capture(guest, "edit-target", ["1", "enter", "enter", "enter"])
            capture(guest, "edit-confirm", ["enter"])
            capture(guest, "edit-attrs", ["y"])
            guest.points(restore)
            guest.key("3", 100, 350)
            guest.key("enter", 100, 350)
            assert guest.regs()["pc"] == restore or guest.seek(restore, 16000)
            guest.frame("save-edited")
            assert guest.regs()["hl"] == 0, "In-place save returned an error"
            guest.points()
            finish(guest, "edit-nc")
            file_entries.clear()
            files = names(read_tree(disk.read_bytes(), file_entries)[0])
            assert decode(files["PROBE.EXE"], "exe") == created, "In-place editor changed retained metadata"
            assert names(file_entries)["PROBE.EXE"][11] & 5 == 5, "System and read-only were not set"

            begin(guest, "mkexe h:/probe.cpu h:/skip.com", "cancel-command")
            capture(guest, "cancel-target", ["2", "enter", "enter", "enter", "enter", "enter"])
            capture(guest, "cancelled", ["esc"])
            finish(guest, "cancel-nc")
            check = names(read_tree(disk.read_bytes())[0])
            assert check == files, "Escape changed a file"
            begin(guest, "mkexe h:/raw.bin", "raw-command")
            capture(guest, "raw-load", ["3", "enter"])
            capture(guest, "raw-empty-load", ["enter"])
            capture(guest, "raw-entry", ["0", "enter"])
            capture(guest, "raw-rks-invalid", ["1", "enter"])
            finish(guest, "invalid-nc")
            assert names(read_tree(disk.read_bytes())[0]) == files, "RKS with differing entry was written"

            begin(guest, "mkexe h:/raw.bin", "rks-command")
            capture(guest, "rks-load", ["3", "enter"])
            capture(guest, "rks-entry", ["0", "enter"])
            capture(guest, "rks-target", ["0", "enter"])
            capture(guest, "rks-attrs", ["enter"])
            capture(guest, "rks-saved", ["enter"])
            finish(guest, "rks-nc")
            final = names(read_tree(disk.read_bytes())[0])
            rks = decode(final["RAW.RKS"], "rks")
            assert (rks.data, rks.load, rks.entry) == (body, 0, 0)
            assert final["RAW.BIN"] == body
            begin(guest, "mkexe h:/raw.rks h:/probe.exe -mon:c:/dos/sp580.mon -hw:mx -y", "batch-core")
            finish(guest, "batch-core-nc")
            file_entries.clear()
            contents = names(read_tree(disk.read_bytes(), file_entries)[0])
            custom = decode(contents["PROBE.EXE"], "exe")
            assert (custom.monitor.upper(), custom.options, custom.data) == ("C:/DOS/SP580.MON", 0x10, body)
            assert names(file_entries)["PROBE.EXE"][11] & 5 == 5
            begin(guest, "mkexe h:/probe.exe h:/probe.exe -mode:mxrf -cache:1 -y", "batch-resident")
            finish(guest, "batch-resident-nc")
            baseline = names(read_tree(disk.read_bytes())[0])
            resident = decode(baseline["PROBE.EXE"], "exe")
            assert (resident.mode, resident.options, resident.monitor, resident.data) == (5, 1, "", body)
            for choice, mode in (("2", 5), ("3", 2)):
                stem = "resident-" + choice
                begin(guest, "mkexe h:/probe.exe h:/mode.com", stem + "-command")
                capture(guest, stem + "-target", ["2", "enter", choice, "enter", "enter", "enter"])
                if choice == "3":
                    capture(guest, stem + "-replace", ["y"])
                capture(guest, stem + "-saved", ["enter"])
                finish(guest, stem + "-nc")
                baseline = names(read_tree(disk.read_bytes())[0])
                profile = decode(baseline["MODE.COM"], "com")
                assert (profile.mode, profile.monitor, profile.options, profile.data) == (mode, "", 1, body)
            begin(guest, "b:", "select-working-drive")
            finish(guest, "working-drive-nc")
            begin(guest, "mkexe h:/raw.rks local.exe -y", "relative-target")
            finish(guest, "relative-nc")
            begin(guest, "mkexe b:/local.exe h:/verify.exe -y", "relative-readback")
            finish(guest, "readback-nc")
            baseline = names(read_tree(disk.read_bytes())[0])
            assert decode(baseline["VERIFY.EXE"], "exe").data == body and "LOCAL.EXE" not in baseline
            seed.write_bytes(fill_free_clusters(disk.read_bytes()))
            slot = machine.start(disk=seed, system=args.system, floppy=ROOT / "images/A-Floppy-720k-Programs.img")
            guest = Guest(slot, folder, ROOT / "bin", "MX", fixture, report)
            assert guest.shell()
            guest.line("mkexe h:/probe.exe h:/probe.cpu -y", "full-disk-command")
            guest.points(restore)
            guest.key("enter", 100, 4000)
            assert guest.regs()["pc"] == restore or guest.seek(restore, 16000)
            assert guest.regs()["hl"] == 1
            assert guest.read(converter["work.txn.error"], 1)[0] == converter["DOS_ERR_FULL"]
            guest.frame("full-disk-error")
            finish(guest, "full-disk-nc")
            assert names(read_tree((slot.media_dir / "flash-disk.bin").read_bytes())[0]) == baseline
            report.update(payload=body.hex(), load=created.load, entry=created.entry, monitor=created.monitor,
                          image_options=created.options, bss=created.bss, attributes=5, cancelled=True,
                          full_disk_preserved_pair=True, resident_mxrf=resident.mode)
    finally:
        machine.close()
        (folder / "result.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--system", type=Path, default=SYSTEM)
    parser.add_argument("--port", type=int)
    parser.add_argument("--out", type=Path, default=OUT)
    parser.add_argument("--hidden", action="store_true")
    args = parser.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    run(args, args.out)


if __name__ == "__main__":
    main()
