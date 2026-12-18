"""Проверка режима сброса и загрузочного кода MX² и MMX без запуска Emu80."""

import argparse
import runpy
from pathlib import Path


def main():
    root = Path(__file__).resolve().parents[2]
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("image", nargs="?", type=Path,
                        default=root / "images/C-Flash-512k-MMX-System-Emu80.bin")
    args = parser.parse_args()
    image = args.image.read_bytes()
    config = Path(__file__).with_name("specialist-mx2.conf").read_text(encoding="utf-8-sig")
    lines = [line.strip() for line in config.splitlines() if line.strip() and not line.lstrip().startswith("#")]
    reset = ["ifdef SYSTEM_FLASH", "@RESET_PAGE = 2", "else", "@RESET_PAGE = 3", "endif",
             "addrSpace.defaultPage = @RESET_PAGE"]
    if "\n".join(reset) not in "\n".join(lines) or "pageSelector.defaultAddr = @RESET_PAGE" not in lines:
        raise ValueError("Неверная конфигурация сброса MX²/MMX")

    if len(image) in (131072, 262144, 524288):
        bootstrap = root / "bin/bootstrap"
        sector = (bootstrap / "sector.bin").read_bytes()
        boot = (bootstrap / "BOOT.bin").read_bytes()
        if image[:3] != bytes.fromhex("C3 3E 00") or image[0x3E:0x100] != sector[0x3E:]:
            raise ValueError("Код загрузочного сектора MMX не совпадает со сборкой")
        if not boot or image[0x2000:0x2000 + len(boot)] != boot:
            raise ValueError("BOOT.SYS по смещению 2000h не совпадает со сборкой")
        print("OK: MMX MX, JMP 003Eh, BOOT.SYS")
        return

    if len(image) != 65536 or image[:4] != bytes.fromhex("31 FF F7 C7"):
        raise ValueError("Ожидается ПЗУ MX² 64 КиБ с LXI SP,F7FFh и RST 0 или flash MMX")
    entry = image[0x8000:0x8003]
    if entry in (bytes(3), b"\xff" * 3):
        raise ValueError("Пустой вход MX")
    print(f"OK: MX² STD, LXI SP,F7FFh, RST 0, MX {entry.hex(' ')}")
    if entry != bytes.fromhex("C3 3E 00"):
        return

    # Прежний загрузчик DOS в двухстраничном ПЗУ.
    system = runpy.run_path(str(root / "scripts/emu80/system-map.py"))["MEMORY_MAP"]
    memory = bytearray(65536)
    memory[:32768] = image[32768:]
    pc = hl = de = a = 0
    zero = False
    copied = 0
    for steps in range(100000):
        opcode = memory[pc]
        pc += 1
        if opcode in (0x21, 0x11):  # LXI H/D
            value = memory[pc] | memory[pc + 1] << 8
            pc += 2
            if opcode == 0x21:
                hl = value
            else:
                de = value
        elif opcode == 0x7E:  # MOV A,M
            a = memory[hl]
        elif opcode == 0x12:  # STAX D
            if not 0xC000 <= de < system['DOS_END_MAX']:
                raise ValueError(f"Unexpected bootstrap write: {de:04X}")
            memory[de] = a
            copied += 1
        elif opcode == 0x13:  # INX D
            de = (de + 1) & 65535
        elif opcode == 0x23:  # INX H
            hl = (hl + 1) & 65535
        elif opcode == 0x7A:  # MOV A,D
            a = de >> 8
        elif opcode == 0xFE:  # CPI
            zero = a == memory[pc]
            pc += 1
        elif opcode in (0xC2, 0xC3):  # JNZ/JMP
            target = memory[pc] | memory[pc + 1] << 8
            pc = target if opcode == 0xC3 or not zero else pc + 2
        elif opcode == 0x31 and pc - 1 == system['mon2_init']:  # LXI SP в DOS
            sp = memory[pc] | memory[pc + 1] << 8
            if sp not in (0xFFC0, system['STACK_ADDR']):
                raise ValueError("Unexpected DOS entry or stack")
            print(f"OK: MX ROM -> DOS C000 -> SP={sp:04X}; {copied} bytes copied, {steps + 1} instructions")
            return
        else:
            raise ValueError(f"Unexpected opcode {opcode:02X} at {pc - 1:04X} before DOS stack setup")
    raise ValueError("Bootstrap did not reach DOS stack setup")


if __name__ == "__main__":
    main()
