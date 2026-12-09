"""Проверка переключения FNT при выборе профиля RAMFOS в Emu80."""
from pathlib import Path
import argparse
import sys
import runpy

ROOT = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(ROOT/'scripts/emu80'), str(ROOT/'scripts/games')]
from campaign_guest import Guest, symbols
from campaign_media import read_tree
from mcp_pool import lease

build = ROOT/'bin'
system = ROOT/'images/C-Flash-512k-MMX-System-Emu80.bin'
disk = ROOT/'images/H-Flash-2M-Games.bin'
artifacts = ROOT/'.local/rf-profile'
word = lambda n: n.to_bytes(2, 'little')
font = symbols(build, 'FONT')
b = symbols(build, 'BIOS')
fmt = runpy.run_path(str(ROOT/'scripts/images/executable.py'))
rf_path = build/'fonts/CtrlRF.cpu'
rf_size = len(fmt['decode'](rf_path.read_bytes(), 'cpu', path=rf_path).data)
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--port',type=int,choices=range(19781,19797),default=19796)
scenario = parser.add_mutually_exclusive_group()
for flag in ('tables','keep','profile-rules','control','corrupt','corrupt-control'):
    scenario.add_argument('--'+flag,action='store_true')
args = parser.parse_args()
bad_control = args.corrupt_control
broken = args.corrupt or bad_control
if broken:
    artifacts.mkdir(parents=True,exist_ok=True)
    media = bytearray(system.read_bytes())
    key = b'CTRLRF  DLL' if bad_control else b'6X8-RF  PF '
    locations = [i for i in range(0,len(media)-32,32) if media[i:i+11].upper() == key]
    assert len(locations) == 1
    at = locations[0]+28
    size = int.from_bytes(media[at:at+4],'little')
    media[at:at+4] = (size-1).to_bytes(4,'little')
    system = artifacts/('bad-control.bin' if bad_control else 'bad-font.bin')
    system.write_bytes(media)
if args.profile_rules:
    media = system.read_bytes()
    for original,replacement in [(b'ProfileMXOS   -KOI8', b'ProfileMXOS   -KOI7'), (b'-KOI8 -KeepRF ', b'-KOI8 '+b' '*8), (b'ProfileSTD    -KOI7', b'ProfileSTD    -KOI8')]:
        assert media.count(original) == 1
        media = media.replace(original,replacement)
    artifacts.mkdir(parents=True,exist_ok=True)
    system = artifacts/'profile-rules.bin'
    system.write_bytes(media)
with lease(port=args.port, system=system, disk=disk, artifact_root=artifacts) as slot:
    g = Guest(slot, slot.artifacts, build, 'MAIN', {}, {})
    with g.keep_alive():
        assert g.shell(reset=True)
        def install(name):
            preset = name if '/' in name or name.startswith('-') else '6x10/'+name
            g.line('C:/FONTS/FONT.COM '+preset, 'install-'+name.replace('/','-').replace(':',''))
            target = font['printMemTop' if args.profile_rules else 'fontExportReady']
            entry = font['fontRequestCheck']
            g.points(entry if args.tables else target)
            g.tap('enter')
            if args.tables:
                if g.regs()['pc'] != entry:
                    assert g.advance(15000) == entry
                start = g.call('cpu_state')['cpu_ticks']
                probe = {font['fontReadEngine']: 'engine', font['fontPair.openTableFile']: 'pf'}
                install.opens = []
                while True:
                    g.points(*probe, font['fontExportReady'], font['error'])
                    pc = g.advance(15000)
                    if pc in probe and g.read(b['bankPage'],1) != bytes(1):
                        g.call('debug_step',mode='into')
                        continue
                    if pc not in probe:
                        assert pc == font['fontExportReady'], (name,hex(pc),g.regs())
                        break
                    install.opens.append(probe.pop(pc))
            expected = (build/'FONT.i80').read_bytes()[target:target+8]
            while g.regs()['pc'] != target or g.read(target,8) != expected:
                if g.regs()['pc'] == target:
                    g.call('debug_step',mode='into')
                assert g.advance(15000) == target
            if args.tables:
                return (g.call('cpu_state')['cpu_ticks']-start)/2000
        def api(op, a):
            stub = 0x4800
            regs = dict(bc=0x1234, de=0x2468, hl=0x3579)
            g.write(stub, b'\xcd'+word(b['mx_callRegs'])+word(op))
            g.points(stub+5)
            g.call('regs_set', pc=stub, sp=0x5600, af=(a<<8)|2, **regs)
            start_ticks = g.call('cpu_state')['cpu_ticks']
            pc = g.advance(15000)
            api.last_ms = (g.call('cpu_state')['cpu_ticks']-start_ticks)/2000
            assert pc == stub+5, (hex(pc), g.regs())
            got = g.regs()
            assert all(got[k] == v for k,v in regs.items()), got
            return got['af']>>8, got['af']&1
        def check_rf_glyph():
            # Напечатать A, вернуть курсор в ту же фазу, прочитать через C821h.
            stub = 0x4800
            pos = b'\x21\x30\x03\x22'+word(b['mx_cursorY'])
            payload = pos+b'\x3eA\xcd'+word(b['FONT_ENGINE_RAW'])+b'\x21\x30\x03\x22'+word(b['ramfos_cursorPos'])+b'\xcd\x21\xc8'
            g.write(stub,payload)
            g.points(stub+len(payload))
            g.call('regs_set',pc=stub,sp=0x5600)
            assert g.advance(10000) == stub+len(payload)
            assert g.regs()['af'] >> 8 == 65,g.regs()
        def active():
            assert g.read(b['io_vars.fontName'],8).upper() == b'SMALLRF '
            origin = int.from_bytes(g.read(b['fontImageOrigin'],2),'little')
            code = (build/'fonts/RamfosS.split.bin').read_bytes()
            assert g.read(b['FONT_ENGINE_HEADER'],8) == b'FNT1'+bytes([3,6,10,3])
            assert origin >= b['ctrlArenaBase']+rf_size, (hex(origin), hex(b['ctrlArenaBase']), g.read(0xda80,12).hex(),g.read(b['FONT_ENGINE_HEADER'],16).hex())
            assert g.read(b['GLYPH_CACHE_START'],2) == word(origin+len(code))
            assert g.read(b['fontCacheCeiling'],2) == word(0xe500)
            assert g.read(b['FONT_ENGINE_HEADER']+10,2) == word(0xe600)
            assert g.read(b['printCharBody']+1,2) == word(b['ctrlArenaBase'])
            assert g.read(b['v_memTop'],2) == word(b['APP_MEMORY_END']-1)
        if args.tables:
            install('6x8/Fast')
            assert g.read(b['io_vars.fontName'],8).strip().upper() == b'FAST'
            previous = 'Fast'
            for engine, upper, lower in (('Fast',0,0),('Fast',0,0),('Packed',0,0),('Fast',0,0),('Rotate',1,1)):
                assert g.shell()
                ms = install('6x8/'+engine)
                flags = (g.read(font['fontPair.reuseUpper'],1)[0], g.read(font['reuseAll'],1)[0])
                assert flags == (upper,lower),(engine,flags)
                if previous == engine:
                    assert not install.opens,(engine,install.opens)
                else:
                    assert install.opens == (['engine'] if upper else ['engine','pf']), install.opens
                previous = engine
                if engine in ('Fast','Packed') and install.opens:
                    prepared = (build/'fonts'/('Fast12K.pre' if engine=='Fast' else 'Packed6K.pre')).read_bytes()
                    base = int.from_bytes(g.read(font['lowerBase'],2),'little')
                    assert base + len(prepared) == b["MON2_MEMORY_END"], (engine, hex(base))
                    assert g.read(base,len(prepared)) == prepared
                print(engine, 'files',install.opens,'upper reused',bool(upper) if install.opens else 'unchanged',
                      'ms',ms,flush=True)
            # На B: переписываем один байт PF через открытый FAT-файл без усечения.
            def guest_write(name, data, *, create):
                saved = g.regs()
                handle = 0x4800
                trap = 0x4a00
                def op(kind):
                    g.write(trap,b'\xcd'+word(b['mx_callRegs'])+word(b['MXOS_DOS_FILEHANDLE']))
                    g.points(trap+5)
                    g.call('regs_set',pc=trap,sp=saved['sp'],hl=handle,af=kind<<8)
                    assert g.advance(15000) == trap+5
                    assert not g.regs()['af'] & 1,(name,kind,g.regs())
                g.write(handle,bytes(font['FILE_HANDLE']))
                g.write(0x4900,name.encode()+bytes(1))
                g.write(handle+font['FH_BUFFER'],word(0x4900))
                mode = font['FILE_MODE_WRITE'] | (font['FILE_MODE_CREATE'] if create else 0)
                g.write(handle+font['FH_MODE'],bytes([mode]))
                op(font['FILE_OP_OPEN_PATH'])
                for offset in range(0,len(data),256):
                    part = data[offset:offset+256]
                    g.write(0x4b00,part)
                    g.write(handle+font['FH_BUFFER'],word(0x4b00))
                    g.write(handle+font['FH_COUNT'],word(len(part)))
                    op(font['FILE_OP_WRITE'])
                cluster = g.read(handle+26,2)
                op(font['FILE_OP_CLOSE'])
                g.call('regs_set',**saved)
                return cluster
            from dataclasses import replace
            preset = fmt['decode']((build/'fonts/6x8/Rotate.fnt').read_bytes(),'fnt')
            descriptor = preset.data[:20]+b'GLYPH.PF'.ljust(32,bytes(1))
            guest_write('B:/TEST.FNT',fmt['encode'](replace(preset,data=descriptor),'fnt'),create=True)
            guest_write('B:/ROTATE.DLL',(build/'fonts/6x8/Rotate.dll').read_bytes(),create=True)
            files = {key.upper(): value for key,value in read_tree(system.read_bytes())[0].items()}
            guest_write('B:/INIT6.DLL',files['FONTS/6X8/INIT6.DLL'],create=True)
            pixels = (build/'fonts/6x8-KOI8.pf').read_bytes()
            cluster = guest_write('B:/GLYPH.PF',pixels,create=True)
            assert g.shell()
            install('B:/TEST.FNT')
            assert install.opens == ['engine','pf']
            changed = bytes([(pixels[0]^0x3f)&0x3f])
            assert guest_write('B:/GLYPH.PF',changed,create=False) == cluster
            saved = g.regs()
            assert api(b['MXOS_BIOS_PROFILE'],2) == (3,0)
            assert api(b['MXOS_BIOS_PROFILE'],3) == (2,0)
            assert g.read(b['FONT_ADDR'],1) == pixels[:1]
            g.call('regs_set',**saved)
            assert g.shell()
            install('B:/TEST.FNT')
            assert not install.opens and g.read(b['FONT_ADDR'],1) == pixels[:1],install.opens
            assert g.shell()
            install('B:/TEST.FNT -RELOAD')
            assert install.opens == ['engine','pf'] and g.read(b['FONT_ADDR'],1) == changed
            assert g.shell()
            install('B:/TEST.FNT')
            assert not install.opens,install.opens
            # Такой же относительный GLYPH.PF из другого каталога имеет свой растр.
            saved = g.regs()
            trap = 0x4a00
            g.write(0x4900,b'B:/SECOND\0')
            g.write(trap,b'\xcd'+word(b['mx_callRegs'])+word(b['MXOS_DOS_DIRECTORY']))
            g.points(trap+5)
            g.call('regs_set',pc=trap,sp=saved['sp'],hl=0x4900,af=font['DIR_OP_MKDIR']<<8)
            assert g.advance(15000) == trap+5 and not g.regs()['af'] & 1
            g.call('regs_set',**saved)
            for leaf,data in (('TEST.FNT',fmt['encode'](replace(preset,data=descriptor),'fnt')),
                              ('ROTATE.DLL',(build/'fonts/6x8/Rotate.dll').read_bytes()),
                              ('INIT6.DLL',files['FONTS/6X8/INIT6.DLL']),('GLYPH.PF',pixels)):
                guest_write('B:/SECOND/'+leaf,data,create=True)
            assert g.shell()
            install('B:/SECOND/TEST.FNT')
            assert install.opens == ['engine','pf'] and g.read(b['FONT_ADDR'],1) == pixels[:1]
            print('Edited PF kept until -RELOAD; repeat opens no files; different parent reads own PF PASS',flush=True)
            sys.exit(0)
        if args.profile_rules:
            install('-P=MXOS')
            assert g.read(b['bios_upper.koi7'],1) == b'\xff'
            assert g.shell()
            install('-P=STD')
            assert g.read(b['bios_upper.koi7'],1) == bytes(1)
            assert g.read(b['io_vars.fontName'],8).strip().upper() == b'ROTATE'
            assert g.read(b['biosProfile'],1) == bytes([3])
            assert g.shell()
            install('-P=RAMFOS')
            assert g.read(b['io_vars.fontName'],8).strip().upper() == b'SMALLRF'
            assert g.read(b['biosProfile'],1) == bytes([3])
            assert g.shell()
            install('6x8/Fast')
            # Отдельная загрузка Ctrl не должна менять адреса переменных, векторы и memTop.
            vectors = g.read(0xc800,b['PROFILE_VECTOR_BYTES'])
            ceiling = g.read(b['v_memTop'],2)
            prepared = (build/'fonts/Fast12K.pre').read_bytes()
            base = b['MON2_MEMORY_END']-len(prepared)
            assert api(b['MXOS_DOS_FONT_CONFIG'],4)[1] == 0
            assert g.read(0xc800,len(vectors)) == vectors and g.read(b['v_memTop'],2) == ceiling
            assert api(b['MXOS_BIOS_PROFILE'],2) == (3,0)
            assert g.read(base,len(prepared)) == prepared
            assert g.read(b['bios_upper.koi7'],1) == bytes(1)
            assert g.read(b['io_vars.fontName'],8).strip().upper() == b'FAST'
            assert api(b['MXOS_BIOS_PROFILE'],1) == (2,0)
            active()
            assert api(b['MXOS_BIOS_PROFILE'],3) == (1,0)
            assert g.read(b['bios_upper.koi7'],1) == b'\xff'
            # Защищённое выделение в последней странице должно отклонить переход без побочных записей.
            def memory_page(op):
                stub = 0x4800
                g.write(stub,b'\xcd'+word(b['mx_callRegs'])+word(b['MXOS_DOS_MEMORY']))
                g.points(stub+5)
                g.call('regs_set',pc=stub,sp=0x5600,af=op<<8,bc=0,hl=0x8ff0,de=16)
                assert g.advance(15000) == stub+5 and not g.regs()['af'] & 1
            memory_page(b['MEM_OP_MAINREGISTER'])
            page = g.read(0x8f00,256)
            assert api(b['MXOS_BIOS_PROFILE'],2) == (b['MEM_ERROR_NOMEM'],1)
            assert g.read(0x8f00,256) == page and api(b['MXOS_BIOS_PROFILE'],255) == (3,0)
            memory_page(b['MEM_OP_FREE'])
            assert api(b['MXOS_BIOS_PROFILE'],2) == (3,0)
            print('ProfileSTD -KOI8; ProfileRAMFOS without -KeepRF selects SmallRF PASS')
            sys.exit(0)
        if args.keep:
            install('6x8/Fast')
            assert g.read(b['io_vars.fontName'],8).strip().upper() == b'FAST'
            assert api(b['MXOS_BIOS_PROFILE'],2) == (3,0)
            assert g.read(b['io_vars.fontName'],8).strip().upper() == b'FAST'
            assert api(b['MXOS_BIOS_PROFILE'],1) == (2,0)
            active()
            check_rf_glyph()
            assert api(b['MXOS_BIOS_PROFILE'],3) == (1,0)
            origin = int.from_bytes(g.read(b['fontImageOrigin'],2),'little')
            assert g.read(b['bios_upper.fontTableKey'],1) == bytes([0x8a])
            # Метка в коде покажет, что повторный вход установил только CtrlRF.
            marker_at = origin+51
            saved = g.read(marker_at,1)
            marker = bytes([saved[0]^0xff])
            g.write(marker_at,marker)
            assert api(b['MXOS_BIOS_PROFILE'],1) == (3,0)
            assert g.read(marker_at,1) == marker
            g.write(marker_at,saved)
            active()
            check_rf_glyph()
            print('-KeepRF replaces MXOS Fast, preserves SmallRF and reads C821h PASS')
            sys.exit(0)
        if args.control:
            install('8x8/Fast')
            assert g.read(b['FONT_ENGINE_HEADER']+8,2) == word((build/'fonts/Graph14K.split.bin').stat().st_size)
            address = b['ctrlArenaBase']
            def resident(name):
                path = build/'fonts'/(name+'.cpu')
                dll = fmt['decode'](path.read_bytes(),'cpu',path=path)
                return fmt['relocated_body'](dll,address)
            for op,name in [(4,'CtrlMon2'),(5,'CtrlMXOS')]:
                status = api(b['MXOS_DOS_FONT_CONFIG'],op)
                assert not status[1], (name,status)
                assert g.read(b['io_vars.fontName'],8).strip().upper() == b'FAST'
                expected = resident(name)
                actual = g.read(address,len(expected))
                assert actual == expected, (name,status,actual[:22].hex(),expected[:22].hex(),next(i for i in range(len(actual)) if actual[i]!=expected[i]))
                print(name, 'FAT -> DOS -> MAIN PASS')
            assert api(b['MXOS_DOS_FONT_CONFIG'],6)[1] == 0
            first_ms = api.last_ms
            active()
            address = b['ctrlArenaBase']
            expected = resident('CtrlRF')
            assert g.read(address,len(expected)) == expected
            at = 0xe600
            before = g.read(at,1)
            marker = bytes([before[0]^0x20])
            g.write(at,marker)
            assert api(b['MXOS_DOS_FONT_CONFIG'],6)[1] == 0
            assert g.read(at,1) == marker
            repeat_ms = api.last_ms
            assert api(b['MXOS_DOS_FONT_CONFIG'],7)[1] == 0
            assert api.last_ms < first_ms/10
            # Меняем обработчик и возвращаем RF. Теперь FONTLOAD обязан войти,
            # но уже загруженный PF всё равно должен остаться нетронутым.
            assert api(b['MXOS_DOS_FONT_CONFIG'],4)[1] == 0
            assert api(b['MXOS_DOS_FONT_CONFIG'],6)[1] == 0
            assert g.read(at,1) == marker
            g.write(at,before)
            print('DOS FONTLOAD: SmallRF cold / same request / same PF after MON2',
                  first_ms,repeat_ms,api.last_ms,'ms; upper raster retained PASS')
            sys.exit(0)
        first = 'Fast' if broken else 'FastRF'
        install(first)
        assert g.read(font['lowerBase'],2) != bytes(2)
        assert g.read(b['io_vars.fontName'],8).strip().upper() == first.upper().encode()
        print(first, 'installed', flush=True)
        status = api(b['MXOS_BIOS_PROFILE'],2)
        assert status == (3,0), status
        assert g.read(b['io_vars.fontName'],8).strip().upper() == first.upper().encode()
        assert g.read(b['bios_upper.koi7'],1) == b'\xff'
        if broken:
            def snapshot():
                return (g.read(b['ctrlArenaBase'],b['FONT_ARENA_END']-b['ctrlArenaBase']),g.read(b['printCharBody'],3),
                        g.read(b['v_memTop'],2),g.read(b['io_vars.fontName'],8))
            previous = snapshot()
            assert api(b['MXOS_BIOS_PROFILE'],1)[1] == 1
            assert api(b['MXOS_BIOS_PROFILE'],255) == (2,0)
            assert previous == snapshot()
            assert g.read(b['bios_upper.koi7'],1) == b'\xff'
            print(('Invalid CtrlRF.dll' if bad_control else 'Invalid PF')+' preserves MON2, renderer and MEM reservation PASS')
            sys.exit(0)
        assert api(b['MXOS_BIOS_PROFILE'],1) == (2,0)
        active()
        assert g.read(b['bios_upper.koi7'],1) == g.read(b['ramfos_koi7'],1) == bytes(1)
        assert api(b['MXOS_BIOS_PROFILE'],255) == (1,0)
        assert api(b['MXOS_BIOS_PROFILE'],0)[1] == 1
        assert api(b['MXOS_BIOS_PROFILE'],3) == (1,0)
        assert g.read(b['io_vars.fontName'],8).strip().upper() == b'SMALLRF'
        assert g.read(b['bios_upper.koi7'],1) == bytes(1)
        g.points(b['biosRunShell'])
        g.call('regs_set',pc=b['biosBankShell'],sp=b['STACK_ADDR'])
        assert g.advance(15000) == b['biosRunShell']
        assert g.read(b['io_vars.fontName'],8).strip().upper() == first.upper().encode()
        assert g.read(b['bios_upper.koi7'],1) == bytes(1)
        print('MXOS -> STD -> RAMFOS fallback -> shell: original FastRF restored in KOI8 PASS',flush=True)
        assert g.shell(reset=True)
        install('-P=MXOS')
        assert g.shell()
        g.line('H:/BURAN/BURAN-RF.EXE','run-mxrf')
        g.points(b['biosSetProfile'])
        g.tap('enter')
        if g.regs()['pc'] != b['biosSetProfile']:
            pc = g.advance(15000)
            if pc != b['biosSetProfile']:
                g.frame('profile-not-reached')
                raise AssertionError((slot.artifacts,hex(pc),g.regs()))
        # После освобождения нижней MAIN обычный растр меняется на SmallRF.
        assert g.regs()['af'] >> 8 == 1
        g.points(0)
        files = {path.upper(): data for path, data in read_tree(disk.read_bytes())[0].items()}
        signature = files['BURAN/BURAN-RF.EXE'][32:44]
        for _ in range(60):
            pc = g.advance(15000)
            assert pc == 0, (hex(pc), g.regs())
            if g.read(b['bankPage'],1) == bytes(1):
                break
            g.call('debug_step',mode='into')
        else:
            raise AssertionError('RUN не передал управление в MAIN')
        assert g.read(0, len(signature)) == signature
        assert g.read(b['biosProfile'],1) == bytes([1])
        assert g.read(b['printCharBody']+1,2) == word(b['ctrlArenaBase'])
        active()
        assert g.read(b['bios_upper.koi7'],1) == bytes(1)
        title = g.read(b['ctrlArenaBase']+3,12).upper()
        assert title == b'BURAN-RF EXE', title
        check_rf_glyph()
        print('RUN: MXRF entry, RF file name and C821h PASS')
