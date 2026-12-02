"""Измерить установку шрифтов через NC по меткам ВИ53 сборки FONT_BENCH."""
from pathlib import Path
import argparse
import json
import struct
import sys
import runpy
import tempfile

ROOT = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(ROOT/'scripts/emu80'), str(ROOT/'scripts/games')]
from campaign_guest import Guest, symbols
from mcp_pool import lease

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--system', type=Path, required=True)
parser.add_argument('--instrumented', type=Path, required=True, help='I80 и соседний SYM FONT_BENCH')
parser.add_argument('--signature', type=Path, default=ROOT/'bin/FONT.i80')
parser.add_argument('--output', type=Path, required=True)
parser.add_argument('--monolithic', action='store_true', help='Подставить полные FNT1 в копию системного образа')
parser.add_argument('--port', type=int, default=19782)
args = parser.parse_args()
lab = args.instrumented
f = symbols(lab.parent, lab.stem)
program = lab.read_bytes()
signature = args.signature.read_bytes()[:12]
rows = []
presets = ['4x8/Compact','4x8/Fast','6x8/Rotate','6x8/Packed','6x8/Fast',
           '6x8/FastK7','6x10/RotateRF','6x10/PackedRF','6x10/FastRF','8x8/Fast']
def monolithic_image(system, path):
    """Заменить только тестовые FNP1 в копии FAT16, сохранив bootstrap и остальные файлы."""
    from campaign_media import read_tree
    fmt = runpy.run_path(str(ROOT/'scripts/images/executable.py'))
    image = bytearray(system.read_bytes())
    entries = {}
    read_tree(bytes(image), entries)
    entries = {k.upper(): bytes(v) for k, v in entries.items()}
    def word(offset):
        return int.from_bytes(image[offset:offset+2], 'little')
    sector = word(11)
    cluster_bytes = sector*image[13]
    fat, fat_bytes = sector*word(14), sector*word(22)
    root = fat+image[16]*fat_bytes
    data = root+((word(17)*32+sector-1)//sector)*sector
    clusters = (len(image)-data)//cluster_bytes
    for preset in presets:
        entry = entries['FONTS/'+preset.upper()+'.FNT']
        raw = (ROOT/'bin/fonts'/preset).with_suffix('.i80').read_bytes()
        full = fmt['encode'](fmt['Image'](raw, load=0xd800, entry=0xd800, flags=4),'fnt')
        assert image.count(entry) == 1
        at = image.index(entry)
        first = int.from_bytes(entry[26:28], 'little')
        assert word(fat+first*2) >= 0xfff8
        count = (len(full)+cluster_bytes-1)//cluster_bytes
        free = [c for c in range(2,clusters+2) if word(fat+2*c) == 0]
        chain = [first]+free[:count-1]
        assert len(chain) == count
        for i, (c, nxt) in enumerate(zip(chain, chain[1:]+[0xffff])):
            for copy in range(image[16]):
                struct.pack_into('<H', image, fat+copy*fat_bytes+c*2, nxt)
            start = data+(c-2)*cluster_bytes
            image[start:start+cluster_bytes] = full[i*cluster_bytes:(i+1)*cluster_bytes].ljust(cluster_bytes, bytes(1))
        struct.pack_into('<I',image,at+28,len(full))
    read_tree(bytes(image))
    path.write_bytes(image)


scratch = tempfile.TemporaryDirectory()
system = args.system.resolve()
if args.monolithic:
    system = Path(scratch.name)/'monolithic.bin'
    monolithic_image(args.system, system)
with lease(port=args.port, size=16, system=system, disk=ROOT/'images/H-Flash-2M-Games.bin') as slot:
    g = Guest(slot, slot.artifacts, ROOT/'bin', 'MAIN', {}, {})
    with g.keep_alive():
        assert g.shell(reset=True)
        for repeat in range(3):
            for preset in presets:
                g.line('C:/FONTS/FONT.COM '+preset, preset.replace('/', '-')+str(repeat))
                g.points(0)
                g.tap('enter')
                for _ in range(100):
                    if g.regs()['pc'] != 0:
                        assert g.advance(15000) == 0
                    if g.read(g.k['bankPage'],1) == bytes(1) and g.read(0,12) == signature:
                        break
                    g.call('debug_step',mode='into')
                else:
                    raise RuntimeError('Не найден вход FONT.COM')
                g.write(0,program)
                g.points(f['committed'],f['error'])
                for _ in range(120):
                    pc = g.advance(20000)
                    if pc not in (f['committed'],f['error']):
                        raise RuntimeError((preset, hex(pc)))
                    if g.read(g.k['bankPage'],1) == bytes(1) and g.read(0,12) == program[:12]:
                        break
                    g.call('debug_step', mode='into')
                assert pc == f['committed'], (preset, g.regs())
                stamps = struct.unpack('<10H', g.read(f['benchStamps'],20))
                elapsed = [(stamps[i]-stamps[i+1]) & 65535 for i in range(7)]
                assert all(t < 32768 for t in elapsed), stamps
                upper_ticks = (stamps[8]-stamps[9]) & 65535
                rows.append(dict(preset=preset, repeat=repeat, ticks=elapsed, upper_ticks=upper_ticks,
                                 ms=round(sum(elapsed)*.128,3)))
                print(preset, rows[-1]['ms'], flush=True)
                assert g.shell()
                args.output.parent.mkdir(parents=True,exist_ok=True)
                args.output.write_text(json.dumps(rows,indent=2),encoding='utf8')
