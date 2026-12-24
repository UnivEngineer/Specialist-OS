"""Проверка отображения двухстраничного ROM MX2 отдельно от загрузки ОС."""

import argparse
from contextlib import contextmanager
import hashlib
import json
from pathlib import Path
import runpy
import struct

from mcp_pool import ROOT, lease

helpers = runpy.run_path(str(ROOT / "source-apps/diskbench/check-emulator.py"))
Bench, symbols = helpers["Bench"], helpers["symbols"]
image_format = runpy.run_path(str(ROOT / "scripts/images/executable.py"))

PAGE_SIZE = 0x8000
ROM_END = 0xFFFC
SELECT_MAIN = 0xFFFC
SELECT_MX_ROM = 0xFFFE
SELECT_STD = 0xFFFF
STD_SELECT_MAIN = 0xF7FC
COLOR = 0xFFF8
STD_CONTROL = 0xFFFA
STD_CONTROL_ALIAS = 0xF7FA
STD_COLOR_ALIAS = 0xF7F8
SERVICE_MAGIC = 0x0080
SERVICE_ENTRY = 0x0084
TARGET = 0xC000
HANDOFF = 0xE000
BOOT_SECTOR = ROOT / "bin/bootstrap/sector.bin"
WORKER = ROOT / "bin/MonLoad.cpu"
WORKER_BASE = 0x2000
MAP_STACK = 0x8F00
ROM_RANGES = (
    ("MX", 0x4000, 0x123),
    ("MX до 7FFFh", 0x7F00, 0x100),
    ("переход 7FFFh–8000h", 0x7F00, 0x303),
    ("STD со смещением 4", 0x8000, 0x123),
    ("конец FFFBh", 0xFF00, 0xFC),
)


def fixture(sector):
    logical = bytearray((i * 13 + (i >> 8) * 29 + 0x5D) & 255 for i in range(ROM_END))
    logical[:3] = b"\xc3\x00\x00"  # Безопасное ожидание в стартовом MX ROM.
    assert sector[SERVICE_MAGIC:SERVICE_ENTRY] == b"MXR\x01", "В секторе нет ABI MXR версии 1"
    logical[SERVICE_MAGIC:len(sector)] = sector[SERVICE_MAGIC:]
    physical = bytes.fromhex("31 FF F7 C7") + logical[PAGE_SIZE:] + logical[:PAGE_SIZE]
    return bytes(logical), bytes(physical)


@contextmanager
def use_rom_config(slot, machine, physical):
    """Запустить штатный двухстраничный маппер на тестовом ROM своего слота."""
    directory = slot.runtime / "specialist-os"
    cold = directory / "cold.conf"
    original = cold.read_text(encoding="utf-8")
    conf = directory / f"rom64-{slot.artifacts.name}.conf"
    rom = conf.with_suffix(".bin")
    specification = (directory / "specialist-mx2.conf").read_text(encoding="utf-8-sig")
    current = (ROOT / "scripts/emu80/specialist-mx2.conf").read_text(encoding="utf-8-sig")
    assert specification == current, "В аренду попала устаревшая конфигурация MX2"
    assert "connect stdControl.output[0] -> stdLower.page" in specification
    assert specification.count("specialist-os/system.bin") == 2
    assert "define SYSTEM_FLASH\n" in original
    assert "include specialist-os/specialist-mx2.conf" in original
    assert len(physical) == 65536
    try:
        rom.write_bytes(physical)
        conf.write_text(specification.replace("specialist-os/system.bin", f"specialist-os/{rom.name}"), encoding="utf-8")
        alternate = original.replace("define SYSTEM_FLASH\n", "").replace(
            "include specialist-os/specialist-mx2.conf", f"include specialist-os/{conf.name}")
        alternate = "\n".join(line for line in alternate.splitlines() if not line.startswith("systemFlash.")) + "\n"
        cold.write_text(alternate, encoding="utf-8")
        machine.call("debug_break")
        reply = machine.call("switch_platform", platform="specialist-os-cold")
        assert reply["switched"] and slot.verify_owner() and slot.hwnd
        machine.call("debug_break")
        yield
    finally:
        cold.write_text(original, encoding="utf-8")
        conf.unlink(missing_ok=True)
        rom.unlink(missing_ok=True)


def confirm_reset(machine, physical):
    # Перед сбросом оставляем включённой MAIN, чтобы проверить оба селектора.
    machine.write(SELECT_MAIN, b"\0")
    machine.stop_at(3)
    machine.call("emu_reset")
    state = machine.until(3, 5)
    assert state["registers"]["sp"]["dec"] == 0xF7FF, state
    assert machine.read(0, 4) == physical[:4], "Reset не выбрал STD"
    machine.call("bp_clear")
    machine.call("debug_step", mode="into")
    regs = machine.call("cpu_state")["registers"]
    assert regs["pc"]["dec"] == 0 and regs["sp"]["dec"] == 0xF7FD, regs
    assert machine.read(0, 32) == physical[PAGE_SIZE:PAGE_SIZE + 32], "RST 0 не выбрал MX"
    assert machine.read(0xF7FD, 1) == b"\x04", "Младший байт PC не попал в ОЗУ MX"


def confirm_map(machine, physical):
    marker = b"MAIN"
    machine.write(SELECT_MAIN, b"\0")
    machine.write(0, marker)
    machine.write(STD_CONTROL, b"\0")
    machine.write(COLOR, b"\x01")
    machine.write(SELECT_MX_ROM, b"\0")
    assert machine.read(0, 32) == physical[PAGE_SIZE:PAGE_SIZE + 32]
    machine.write(SELECT_STD, b"\0")
    assert machine.read(0, 32) == physical[:32]
    machine.write(STD_COLOR_ALIAS, b"\x01")
    assert machine.read(0, 32) == physical[:32], "Регистр цвета закрыл ПЗУ в STD"
    machine.write(STD_CONTROL_ALIAS, b"\x01")
    assert machine.read(0, len(marker)) == marker
    machine.write(STD_COLOR_ALIAS, b"\0")
    assert machine.read(0, len(marker)) == marker, "Регистр цвета открыл ПЗУ в STD"
    machine.write(STD_CONTROL_ALIAS, b"\0")
    assert machine.read(0, 32) == physical[:32]
    machine.write(STD_SELECT_MAIN, b"\0")
    assert machine.read(0, len(marker)) == marker


def check_mapper(machine, body, labels, name, lba, length, capacity, expected):
    machine.call("debug_break")
    machine.write(SELECT_MAIN, b"\0")
    machine.write(WORKER_BASE, body)
    machine.write(WORKER_BASE + labels["monKernelSize"], struct.pack("<H", length))
    machine.write(WORKER_BASE + labels["monRomBlocks"], bytes([(length + 255) // 256]))
    machine.write(MAP_STACK - 2, struct.pack("<H", HANDOFF))
    machine.stop_at(HANDOFF)
    machine.call("regs_set", pc=WORKER_BASE + labels["monRomMap"], sp=MAP_STACK - 2, hl=lba, de=capacity)
    state = machine.until(HANDOFF, 20)
    assert state["registers"]["sp"]["dec"] == MAP_STACK, (name, state)
    mapping = None
    if not state["flags"]["C"]:
        bank = machine.read(WORKER_BASE + labels["monRomBank"], 1)[0]
        start = int.from_bytes(machine.read(WORKER_BASE + labels["monRomSource"], 2), "little")
        mapping = (bank, start)
    assert mapping == expected, (name, mapping, expected, state)
    return {
        "case": name, "capacityBlocks": capacity, "startBlock": lba, "length": length,
        "accepted": mapping is not None, "bankAndAddress": mapping,
    }


def check_copy(machine, logical, name, start, length, bank):
    seed = bytes((0xA7 ^ (i + (i >> 8) * 3)) & 255 for i in range(TARGET))
    expected = logical[start:start + length]
    guard = b"\xa1\x54\x1c\x22"
    assert len(expected) == length
    machine.call("debug_break")
    machine.write(SELECT_MAIN, b"\0")
    machine.write(STD_CONTROL, b"\x01")
    machine.write(0, seed)
    machine.write(TARGET, bytes(byte ^ 0xFF for byte in expected) + guard)
    machine.write(0xF900, guard)
    machine.stop_at(HANDOFF)
    machine.write(SELECT_MX_ROM, b"\0")
    machine.call("regs_set", pc=SERVICE_ENTRY, af=(bank << 8) | 2, hl=start, bc=length, de=0x4567, sp=MAP_STACK)
    state = machine.until(HANDOFF, 20)
    assert machine.read(TARGET, length) == expected, (name, state)
    assert machine.read(TARGET + length, len(guard)) == guard, (name, "запись за границей")
    assert machine.read(0, TARGET) == seed, (name, "MAIN и видеопамять")
    assert machine.read(0xF900, len(guard)) == guard, (name, "верхнее ОЗУ скрыто")
    return {
        "case": name, "logicalStart": start, "length": length, "mainRestored": True,
        "copySha256": hashlib.sha256(expected).hexdigest(),
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", type=int)
    parser.add_argument("--sector", type=Path, default=BOOT_SECTOR)
    parser.add_argument("--worker", type=Path, default=WORKER)
    parser.add_argument("--report", type=Path, default=ROOT / "docs/compat/monload-rom64")
    args = parser.parse_args()
    report = args.report.resolve()
    report.mkdir(parents=True, exist_ok=True)
    sector = args.sector.read_bytes()
    logical, physical = fixture(sector)
    labels = symbols(args.worker.with_suffix(".sym"))
    worker = image_format["decode"](args.worker.read_bytes(), "cpu", path=args.worker)
    body = image_format["relocated_body"](worker, WORKER_BASE)
    copies = []
    mappings = []
    with lease(port=args.port, artifact_root=report / "slots") as slot:
        machine = Bench(slot.url)
        assert slot.hwnd and slot.verify_owner()
        with use_rom_config(slot, machine, physical):
            confirm_reset(machine, physical)
            confirm_map(machine, physical)
            for name, start, length in ROM_RANGES:
                row = check_mapper(machine, body, labels, name, start // 256, length, 256, (0x80, start))
                mappings.append(row)
                bank, address = row["bankAndAddress"]
                copies.append(check_copy(machine, logical, name, address, length, bank))
            for length in range(0xFD, 0x101):
                name = f"MX2: включён недоступный байт {0xFF00 + length - 1:04X}h"
                mappings.append(check_mapper(machine, body, labels, name, 0xFF, length, 256, None))
            for name, lba, length, capacity, expected in (
                ("MX2: блок вне окна", 0x100, 1, 256, None),
                ("MX: линейный ROM 48 КиБ", 0x80, 512, 192, (0, 0x8000)),
                ("MMX: банк 1", 0x81, 512, 2048, (1, 0x0100)),
                ("MMX: пересечение банков", 0x7F, 257, 2048, None),
            ):
                mappings.append(check_mapper(machine, body, labels, name, lba, length, capacity, expected))
    (report / "results.json").write_text(json.dumps({
        "bootstrapSha256": hashlib.sha256(sector).hexdigest(),
        "workerSha256": hashlib.sha256(worker.data).hexdigest(),
        "physicalSha256": hashlib.sha256(physical).hexdigest(),
        "logicalSha256": hashlib.sha256(logical).hexdigest(),
        "stdResetToMx": True,
        "mxRomOffset": PAGE_SIZE,
        "stdRomOffset": 0,
        "colorDoesNotChangeRomEnable": True,
        "mappings": mappings,
        "copies": copies,
    }, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    print(f"MX2 ROM: {len(copies)} копирований Bootstrap, {len(mappings)} проверок диапазонов MonLoad")


if __name__ == "__main__":
    main()
