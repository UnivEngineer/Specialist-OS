"""Упаковать резиденты FNT1 в описатели, общие ядра и растры."""
from pathlib import Path
import re
import runpy
import struct
import subprocess


def expand(data, rule):
    if rule == 0:
        return data
    if rule == 1:
        return bytes((v << 6 | v) & 255 for v in data)
    if rule == 2:
        return bytes(v & 240 for v in data)
    if len(data) != 1024:
        raise ValueError('Размер компактного растра должен быть 1024 Б')
    if rule in (3, 4):
        scale = 17 if rule == 3 else 16
        return bytes(n*scale for v in data for n in (v >> 4, v & 15))
    if rule == 5:
        return bytes(data[y*128+i] for i in range(128) for y in range(8))
    if rule == 6:
        return bytes(((v << shift) | (v >> (6-shift))) & 255 for shift in (2, 4, 6) for v in data)
    if rule in (7, 8):
        pages = []
        for y in range(8):
            i = (2*(y%4) + y//4)*128
            row = data[i:i+128]
            if rule == 7:
                pages.extend((bytes(v >> 2 for v in row), bytes((v << 4) & 255 for v in row)))
            else:
                pages.extend((bytes((v << 6) & 255 for v in row), row))
        return b''.join(pages) + (data if rule == 7 else b'')
    raise ValueError(f'Неизвестная раскладка PF: {rule}')


def prepare_pf(flat, width, height, rule):
    """Описатель задаёт раскладку, PF хранит последовательные строки глифов."""
    rf = bool(rule & 128)
    rule &= 127
    if len(flat) != (1536 if rf else 2048):
        raise ValueError('Некорректная длина PF')
    if rule == 11 and not rf:
        rectangle = bytes((63, 33, 33, 33, 33, 33, 63, 0))
        selected = flat[32*8:127*8]+rectangle+flat[192*8:]+flat[163*8:164*8]+flat[179*8:180*8]
        return bytes(v & 63 for v in selected)
    if rf:
        mapping = bytes(c-64 if c >= 0xc0 else c-127 if 0x80 <= c <= 0x86 else c for c in range(256))
        if rule == 10:
            return mapping+flat
        tools = runpy.run_path(str(Path(__file__).with_name('build-font-engines.py')))
        planes = tools['ramfos_raster'](flat, mapping)
    elif rule in (6, 7, 8, 9):
        codes = list(range(96))+list(range(224,255))
        planes = b''.join(bytes(flat[c*8+y]&63 for c in codes)+bytes(1) for y in (0,4,1,5,2,6,3,7))
        return expand(planes, 0 if rule == 9 else rule)
    else:
        mask = (1 << width)-1
        planes = bytes(flat[c*8+y] & mask for y in range(8) for c in range(256))
        if width == 4:
            planes = bytes(a*16+b for a, b in zip(planes[::2], planes[1::2]))
        if height == 10:
            tools = runpy.run_path(str(Path(__file__).with_name('build-font-engines.py')))
            planes = tools['standard_tall_raster'](planes)
    return expand(planes, rule)


def boot_parts(path, fmt):
    """Вернуть полное тело FNT1 и его файловые зависимости."""
    if path.suffix.lower() == '.cpu':
        path = path.with_suffix('.i80')
    blob = path.read_bytes()
    if not blob.startswith(fmt['MAGIC'][:4]):
        return blob, [path]
    body = fmt['decode'](blob, 'fnt').data
    if body[:4] not in (b'FNP1', b'FNP2'):
        return body, [path]
    if len(body) != 52:
        raise ValueError('Некорректная длина описателя шрифта')
    dll_name = body[4:12].rstrip().decode('ascii')+'.dll'
    dll = next(p for p in path.parent.iterdir() if p.name.lower() == dll_name.lower())
    pf_name = body[20:].split(bytes(1))[0].decode('ascii').replace(chr(92), '/')
    pf = path.parent/pf_name
    offset, size, rule = struct.unpack_from('<HHB', body, 15)
    code = fmt['decode'](dll.read_bytes(), 'dll').data
    pixels = prepare_pf(pf.read_bytes(), code[37], code[38], rule)
    if body[:4] == b'FNP2':
        # BOOT.SYS копирует один блок по D800h. Берём отдельную линковку того
        # же ядра под этот контракт и подставляем текущий PF из описателя.
        fixed_path = path.with_suffix('.i80')
        fixed = bytearray(fixed_path.read_bytes())
        extra = []
        if rule == 11:
            mapping = path.parent.parent/'compact-map.bin'
            extra.append(mapping)
            pixels = mapping.read_bytes()+pixels+bytes(8)
        local_raster = struct.unpack_from('<H', fixed, 42)[0]
        dll_raster = struct.unpack_from('<H', code, 42)[0]
        start = local_raster - (dll_raster-offset) - 0xd800
        if start < 51 or start+size > len(fixed) or len(pixels) != size:
            raise ValueError('Растр FNP2 выходит за границы загрузочного шрифта')
        fixed[start:start+size] = pixels
        return bytes(fixed), [path, dll, pf, fixed_path, *extra]
    if not 51 <= offset <= len(code) or len(pixels) != size:
        raise ValueError('Некорректные границы растра FNP1')
    return code[:offset]+pixels+code[offset:], [path, dll, pf]


def build(root, out, profiles):
    fmt = runpy.run_path(str(root/'scripts/images/executable.py'))
    assembled = {}
    arena_end = int(re.search(r'^FONT_ARENA_END: EQU 0x([0-9A-Fa-f]+)$', (out.parent/'BIOS.sym').read_text(), re.M)[1], 16)
    arena = dict(re.findall(r'(CTRL_\w+) = 0([0-9A-F]+)h', (out.parent/'ctrl-arena.inc').read_text('ascii')))
    def native(data, load, kind):
        return fmt['encode'](fmt['Image'](bytes(data), load=load, entry=load, flags=4), kind)

    def fat_name(name, ext):
        return (name.ljust(8)+ext).upper().encode('ascii')

    def split_engine(family, dest, size, rule):
        # Все растрированные страницы примыкают к потолку арены. Compact 4x8
        # дополнительно строит обращённую таблицу непосредственно под растром.
        address = (arena_end-size) & 0xff00
        anchor = address
        if family.endswith('10'):
            anchor += 512
        if family in ('K7Packed', 'K7Hybrid'):
            anchor += 1024
        if rule in (10, 11):
            anchor += 256
        if dest in assembled:
            assert assembled[dest] == (address, anchor, rule)
            return address
        source, options = profiles[family]
        target = out/(family+'.split')
        def link(origin):
            subprocess.run([str(root/'tasm/sjasmplus.exe'), '--i8080', f'--inc={root / "bin"}', '-Wno-rdlow',
                            *options, '-DFONT_SPLIT', f'-DSPLIT_PAGES_BASE={anchor}',
                            f'-DENGINE_LINK_ORIGIN={origin}', f'--raw={target}.bin',
                            f'--sym={target}.sym', f'--lst={target}.lst',
                            (root/f'source/font/{source}.asm').as_posix()], check=True)
            return Path(str(target)+'.bin').read_bytes()
        # Старший байт нужен и в положениях, вычисленных макросами SjASMPlus.
        # Две линковки отделяют ссылки внутри кода от абсолютных адресов BIOS и PF.
        other = link(0x4180)
        origin = ((int(arena['CTRL_NORMAL_END'],16)+127) & 0xff00)+128
        actual = link(origin)
        raw = link(0x80)
        assert len(raw) == len(other) == len(actual)
        fixes = tuple(i for i,(a,b) in enumerate(zip(raw,other)) if a!=b)
        core = fmt['Image'](raw, load=128, entry=128, flags=4,
                            reloc_kind=fmt['HIGH8'], align_log2=8, relocations=fixes)
        assert fmt['relocated_body'](core,0x4100) == other
        assert fmt['relocated_body'](core,origin-128) == actual
        floor = address - (1024 if rule == 5 else 0)
        if origin+len(raw) > floor:
            raise ValueError(f'{dest}: код и растр перекрываются по {floor:04X}h')
        if family == 'Rotate':
            assert (len(raw)+255)//256*256+size <= 0x1300
        if rule == 10:
            assert (len(raw)+255)//256*256+size <= 0xa00
            rf_origin = ((int(arena['CTRL_BASE'],16)+int(arena['CTRL_RF_BYTES'],16)+127) & 0xff00)+128
            assert rf_origin+len(raw) <= floor
        assembled[dest] = address, anchor, rule
        dest.write_bytes(fmt['encode'](core,'dll'))
        return address

    def pack(folder, name, engine, family, pf, page, transform=0):
        dest = out/folder
        dest.mkdir(exist_ok=True)
        body = (out/(family+'.i80')).read_bytes()
        labels = dict(re.findall(r'^(\w+): EQU 0x(\w+)', (out/(family+'.sym')).read_text('utf8'), re.M))
        offset = int(labels[page], 16) - 0xd800
        pixels = prepare_pf((dest/pf).read_bytes(), body[37], body[38], transform)
        end = offset + len(pixels)
        if name.endswith('RF'):
            body = body[:offset]+pixels+body[end:]
            # Эталон установленной пары для стендов и начальной загрузки.
            (out/(name+'.i80')).write_bytes(body)
            (out/(name+'.sym')).write_bytes((out/(family+'.sym')).read_bytes())
        assert body[offset:end] == pixels, (folder, name)
        resident_size = len(pixels) + (264 if transform == 11 else 0)
        address = split_engine(family, dest/(engine+'.dll'), resident_size, transform & 127)
        path = pf.replace('/', chr(92)).encode('ascii')
        assert len(path) < 32
        desc = b'FNP2'+fat_name(engine,'DLL')+struct.pack('<HHB', address,resident_size,transform)+path.ljust(32,bytes(1))
        (dest/(name+'.fnt')).write_bytes(native(desc, 0xd800, 'fnt'))
        (dest/(name+'.i80')).write_bytes(body)

    default = out/'6x8/Default.fnt'
    default.parent.mkdir(exist_ok=True)
    default.with_suffix('.i80').write_bytes((out/'Default.i80').read_bytes())
    default.write_bytes(native((out/'Default.i80').read_bytes(), 0xd800, 'fnt'))

    for name in ('4x8-KOI8.pf', '6x8-KOI8.pf', '8x8-KOI8.pf', '6x8-RF.pf'):
        (out/name).write_bytes((root/"assets/system-rom/fonts"/name).read_bytes())

    pre = runpy.run_path(str(root/'scripts/build/build-font-prerender.py'))['build_planes']
    for name, ordinary in [('Rotate','Rotate'), ('Packed','Packed6K'), ('Fast','Fast12K')]:
        rule = int(name == 'Packed')
        pack('6x8',name,name,ordinary,'../6x8-KOI8.pf','fontData',rule)
        for suffix, pf, flag in [('', '../6x8-KOI8.pf',0), ('RF','../6x8-RF.pf',128)]:
            pack('6x10',name+suffix,name,name+'10',pf,'FONT_RASTER_ADDR',rule | flag)
        if name != 'Rotate':
            (out/(name+'RF.pre')).write_bytes(pre((out/'ramfos-paged.bin').read_bytes(),
                                                  'packed' if rule else 'full'))
    for name, family in [('Rotate','Graph8x4'), ('Packed','GraphP8K'), ('Fast','Graph14K')]:
        pack('8x8',name,name,family,'../8x8-KOI8.pf','fontData')
    for name, family, rule in [('Packed','Cpm4',3), ('Fast','Cpm4Fast',4), ('Compact','Cpm4Compact',5)]:
        pack('4x8',name,name,family,'../4x8-KOI8.pf','fontData',rule)
    for name, family, rule in [('RotateK7','K7Rotate',9), ('PackedK7','K7Packed',6),
                               ('HybridK7','K7Hybrid',7), ('FastK7','FastK7',8)]:
        pack('6x8',name,name,family,'../6x8-KOI8.pf','K7_TABLES',rule)
    pack('6x8','Small','Small','Compact','../6x8-KOI8.pf','fontData',11)
    pack('6x8','SmallRF','SmallRF','RamfosS','../6x8-RF.pf','glyphMap',128+10)
