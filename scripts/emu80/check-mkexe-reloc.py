"""Check MKEXE v3 conversions from NC on isolated media."""
import argparse
from dataclasses import replace
import json
from pathlib import Path
import struct
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(ROOT / "scripts/games"), str(ROOT / "scripts/images")]
from campaign_guest import Guest
from campaign_media import DISK, SYSTEM, read_tree, sha, trial_disk
from executable import Image, decode, encode, relocated_body
from mcp_pool import WorkerMachine

OUT = ROOT / "docs/compat/mkexe-reloc"


def add_image(path, base, content, extension, stem, marker):
    image, _ = trial_disk(content, extension, base)
    sector = struct.unpack_from("<H", image, 11)[0]
    reserved = struct.unpack_from("<H", image, 14)[0]
    sectors_per_fat = struct.unpack_from("<H", image, 22)[0]
    root = (reserved + image[16] * sectors_per_fat) * sector
    end = root + 32 * struct.unpack_from("<H", image, 17)[0]
    staged = b"PROBE   " + extension.upper().encode()
    for offset in range(root, end, 32):
        name = image[offset:offset + 11]
        if name == staged:
            image[offset:offset + 8] = stem.encode().ljust(8)
        elif name == b"CHECK   TXT":
            image[offset:offset + 8] = marker.encode().ljust(8)
    path.write_bytes(image)
    return bytes(image)


def grow_test_root(path):
    image = bytearray(path.read_bytes())
    word = lambda offset: struct.unpack_from("<H", image, offset)[0]
    sector = word(11)
    entries = word(17)
    fat = word(14) * sector
    data = fat + image[16] * word(22) * sector + entries * 32
    cluster_size = sector * image[13]
    new_data = data + sector
    last_new_cluster = 2 + (len(image) - new_data) // cluster_size
    end = 2 + (len(image) - data) // cluster_size
    assert all(word(fat + cluster * 2) == 0 for cluster in range(last_new_cluster, end))
    previous = read_tree(image)
    image[new_data:] = image[data:-sector]
    image[data:new_data] = bytes(sector)
    struct.pack_into("<H", image, 17, entries + sector // 32)
    assert read_tree(image) == previous
    path.write_bytes(image)


def invoke(guest, command, name):
    assert guest.shell(), f"NC keyboard input absent before {name}"
    guest.line(command, name + "-command")
    guest.key("enter", 100, 4000)
    guest.points()
    guest.frame(name + "-output")
    assert guest.shell(), f"MKEXE did not return after {name}"


def uppercase(entries):
    return {key.upper(): value for key, value in entries.items()}


def flatten_in_wizard(guest, source, target, option):
    assert guest.shell(), "NC keyboard input absent before wizard"
    guest.line(f"c:/wizrel.com h:/{source} h:/{target}", target + "-command")
    guest.key("enter", 100, 5500)
    guest.key(option, 100, 450)
    guest.key("enter", 100, 600)
    if option in ("1", "2"):
        guest.key("enter", 100, 650)     # Keep BIOS profile.
    if option != "3":
        guest.key("enter", 100, 650)     # Keep memory settings.
    guest.frame(target + "-base")
    for key in ("2", "0", "0", "0", "enter"):
        guest.key(key, 100, 450)
    guest.advance(600)
    guest.frame(target + "-target")
    guest.key("enter", 100, 1000)
    guest.frame(target + "-attributes")
    guest.key("enter", 100, 4000)
    assert guest.shell(), "MKEXE wizard did not return to NC"


def run(args):
    build = ROOT / "bin"
    folder = args.out
    folder.mkdir(parents=True, exist_ok=True)
    metadata = build / "MKEXE.cpu"
    mkexe = decode(metadata.read_bytes(), "cpu", path=metadata)
    guest = None
    report = {}
    slot_manager = WorkerMachine(16, args.port, folder / "slots", hidden=True)
    try:
        with tempfile.TemporaryDirectory() as temporary:
            seed = Path(temporary)
            system = seed / "C.bin"
            h = seed / "H.bin"
            fixture = add_image(system, args.system, encode(mkexe, "com"), "com", "WIZREL", "MKEXECHK")
            word = Image(bytes(range(256)) * 5, load=2, entry=2, bss=0, memory_begin=0, memory_end=0x502,
                         policy=2, api=2, reloc_kind=0, relocations=(*range(0, 200, 2), 1023, 1278))
            high = Image(bytes(range(256)) * 2, load=4, entry=4, flags=1, bss=0, memory_begin=0,
                         memory_end=0x204, policy=2, api=2, reloc_kind=1, align_log2=8, relocations=(0, 255, 511))
            word_blob = encode(word, "dll")
            distinct = replace(word, entry=5, bss=7, memory_end=0x520, min_heap=5, stack=0x80)
            high_blob = encode(high, "exe")
            damage = bytearray(word_blob)
            damage[-1] ^= 1
            add_image(h, DISK, word_blob, "dll", "WORD", "WORDCHK")
            add_image(h, h, high_blob, "exe", "HIGH", "HIGHCHK")
            add_image(h, h, damage, "dll", "BAD", "BADCHK")
            add_image(h, h, encode(distinct, "dll"), "dll", "ENTRY", "ENTRYCHK")
            grow_test_root(h)
            grow_test_root(h)
            slot = slot_manager.start(disk=h, system=system, floppy=ROOT / "images/A-Floppy-720k-Programs.img")
            guest = Guest(slot, folder, build, "MX", uppercase(read_tree(fixture)[0]), report)
            disk = slot.media_dir / "flash-disk.bin"
            commands = {
                "preserve-dll": "h:/word.dll h:/copy.dll -y",
                "preserve-driver": "h:/high.exe h:/copy.com -y",
                "export-pair": "h:/word.dll h:/pair.cpu -y",
                "import-pair": "h:/pair.i80 h:/pair.dll -y",
                "expand-pair": "h:/pair.cpu h:/pair.rks -y",
                "expand-word": "h:/word.dll h:/word.rks -l=1234 -y",
                "expand-high": "h:/high.exe h:/high.rks -l=3400 -y",
                "reject-alignment": "h:/high.exe h:/bad1.rks -l=1234 -y",
                "reject-checksum": "h:/bad.dll h:/bad2.rks -l=1234 -y",
                "fixed-exe": "h:/entry.dll h:/fixed.exe -l=1240 -y",
                "fixed-com": "h:/entry.dll h:/fixed.com -l=1800 -e=1806 -begin=17f0 -end=1d40 -y",
                "fixed-fnt": "h:/entry.dll h:/fixed.fnt -l=2400 -y",
            }
            for name, operands in commands.items():
                invoke(guest, "c:/wizrel.com " + operands, name)
            flatten_in_wizard(guest, "word.dll", "wiz.rks", "3")
            flatten_in_wizard(guest, "entry.dll", "wiz.exe", "1")
            flatten_in_wizard(guest, "entry.dll", "wiz.com", "2")
            flatten_in_wizard(guest, "entry.dll", "wiz.fnt", "6")
            files = uppercase(read_tree(disk.read_bytes())[0])
            assert files["COPY.DLL"] == word_blob
            assert files["COPY.COM"] == high_blob
            assert files["PAIR.DLL"] == word_blob
            for name, image, base in (("WORD.RKS", word, 0x1234), ("HIGH.RKS", high, 0x3400),
                                      ("WIZ.RKS", word, 0x2000), ("PAIR.RKS", word, 0)):
                actual = decode(files[name], "rks")
                assert (actual.load, actual.entry, actual.data) == (
                    base + image.load, base + image.entry, relocated_body(image, base)), name
            assert "BAD1.RKS" not in files and "BAD2.RKS" not in files
            for name, base, entry, begin, end in (
                ("FIXED.EXE", 0x1240, 0x1245, 0x1240, 0x1760),
                ("FIXED.COM", 0x1800, 0x1806, 0x17F0, 0x1D40),
                ("FIXED.FNT", 0x2400, 0x2405, 0x2400, 0x2920),
                ("WIZ.EXE", 0x2000, 0x2005, 0x2000, 0x2520),
                ("WIZ.COM", 0x2000, 0x2005, 0x2000, 0x2520),
                ("WIZ.FNT", 0x2000, 0x2005, 0x2000, 0x2520),
            ):
                fixed = decode(files[name], name.rsplit(".", 1)[1])
                expected = replace(distinct, data=relocated_body(distinct, base), load=base + 2, entry=entry,
                                   memory_begin=begin, memory_end=end, reloc_kind=None, relocations=())
                assert fixed == expected, name
            report["outputs"] = {name: sha(files[name]) for name in
                                 ("COPY.DLL", "COPY.COM", "PAIR.CPU", "PAIR.I80", "PAIR.DLL",
                                  "WORD.RKS", "HIGH.RKS", "WIZ.RKS", "PAIR.RKS", "FIXED.EXE",
                                  "FIXED.COM", "FIXED.FNT", "WIZ.EXE", "WIZ.COM", "WIZ.FNT")}
            report["cases"] = [*commands, "expand-rks-in-wizard", "expand-exe-in-wizard",
                               "expand-com-in-wizard", "expand-fnt-in-wizard"]
    finally:
        slot_manager.close()
        (folder / "result.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--system", type=Path, default=SYSTEM)
    parser.add_argument("--out", type=Path, default=OUT)
    parser.add_argument("--port", type=int)
    args = parser.parse_args()
    run(args)


if __name__ == "__main__":
    main()
