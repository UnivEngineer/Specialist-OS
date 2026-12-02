"""Сравнение установленных RAMFOS 6×10 и контрольных движков в FontBen."""
from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
import argparse
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(ROOT/'scripts/emu80'), str(ROOT/'scripts/games')]
from campaign_guest import Guest, symbols
from mcp_pool import lease

OUT = ROOT/'docs/bench/font-6x10/compat'
BUILD = ROOT/'bin'
SYSTEM = ROOT/'images/C-Flash-512k-MMX-System-Emu80.bin'
DISK = ROOT/'images/H-Flash-2M-Games.bin'
RAMFOS = ('SmallRF', 'RotateRF', 'PackedRF', 'FastRF')


def advance_to_guest(g, stops, signature):
    # Адреса MAIN-программ пересекаются с адресами DOS и других банков.
    for _ in range(250):
        pc = g.advance(15000)
        if pc not in stops:
            raise RuntimeError(f'Не достигнута точка FontBen, PC={pc:04X}h')
        if g.read(g.k['bankPage'], 1) == bytes(1) and g.read(0, 12) == signature:
            return pc
        g.call('debug_step', mode='into')
    raise RuntimeError('Не найдена программа в MAIN')


def launch(g, command, stop, signature):
    g.line(command, 'command')
    g.points(stop)
    g.tap('enter')
    advance_to_guest(g, [stop], signature)


def measure(job, main_text=False):
    index, (module, engine, inverse) = job
    font = symbols(BUILD, 'FONT')
    grid = symbols(BUILD, 'FONTCOM')
    signature = (BUILD/'FONTCOM.i80').read_bytes()[:12]
    tall = module.endswith('10')
    folder = '6x10' if tall or module in RAMFOS[1:] else '6x8'
    name = module[:-2] if tall else module
    if '/' in module:
        folder, name = module.split('/')
    tag = module.replace('/', '-') if engine == 'BIOS' else 'legacy-'+engine
    if inverse:
        tag += '-inv'
    with lease(port=19782+index, size=16, system=SYSTEM, disk=DISK, artifact_root=OUT/'slots') as slot:
        g = Guest(slot, slot.artifacts, BUILD, 'MAIN', {}, {})
        with g.keep_alive():
            assert g.shell(reset=True)
            # Уже установленный движок идёт к отчёту без повторного attach.
            launch(g, 'C:/FONTS/FONT.COM '+folder+'/'+name, font['fontExportReady'], (BUILD/'FONT.i80').read_bytes()[:12])
            if module in ('PackedRF', 'FastRF', 'Packed10', 'Fast10'):
                lower = int.from_bytes(g.read(font['lowerBase'], 2), 'little')
                expected = (BUILD/'fonts'/(module+'.pre')).read_bytes()
                assert lower and g.read(lower, len(expected)) == expected, module
            assert g.shell()
            command = 'H:/BENCH/FONTBEN/FONTBEN.COM -Q -N -E '+engine
            if main_text:
                command += ' -M -P OFF'
            launch(g, command+(' -I' if inverse else ''), grid['gridPreNext'], signature)
            stops = [grid[n] for n in ('gridMeasured', 'gridError', 'gridInverseError', 'gridExit')]
            g.points(*stops)
            results = []
            while True:
                pc = advance_to_guest(g, stops, signature)
                if pc == grid['gridExit']:
                    break
                assert pc == grid['gridMeasured'], (tag, hex(pc))
                pre, kind, route = g.read(grid['gridPre'], 3)
                ticks = int.from_bytes(g.read(grid['v_elapsed'], 4), 'little')
                assert 0 < ticks < 65536, (tag, kind, route, ticks)
                video = g.read(0x9000, 12288)
                # Нижние 16 строк принадлежат индикатору самого FontBen.
                frame = b''.join(video[i:i+240] for i in range(0, len(video), 256))
                results.append(dict(pre=pre, kind=kind, route=route, ticks=ticks, ms=round(ticks*.128, 3),
                                    screen=hashlib.sha256(frame).hexdigest(),
                                    cursor=g.read(grid['mon2_vars.cursorY'], 2).hex()))
                g.call('debug_step', mode='into')
            keys = {(r['pre'], r['kind'], r['route']) for r in results}
            if main_text:
                assert {(k,r) for _,k,r in keys} == {(k,0) for k in (0,1,2,3,4,6)} and len(results) == 6, tag
                assert results[2]['cursor'] == results[-1]['cursor'] and results[2]['screen'] == results[-1]['screen'], tag
            else:
                assert len(keys) == len(results) == (15 if engine == 'BIOS' else 30), tag
            assert g.shell()
    (OUT/(tag+'.json')).write_text(json.dumps(dict(engine=engine, module=module, inverse=int(inverse),
                                                   results=results), indent=2), encoding='utf8')
    return tag, results


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--main-text', action='store_true', help='Шесть текстовых ABI MAIN для сравнения с историческими ядрами')
    parser.add_argument('--tall', action='store_true', help='Сравнить обычные ядра 6×8, 6×10 и RF')
    parser.add_argument('--rotate', action='store_true', help='Обе высоты Rotate и RF-растр в двух полярностях')
    parser.add_argument('--report', type=Path, help='Каталог отсчётов и артефактов MCP')
    args = parser.parse_args()
    if args.tall:
        OUT = ROOT/'docs/bench/font-6x10'
    if args.report:
        OUT = args.report.resolve()
    OUT.mkdir(parents=True, exist_ok=True)
    jobs = [(name, 'BIOS', inv) for inv in (False, True) for name in RAMFOS]
    jobs.extend((name, 'BIOS', False) for name in ('Rotate', 'Packed', 'Fast'))
    jobs.extend(('Rotate', name, False) for name in ('ZIDANE', 'RAMFOS'))
    if args.tall:
        jobs = [(name+suffix, 'BIOS', False) for suffix in ('', '10', 'RF') for name in ('Rotate', 'Packed', 'Fast')]
        jobs.extend((name+suffix, 'BIOS', True) for suffix in ('10', 'RF') for name in ('Rotate', 'Packed', 'Fast'))
    if args.rotate:
        jobs = [(name, 'BIOS', inv) for name in ('Rotate', 'Rotate10', 'RotateRF') for inv in (False, True)]
    if args.main_text:
        jobs = [(name, 'BIOS', False) for name in ('Rotate', 'Packed', 'Fast', 'Small')]
        jobs += [('Rotate', name, False) for name in ('ZIDANE','MXOS1','RAMFOS','ORIONM1','MON2')]
        with ThreadPoolExecutor(max_workers=len(jobs)) as pool:
            for tag, rows in pool.map(lambda job: measure(job, main_text=True), enumerate(jobs)):
                print(tag, [r['ticks'] for r in rows], flush=True)
        sys.exit(0)
    with ThreadPoolExecutor(max_workers=8) as pool:
        results = dict(pool.map(measure, enumerate(jobs)))
    for suffix in ('', '-inv'):
        def frames(name):
            return {(r['kind'], r['route']): (r['screen'], r['cursor'])
                    for r in results[name+suffix]}
        if args.rotate:
            for name in ('Rotate', 'Rotate10', 'RotateRF'):
                rows = results[name+suffix]
                for kind in range(5):
                    assert len({(r['screen'], r['cursor']) for r in rows if r['kind'] == kind}) == 1, (name, suffix, kind)
            continue
        families = [RAMFOS[1:]]
        if args.tall:
            families.append(('Rotate10', 'Packed10', 'Fast10'))
        if not suffix:
            families.append(('Rotate', 'Packed', 'Fast'))
        for family in families:
            for name in family[1:]:
                assert frames(name) == frames(family[0]), name+suffix
    for name, rows in results.items():
        print(name, [(r['kind'], r['ms']) for r in rows if not r['route']], flush=True)
