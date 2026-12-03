"""Проверить установку всех поставляемых шрифтов через командную строку NC."""
from pathlib import Path
import sys
import struct
import runpy
import tempfile

ROOT = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(ROOT/'scripts/emu80'), str(ROOT/'scripts/games')]
from campaign_guest import Guest, symbols
from campaign_media import read_tree
from mcp_pool import lease

fmt = runpy.run_path(str(ROOT/'scripts/images/executable.py'))
prepare_pf = runpy.run_path(str(ROOT/'scripts/build/font-pairs.py'))['prepare_pf']
build = ROOT/'bin'
system = ROOT/'images/C-Flash-512k-MMX-System-Emu80.bin'
disk = ROOT/'images/H-Flash-2M-Games.bin'
font = symbols(build, 'FONT')
bios = symbols(build, 'BIOS')
cases = [line.split()[0].split('/', 1)[1][:-4]
         for line in (ROOT/'assets/C-Flash-512k-MMX-System.txt').read_text('utf8').splitlines()
         if line.startswith('FONTS/') and line.split()[0].lower().endswith('.fnt')]
edited = '--edited' in sys.argv
changed = {}
if edited:
    work = tempfile.TemporaryDirectory()
    image = bytearray(system.read_bytes())
    entries = {}
    read_tree(bytes(image),entries)
    u16 = lambda at: int.from_bytes(image[at:at+2], 'little')
    sector = u16(11)
    cluster_size = sector*image[13]
    fat = sector*u16(14)
    data = sector*(u16(14)+image[16]*u16(22)+(u16(17)*32+sector-1)//sector)
    for path in ('6x8-KOI8.pf', '6x8-RF.pf'):
        original = (build/'fonts'/path).read_bytes()
        flat = bytearray(original)
        flat[65*8:65*8+8] = bytes([0xB1,4,8,16,30,17,2,0xA3])
        entry = next(e for k,e in entries.items() if k.upper() == ('FONTS/'+path).upper())
        cluster = int.from_bytes(entry[26:28], 'little')
        for at in range(0,len(flat),cluster_size):
            start = data+(cluster-2)*cluster_size
            part = flat[at:at+cluster_size]
            image[start:start+len(part)] = part
            cluster = u16(fat+2*cluster)
        changed[Path(path).name.upper()] = flat
    system = Path(work.name)/'edited.bin'
    system.write_bytes(image)
    cases = ['6x8/Small','6x8/Rotate','6x8/FastK7','6x8/SmallRF','6x10/Fast','6x10/RotateRF','6x10/PackedRF','6x10/FastRF']
def check_glyph_reader(g, enabled, flat, fmt_byte):
    vector = bios['ramfosGetGlyph']
    ptr = int.from_bytes(g.read(vector+1,2),'little')
    assert (ptr != bios['fontNoGlyph']) == enabled
    if not enabled:
        return
    saved = g.regs()
    stub = 0x5800
    coords = 0xc63e
    saved_rf = g.read(coords,2)
    flag = bios['mon2_vars.inverse']
    saved_inv = g.read(flag,1)
    before = g.read(0x9000,512)
    g.write(stub, b'\xcd'+vector.to_bytes(2,'little'))
    g.points(stub+3)
    for inverse in (0,255):
        g.write(flag,bytes([inverse]))
        for x in (0,1,2,3):
            code = 65
            y = 31
            g.write(coords,bytes([y,x]))
            for row,bits in enumerate(flat[code*8:code*8+8]):
                pattern = ((bits ^ inverse) & 63) << (10-2*x)
                pixels = pattern.to_bytes(2,'big')
                g.write(0x9000+y-7+row,pixels[:1])
                g.write(0x9100+y-7+row,pixels[1:])
            hl,bc,de = 0x1234,0xabcd,0x2468
            g.call('regs_set',pc=stub,sp=0x6000,hl=hl,bc=bc,de=de)
            assert g.advance(15000) == stub+3
            regs = g.regs()
            assert (regs['af']>>8,regs['hl'],regs['bc'],regs['de']) == (code,hl,bc,de),(fmt_byte,x,inverse,regs)
    g.write(0x9000,before)
    g.write(flag,saved_inv)
    g.write(coords,saved_rf)
    g.points()
    g.call('regs_set',**saved)


with lease(port=19795, size=16, system=system, disk=disk) as slot:
    guest = Guest(slot, slot.artifacts, build, 'MAIN', {}, {})
    with guest.keep_alive():
        assert guest.shell(reset=True)
        jobs = [(preset, preset) for preset in cases]
        if not edited:
            jobs.extend([('6x8/Default -IMPORT C:/FONTS/6x8-KOI8.pf', '6x8/Default'),
                         ('6x10/Packed -IMPORT C:/FONTS/6x8-KOI8.pf -OUT B:/TESTFONT', '6x10/Packed'),
                         ('B:/TESTFONT.FNT', '6x10/Packed'),
                         ('B:/TESTFONT.FNT -FILE', '6x10/Packed')])
        if '--export' in sys.argv:
            jobs = jobs[-3:]
        for index, (command, preset) in enumerate(jobs):
            guest.line('FONT '+command, f'{index:02}-'+preset.replace('/', '-'))
            guest.points(font['committed'], font['error'])
            guest.tap('enter')
            for _ in range(80):
                pc = guest.regs()['pc']
                if pc not in (font['committed'], font['error']):
                    pc = guest.advance(15000)
                if pc not in (font['committed'], font['error']):
                    raise AssertionError((preset, hex(pc)))
                if guest.read(guest.k['bankPage'], 1) == bytes(1) and guest.read(0, 12) == (build/'FONT.i80').read_bytes()[:12]:
                    break
                guest.call('debug_step', mode='into')
            assert pc == font['committed'], (command, guest.regs(), guest.read(font['staging'],84).hex(), guest.read(font['request'],10).hex())
            base = build/'fonts'/preset
            desc = fmt['decode'](base.with_suffix('.fnt').read_bytes(),'fnt').data
            word = lambda key: int.from_bytes(guest.read(font[key], 2), 'little')
            origin = int.from_bytes(guest.read(bios['fontImageOrigin'], 2), 'little')
            if command.startswith('B:/TESTFONT'):
                end = int.from_bytes(guest.read(origin+40,2), 'little')
                assert end == address+size-origin and guest.read(origin+32,4) == b'FNT1'
                assert guest.read(address,size) == exported_pixels
                assert guest.read(word('lowerBase'),len(exported_lower)) == exported_lower,command
            elif desc[:4] == b'FNP2':
                address, size, rule = struct.unpack_from('<HHB', desc, 15)
                dll = base.parent/(desc[4:12].decode().rstrip()+'.dll')
                core = fmt['decode'](dll.read_bytes(),'dll')
                expected = fmt['relocated_body'](core, origin-128)
                if expected[38] == 10 and expected[39] < 3:
                    expected = expected[:51]+bytes([rule & 128])+expected[52:]
                assert guest.read(font['staging']+32, len(expected)) == expected, preset
                pf = base.parent/desc[20:].rstrip(bytes(1)).decode().replace(chr(92),'/')
                pixels = prepare_pf(changed.get(pf.name.upper(), pf.read_bytes()), expected[37], expected[38], rule)
                if rule == 11:
                    pixels = (build/'fonts/compact-map.bin').read_bytes()+pixels+bytes(8)
                assert size == len(pixels) and guest.read(address, size) == pixels, preset
                check_glyph_reader(guest,bool(rule & 128), changed.get(pf.name.upper(), pf.read_bytes()), expected[39])
                assert word('biosFontCacheCeiling') <= address and origin+len(expected) <= word('biosFontCacheCeiling')
            else:
                expected = base.with_suffix('.i80').read_bytes()
                assert guest.read(font['staging']+32, len(expected)) == expected, preset
            if ' -OUT ' in command:
                exported_pixels = guest.read(address,size)
                extent = int.from_bytes(guest.read(origin+44,2),'little')
                exported_lower = guest.read(word('lowerBase'),extent)
                guest.points(font['fontExportReady'], font['error'])
                pc = guest.advance(15000)
                assert pc == font['fontExportReady'], (command, guest.regs(),guest.read(font['exportIO'],8).hex())
            assert guest.shell()
            print(command, hex(origin), 'PASS', flush=True)
