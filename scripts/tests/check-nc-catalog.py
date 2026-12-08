r"""CPU-стенд общего кэша NC; --prepare-only не запускает CPU-стенд.

Проверяет пул MAIN, сохранность соседнего каталога, индексы и уведомления DOS.
С ключом --banked проверяет уплотнение и вытеснение в пуле EXEC.
"""
import argparse
from pathlib import Path
import re
import subprocess

ROOT = Path(__file__).resolve().parents[2]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--prepare-only', action='store_true')
    parser.add_argument('--ticks', type=Path, default=Path(
        'D:/Projects/RetroPC/Specialist/MySoft/z88dk/bin/z88dk-ticks.exe'))
    parser.add_argument('--output', type=Path, default=ROOT/'.local/nc-catalog/cpu')
    parser.add_argument('--banked', action='store_true', help='Проверить уплотнение и LRU пула EXEC')
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    if args.banked:
        check_banked(args)
        return
    s = {k: int(v, 16) for k, v in re.findall(
        r'^([\w.]+): EQU 0x([\dA-Fa-f]+)',
        (ROOT/'bin/NC.sym').read_text(encoding='utf-8'), re.M)}
    nc = (ROOT/'bin/NC.i80').read_bytes()
    bios = (ROOT/'bin/BIOS.sys').read_bytes()
    word = lambda x: x.to_bytes(2, 'little')
    assert s['NC_CATALOG_SLOTS'] > 2
    pool=0x0d00
    physical=[s['FILE_CACHE_A']+3,s['FILE_CACHE_A']+16*12+4+3]
    long_count = 140

    def slot(drive, directory, count, mode, age):
        return bytes([1, drive])+word(directory)+bytes([count, mode, age, 0])

    def memory():
        m = bytearray(65536)
        m[:len(nc)] = nc
        m[0xC000:0xC000+len(bios)] = bios
        m[s['ncCatalogPoolSize']:s['ncCatalogPoolSize']+2]=word(pool)
        m[s['ncMemoryEnd']:s['ncMemoryEnd']+2]=word(s['FILE_CACHE_A']+pool)
        m[s['ncCatalogs']:s['ncCatalogs']+16]=slot(7,0,12,1,1)+slot(1,0x1234,long_count,1,0)
        m[s['ncCatalogBases']:s['ncCatalogBases']+4]=b''.join(word(p) for p in physical)
        for name, value in [('state.activePanel', 0), ('state.panelA_sort', 1),
                            ('vars.cacheSlotA', 0), ('vars.cacheSlotB', 1),
                            ('vars.cacheValidA', 1), ('vars.cacheValidB', 1),
                            ('vars.cacheSortA', 1), ('vars.cacheSortB', 1)]:
            m[s[name]] = value
        for i, count in enumerate((12,long_count)):
            start=physical[i]
            m[start-3:start]=bytes([i])+word(16*count+4)
            m[start:start+16*count]=bytes([0x60+i])*16*count
            m[start+16*count]=255
        tail=physical[1]+16*long_count+1
        for key in ('ncArenaTail','ncArenaUsedEnd'):
            m[s[key]:s[key]+2]=word(tail)
        m[s['FILE_INDEX_A']:s['FILE_INDEX_A']+256] = b'\xA5'*256
        m[s['FILE_INDEX_B']:s['FILE_INDEX_B']+256] = b'\x5A'*256
        # Счётчик реальных перестроений: исходный первый CALL исполняется
        # в хвосте trampoline, затем возвращаемся в тело buildFileIndex.
        start = s['buildFileIndex']
        assert m[start] == 0xCD
        original = bytes(m[start:start+3])
        hook = b'\xF5\x3A'+word(0x8E80)+b'\x3C\x32'+word(0x8E80)+b'\xF1'
        hook += original+b'\xC3'+word(start+3)
        m[0x8E00:0x8E00+len(hook)] = hook
        m[start:start+3] = b'\xC3'+word(0x8E00)
        return m

    def metadata(m, i):
        return m[s['ncCatalogs']+8*i:s['ncCatalogs']+8*i+8]

    def invoke(name, m, calls, check):
        before = bytes(m)
        code = b'\x31'+word(0x8F00)
        for i, (label, a, bc, de) in enumerate(calls):
            code += b'\x3E'+bytes([a])+b'\x01'+word(bc)+b'\x11'+word(de)
            code += b'\xCD'+word(s[label])
            code += b'\xE5\xF5\xC1\x60\x69\x22'+word(0x8DC0+2*i)+b'\xE1'
        code += b'\xC3'+word(0x8DFF)
        m[0x8D00:0x8D00+len(code)] = code
        input_path = args.output/(name+'.in.bin')
        output_path = args.output/(name+'.out.bin')
        input_path.write_bytes(m)
        if args.prepare_only:
            return
        result = subprocess.run([str(args.ticks), '-m8080', '-pc', '8d00',
            '-end', '8dff', '-counter', '50000000', '-output', str(output_path),
            str(input_path)], capture_output=True, text=True, check=True, timeout=30)
        output = output_path.read_bytes()
        assert int.from_bytes(output[65542:65544], 'little') == 0x8DFF, result.stdout
        check(output, before)

    cases = 0
    # Каталог H:0 уже в кэше. Рабочий индекс строится один раз из записей.
    m = memory()
    m[s['vars.cacheValidA']] = 0
    def hit(b, old):
        assert not b[0x8DC0] & 1
        assert b[s['vars.cacheSlotA']] == 0 and b[s['state.panelA_filesCnt']] == 12
        assert b[s['FILE_INDEX_A']:s['FILE_INDEX_A']+13] == bytes(range(12)) + b'\xff'
        assert b[s['FILE_CACHE_A']:0x8c00] == old[s['FILE_CACHE_A']:0x8c00]
        assert b[s['FILE_INDEX_B']:s['FILE_INDEX_B']+256] == old[s['FILE_INDEX_B']:s['FILE_INDEX_B']+256]
        assert b[0x8E80] == 1
    invoke('root-hit', m, [('ncCatalogAcquire', 0, 7, 0),
                         ('ncCatalogUseIndex', 0, 0, 0),
                         ('ncCatalogUseIndex', 0, 0, 0)], hit)
    cases += 1

    for other in (1,0,0xFF):
        m = memory()
        m[s['vars.cacheSlotB']] = other
        m[s['state.panelA_dirLow']] = 0x45
        m[s['state.panelA_dirHigh']] = 0x23
        def miss(b, old, other=other):
            want = 2
            assert b[0x8DC0] & 1
            assert b[s['vars.cacheSlotA']] == want
            assert metadata(b,want)[:6] == b'\0\x07\x45\x23\0\xff'
            assert b[s['vars.cacheValidA']] == 0 and b[0x8E80] == 0
            count=metadata(old,other)[4] if other != 0xFF else 0
            assert b[s['ncCatalogCapacity']]==min(255,(pool-16*max(count,19)-8)//16)
            assert b[s['FILE_CACHE_A']:0x8c00] == old[s['FILE_CACHE_A']:0x8c00]
            assert metadata(b,0)==metadata(old,0) and metadata(b,1)==metadata(old,1)
        invoke('victim-'+str(other),m,[('ncCatalogAcquire',0,7,0)],miss)
        cases += 1

    m = memory()
    m[s['ncCatalogs']+s['CATALOG_OVERFLOW']]=2
    def grow(b, old):
        assert b[0x8DC0]&1
        assert b[s['ncCatalogCapacity']]==min(255,(pool-16*long_count-8)//16)
        assert metadata(b,0)[7]==2
        assert metadata(b,1)==metadata(old,1)
    invoke('truncated-hit-grows',m,[('ncCatalogAcquire',0,7,0)],grow)
    cases += 1

    # Новому списку не хватает непрерывного хвоста. Освобождается холодный
    # каталог, а список соседней панели при уплотнении сохраняется побайтно.
    m = memory()
    m[s['state.panelA_dirLow']] = 3
    count = 65
    stage = s['ncCatalogStage']
    m[stage:stage+16*count+1] = b'\x44'*16*count + b'\xff'
    def pressure(b, old):
        bases = s['ncCatalogBases']
        pinned = int.from_bytes(b[bases+2:bases+4], 'little')
        added = int.from_bytes(b[bases+4:bases+6], 'little')
        assert b[s['vars.cacheSlotB']] == 1 and not metadata(b,0)[0]
        assert metadata(b,1)[4] == long_count and metadata(b,2)[4] == count
        assert pinned == s['FILE_CACHE_A']+3 and added == pinned+16*long_count+4
        assert b[pinned:pinned+16*long_count+1] == old[physical[1]:physical[1]+16*long_count+1]
        assert b[added:added+16*count+1] == old[stage:stage+16*count+1]
    invoke('arena-pressure',m,[('ncCatalogAcquire',0,7,0),('ncArenaPublish',count,0,0)],pressure)
    cases += 1

    # Совпадение младшего байта кластера не является попаданием.
    for drive, directory in [(1, 0x1234), (1, 0x2234), (0, 0x1234)]:
        m = memory()
        m[s['state.panelA_dirLow']] = directory & 255
        m[s['state.panelA_dirHigh']] = directory >> 8
        expect_hit = drive == 1 and directory == 0x1234
        def key_check(b, old, expect_hit=expect_hit):
            assert bool(b[0x8DC0] & 1) != expect_hit
        invoke(f'key-{drive}-{directory}', m, [('ncCatalogAcquire', 0, drive, 0)], key_check)
        cases += 1

    for drive, directory, whole, invalid in [
            (7, 0, 0, [0]), (1, 0x1234, 0, [1]),
            (7, 0x2234, 0, []), (7, 0, 1, [0]),
            (1, 0, 1, [1]), (0, 0, 1, [])]:
        m = memory()
        def notify(b, old, invalid=invalid):
            for i in range(2):
                assert metadata(b, i)[0] == (0 if i in invalid else 1)
                if i in invalid:
                    assert metadata(b, i)[5] == 255
            assert b[s['vars.cacheValidA']] == (0 if 0 in invalid else 1)
            assert b[s['vars.cacheValidB']] == (0 if 1 in invalid else 1)
            expected = bytearray(old[s['FILE_CACHE_A']:0x8c00])
            for i in invalid:
                expected[physical[i]-3-s['FILE_CACHE_A']] = 255
            assert b[s['FILE_CACHE_A']:0x8c00] == expected
        invoke(f'notify-{drive}-{directory}-{whole}', m,
               [('ncCatalogChanged', drive, whole, directory)], notify)
        cases += 1

    m = memory()
    m[s['vars.cacheSlotB']] = 0
    def explicit(b, old):
        assert metadata(b, 0)[0] == 0
        assert b[s['vars.cacheValidA']] == b[s['vars.cacheValidB']] == 0
    invoke('explicit-shared-refresh', m, [('invalidateFileCache', 0, 0, 0)], explicit)
    cases += 1

    m = memory()
    m[s['state.panelA_sort']] = 0
    m[s['state.panelA_filesCnt']] = 0
    m[s['ncCatalogs']] = 0      # Неопубликованный слот после резервирования.
    def failed_read(b, old):
        assert metadata(b, 0)[0] == b[s['vars.cacheValidA']] == 0
        assert b[s['FILE_INDEX_A']] == 255
    invoke('failed-read-not-cached', m, [('ncCatalogCommit', 0, 0, 0)], failed_read)
    cases += 1
    print(('PREPARED (CPU not started)' if args.prepare_only else 'NC CATALOG PASS'), cases)


def check_banked(args):
    s = {k: int(v, 16) for k, v in re.findall(
        r'^([\w.]+): EQU 0x([\dA-Fa-f]+)',
        (ROOT/'bin/NC_CORE.sym').read_text(encoding='utf-8'), re.M)}
    body = (ROOT/'bin/NC_CORE.i80').read_bytes()
    word = lambda value: value.to_bytes(2, 'little')
    memory = bytearray(65536)
    memory[0x100:0x100+len(body)] = body
    stage = s['ncCatalogStage']
    memory[stage:stage+4096] = b'\x41' * 4096
    code = bytearray(b'\x31\x00\xF0')

    def call(label):
        code.extend(b'\xCD' + word(s[label]))

    def put(address, value):
        code.extend(b'\x3E' + bytes([value]) + b'\x32' + word(address))

    def put_word(label, value):
        code.extend(b'\x21' + word(value) + b'\x22' + word(s[label]))

    def publish(slot, count, cluster):
        put(s['ncCatalogChoice'], slot)
        put(s['ncCatalogDrive'], 2)
        put_word('ncCatalogDirectory', cluster)
        call('ncCatalogPrepare')
        put(stage, 0x41 + slot)
        put(stage + 16 * count, 255)
        code.extend(b'\x3E' + bytes([count]))
        call('ncArenaPublish')
        # Сохранённый индекс должен переехать вместе с записью каталога.
        code.extend(b'\x3E' + bytes([slot]))
        call('ncCatalogIndexBase')
        code.extend(b'\x36' + bytes([count - 1]))

    call('ncCatalogInit')
    for slot, count, cluster in ((1, 255, 2), (0, 100, 1), (2, 120, 0), (3, 130, 3)):
        publish(slot, count, cluster)
    put(s['vars.cacheSlotB'], 1)  # Самый старый, но виден в соседней панели.
    put(s['state.panelA_dirLow'], 1)
    code.extend(b'\x0E\x02')
    call('ncCatalogAcquire')     # Слот 0 снова становится самым свежим.
    publish(4, 200, 4)          # Вытесняется корень, слот 3 переезжает в дырку.
    def invalidate_tail(destination):
        code.extend(b'\x3E\x02\x0E\x00\x11\x04\x00')
        call('ncCatalogChanged')
        code.extend(b'\x2A' + word(s['ncArenaTail']) + b'\x22' + word(destination))

    invalidate_tail(0xE400)
    publish(4, 201, 4)
    invalidate_tail(0xE402)
    publish(4, 199, 4)
    code.extend(b'\xC3\xFF\xE3')
    memory[0xE200:0xE200+len(code)] = code
    input_path = args.output/'exec-arena.in.bin'
    output_path = args.output/'exec-arena.out.bin'
    input_path.write_bytes(memory)
    if args.prepare_only:
        return
    result = subprocess.run([str(args.ticks), '-m8080', '-pc', 'e200', '-end', 'e3ff',
                             '-counter', '50000000', '-output', str(output_path), str(input_path)],
                            capture_output=True, text=True, check=True, timeout=30)
    after = output_path.read_bytes()
    assert int.from_bytes(after[65542:65544], 'little') == 0xE3FF, result.stdout
    def value(label, offset=0):
        start = s[label] + offset
        return int.from_bytes(after[start:start+2], 'little')

    cursor = s['FILE_CACHE_A']
    for slot, count, age in ((1, 255, 3), (0, 100, 1), (3, 130, 2), (4, 199, 0)):
        base = value('ncCatalogBases', 2 * slot)
        metadata = s['ncCatalogs'] + 8 * slot
        assert base == cursor + 3 and after[cursor] == slot, (slot, hex(base), hex(cursor))
        assert after[metadata] == 1 and after[metadata+4] == count and after[metadata+6] == age
        assert after[base] == 0x41 + slot
        assert after[base+16*count:base+16*count+2] == bytes([255, count - 1])
        if slot == 4:
            assert after[0xE400:0xE404] == word(cursor) * 2
        cursor += 17 * count + 5
    assert after[s['ncCatalogs']+16] == 0
    assert after[s['vars.cacheSlotB']] == 1
    assert value('ncArenaTail') == value('ncArenaUsedEnd') == cursor
    print('NC EXEC arena: LRU, compaction, visible catalog retained, tail reused after growth and shrink')


if __name__ == '__main__':
    main()
