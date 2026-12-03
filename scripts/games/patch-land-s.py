"""Подготовить или сверить LAND_S с программным возвратом в MXOS2."""

import argparse
from dataclasses import replace
from hashlib import sha256
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'scripts/images'))
from executable import decode, encode

FAMILY = ROOT / 'assets/games/families/land'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check', action='store_true')
    args = parser.parse_args()
    original = (FAMILY / 'originals/Land_s.rks.bin').read_bytes()
    if sha256(original).hexdigest() != '30034bcb72bb0cd061217e65ea07674e7d7735ed01996697697af40f338aa85f':
        raise ValueError('Неизвестный оригинал LAND_S')
    image = decode(original, 'rks')
    offset = 0x05bf - image.load
    if image.data[offset:offset + 3] != bytes.fromhex('CA 00 D8'):
        raise ValueError('По 05BFh ожидался переход JZ D800h')
    body = bytearray(image.data)
    body[offset + 2] = 0xc0
    fixed = encode(replace(image, data=bytes(body)), 'rks')
    target = FAMILY / 'patched/Land_s.rks'
    if args.check:
        if target.read_bytes() != fixed:
            raise ValueError('Опубликованный LAND_S отличается от результата патча')
    else:
        target.write_bytes(fixed)


if __name__ == '__main__':
    main()
