"""Подготовить EdRAM_MX для резидентной консоли MXRF."""
import argparse
import hashlib
from pathlib import Path


ROOT = Path(__file__).resolve().parents[2]
PROGRAMS = ROOT / "assets/programs/mx"
ARCHIVE_HASH = "843483dcb0cae6273654692a77c15c9b6951aa53143396dcc5046ecc7626181f"


def mxrf_body(archive):
    if hashlib.sha256(archive).hexdigest() != ARCHIVE_HASH:
        raise ValueError("Архив EdRAM_MX отличается от эталона")
    heading_lf = 0xCB0
    # 1F очищает рабочую область. Home в MXRF уже находится под тулбаром.
    # Заменить следующий LF на CR, чтобы заголовок не попал в строку адреса.
    return archive[:heading_lf] + b"\r" + archive[heading_lf+1:]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    body = mxrf_body((PROGRAMS / "EdRAM_MX.COM").read_bytes())
    target = PROGRAMS / "EdRAM_MX-mxrf.COM"
    if args.check:
        if target.read_bytes() != body:
            raise ValueError(f"Вариант MXRF отличается от результата сборки: {target}")
    else:
        target.write_bytes(body)
    print(f"{target.name}: {len(body)} bytes, SHA-256 {hashlib.sha256(body).hexdigest()}")


if __name__ == "__main__":
    main()
