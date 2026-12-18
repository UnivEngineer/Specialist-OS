"""Сборка локального bootstrap, без вызовов BIOS и зависимости от COPYBEN."""
from pathlib import Path
import argparse, subprocess, runpy, re, json, sys, hashlib
from build_cache import main as cached_build

ROOT = Path(__file__).absolute().parents[2]
p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--probe', action='store_true')
p.add_argument('--font-body', type=Path)
p.add_argument('--font-name')
p.add_argument('--fonts-ready', action='store_true', help='Use the font engines prepared by the OS build')
p.add_argument('--force', action='store_true')
p.add_argument('--run-build', action='store_true', help=argparse.SUPPRESS)
a = p.parse_args()
if a.font_body is None:
 lines=(ROOT/'assets/C-Flash-512k-MMX-System.txt').read_text(encoding='utf-8-sig').splitlines()
 names=[line.split()[1] for line in lines if line.strip().lower().startswith('@bootfont ')]
 if len(names)!=1:raise ValueError('System manifest requires exactly one @bootfont')
 entries=[line.split() for line in lines if line.strip() and not line.lstrip().startswith(('#','@'))]
 sources=[fields[1] for fields in entries if fields[0].lower()==names[0].lower()]
 if len(sources)!=1:raise ValueError('Boot font must name exactly one manifest entry')
 a.font_body=ROOT/'assets'/sources[0]
 if a.font_name is None:a.font_name=Path(names[0]).stem
font_path = a.font_body
a.font_name = a.font_name or font_path.stem
out = ROOT / 'bin/bootstrap'
if not a.run_build and not a.fonts_ready:
    subprocess.run([sys.executable, str(ROOT/'scripts/build/build-font-engines.py')], check=True)
fmt = runpy.run_path(str(ROOT/'scripts/images/executable.py'))
pairs = runpy.run_path(str(ROOT/'scripts/build/font-pairs.py'))
font, font_files = pairs['boot_parts'](font_path, fmt)
if not a.run_build:
    options = ['Bootstrap', '--input-content', '--exclude', str(out), '--exclude', str(ROOT / 'bin/mx'), '--scan-output', str(out)]
    for source in ('BOOTBANK.asm', 'SECTOR.asm'):
        options.extend(('--asm', str(ROOT / 'source/bootstrap' / source)))
    for product in ('BOOT.bin', 'sector.bin', 'boot-set.json', 'CtrlMXOS.bin', 'RomMMX.dll', 'RomMMX.bin', 'config.inc'):
        options.extend(('--output', str(out / product)))
    for name in ('sdk/asm/formats/font.inc', 'source/bootstrap/splash.bin', 'source/bootstrap/MMXROM.asm', 'bin/bios-copy-imports.inc', 'scripts/build/build-boot-splash.py',
                 'scripts/images/executable.py', 'scripts/images/cpu.py', 'assets/C-Flash-512k-MMX-System.txt',
                 'assets/system-rom/boot-system.bin', 'bin/BIOS.sys', 'bin/fonts/CtrlMXOS.cpu', 'bin/fonts/CtrlMXOS.i80', 'bin/BIOS.sym', 'bin/BIOS.main-profile.bin', 'bin/BIOS.defaults.bin', 'bin/BIOS.vectors.bin', 'bin/IO.sys', 'bin/MEM.sys', 'bin/DOS.sys', 'bin/DOS.defaults.bin',
                 'bin/System.layout.json', 'bin/banked/TRANSPORT.sym', 'bin/banked/KERNEL.sym', 'bin/MEM.sym'):
        options.extend(('--input', str(ROOT / name)))
    for dependency in [*font_files, ROOT/'scripts/build/font-pairs.py', ROOT/'scripts/build/build-rom-driver.py', ROOT/'scripts/images/executable.py']:
        options.extend(('--input', str(dependency.absolute())))
    if a.force:
        options.append('--force')
    command = [__file__, '--run-build', '--font-body', str(a.font_body.absolute()), '--font-name', a.font_name]
    if a.probe:
        command.append('--probe')
    sys.exit(cached_build([*options, '--', *command]))

out.mkdir(parents=True, exist_ok=True)
module = (ROOT / 'bin/DOS.sys').read_bytes()
io = json.loads((ROOT / 'bin/System.layout.json').read_text('utf8'))['io']
assert io['bytes'] + io['bankBytes'] == (ROOT / 'bin/IO.sys').stat().st_size
abi_source=(ROOT/'sdk/asm/formats/font.inc').read_text(encoding='utf-8')
font_version=int(re.search(r'^FONT_ENGINE_VERSION\s*=\s*(\d+)',abi_source,re.M).group(1))
if len(font)<48 or font[32:37]!=b'FNT1'+bytes([font_version]) or int.from_bytes(font[40:42],'little')!=len(font):
 raise ValueError('Invalid boot font module descriptor')
if int.from_bytes(font[44:46],'little'):
 raise ValueError('Bootstrap font must be self-contained: MAIN prerender reservation is not supported; use Rotate/Compact and install another engine in AUTOEXEC')
if len(font)>0x1480:raise ValueError('Boot font exceeds resident slot')
(out/'BootFont.fnt').write_bytes(fmt['encode'](fmt['Image'](font, load=0xd800, entry=0xd800, flags=4), 'fnt'))
(out/'config.inc').write_text(f'DOS_BYTES = {(ROOT/"bin/BIOS.sys").stat().st_size}\nMODULE_SECTORS = {(len(module)+255)//256}\nBOOT_PROBE = {int(a.probe)}\n',encoding='utf-8')
symbols=dict(re.findall(r'^([\w.]+): EQU 0x([0-9A-Fa-f]+)',(ROOT/'bin/BIOS.sym').read_text(),re.M))
ctrl_path = ROOT/'bin/fonts/CtrlMXOS.cpu'
ctrl = fmt['decode'](ctrl_path.read_bytes(), 'cpu', path=ctrl_path)
ctrl_base = int(symbols['ctrlArenaBase'], 16)
ctrl_bytes = fmt['relocated_body'](ctrl, ctrl_base)
driver_base = int(symbols['systemDriverBase'],16)
assert driver_base == 0xc000+(ROOT/'bin/BIOS.sys').stat().st_size
pack = runpy.run_path(str(ROOT/'scripts/build/pack-dos.py'))
driver_tools = runpy.run_path(str(ROOT/'scripts/build/build-rom-driver.py'))
driver_tools['boot_driver'](ROOT/'source/bootstrap/MMXROM.asm',out/'RomMMX',driver_base,int(symbols['systemDriverLimit'],16),pack,fmt)
assert ctrl_base+len(ctrl_bytes) <= int(symbols['FONT_ENGINE_BASE'], 16)
(out/'CtrlMXOS.bin').write_bytes(ctrl_bytes)
with (out/'config.inc').open('a', encoding='utf8') as f:
 f.write(f'BOOT_CTRL_BASE = 0{ctrl_base:04X}h\nBOOT_DRIVER_BASE = 0{driver_base:04X}h\n')
ms=dict(re.findall(r'^([\w.]+): EQU 0x([0-9A-Fa-f]+)',(ROOT/'bin/MEM.sym').read_text(),re.M))
# Два POP H / SHLD в первом полном блоке CPM32 имеют один образец с rev65.
# Эти восемь байт не содержат состояния и доступны во всех DATA-хвостах.
ram_signature = 0xFF0E
signature = bytes.fromhex('E1 22 C0 FF E1 22 C2 FF')
data_delta = ram_signature - int(symbols['MEM_DATA_START'], 16)
data_offset = int(ms['MEM_DATA_OFFSET'], 16)
data_size = int(ms['MEM_DATA_SIZE'], 16)
mem_image = (ROOT/'bin/MEM.sys').read_bytes()
if (not 0 <= data_delta <= data_size - len(signature)
        or mem_image[data_offset+data_delta:data_offset+data_delta+len(signature)] != signature):
 raise ValueError('Изменился образец DATA по FF0Eh, необходимый для сохранения F: при Reset')
with (out/'config.inc').open('a',encoding='utf-8') as f:
 f.write(f'BOOT_STAGE_LIMIT = 0{int(symbols["MON2_MEMORY_END"],16):04X}h\n')
 f.write(f'MEM_DATA_START = 0{int(symbols["MEM_DATA_START"],16):04X}h\n')
 f.write(f'BOOT_RAM_PROBE = 0{int(symbols["RAMD_PAGE_END"],16):04X}h\n')
 f.write(f'bankDataMoveReturn = 0{int(symbols["bankDataMoveReturn"],16):04X}h\n')
 f.write(f'bankMoveCountEntry = 0{int(symbols["bankMoveCountEntry"],16):04X}h\n')
 f.write(f'BOOT_DATA_MOVE = 0{int(symbols["bankMoveDataEntry"],16):04X}h\n')
 f.write(f'BOOT_DATA_MOVE_BYTES = 0{int(symbols["bankMoveDataBytes"],16):04X}h\n')
 f.write(f'BOOT_RAM_SIGNATURE = 0{ram_signature:04X}h\n')
 f.write(f'BOOT_COLOR_PORT = 0{int(symbols["IO_COLOR"],16):04X}h\n')
 f.write(f'BANK_MAIN_CLIENT_BYTES = {int(symbols["BANK_MAIN_CLIENT_BYTES"],16)}\n')
 f.write(f'BANK_MAIN_LOCAL_BYTES = {int(symbols["BANK_MAIN_LOCAL_BYTES"],16)}\n')
 f.write(f"BOOT_IO_BYTES = {io['bytes']}\nBOOT_IO_BANK = {io['bankAddress']}\nBOOT_IO_BANK_BYTES = {io['bankBytes']}\nBOOT_IO_ROM = 06000h\n")
 for alias,key in [('BOOT_IO_RAM','BIOS_IO_ADDR'),('BOOT_LOCAL_BLOCK','MEM_IMAGE_LOCAL_START'),('BOOT_BANK_CLIENT','MEM_BANK_CLIENT_START'),('BOOT_BIOS_VECTORS_DOS','DOS_BIOS_VECTORS_ADDR'),('BOOT_MAIN_CLIENT','mx_callPacket'),('BOOT_MEM_KIND','MEM_BANK_KIND'),('BOOT_DOS_STACK_TOP','DOS_BANK_STACK_TOP'),('BOOT_DOS_STACK_BOTTOM','DOS_BANK_STACK_BOTTOM'),('BOOT_BIOS_STACK_TOP','BIOS_BANK_STACK_TOP')]:
  f.write(f'{alias} = 0{int(symbols[key],16):04X}h\n')
 f.write(f'BOOT_BIOS_STACK_FLOOR = 0{int(symbols["BIOS_BANK_STACK_BOTTOM"],16)+64:04X}h\n')
 f.write(f'BOOT_FONT_ROM = 04820h\nBOOT_FONT_BYTES = {len(font)}\n')
 for alias,key in [('BOOT_FONT_RAM','FONT_ENGINE_BASE')]:
  f.write(f'{alias} = 0{int(symbols[key],16):04X}h\n')
 name=(a.font_name or font_path.stem).encode('ascii')
 if not 1<=len(name)<=8:raise ValueError('Boot font basename must fit FAT 8.3')
 f.write(f'BOOT_FONT_NAME_RAM = 0{int(symbols["io_vars.fontName"],16):04X}h\n')
 f.write('    DEFINE BOOT_SELECTED_BASENAME '+','.join(str(n) for n in name.ljust(8,b' '))+'\n')
 f.write(f'BIOS_BOOT_LOAD_DOS = 0{int(symbols["biosLoadDosImage"],16):04X}h\n')
ts=dict(re.findall(r'^([\w.]+): EQU 0x([0-9A-Fa-f]+)',(ROOT/'bin/banked/TRANSPORT.sym').read_text(),re.M))
with (out/'config.inc').open('a',encoding='utf-8') as f:
 for alias,key in [('BIOS_BOOT_PAGES','biosBootPages'),('BIOS_BOOT_WARM','biosBootWarm'),('BIOS_BANKED','v_dosBanked'),('BIOS_DOS_READY','v_dosModuleReady')]:
  f.write(f'{alias} = 0{int(symbols[key],16):04X}h\n')
 for name in ('MAIN_PATCH_DOS','MAIN_CLIENT_PATCH_BYTES','MAIN_MOVE_PATCH_BYTES','DOS_MAIN_PROFILE_SIZE','bankLocalForward','bankMoveFullEntry',
              'biosBootFinish', 'biosBootWarm', 'biosBootPages',
              'biosBootRomBlocks', 'biosLoadHalt',
              'bios_reset_sound', 'biosApplyProfile', 'BIOS_PROFILE_DEFAULT',
              'mx_vars', 'mx_cursorY', 'STACK_ADDR', 'PROFILE_VECTOR_BYTES', 'bios_upper.charGen',
              'bios_upper.ramPageCount', 'MON2_VARIABLES', 'glyphCacheService', 'memcpy_bc_hl', 'FONT_ENGINE_BASE',
              'COLOR_BIOS', 'IO_PAGE_RAM', 'IO_COLOR',
              'v_drive', 'SYSTEM_DRIVE', 'sysInstall', 'setMemTop', 'clearScreen', 'printString',
              'printDecWord', 'BANK_DOS_GATE', 'bankCall', 'mx_callRegs',
              'MXOS_DOS_DRIVER_REFRESH', 'APP_MEMORY_END'):
  f.write(f'{name} = 0{int(symbols[name],16):04X}h\n')
 for alias,key in [('BANK_PAGE','bankPage'),('BANK_PAGE_COUNT','bankPageCount'),('BANK_SERVICE_SP','bankServiceSP'),('BANK_STACK_FLOOR','bankStackFloor')]:
  f.write(f'{alias} = 0{int(ts[key],16):04X}h\n')
ks=dict(re.findall(r'^([\w.]+): EQU 0x([0-9A-Fa-f]+)',(ROOT/'bin/banked/KERNEL.sym').read_text(),re.M))
with (out/'config.inc').open('a',encoding='utf-8') as f:
 f.write(f'BOOT_KERNEL_BYTES = {len(module)}\n')
 f.write(f'BOOT_VERSION_OFFSET = {int(ks["kernelVersionNumber"],16)-int(ks["DOS_BANK_CODE_ADDR"],16)}\n')
 f.write(f'BOOT_VERSION_BYTES = {int(ks["kernelVersionBytes"],16)}\n')
 f.write(f'BOOT_DOS_DEFAULTS_ADDR = 0{int(ks["dosWorkStart"],16):04X}h\n')
 f.write(f'BOOT_DOS_DEFAULTS_SIZE = {(ROOT/"bin/DOS.defaults.bin").stat().st_size}\n')
 f.write(f'BOOT_KERNEL_END_LIMIT = 0{int(ks["DOS_CODE_END_MAX"],16):04X}h\n')
 for alias,key in [('BOOT_WINDOW','BANK_WINDOW'),('BOOT_MAX_PAGES','RAMD_MAX_PAGE')]:
  f.write(f'{alias} = 0{int(symbols[key],16):04X}h\n')
 f.write(f'BOOT_MEM_LOCAL_SYSTEM = 0{int(symbols["MEM_LOCAL_SYSTEM"],16):04X}h\n')
 f.write(f'BOOT_MEM_NEAR_COPY = 0{int(symbols["MEM_NEAR_COPY"],16):04X}h\n')
 f.write(f'BOOT_DOS_NEAR_COPY = 0{int(ks["memcpy_bc_hl"],16):04X}h\n')
 f.write(f'BOOT_DOS_LOCAL_A = 0{int(ks["dosSystemDriver"],16):04X}h\n')
 f.write(f'DOS_READY = 0{int(ks["v_dosModuleReady"],16):04X}h\n')
 f.write(f'BOOT_RAM_FRESH = 0{int(ks["memoryRamFresh"],16):04X}h\n')
 f.write(f'BOOT_MEM_REVISION_ADDR = 0{int(symbols["MEM_RUNTIME_REVISION_ADDR"],16):04X}h\n')
 f.write(f'BOOT_MEM_REVISION = {int(symbols["MEM_RUNTIME_REVISION"],16)}\n')
 f.write(f'MODULE_LOAD = 0{int(ks["DOS_BANK_CODE_ADDR"],16):04X}h\n')
with (out/'config.inc').open('a',encoding='utf-8') as f:
 for part in ('TRANSPORT','CLIENT','LOCAL','WINDOW','DATA'):
  for field in ('OFFSET','SIZE'):
   key=f'MEM_{part}_{field}'
   f.write(f'{key} = {int(ms[key],16)}\n')
subprocess.run(['python', str(ROOT/'scripts/build/build-boot-splash.py')], check=True)
for name,source,defines in [('BOOT','BOOTBANK',[]),('legacy' ,'SECTOR',[]),('sector','SECTOR',['-DSTAGED_BOOT=1'])]:
 if name=='sector':
  (out/'sector-config.inc').write_text(f'BOOT_COLOR_PORT = 0{int(symbols["IO_COLOR"],16):04X}h\nBOOT_STAGE_BYTES = {(out/"BOOT.bin").stat().st_size}\n',encoding='utf-8')
 subprocess.run([str(ROOT/'tasm/sjasmplus.exe'),'--i8080', f'--inc={ROOT / "bin"}','-Wno-rdlow',*defines,f'--raw={out/name}.bin',f'--sym={out/name}.sym',f'--lst={out/name}.lst',(ROOT/f'source/bootstrap/{source}.asm').as_posix()],check=True)
assert (out/'legacy.bin').read_bytes()==(ROOT/'assets/system-rom/boot-system.bin').read_bytes()
files = {'DOS/BOOT.SYS': out/'BOOT.bin', 'sector': out/'sector.bin',
         **{f'DOS/{name}.SYS': ROOT/f'bin/{name}.sys' for name in ('BIOS', 'IO', 'MEM', 'DOS')}}
boot_set = {'dosLimit': int(ks['DOS_CODE_END_MAX'], 16), 'fontName': (a.font_name or font_path.stem),
            'fontHash': hashlib.sha256(font).hexdigest(), 'probe': a.probe,
            'files': {name: hashlib.sha256(path.read_bytes()).hexdigest() for name, path in files.items()}}
(out/'boot-set.json').write_text(json.dumps(boot_set, indent=2)+'\n', encoding='utf-8')
