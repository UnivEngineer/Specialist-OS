"""CPU 8080: владельцы MAIN, тёплый сброс, FILL и статистика арены."""
from pathlib import Path
from dos_state import initialize_dos_state
import re
import runpy
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def symbols(path):
    return {n: int(v, 16) for n, v in re.findall(r'^([\w.]+): EQU 0x([\dA-Fa-f]+)', path.read_text('utf-8'), re.M)}


def main():
    bios = symbols(ROOT / 'bin/BIOS.sym')
    kernel = symbols(ROOT / 'bin/banked/KERNEL.sym')
    names = ('memoryInit', 'memoryAlloc', 'bankCopyPageCheck', 'moduleInit', 'moduleWarm', 'dosMemoryService', 'kdPage',
             'appEnter', 'appLeave', 'appOwner', 'appImage', 'memoryMainStart',
             'moduleActor', 'residentKeys', 'residentActorCheck',
             'memoryRamOwner',
             'memoryRamPages', 'memoryRamFresh', 'diActive', 'legacyPageOwner',
             'bankPageCount', 'dosLegacyRamfosError', 'dosLegacyRamfosErrorOwner')
    imports = '\n'.join(f'{n} = 0{kernel[n]:04X}h' for n in names)
    body = '''
    call memoryInit
    call moduleInit
    xor a
    ld (kdPage),a
    ; Отказ без MAIN-образа, у DLL и у банкового клиента. Проба не пишет в BIOS.
    ld a,MEM_OP_BOOT_TAKEOVER
    call dosMemoryService
    jp nc,fail
    ld hl,MEM_ALLOC_TABLE
    ld (appImage),hl
    ld a,1
    ld (moduleActor),a
    ld a,MEM_OP_BOOT_TAKEOVER
    call dosMemoryService
    jp nc,fail
    xor a
    ld (moduleActor),a
    inc a
    ld (kdPage),a
    ld a,MEM_OP_BOOT_TAKEOVER
    call dosMemoryService
    jp nc,fail
    xor a
    ld (kdPage),a
    ld a,MEM_OP_BOOT_TAKEOVER
    call dosMemoryService
    jp c,fail
    ld a,h
    cp 0C0h
    jp nz,fail
    ld a,d
    cp 03Fh
    jp nz,fail
    ld a,e
    cp 0C0h
    jp nz,fail
    ld a,l
    or a
    jp nz,fail
    ld hl,0
    ld (appImage),hl
    call appEnter
    ; Flat CPU model: MAIN arena must not overwrite the banked DOS image.
    ld hl,08700h
    ld de,00400h
    ld b,0
    ld a,MEM_OP_ARENA
    call dosMemoryService
    jp c,fail
    ld hl,32
    ld b,0
    ld a,MEM_OP_ALLOC
    call dosMemoryService
    jp c,fail
    ld (08810h),hl
    call appEnter
    ld hl,08700h
    ld b,0
    ld a,MEM_OP_FREE
    call dosMemoryService
    jp nc,fail
    cp MEM_ERROR_OWNER
    jp nz,fail
    call appLeave
    ld hl,(memoryMainStart)
    ld (08812h),hl
    ld hl,08700h
    ld de,32
    ld bc,000A5h
    ld a,MEM_OP_FILL
    call dosMemoryService
    jp c,fail
    ld b,0
    ld a,MEM_OP_QUERY
    call dosMemoryService
    jp c,fail
    ld (08814h),hl
    ex de,hl
    ld (08816h),hl
    ld a,c
    ld (08818h),a
    ; Неверный конец не должен записывать даже первый байт.
    ld hl,MEM_DATA_LIMIT-1
    ld de,2
    ld bc,00099h
    ld a,MEM_OP_FILL
    call dosMemoryService
    jp nc,fail
    cp MEM_ERROR_RANGE
    jp nz,fail
    call appLeave
    call appEnter
    ld hl,08700h
    ld de,00400h
    ld b,0
    ld a,MEM_OP_ARENA
    call dosMemoryService
    jp c,fail
    ld hl,32
    ld b,0
    ld a,MEM_OP_ALLOC
    call dosMemoryService
    jp c,fail
    call moduleWarm
    ld hl,08700h
    ld de,00400h
    ld b,0
    ld a,MEM_OP_ARENA
    call dosMemoryService
    jp c,fail
    ; Потомок резидента не должен получать MAIN-арену.
    ld hl,04452h
    ld (residentKeys),hl
    ld a,MODULE_OWNER_BASE
    ld (MODULE_TABLE+MODULE_RECORD_SIZE+8),a
    inc a
    ld (moduleActor),a
    call residentActorCheck
    jp z,fail
    ld hl,08700h
    ld de,00400h
    ld b,0
    ld a,MEM_OP_ARENA
    call dosMemoryService
    jp c,fail
    ; Владение пулом DOS не требует модуля и сохраняется после очистки.
    ld a,4
    ld (memoryRamPages),a
    ld a,DOS_BANK_PAGE
    ld (memoryRamOwner),a
    ld a,1
    ld (memoryRamFresh),a
    xor a
    ld (diActive),a
    ld c,MEM_RAMDISK_STATUS
    ld a,MEM_OP_RAMDISK
    call dosMemoryService
    jp c,fail
    ld a,b
    cp 4
    jp nz,fail
    ld a,c
    cp 1
    jp nz,fail
    ld a,d
    dec a
    jp nz,fail
    ld a,e
    cp RAM_DRIVE
    jp nz,fail
    ld c,MEM_RAMDISK_COMMIT
    ld a,MEM_OP_RAMDISK
    call dosMemoryService
    jp nc,fail
    cp MEM_ERROR_OWNER
    jp nz,fail
    call moduleWarm
    ld a,(memoryRamOwner)
    cp DOS_BANK_PAGE
    jp nz,fail
    ld a,(memoryRamFresh)
    dec a
    jp nz,fail
    ; Reset сохраняет резидентный DOS-слот и освобождает временную арену.
    call moduleInit
    ld hl,dosRecords
    ld de,MODULE_TABLE
    ld b,2*MODULE_RECORD_SIZE
copyDosRecords:
    ld a,(hl)
    ld (de),a
    inc hl
    inc de
    dec b
    jp nz,copyDosRecords
    ld hl,04452h
    ld (residentKeys),hl
    call moduleWarm
    ld hl,(MODULE_TABLE)
    ld a,h
    or l
    jp z,fail
    ld hl,(MODULE_TABLE+MODULE_RECORD_SIZE)
    ld a,h
    or l
    jp nz,fail
    ld hl,0
    ld (residentKeys),hl
    call moduleWarm
    ld hl,(MODULE_TABLE)
    ld a,h
    or l
    jp nz,fail
    ; Целая DATA-страница векторов RAMFOS: адресный выбор, fallback, RET и Reset.
    ld a,4
    ld (bankPageCount),a
    xor a
    ld (memoryRamPages),a
    ld (memoryRamOwner),a
    ld (kdPage),a
    ld b,3
    call getLegacy
    jp nc,fail
    cp MEM_ERROR_OWNER
    jp nz,fail
    call appEnter
    ld b,3
    call getLegacy
    jp c,fail
    ld a,b
    cp 3
    jp nz,fail
    ld a,(MEM_ALLOC_TABLE)
    cp 4
    jp nz,fail
    ld a,(MEM_ALLOC_TABLE+5)
    cp LEGACY_RAMFOS_APP
    jp nz,fail
    ld b,3
    call getLegacy
    jp c,fail
    ld a,(MEM_ALLOC_TABLE+6)
    inc a
    jp nz,fail
    ld a,4
    ld (RAMFOS_PAGE_STATE),a
    call appEnter
    ld a,(RAMFOS_PAGE_STATE)
    or a
    jp nz,fail
    ld b,3
    call getLegacy
    jp nc,fail
    cp MEM_ERROR_ACTIVE
    jp nz,fail
    ; Здесь нет терминала; отчёт об отказе проверяется отдельно.
    xor a
    ld (dosLegacyRamfosError),a
    dec a
    ld (RAMFOS_PAGE_STATE),a
    call appLeave
    ld a,(RAMFOS_PAGE_STATE)
    or a
    jp nz,fail
    ld a,(MEM_ALLOC_TABLE)
    cp 4
    jp nz,fail
    call appLeave
    ld a,(MEM_ALLOC_TABLE)
    inc a
    jp nz,fail
    ; Страницы 0 (DOS), 1 и 2 (RAM-диск) заняты. Выдаётся селектор 3.
    ld a,2
    ld (memoryRamPages),a
    call appEnter
    ld b,0
    call getLegacy
    jp c,fail
    ld a,b
    cp 3
    jp nz,fail
    call moduleWarm
    ld a,(MEM_ALLOC_TABLE)
    inc a
    jp nz,fail
    ld a,(legacyPageOwner)
    or a
    jp nz,fail
    ; Все имеющиеся банки заняты, вытеснять некого.
    ld a,3
    ld (bankPageCount),a
    call appEnter
    ld b,3
    call getLegacy
    jp nc,fail
    cp MEM_ERROR_NOMEM
    jp nz,fail
    ld hl,dosLegacyRamfosError
    cp (hl)
    jp nz,fail
    ld a,(appOwner)
    ld hl,dosLegacyRamfosErrorOwner
    cp (hl)
    jp nz,fail
    ld a,(MEM_ALLOC_TABLE)
    inc a
    jp nz,fail
    ; Доступен один банк DATA. Наличие неактивного выгружаемого резидента
    ; требует запуска настоящего pressureReclaim и повторного ALLOC.
    xor a
    ld (memoryRamPages),a
    inc a
    ld (residentKeys),a
    inc a
    ld (bankPageCount),a
    ld hl,evictable
    ld de,MODULE_TABLE
    ld bc,MODULE_RECORD_SIZE
    call copyTestBytes
    ld hl,evictableBlock
    ld de,MEM_ALLOC_TABLE
    ld bc,6
    call copyTestBytes
    ld b,3
    call getLegacy
    jp c,fail
    ld a,b
    cp 1
    jp nz,fail
    ld hl,(MODULE_TABLE)
    ld a,h
    or l
    jp nz,fail
    ld a,(MEM_ALLOC_TABLE+5)
    cp LEGACY_RAMFOS_APP
    jp nz,fail
    ; 256 физических банков. F: занимает 1..16 и 49..255.
    xor a
    ld (bankPageCount),a
    call memoryInit
    ld a,(memoryRamPages)
    cp 255
    jp nz,fail
    ld b,MEM_ALLOC_ANY
    ld hl,256
    call memoryAlloc
    jp nc,fail
    ld a,223
    ld (memoryRamPages),a
    ld b,50
    ld hl,256
    call memoryAlloc
    jp nc,fail
    ld a,MEM_FAR_LAST
    call bankCopyPageCheck
    jp c,fail
    ld a,080h
    call bankCopyPageCheck
    jp nc,fail
    ld a,0FEh
    ld b,a
    ld hl,256
    call memoryAlloc
    jp nc,fail
    ld a,18
fillPages:
    push af
    ld b,MEM_ALLOC_ANY
    ld hl,MEM_DATA_LIMIT
    call memoryAlloc
    jp c,fail
    pop af
    cp b
    jp nz,fail
    inc a
    cp 50
    jp nz,fillPages
    ld hl,055AAh
    ld (08800h),hl
    jp 08700h
getLegacy:
    ld a,MEM_OP_LEGACY_RAMFOS_PAGE
    jp dosMemoryService
copyTestBytes:
    ld a,(hl)
    ld (de),a
    inc hl
    inc de
    dec c
    jp nz,copyTestBytes
    ret
fail:
    push af
    pop hl
    ld (08800h),hl
    jp 08700h
dosRecords:
    DW 1
    DB 0,DOS_BANK_PAGE
    DW DOS_ARENA_START,0
    DB 0,MODULE_OWNER_BASE
    DW DOS_ARENA_START,DOS_ARENA_START+1
    DW 0
    DW 2
    DB 0,DOS_BANK_PAGE
    DW DOS_BANK_DRIVER_ADDR,0
    DB 0,MODULE_OWNER_BASE+1
    DW DOS_BANK_DRIVER_ADDR,DOS_BANK_DRIVER_ADDR+1
    DW 0
evictable:
    DW 1
    DB 0,2
    DW 0,MEM_ALLOC_TABLE
    DB 0,MODULE_OWNER_BASE
    DW 0,32
    DW 0
evictableBlock:
    DB 2
    DW 0,32
    DB MODULE_OWNER_BASE
'''
    branches = []
    def mark(match):
        branches.append(match.group(0))
        return match.group(0).replace('fail', 'fail_' + str(len(branches)))
    body = re.sub(r'jp (?:n?[zc]),fail', mark, body)
    marks = ''.join(f'fail_{index}:\n ld hl,{index}\n ld (0881Ch),hl\n jp fail\n'
                    for index in range(1, len(branches)+1))
    body += marks
    with tempfile.TemporaryDirectory(prefix='mxos-memory-') as folder:
        out = Path(folder)
        src = imports + f'\n INCLUDE "{(ROOT / "source/common/system.inc").as_posix()}"\n ORG 0B800h\n ld sp,08FDFh\n' + body + '\n END\n'
        (out / 'case.asm').write_text(src, encoding='utf-8')
        subprocess.run([str(ROOT / 'tasm/sjasmplus.exe'), '--i8080', f'--raw={out / "case.bin"}', str(out / 'case.asm')], check=True, capture_output=True)
        memory = bytearray(65536)
        runpy.run_path(str(ROOT / 'scripts/tests/mem-image.py'))['install'](memory, bios)
        data = (ROOT / 'bin/DOS.sys').read_bytes()
        memory[0x100:0x100 + len(data)] = data
        initialize_dos_state(memory, kernel)
        code = (out / 'case.bin').read_bytes()
        memory[0xb800:0xb800 + len(code)] = code
        (out / 'in.bin').write_bytes(memory)
        subprocess.run(['D:/Projects/RetroPC/Specialist/MySoft/z88dk/bin/z88dk-ticks.exe', '-m8080', '-pc', 'b800', '-end', '8700', '-counter', '10000000', '-output', str(out / 'out.bin'), str(out / 'in.bin')], check=True, capture_output=True, timeout=20)
        result = (out / 'out.bin').read_bytes()
        assert result[0x8800:0x8802] == bytes.fromhex('aa55'), (result[0x8800:0x8802].hex(), int.from_bytes(result[0x881c:0x881e], 'little'))
        assert result[0x8700:0x8720] == bytes([0xA5]) * 32
        boundary = kernel['MEM_DATA_LIMIT']
        assert result[boundary-1:boundary+1] == memory[boundary-1:boundary+1]
        assert int.from_bytes(result[0x8814:0x8816], 'little') == 1024 - 32
        assert result[0x8814:0x8816] == result[0x8816:0x8818]
        assert result[0x8818] == 31
        print('PASS: MAIN owners, nested arena, cleanup, warm reset, DOS slots, FILL, QUERY, legacy DATA, eviction, 256 banks and 32 disjoint DATA allocations')


if __name__ == '__main__':
    main()
