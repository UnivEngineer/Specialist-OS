"""Проверка Reset после передачи приложению всей верхней MAIN в Emu80."""
from pathlib import Path
import re
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(ROOT / "scripts/games"), str(ROOT / "scripts/images"), str(ROOT / "scripts/emu80")]
from campaign_guest import Guest
from campaign_media import DISK, SYSTEM, read_tree, trial_disk
from executable import Image, encode
from mcp_pool import WorkerMachine


def main():
    files = {name.upper(): data for name, data in read_tree(SYSTEM.read_bytes())[0].items()}
    output = ROOT / "docs/compat/boot-takeover"
    output.mkdir(parents=True, exist_ok=True)
    machine = WorkerMachine(16, None, output / "slots")
    try:
        with tempfile.TemporaryDirectory() as tmp:
            # Локальный стек, запрос MEMORY/BOOT_TAKEOVER, проверка CF, DI,
            # заполнение [HL, HL+DE), затем остановка в собственном коде.
            entry = 0x2000
            asm = Path(tmp) / "probe.asm"
            asm.write_text(f"""
    include "{(ROOT/'sdk/asm/mxos.inc').as_posix()}"
    org 02000h
    ld sp,04000h
    ld a,MEM_OP_BOOT_TAKEOVER
    MXOS_CALL_REGS MXOS_DOS_MEMORY
    jp c,denied
    di
fill:
    ld (hl),05Ah
    inc hl
    dec de
    ld a,d
    or e
    jp nz,fill
finished:
    halt
denied:
    halt
""", encoding="utf-8")
            raw = asm.with_suffix(".bin")
            sym = asm.with_suffix(".sym")
            subprocess.run([ROOT/"tasm/sjasmplus.exe", "--i8080", f"--raw={raw}", f"--sym={sym}", asm],
                           check=True, capture_output=True)
            body = raw.read_bytes()
            stop = int(re.search(r"(?m)^finished: EQU 0x([0-9a-fA-F]+)", sym.read_text())[1], 16)
            disk = Path(tmp) / "H.bin"
            seed = bytearray(DISK.read_bytes())
            sector = int.from_bytes(seed[11:13], "little")
            fat = sector * int.from_bytes(seed[14:16], "little")
            assert seed[16] == 1
            seed[fat+4:] = bytes(len(seed)-fat-4)
            root = fat + sector * int.from_bytes(seed[22:24], "little")
            for index in range(int.from_bytes(seed[17:19], "little")):
                seed[root+32*index] = 0xe5
            empty = Path(tmp) / "empty.bin"
            empty.write_bytes(seed)
            disk.write_bytes(trial_disk(encode(Image(body, entry, entry, flags=4), "exe"), "EXE", empty)[0])
            slot = machine.start(disk=disk, system=SYSTEM, floppy=ROOT / "images/A-Floppy-720k-Programs.img")
            guest = Guest(slot, output, ROOT / "bin", "NATIVE", files, {})
            assert guest.shell(reset=True)
            guest.line("H:/PROBE.EXE", "command")
            guest.points(stop, stop + 1)
            guest.tap("enter")
            assert guest.seek(stop, 18000, lambda: guest.read(entry, len(body)) == body)
            for pos in range(0xc000, 0xffc0, 256):
                count = min(256, 0xffc0 - pos)
                assert guest.read(pos, count) == b"\x5a" * count, hex(pos)
            assert guest.shell(reset=True)
            guest.frame("reset-nc")
            print("BOOT_TAKEOVER: C000h–FFBFh заполнены; аппаратный Reset вернул NC.")
    finally:
        machine.close()


if __name__ == "__main__":
    main()
