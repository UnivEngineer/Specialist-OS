"""Сверка RAMFOS 6×10 с пиксельным ядром автономного RAMFOS на 8080."""
import argparse
from pathlib import Path
import re
import runpy
import struct
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
BIN = ROOT / 'bin'
VIDEO = slice(0x9000, 0xc000)
BACKGROUND = bytes((i * 37 + (i >> 8) * 13) & 255 for i in range(0x3000))


def symbols(path):
    return {k: int(v, 16) for k, v in re.findall(
        r'^([\w.]+): EQU 0x([\da-fA-F]+)', path.read_text('utf8'), re.M)}


def word(value):
    return struct.pack('<H', value)


def store(address, value):
    return b'\x21' + word(value) + b'\x22' + word(address)


def call(entry):
    return b'\xcd' + word(entry)


def char(code, entry, raw=False):
    return bytes([0x3e if raw else 0x0e, code]) + call(entry)


def execute(seed, program, ticks, path):
    memory = bytearray(seed)
    stop = 0x7000
    program = b'\x31\x00\x80' + program + b'\xc3' + word(stop)
    assert len(program) < 0x3000
    memory[0x100:0x100+len(program)] = program
    src, dst = path/'input', path/'output'
    src.write_bytes(memory)
    p = subprocess.run([ticks, '-m8080', '-pc', '100', '-end', '7000', '-counter',
                        '10000000', '-output', dst, src], check=True, capture_output=True)
    data = dst.read_bytes()
    assert data[65542:65546] == word(stop) + word(0x8000)
    return data[:65536], int(p.stdout.strip())


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--ticks', type=Path, default=Path(
        'D:/Projects/RetroPC/Specialist/MySoft/z88dk/bin/z88dk-ticks.exe'))
    args = parser.parse_args()
    bs = symbols(BIN/'BIOS.sym')
    raster = runpy.run_path(str(ROOT/'scripts/build/build-font-engines.py'))['ramfos_raster']
    native_slots = bytes(c-64 if c >= 0xc0 else c-0x7f if 0x80 <= c <= 0x86 else c for c in range(256))
    with tempfile.TemporaryDirectory() as tmp:
        oracle = Path(tmp) / 'ramfos'
        subprocess.run([ROOT/'tasm/sjasmplus.exe', '--i8080', '-Wno-rdlow', '-DMXOS_KERNEL=0',
                        f'--raw={oracle}.rom', f'--sym={oracle}.sym', 'ramfos.asm'],
                       cwd=ROOT/'source/ramfos', check=True)
        rs = symbols(oracle.with_suffix('.sym'))
        native = bytearray(65536)
        rom = oracle.with_suffix('.rom').read_bytes()
        native[0xc000:0xc000+len(rom)] = rom
        native[rs['v_screenHeight']] = 255
        native[rs['v_topLineHeight']] = 0
        seed = bytearray(65536)
        bios = (BIN/'BIOS.boot.bin').read_bytes()
        seed[0xc000:0xc000+len(bios)] = bios
        seed[bs['bios_upper.escMode']] = 255
        seed[VIDEO] = native[VIDEO] = BACKGROUND

        def run(seed, code):
            return execute(seed, code, args.ticks, Path(tmp))

        def prepare(memory, lower):
            image = bytearray(memory)
            init = (BIN/'fonts'/('Init6x10.i80' if paged else 'InitRF.i80')).read_bytes()
            image[0x5000:0x5000+len(init)] = init
            image[0x5400:0x5406] = word(0xd800) + word(0) + word(lower)
            # FIN1 ожидает заголовок подготовленного образа. После Attach по D780h
            # этот адрес может содержать код, поэтому подставляем заголовок на время вызова.
            previous = image[0xd800:0xd800+51]
            image[0xd800:0xd800+51] = body[:51]
            generated = bytearray(run(image, bytes.fromhex('21 00 54 3e 01') + call(0x5000))[0])
            generated[0xd800:0xd800+51] = previous
            return generated

        for name in ('RotateRF', 'PackedRF', 'FastRF', 'RamfosS', 'Ramfos10'):
            stem = BIN/'fonts'/name
            s = symbols(stem.with_suffix('.sym'))
            body = stem.with_suffix('.i80').read_bytes()
            seed[0xd800:0xd800+len(body)] = body
            lower = 0x1800
            paged = 'FONT_RASTER_ADDR' in s
            size = int.from_bytes(body[44:46], 'little')
            if size:
                seed = prepare(seed, lower)
                assert seed[lower:lower+size] == stem.with_suffix('.pre').read_bytes()
            if paged:
                # Проверяем ядро, которое действительно загружает FONT из RF-описателя.
                fmt = runpy.run_path(str(ROOT/'scripts/images/executable.py'))
                engine = name.removesuffix('RF')
                dll = fmt['decode']((BIN/'fonts/6x10'/(engine+'.dll')).read_bytes(),'dll')
                origin = ((bs['ctrlBootEnd']+127)&0xff00)+128
                resident = bytearray(fmt['relocated_body'](dll,origin-128))
                resident[51] = 128
                seed[origin:origin+len(resident)] = resident
                mod = symbols(BIN/'fonts'/(engine+'10.split.sym'))
                for key in ('attach','scalar','printStringLim','printStringZ','printStringRawLim','printStringRawZ',
                            'FONT_ENGINE_RAW','FONT_ENGINE_RAWZ','FONT_ENGINE_LIM','FONT_ENGINE_ENCODING'):
                    s[key] = mod[key]+origin-128
            installed, _ = run(seed, b'\x11' + word(lower) + call(s['attach']))
            koi7, _ = run(installed, char(255, s['FONT_ENGINE_ENCODING'], True))
            again, _ = run(koi7, char(1, s['FONT_ENGINE_ENCODING'], True))
            if paged:
                pages = list(range(s['FONT_RASTER_ADDR'], s['FONT_RASTER_ADDR'] + 2560, 256))
                pages.extend(range(lower, lower+size, 256))
            else:
                pages = [s['glyphMap']]
            assert koi7[bs['bios_upper.koi7']] == 255
            for page in pages:
                expected = bytearray(installed[page:page+256])
                expected[0x60:0x7f], expected[0xe0:0xff] = expected[0xe0:0xff], expected[0x60:0x7f]
                expected[0x7f] = expected[0x20]
                assert koi7[page:page+256] == again[page:page+256] == expected, (name, hex(page))
            for reset in [char(0, s['FONT_ENGINE_ENCODING'], True), b'\x11'+word(lower)+call(s['attach'])]:
                restored, _ = run(again, reset)
                assert all(restored[p:p+256] == installed[p:p+256] for p in pages)
                assert restored[bs['bios_upper.koi7']] == 0
            text = bytes.fromhex('60 61 7e 7f e0 e1 fe ff 80 81 82 83 84 85 86 41')
            pos = store(bs['mon2_vars.cursorY'], 0x0c30)
            for raw, entry, limited in [(False,'printStringLim',True), (False,'printStringZ',False),
                                        (True,'printStringRawLim',True), (True,'printStringRawZ',False)]:
                screen = bytearray(koi7)
                screen[0x5500:0x5501+len(text)] = text+b'\0'
                single = s['FONT_ENGINE_RAW'] if raw else s['biosEngineControl']
                reference, _ = run(screen, pos+b''.join(char(c, single, raw) for c in text))
                setup = b'\x21\x00\x55' + (b'\x01'+word(len(text)) if limited else b'')
                result, _ = run(screen, pos+setup+call(s[entry]))
                assert result[VIDEO] == reference[VIDEO], (name, 'KOI7', entry)
                cursor = bs['mon2_vars.cursorY']
                assert result[cursor:cursor+2] == reference[cursor:cursor+2]
            rendered = bytearray(installed)
            for inverse in (0, 255):
                native[rs['v_inverse']] = inverse
                rendered[bs['mon2_vars.inverse']] = inverse
                for x in range(4):
                    for code in range(0x80, 0x87):
                        pos = ((12+x) << 8) + 43
                        old = store(rs['v_cursorPos'], pos) + char(code-0x7f, rs['printCharAll'])
                        # Публичный C809h забирает Y/X непосредственно из C63Eh.
                        new = store(rs['v_cursorPos'], pos) + char(code, 0xc809)
                        ref, _ = run(native, old)
                        actual, _ = run(rendered, new)
                        assert ref[VIDEO] == actual[VIDEO], (name, inverse, x, code)
                        assert actual[0xc63e:0xc640] == ref[0xc63e:0xc640]
                        # Чтение по метаданным FNT1, включая произвольную фазу.
                        read, _ = run(actual, store(0xc63e, pos) + call(0xc821) + b'\x32\x00\x60')
                        assert read[0x6000] == code, (name, 'glyph', code, read[0x6000])
                    old = bytearray()
                    new = bytearray()
                    z = bytearray()
                    lim = bytearray()
                    text = bytes(range(0x80, 0x87))*2
                    rendered[0x5500:0x5500+len(text)+1] = text+b'\0'
                    for y in (48, 58):
                        pos = ((12+x) << 8)+y
                        old += store(rs['v_cursorPos'], pos)
                        new += store(bs['mon2_vars.cursorY'], pos)
                        for c in text:
                            old += char(c-0x7f, rs['printCharAll'])
                            new += char(c, s['FONT_ENGINE_RAW'], True)
                        pointer = store(bs['mon2_vars.cursorY'], pos)+b'\x21\x00\x55'
                        z += pointer+call(s['FONT_ENGINE_RAWZ'])
                        lim += pointer+b'\x01'+word(len(text))+call(s['FONT_ENGINE_LIM'])
                    reference, _ = run(native, old)
                    for api, program in [('RAW', new), ('RAW_Z', z), ('RAW_LIM', lim)]:
                        assert run(rendered, program)[0][VIDEO] == reference[VIDEO], (name, x, inverse, api)
                    for c in (32, 65):
                        pos = ((12+x) << 8)+48
                        a = old+store(rs['v_cursorPos'], pos)+char(c, rs['printCharAll'])
                        b = new+store(bs['mon2_vars.cursorY'], pos)+char(c, s['FONT_ENGINE_RAW'], True)
                        assert run(native, a)[0][VIDEO] == run(rendered, b)[0][VIDEO], (name, 'overwrite', c)
            native[rs['v_inverse']] = rendered[bs['mon2_vars.inverse']] = 0
            # Все 256 входных кодов, в том числе нуль внутри пакета и
            # псевдографика на каждой позиции. Сравниваем все 12 КиБ экрана.
            for block in range(8):
                text = bytes(range(block*32, (block+1)*32))
                pos = (12 << 8) | (48 if block % 2 else 250)
                rendered[0x5500:0x5520] = text
                expected = store(rs['v_cursorPos'], pos)
                for code in text:
                    glyph = code-0x7f if 0x80 <= code <= 0x86 else code-64 if code >= 0xc0 else code
                    expected += char(glyph, rs['printCharAll'])
                actual = store(bs['mon2_vars.cursorY'], pos) + bytes.fromhex('21 00 55 01 20 00')
                assert run(native, expected)[0][VIDEO] == run(
                    rendered, actual + call(s['FONT_ENGINE_LIM']))[0][VIDEO], (name, 'all codes', block)
            for y in ((8, 254) if paged else (7, 8, 254, 255)):
                for x in range(12, 16):
                    pos = (x << 8) | y
                    expected = store(rs['v_cursorPos'], pos) + char(7, rs['printCharAll'])
                    actual = store(0xc63e, pos) + char(0x86, 0xc809)
                    assert run(native, expected)[0][VIDEO] == run(rendered, actual)[0][VIDEO], (name, x, y)
            # Управляющие коды здесь передаются как глифы, напрямую.
            for text in (bytes([0x1b, 0x87, 0x97, 0x9a, 0xa0, 0xbf]), bytes([0])):
                pos = 0x0c30
                reference = store(rs['v_cursorPos'], pos)
                direct = store(bs['mon2_vars.cursorY'], pos)
                for code in text:
                    reference += char(code, rs['printCharAll'])
                    direct += char(code, s['FONT_ENGINE_RAW'], True)
                rendered[0x5500:0x5501+len(text)] = text + bytes(1)
                pointer = store(bs['mon2_vars.cursorY'], pos) + bytes.fromhex('21 00 55')
                cases = [direct, pointer + b'\x01' + word(len(text)) + call(s['FONT_ENGINE_LIM'])]
                if 0 not in text:
                    cases.append(pointer + call(s['FONT_ENGINE_RAWZ']))
                expected = run(native, reference)[0][VIDEO]
                for case in cases:
                    assert run(rendered, case)[0][VIDEO] == expected, (name, 'RAW', text)
            # Проверить независимость признаков на непустых границах буквы.
            for flags in range(4):
                a = bytearray(native)
                b = bytearray(rendered)
                offset = 65*8
                a[0xc000+offset] = 0x31 | ((flags & 1) << 7)
                a[0xc007+offset] = 0x23 | ((flags & 2) << 6)
                if paged:
                    changed = raster(a[0xc000:0xc600], native_slots)
                    if name == 'PackedRF':
                        changed = bytes((v | v << 6) & 255 for v in changed)
                    b[s['FONT_RASTER_ADDR']:s['FONT_RASTER_ADDR']+2560] = changed
                else:
                    b[s['fontData']+offset:s['fontData']+offset+8] = a[0xc000+offset:0xc008+offset]
                if size:
                    b = prepare(b, lower)
                assert run(a, store(rs['v_cursorPos'], 43)+char(65, rs['printCharAll']))[0][VIDEO] == run(
                    b, store(bs['mon2_vars.cursorY'], 43)+char(65, s['scalar']))[0][VIDEO]
            if paged:
                # Края MXOS2 ограничивают физическим экраном. RAMFOS переносил
                # переполнение младшего адреса в соседний столбец.
                planes = (BIN/'fonts/ramfos-paged.bin').read_bytes()
                for y in (0, 1, 6, 7, 8, 254, 255):
                    for x in range(12, 16):
                        for inverse in (0, 255):
                            screen = bytearray(installed)
                            screen[bs['mon2_vars.inverse']] = inverse
                            text = bytes([0x80, 0xff, 0x86, 0, 0x41, 0x83, 0x7f, 0x86])
                            screen[0x5500:0x5508] = text
                            expected = bytearray(screen[VIDEO])
                            for i, code in enumerate(text):
                                for row in range(10):
                                    line = y-8+row
                                    if 0 <= line < 256:
                                        bits = planes[row*256+code] ^ inverse
                                        for bit in range(6):
                                            px = x*2+i*6+bit
                                            at, mask = (px//8)*256+line, 0x80 >> (px%8)
                                            expected[at] &= 255-mask
                                            if bits & (32 >> bit):
                                                expected[at] |= mask
                            pos = store(bs['mon2_vars.cursorY'], x*256+y)
                            for code in (b''.join(char(c, s['FONT_ENGINE_RAW'], True) for c in text),
                                         bytes.fromhex('21 00 55 01 08 00')+call(s['FONT_ENGINE_LIM'])):
                                actual = run(screen, pos+code)[0]
                                assert actual[VIDEO] == expected, (name, 'край', x, y, inverse)
                print(name, 'PASS')
                continue
            # Перенос только скалярного ядра на невыровненный адрес.
            start = s['kernelStart']
            core = bytearray(body[start-0xd800:])
            target = 0x6203 if s['RF_LOWER'] else 0x4003
            for (offset,) in struct.iter_unpack('<H', stem.with_suffix('.rel').read_bytes()):
                struct.pack_into('<H', core, offset, struct.unpack_from('<H', core, offset)[0]+target-start)
            pos = store(bs['mon2_vars.cursorY'], 0x0e30)
            original, _ = run(rendered, pos + char(0x86, start))
            relocated = bytearray(rendered)
            relocated[target:target+len(core)] = core
            relocated[start:start+len(core)] = bytes([0x76]) * len(core)
            assert run(relocated, pos + char(0x86, target))[0][VIDEO] == original[VIDEO]
            if 'rfQuad' in s:
                quad = store(bs['mon2_vars.cursorY'], 0x0c30) + bytes.fromhex('21 00 55')
                offset = s['rfQuad']-start
                assert run(rendered, quad+call(s['rfQuad']))[0][VIDEO] == run(
                    relocated, quad+call(target+offset))[0][VIDEO], (name, 'relocated quad')
            rendered[0x5500:0x552a] = bytes(range(0x80, 0x87))*6
            for title, setup, code in (
                ('scalar', pos+b'\x0e\x86', call(start)),
                ('BIOS C809', store(0xc63e, 0x0e30)+b'\x0e\x86', call(0xc809)),
                    ('RAW_LIM 42', pos+b'\x21\x00\x55\x01\x2a\x00', call(s['FONT_ENGINE_LIM']))):
                clocks = run(rendered, setup+code)[1]-run(rendered, setup)[1]
                print(name, title, clocks, 'T', clocks/2000, 'ms')
            print(name, 'PASS')


if __name__ == '__main__':
    main()
