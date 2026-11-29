"""Проверить упакованный эталон и прочитать 125 встроенных сценариев Exolon-MX."""
from hashlib import sha256
from pathlib import Path
from struct import unpack_from

ROOT = Path(__file__).resolve().parents[2]
REFERENCE = ROOT/"assets/games/families/exolon/originals/exolonmx.i80.bin"


def unpack():
    raw = REFERENCE.read_bytes()
    if sha256(raw).hexdigest() != "87b12e88a026de1c37ddc0386c29975e6728524dc87f80b2c11b51a5d4066ff3":
        raise ValueError("Неизвестный Exolon-MX")
    src = 0x25
    output = bytearray()

    def byte():
        nonlocal src
        src += 1
        return raw[src-1]

    def length(n, escape):
        if n != escape:
            return n
        n += byte()
        if n < 256:
            return n
        if n == 257:
            return 256 + byte()
        return byte() + byte()*256

    while True:
        token = byte()
        count = length((token >> 4) & 7, 7)
        output.extend(raw[src:src+count])
        src += count
        offset = byte()-256
        if token & 128:
            offset += (byte()-255)*256
        count = length((token & 15)+3, 18)
        if count == 0:
            break
        for _ in range(count):
            output.append(output[offset])
        # Даже в нижнем размещении нативной версии запись не догоняет поток.
        assert len(output) <= 0x2B00+src-0x25
    assert src == 0x5661 and len(output) == 0x8030
    assert sha256(output).hexdigest() == "09d96f7b2ecab519d8b63f49dd9e5ef581aaf35c2b7507d0f339d779baa30f42"
    return output


def zones():
    data = unpack()
    addresses = list(unpack_from("<125H",data,0x59F0)) + [0x6ADC]
    for begin,end in zip(addresses,addresses[1:]):
        row = data[begin:end]
        assert 1 <= len(row) <= 64 and row[::3].index(255)*3+1 == len(row)
        yield row


def sprite_planes(game):
    """Одна страница на байт строки и фазу. Герой в таблице смотрит вправо."""
    def bank(base, frames, height, width):
        unique = {}
        indices = bytearray()
        for frame in range(frames):
            for y in range(height):
                pos = base+(frame*height+y)*width
                raw = game[pos:pos+width]
                bits = int.from_bytes(raw,"little") if width == 2 else (raw[0]<<16 | raw[2]<<8 | raw[1])
                indices.append(unique.setdefault(bits,len(unique)))
        planes = bytearray()
        for shift in (0,2,4,6):
            for col in range(width+1):
                if width == 3 and shift == 0 and col == 3:
                    continue
                plane = bytes(((v<<(8-shift)) >> (8*(width-col))) & 255 for v in unique)
                planes.extend(plane)
        return planes,indices,len(unique)
    medium,mi,n = bank(0x1820,45,16,2)
    hero,hi,m = bank(0x0c29,25,32,3)
    assert (n,m) == (224,236)
    return medium+mi+hi+hero


def pack_planes(data):
    """Пачки литералов и повторов отдельно для каждой страницы или массива."""
    sizes = [224]*12+[720,800]+[236]*15
    packed = bytearray()
    pos = 0
    for size in sizes:
        end = pos+size
        literal = bytearray()
        while pos < end:
            run = 1
            while pos+run < end and run < 127 and data[pos+run] == data[pos]:
                run += 1
            if literal and (run >= 3 or len(literal)==127):
                packed.append(len(literal))
                packed.extend(literal)
                literal.clear()
            if run >= 3:
                packed.extend((128+run,data[pos]))
                pos += run
            else:
                literal.append(data[pos])
                pos += 1
        if literal:
            packed.append(len(literal))
            packed.extend(literal)
        packed.append(0)
    assert pos==len(data)
    return packed


if __name__ == "__main__":
    import argparse
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--hero-planes", type=Path)
    parser.add_argument("--packed", type=Path)
    args = parser.parse_args()
    if args.hero_planes:
        tables=sprite_planes(unpack())
        args.hero_planes.write_bytes(tables)
        if args.packed:
            args.packed.write_bytes(pack_planes(tables))
    else:
        rooms = list(zones())
        print(f"{len(rooms)} комнат, {sum(map(len, rooms))} байт сценариев")
