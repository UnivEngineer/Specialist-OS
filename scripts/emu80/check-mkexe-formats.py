"""Проверить преобразования MKEXE через NC на отдельном тестовом H:."""
import argparse
import json
from pathlib import Path
import runpy
import struct
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(ROOT / "scripts/games"), str(ROOT / "scripts/images"), str(ROOT / "scripts/emu80")]
from campaign_guest import Guest, symbols
from campaign_media import SYSTEM, read_tree
from executable import Image, checksum, decode, encode
from cpu import parse_cpu
from mcp_pool import WorkerMachine

OUT = ROOT / "docs/compat/mkexe-formats"
BODY = bytes(range(1, 129))
SRC = b"0100\r\n0100\r\nMON2.MON\r\nNOTE=Fixture\r\n"


def add_files(path, additions):
    """Добавить фикстуры в свободные записи и кластеры подготовленного H:."""
    image = bytearray(path.read_bytes())
    word = lambda at: struct.unpack_from("<H", image, at)[0]
    sector = word(11)
    fat = word(14) * sector
    fat_size = word(22) * sector
    copies = image[16]
    root = fat + copies * fat_size
    first = root + ((word(17) * 32 + sector - 1) // sector) * sector
    cluster_size = image[13] * sector
    total = word(19) * sector
    slots = [at for at in range(root, first, 32) if image[at] in (0, 0xE5)]
    if len(slots) < len(additions):
        raise ValueError("Недостаточно свободных записей в корне тестового H:")
    free = iter(c for c in range(2, 2 + (total - first) // cluster_size)
                if word(fat + c * 2) == 0)
    original = {name.upper(): data for name, data in read_tree(image)[0].items()}
    if set(additions) & set(original):
        raise ValueError("Имя фикстуры уже занято на тестовом H:")
    for slot, (name, data) in zip(slots, additions.items()):
        chain = []
        for offset in range(0, len(data), cluster_size):
            cluster = next(free)
            chain.append(cluster)
            at = first + (cluster - 2) * cluster_size
            image[at:at + cluster_size] = data[offset:offset + cluster_size].ljust(cluster_size, b"\0")
        for cluster, following in zip(chain, chain[1:] + [0xFFFF]):
            for copy in range(copies):
                struct.pack_into("<H", image, fat + copy * fat_size + cluster * 2, following)
        stem, extension = name.split(".")
        image[slot:slot + 32] = bytes(32)
        image[slot:slot + 11] = (stem.ljust(8) + extension.ljust(3)).encode("ascii")
        struct.pack_into("<HI", image, slot + 26, chain[0], len(data))
    current = {name.upper(): data for name, data in read_tree(image)[0].items()}
    if current != original | additions:
        raise ValueError("Фикстуры тестового H: не прошли обратное чтение")
    path.write_bytes(image)


def make_disk(path):
    """Создать H: штатной геометрии, добавив файлы четырёх исходных форматов."""
    wizard = runpy.run_path(str(ROOT / "scripts/emu80/check-mkexe.py"))
    wizard["make_disk"](path)
    sample = Image(BODY, 0x100, 0x100)
    additions = {f"SRC.{kind.upper()}": encode(sample, kind) for kind in ("exe", "com", "rks")}
    old_header = bytearray(b"\xCD\x20MX\x01\0" + struct.pack("<4H", 0x100, 0x100, len(BODY), checksum(BODY)))
    old_header.extend(struct.pack("<H", checksum(old_header)))
    bad_header = bytearray(old_header)
    bad_header[-1] ^= 1
    additions.update({
        "SRC.CPU": SRC,
        "SRC.I80": BODY,
        "LEGACY.CPU": bytes([0xC3, 0, 1]) + BODY,
        "BROKEN.CPU": b"bad-address\r\n0100\r\nmxos2.mon\r\n",
        "BROKEN.I80": BODY,
        "DUP.CPU": b"0100\n0100\nmxos2.mon\nFLAGS=04\nflags=04\n",
        "DUP.I80": BODY,
        "CONF1.CPU": b"0100\n0100\nmxos2.mon\nCACHEABLE=3\nREUSABLE=0\n",
        "CONF1.I80": BODY,
        "CONF2.CPU": b"0100\n0100\nmxos2.mon\nREUSABLE=0\nCACHEABLE=3\n",
        "CONF2.I80": BODY,
        "TEXT.CPU": b"not-a-cpu-descriptor",
        "LONE.I80": b"\xCD\x20MX\x02" + BODY,
        "OLD1.EXE": bytes(old_header) + BODY,
        "BADV1.EXE": bytes(bad_header) + BODY,
    })
    add_files(path, additions)
    return additions


def run(args):
    """Выполнить 16 преобразований, проверить RAW, повреждения и обратную ориентацию."""
    args.out.mkdir(parents=True, exist_ok=True)
    fixture = {k.upper(): v for k, v in read_tree(args.system.read_bytes())[0].items()}
    if fixture["DOS/MKEXE.COM"][32:] != (ROOT / "bin/MKEXE.i80").read_bytes():
        raise ValueError("Пересоберите системный образ с актуальным DOS/MKEXE.COM")
    restore = symbols(ROOT / "bin", "MKEXE")["exeRestoreEncoding"]
    machine = WorkerMachine(16, args.port, args.out / "slots", hidden=args.hidden)
    rows = []
    try:
        with tempfile.TemporaryDirectory(prefix="mkexe-formats-") as temporary:
            seed = Path(temporary) / "H.bin"
            sources = make_disk(seed)
            slot = machine.start(disk=seed, system=args.system, floppy=ROOT / "images/A-Floppy-720k-Programs.img")
            guest = Guest(slot, args.out, ROOT / "bin", "MX", fixture, {})
            if not guest.shell(reset=True):
                raise RuntimeError("NC не дошёл до ввода после холодной загрузки")

            def execute(source, target, expected, options="", expected_mode=None):
                command = f"C:/DOS/MKEXE.COM H:/{source} H:/{target}{options} -Y"
                guest.line(command, f"command-{len(rows):02d}")
                guest.points(restore)
                guest.tap("enter")
                pc = guest.regs()["pc"]
                if pc != restore:
                    pc = guest.advance(30000)
                if pc != restore:
                    raise AssertionError(f"MKEXE не вернул управление: {command}, PC={pc:04X}")
                status = guest.regs()["hl"]
                if not guest.shell():
                    raise AssertionError(f"NC не восстановлен после {command}")
                files = {name.upper(): data for name, data in read_tree(
                    (slot.media_dir / "flash-disk.bin").read_bytes())[0].items()}
                if bool(status) != bool(expected):
                    raise AssertionError(f"Неожиданный код {status} для {command}")
                if expected:
                    if target in files:
                        raise AssertionError(f"При отказе создан {target}")
                elif target.endswith((".CPU", ".I80")):
                    descriptor_name = target[:-3] + "CPU"
                    body_name = target[:-3] + "I80"
                    descriptor = parse_cpu(files[descriptor_name])
                    if (descriptor["load"], descriptor["entry"], files[body_name]) != (0x100, 0x100, BODY):
                        raise AssertionError(f"Описатель или тело изменены: {target}")
                    if source in ("SRC.CPU", "SRC.I80") and descriptor["fields"].get("NOTE") != "Fixture":
                        raise AssertionError(f"Дополнительное поле CPU потеряно: {target}")
                    if expected_mode is not None:
                        with tempfile.TemporaryDirectory(prefix="mkexe-cpu-host-") as temporary:
                            cpu_path = Path(temporary) / "PAIR.CPU"
                            cpu_path.write_bytes(files[descriptor_name])
                            cpu_path.with_suffix(".i80").write_bytes(files[body_name])
                            host_image = decode(files[descriptor_name], "cpu", path=cpu_path)
                        if host_image.mode != expected_mode:
                            raise AssertionError(f"Повторный импорт CPU сменил режим: {target}")
                else:
                    image = decode(files[target], target.rsplit(".", 1)[1].lower())
                    expected_body = b"\xCD\x20MX\x02" + BODY if source == "LONE.I80" else BODY
                    if source == "LEGACY.CPU":
                        expected_body = bytes([0xC3, 0, 1]) + BODY
                    if image.data != expected_body:
                        raise AssertionError(f"Нагрузка изменилась: {target}")
                    if source in ("SRC.CPU", "SRC.I80") and target.endswith((".EXE", ".COM")):
                        if (image.mode, image.monitor.upper()) != (3, "MONITOR2.MON"):
                            raise AssertionError(f"Исходный монитор потерян: {target}")
                    if expected_mode is not None and image.mode != expected_mode:
                        raise AssertionError(f"Неверный режим повторного импорта: {target}")
                    if source == "OLD1.EXE" and (files[target][4], image.load, image.entry) != (2, 0x100, 0x100):
                        raise AssertionError(f"Преобразование v1 не сохранило адреса: {target}")
                if any(files[name] != data for name, data in sources.items()):
                    raise AssertionError("Исходный файл изменился")
                rows.append(dict(source=source, target=target, status=status, passed=True))
                print(f"{source} -> {target}: OK", flush=True)
                (args.out / "result.json").write_text(json.dumps(rows, indent=2) + "\n", encoding="utf-8")

            for i, source in enumerate(("EXE", "COM", "RKS", "CPU")):
                for j, target in enumerate(("EXE", "COM", "RKS", "CPU")):
                    execute(f"SRC.{source}", f"Q{i * 4 + j:02d}.{target}", 0)
            execute("SRC.I80", "FROMI80.EXE", 0)
            execute("SRC.I80", "FROMI80.CPU", 0)
            execute("SRC.EXE", "TOI80.I80", 0)
            execute("SRC.I80", "PAIR.I80", 0)
            execute("SRC.CPU", "MODSTD.CPU", 0, " -MODE:STD", 2)
            execute("MODSTD.CPU", "ROUND.EXE", 0, expected_mode=2)
            execute("Q12.EXE", "MODEXE.CPU", 0, " -MODE:STD", 2)
            execute("MODEXE.CPU", "ROUND2.EXE", 0, expected_mode=2)
            execute("LEGACY.CPU", "FROMRAW.EXE", 0)
            execute("LONE.I80", "FROMI80.COM", 0)
            execute("BROKEN.CPU", "BAD1.EXE", 1)
            execute("TEXT.CPU", "BAD2.EXE", 1)
            execute("BROKEN.I80", "BAD3.EXE", 1)
            execute("DUP.CPU", "BAD4.EXE", 1)
            execute("CONF1.CPU", "BAD5.EXE", 1)
            execute("CONF2.CPU", "BAD6.EXE", 1)
            execute("OLD1.EXE", "NEW1.EXE", 0)
            execute("BADV1.EXE", "BAD7.EXE", 1)
    finally:
        machine.close()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--system", type=Path, default=SYSTEM)
    parser.add_argument("--port", type=int, choices=range(19781, 19797))
    parser.add_argument("--out", type=Path, default=OUT)
    parser.add_argument("--hidden", action="store_true", help="Скрыть собственный экземпляр Emu80")
    run(parser.parse_args())


if __name__ == "__main__":
    main()
