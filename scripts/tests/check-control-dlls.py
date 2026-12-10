"""Проверка перемещения и вызова управляющих DLL из установленного FNT на 8080."""
import subprocess
import runpy
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
BIN = ROOT/'bin'
fmt = runpy.run_path(str(ROOT/'scripts/images/executable.py'))
cpu = runpy.run_path(str(ROOT/'scripts/tests/check-ramfos-font.py'))
bios = cpu['symbols'](BIN/'BIOS.sym')
word = cpu['word']
call = cpu['call']
ticks = Path('D:/Projects/RetroPC/Specialist/MySoft/z88dk/bin/z88dk-ticks.exe')
base = bios['ctrlArenaBase']
boot = (BIN/'bootstrap/CtrlMXOS.bin').read_bytes()
core = (BIN/'BIOS.sys').read_bytes()
assert 0xc000+len(core) == bios['systemDriverBase']
assert core+bytes(base-bios['systemDriverBase'])+boot == (BIN/'BIOS.boot.bin').read_bytes()

def text_bytes(data):
    return b''.join(bytes((0x0e, c)) + call(bios['mon2_printCharOld']) for c in data)

with tempfile.TemporaryDirectory() as work:
    def run(seed, code):
        return cpu['execute'](seed, code, ticks, Path(work))[0]
    oracle = Path(work)/'ramfos'
    subprocess.run([ROOT/'tasm/sjasmplus.exe','--i8080','-Wno-rdlow','-DMXOS_KERNEL=0',
                    f'--sym={oracle}.sym',f'--raw={oracle}.rom','ramfos.asm'],
                   cwd=ROOT/'source/ramfos',check=True,capture_output=True)
    rs = cpu['symbols'](oracle.with_suffix('.sym'))
    native = bytearray(65536)
    rom = oracle.with_suffix('.rom').read_bytes()
    native[0xc000:0xc000+len(rom)] = rom
    def check_scroll(installed,address):
        cs = cpu['symbols'](BIN/'fonts/CtrlRF.sym')
        checks = 0
        for top,bottom in [(0,250),(10,240)]:
            for inverse in (0,255):
                for command,y,x in ((0x91,68,0),(0x91,69,3),(0x92,108,6),(0x92,109,3),
                                    (0x9a,58,0),(0x1f,58,3),(0x1a,bottom-2,3),(0x41,bottom-2,192),(0x8f,58,3)):
                    pos = word(y+x*256)
                    for original in (True,False):
                        screen = bytearray(native if original else installed)
                        symbols = rs if original else cs
                        origin = 0 if original else address
                        for key,start in [('v_topLineHeight',top),('v_screenHeight',bottom)]:
                            at = origin+symbols[key]
                            screen[at:at+2] = bytes((start,start+(10 if key=='v_topLineHeight' else -10)))
                        cur = rs['v_cursorPos'] if original else bios['mx_cursorY']
                        inv = rs['v_inverse'] if original else bios['mx_vars.inverse']
                        screen[cur:cur+2] = pos
                        if not original:
                            screen[bios['mx_vars.keyLocks']] = 0
                            screen[bios['ramfos_rusLat']] = native[rs['v_rusLat']]
                        screen[inv] = inverse
                        if not original:
                            screen[inv+1] = inverse
                        screen[cpu['VIDEO']] = cpu['BACKGROUND']
                        entry = rs['printChar'] if original else bios['mon2_printCharOld']
                        code = cpu['char'](command,entry)
                        # В оригинале внутренний scrollUp затирает C перед прорисовкой.
                        # Явный перевод строки даёт эталон для запрошенного глифа.
                        if original and command == 0x41 and x >= 190:
                            code = cpu['char'](0x0a,entry)+code
                        out = run(screen,code)
                        result = out[cpu['VIDEO']],out[cur:cur+2]
                        if original:
                            expected = result
                        else:
                            assert result == expected, (hex(command),y,x,top,bottom,inverse,
                                next((divmod(i,256) for i,(a,b) in enumerate(zip(result[0],expected[0])) if a!=b),None),result[1],expected[1])
                    checks += 1
        print(f'RAMFOS original vs BIOS, {checks} complete VRAM and cursor comparisons PASS')

    def check_service_rows(installed, address):
        cs = cpu['symbols'](BIN/'fonts/CtrlRF.sym')
        top = address + cs['v_topLineHeight']
        bottom = address + cs['v_screenHeight']
        cursor = bios['mx_cursorY']
        frame = bytearray(installed)
        frame[top:top+2] = bytes((10,20))
        frame[bottom:bottom+2] = bytes((240,230))
        frame[cpu['VIDEO']] = cpu['BACKGROUND']

        def bars(memory):
            return [(memory[at:at+10], memory[at+240:at+256])
                    for at in range(0x9000, 0xc000, 256)]

        for commands, y, x, home in ((b'\x1fa\x1f',58,3,True), (b'\x0c',138,30,True),
                (b'\x1a',238,3,False), (b'A',238,192,False), (b'\x1a',248,0,False),
                (b'\x19',8,3,False), (b'\x91',8,0,False), (b'\x9a',8,0,False),
                (b'\x9a',2,0,False)):
            frame[cursor:cursor+2] = word(y+x*256)
            actual = run(frame,text_bytes(commands))
            assert bars(actual) == bars(frame), (commands,y,x)
            assert actual[top:top+2] == bytes((10,20)) and actual[bottom:bottom+2] == bytes((240,230))
            if home:
                assert actual[cursor:cursor+2] == word(18), (commands,actual[cursor:cursor+2])

        actual = run(frame,text_bytes(b'\x1f\x1f'))
        assert actual[top:top+2] == bytes((0,10)) and actual[bottom:bottom+2] == bytes((250,240))
        assert actual[cursor:cursor+2] == word(8)
        print('CtrlRF: service rows survive clear, Home, scrolling and text wrap PASS')
    for name in ('CtrlMXOS','CtrlMon2','CtrlRF'):
        path = BIN/'fonts'/(name+'.cpu')
        dll = fmt['decode'](path.read_bytes(), 'cpu', path=path)
        assert dll.reloc_kind == fmt['WORD16']
        font = '6x8/SmallRF' if name == 'CtrlRF' else '6x8/Default'
        path = (BIN/'fonts'/font).with_suffix('.fnt')
        preset = fmt['decode'](path.read_bytes(),'fnt').data
        for address in (base, 0x3547):
            memory = bytearray(65536)
            memory[0xc000:0xc000+len(core)] = core
            origin = 0xd800
            if name == 'CtrlRF':
                origin = ((base+bios['RF_CONTROL_CAPACITY']+127) & 0xff00)+128
                kernel = fmt['decode'](path.with_suffix('.dll').read_bytes(),'dll')
                renderer = fmt['relocated_body'](kernel,origin-128)
                raster = int.from_bytes(preset[15:17],'little')
                source = BIN/'fonts/6x8-RF.pf'
                data = runpy.run_path(str(ROOT/'scripts/build/font-pairs.py'))['prepare_pf'](source.read_bytes(),6,10,preset[19])
                memory[raster:raster+len(data)] = data
            else:
                renderer = preset
            body = fmt['relocated_body'](dll,address)
            assert address+len(body) <= bios['FONT_ENGINE_END']
            assert address+len(body) <= origin or origin+len(renderer) <= address
            memory[origin:origin+len(renderer)] = renderer
            pc = bios['printCharBody']
            assert memory[pc] == 0xc3
            memory[pc+1:pc+3] = word(address)
            cursor = bios['mx_cursorY']
            if name == 'CtrlMon2':
                size = bios['PROFILE_VECTOR_BYTES']
                memory[0xc800:0xc800+size] = (BIN/'BIOS.vectors.bin').read_bytes()[-size:]
                cursor = bios['mon2_vars.cursorY']
            memory[cursor:cursor+2] = word(8)
            memory[bios['bios_upper.escMode']] = 255
            initialized = bytearray(run(memory,b'\x11'+word(0)+call(origin)))
            initialized[address:address+len(body)] = body
            if name == 'CtrlMXOS':
                result = run(initialized,text_bytes(b'\x1bY!!A'))
                assert result[cursor:cursor+2] == bytes((18,6))
                assert fmt['relocated_body'](dll,base) == boot
            elif name == 'CtrlMon2':
                result = run(initialized,text_bytes(b'A \x08\x0d\x0a'))
                assert result[cursor:cursor+2] == bytes((18,0))
            else:
                if address == base:
                    check_scroll(initialized,address)
                    check_service_rows(initialized,address)
                result = run(initialized,text_bytes(b'\x97'))
                assert result[0xc62c] == result[bios['bios_upper.koi7']] == 255
                result = run(result,text_bytes(b'\x98\x1bY!!A'))
                assert result[0xc62c] == result[bios['bios_upper.koi7']] == 0
                assert result[cursor:cursor+2] == bytes((18,6))
            assert any(result[0x9000:0xc000])
            print(f'{name}: {len(body)} B at {address:04X}h PASS')
