"""Подготовить самораспаковывающиеся мониторы для 32-КиБ ПЗУ исходного MX."""

from collections import defaultdict
from pathlib import Path
import subprocess
import sys
import tempfile

from build_cache import python_build


ROOT = Path(__file__).resolve().parents[2]
BIN = ROOT / 'bin'
SOURCE = ROOT / 'source/run/PACKMON.asm'
PROFILES = {'Monitor2X': 1, 'RamfosX': 2, 'SP580': 3}


def gamma_bits(value):
    return 2 * value.bit_length() - 1


class BitWriter:
    """Чередование битов управления и байтов данных в прямом ZX0 v1."""

    def __init__(self):
        self.data = bytearray()
        self.mask = 0
        self.index = 0

    def bit(self, value):
        if not self.mask:
            self.mask = 128
            self.index = len(self.data)
            self.data.append(0)
        if value:
            self.data[self.index] |= self.mask
        self.mask >>= 1

    def gamma(self, value, low_byte=None):
        flags = f'{value:b}'[1:]
        first = 0 if flags else 1
        if low_byte is None:
            self.bit(first)
        else:
            self.data.append(low_byte | first)
        for index, bit in enumerate(flags):
            self.bit(bit == '1')
            self.bit(index == len(flags) - 1)


def tokens(data, lazy_gain):
    """Выбрать совпадения по стоимости битов, с пробой следующей позиции."""
    starts = defaultdict(list)
    for pos in range(len(data) - 1):
        starts[data[pos:pos + 2]].append(pos)

    def match(pos, last_offset, can_repeat):
        best = (0, 0, 0)
        if pos == len(data):
            return best
        previous = pos - last_offset
        if can_repeat and previous >= 0 and data[pos] == data[previous]:
            best = (6, 1, last_offset)
        for previous in starts.get(data[pos:pos + 2], ()):
            if previous >= pos:
                break
            offset = pos - previous
            if offset == last_offset and not can_repeat:
                continue
            length = 2
            while pos + length < len(data) and data[pos + length] == data[previous + length]:
                length += 1
            cost = (1 + gamma_bits(length) if offset == last_offset else
                    8 + gamma_bits((offset - 1) // 128 + 1) + gamma_bits(length - 1))
            choice = (8 * length - cost, length, offset)
            if choice > best:
                best = choice
        return best

    last_offset = 1
    literal = 0
    pos = 1
    while pos < len(data):
        gain, length, offset = match(pos, last_offset, pos > literal)
        if gain <= 0 or (lazy_gain and match(pos + 1, last_offset, True)[0] > gain + lazy_gain):
            pos += 1
            continue
        if pos > literal:
            yield 0, pos - literal
        yield offset, length
        last_offset = offset
        pos += length
        literal = pos
    if literal < pos:
        yield 0, pos - literal


def encode(data, lazy_gain):
    stream = BitWriter()
    pos = 0
    last_offset = 1
    for offset, length in tokens(data, lazy_gain):
        if not offset:
            if pos:
                stream.bit(0)
            stream.gamma(length)
            stream.data.extend(data[pos:pos + length])
        elif offset == last_offset:
            stream.bit(0)
            stream.gamma(length)
        else:
            stream.bit(1)
            high, low = divmod(offset - 1, 128)
            stream.gamma(high + 1)
            stream.gamma(length - 1, (127 - low) << 1)
            last_offset = offset
        pos += length
    stream.bit(1)
    stream.gamma(256)
    return bytes(stream.data)


def encode_shortest(data):
    return min((encode(data, gain) for gain in (0, 6, 8, 12)), key=len)


def decode(stream, size):
    """Независимая сверка потока со всеми исходными байтами."""
    data = bytearray()
    source = iter(stream)
    mask = 0
    control = 0

    def bit():
        nonlocal mask, control
        if not mask:
            control = next(source)
            mask = 128
        result = bool(control & mask)
        mask >>= 1
        return result

    def gamma(first=None):
        value = 1
        more = not (bit() if first is None else first)
        while more:
            value = value * 2 + bit()
            more = not bit()
        return value

    offset = 1
    literals = True
    while True:
        if literals:
            length = gamma()
            data.extend(next(source) for _ in range(length))
        new_offset = bit()
        if new_offset:
            high = gamma()
            if high == 256:
                break
            low = next(source)
            offset = (high - 1) * 128 + 128 - (low >> 1)
            length = gamma(low & 1) + 1
        elif literals:
            length = gamma()
        else:
            literals = True
            continue
        if offset > len(data) or len(data) + length > size:
            raise ValueError('Некорректная ссылка в потоке ZX0')
        for _ in range(length):
            data.append(data[-offset])
        literals = False
    if next(source, None) is not None or len(data) != size:
        raise ValueError('Некорректная длина потока ZX0')
    return bytes(data)


def build():
    with tempfile.TemporaryDirectory() as work:
        work = Path(work)
        for name, profile in PROFILES.items():
            path = BIN / f'{name}.mon'
            raw = path.read_bytes()
            if len(raw) > 0x1C00 or raw[-8:-3] != b'MXM\x01' + bytes([profile]):
                raise ValueError(f'Некорректный образ {path}')
            packed = encode_shortest(raw)
            if decode(packed, len(raw)) != raw:
                raise ValueError(f'Ошибка контрольной распаковки {path}')
            (work / 'body.zx0').write_bytes(packed)
            target = BIN / 'mx' / path.name
            target.parent.mkdir(exist_ok=True)
            assembled = work / path.name
            subprocess.run([ROOT / 'tasm/sjasmplus.exe', '--i8080', f'--inc={work}',
                            f'-DPACK_RAW_SIZE={len(raw)}', f'-DPACK_RAW_SUM={sum(raw) & 0xFFFF}',
                            f'-DPACK_STREAM_SUM={sum(packed) & 0xFFFF}',
                            f'-DPACK_PROFILE={profile}', f'--raw={assembled}', SOURCE.name],
                           cwd=SOURCE.parent, check=True)
            target.write_bytes(assembled.read_bytes())
            print(f'{name}: {len(raw)} -> {target.stat().st_size} B')


if __name__ == '__main__':
    sys.exit(python_build(__file__, 'Original MX packed monitors', build,
        asm=[SOURCE], inputs=[BIN / f'{name}.mon' for name in PROFILES],
        outputs=[BIN / 'mx' / f'{name}.mon' for name in PROFILES], input_content=True))
