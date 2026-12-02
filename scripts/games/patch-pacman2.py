"""Подготовить или сверить пару CPU/I80 для запуска PACMAN2 с резидентным BIOS."""

import argparse
from hashlib import sha256
from pathlib import Path


FAMILY = Path(__file__).resolve().parents[2] / "assets/games/families/pacman2"


def original(name, digest):
    data = (FAMILY / "originals" / name).read_bytes()
    if sha256(data).hexdigest() != digest:
        raise ValueError(f"Неизвестный оригинал {name}")
    return data


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true", help="Сверить опубликованные файлы")
    args = parser.parse_args()
    cpu = original("pacman2.cpu", "e6d9ef0f83db5dbb23a682f77170ef9e533b953ddb5c3ef7ab03bfd13a53657f")
    body = bytearray(original("pacman2.i80", "9d7f6529a43ac50fa06ce62d0f545c07362ff0f4192a800d8e8f338650914e23"))
    if body[0x80:0x83] != bytes.fromhex("31 FF D2"):
        raise ValueError("По адресу 0080h ожидалась команда LXI SP,D2FFh")
    body[0x81:0x83] = bytes.fromhex("00 8C")
    for name, data in (("pacman2.cpu", cpu), ("pacman2.i80", body)):
        target = FAMILY / "patched" / name
        if args.check:
            if target.read_bytes() != data:
                raise ValueError(f"Файл {target} отличается от воспроизведённого")
        else:
            target.write_bytes(data)


if __name__ == "__main__":
    main()
