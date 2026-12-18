"""Штатный bootstrap: BIOS в main, DOS в банке 0; холодный и тёплый сброс."""
from pathlib import Path
from contextlib import ExitStack
import runpy, json, argparse
from mcp_pool import lease


def verify_mem_profiles(m,page,BIN,b,k,ls,s,symbols):
 client=(BIN/'banked/CLIENT.bin').read_bytes()
 local=(BIN/'banked/LOCALBLOCK.bin').read_bytes()
 transport=(BIN/'banked/TRANSPORT.bin').read_bytes()
 for bank,kind in ((0,1),(1,2)):
  page(bank)
  bank_client=b.get('MEM_BANK_CLIENT_START',b['mx_callPacket'])
  client_start=b['mx_callPacket'] if bank==0 else bank_client
  client_end=b['BANK_MAIN_CLIENT_BYTES']+b['mx_callPacket']-bank_client if bank==0 else len(client)
  expected=bytearray(client[client_start-bank_client:client_end])
  actual=bytearray(m.read(client_start,len(expected)))
  if 'memTextRemaining' in ls:  # Сохранённые сборки с рабочими полями TEXT внутри CLIENT.
   at=ls['memTextRemaining']-client_start
   expected[at:at+9]=actual[at:at+9]
  if bank==0 and 'bankMxRegsRouteCall' in ls:
   at=ls['bankMxRegsRouteCall']+1-client_start
   expected[at:at+2]=b['sysRegsEntry'].to_bytes(2,'little')
  if 'MEM_FORWARD_RESTORE' in ls:
   at=ls['MEM_FORWARD_RESTORE']+1-client_start
   expected[at:at+2]=actual[at:at+2]  # SP последнего прямого MOVE.
  if bank==0:
   for address,body in (*overlays,*main_profile):
    if client_start<=address<client_start+len(expected):
     start=address-client_start
     expected[start:start+len(body)]=body
  assert actual==expected
  assert m.read(b['LOCAL_BLOCK_ENTRY'],ls['localDriverKind']-b['LOCAL_BLOCK_ENTRY'])==local[b['LOCAL_BLOCK_ENTRY']-b['MEM_IMAGE_LOCAL_START']:ls['localDriverKind']-b['MEM_IMAGE_LOCAL_START']]
  assert m.read(b['MEM_BANK_KIND'],1)==bytes([kind])
 data_size=symbols(BIN/'MEM.sym')['MEM_DATA_SIZE']
 data_start=b['MEM_DATA_START']
 assert data_start+data_size==b['BANK_WINDOW']
 page(0)
 warm=m.read(b['biosBootWarm'],1)==b'\1'
 page(2)
 actual=m.read(data_start,data_size)
 expected=bytearray(transport[data_start-0xfc00:data_start-0xfc00+data_size])
 ts=symbols(BIN/'banked/TRANSPORT.sym')
 # После первого обращения изменяемы стек MOVE и параметры последнего CPM32.
 variable = [(ts['bankCopyLocalParams'],8)]
 variable += [(ts[name],2) for name in
              ('bankCopySourcePair','bankCopyDestPair','bankCopyReturnPair','bankCopyCount')]
 for address,length in variable:
  start=address-data_start
  expected[start:start+length]=actual[start:start+length]
 if 'mdDataMoveTemplate' in k:
  offset=k['mdDataMoveTemplate']-k['DOS_CODE_START']
  length=k['bankMoveDataBytes']
  start=k['bankMoveDataEntry']-data_start
  expected[start:start+length]=(BIN/'DOS.sys').read_bytes()[offset:offset+length]
  start=ts['bankMoveHome']+1-data_start
  expected[start:start+2]=actual[start:start+2]
 if warm and 'checkBootRam' in s:
  expected[s['BOOT_RAM_PROBE']-data_start]=0xA6
 elif warm and 'installDosProfile' in s:
  # Детектор оставил номер физической страницы + 1 в пробном байте DATA.
  expected[s['BOOT_RAM_PROBE']-data_start]=2
 assert actual==expected
 page(0)


ROOT=Path(__file__).resolve().parents[2]
p=argparse.ArgumentParser();p.add_argument('--normal',action='store_true',help='Сохранён для прежних команд; сборка всегда штатная');p.add_argument('--report',type=Path,default=ROOT/'docs/banked/bootstrap-current')
p.add_argument('--bundle',type=Path,help='Frozen directory with bin/, System.bin and FONT.PF')
p.add_argument('--hidden',action='store_true')
p.add_argument('--runtime',type=Path,default=ROOT/'.local/monitor2-001');p.add_argument('--port',type=int,default=19781)
a=p.parse_args();a.report.mkdir(parents=True,exist_ok=True)
BIN=(a.bundle/'bin') if a.bundle else ROOT/'bin'
FONT=(a.bundle/'FONT.PF') if a.bundle else ROOT/'assets/system-rom/fonts/6x8-KOI8.pf'
h=runpy.run_path(str(ROOT/'scripts/emu80/benchmark-disks.py'));g=h['Matrix'].__init__.__globals__;g['RUNTIME']=a.runtime.resolve();g['OUT']=a.report.resolve()
g['mcp_owner']=lambda:h['shell'](f'$p=Get-NetTCPConnection -State Listen -LocalPort {a.port} -ErrorAction SilentlyContinue; if($p){{$p[0].OwningProcess}};exit 0')
x=h['Matrix']();m=x.m;m.url=f'http://127.0.0.1:{a.port}/mcp';s=h['symbols'](BIN/'bootstrap/BOOT.sym');b=h['symbols'](BIN/'BIOS.sym');k=h['symbols'](BIN/'banked/KERNEL.sym');n=h['symbols'](BIN/'NC.sym');ls=h['symbols'](BIN/'banked/LOCALBLOCK.sym');rows=[]
# A800h входит в арену DOS DLL. Метка в тексте ошибки BAT лежит в самом загруженном ядре.
dos_marker = k.get('batErrorText', 0xA800)
dos_tag = b'bat ' if 'batErrorText' in k else b'DOS survives warm'
def page(value):m.write(0xFFFD if value else 0xFFFC,bytes([value-1 if value else 0]))
core_symbols=BIN/'NC_CORE.sym'
core=h['symbols'](core_symbols) if core_symbols.exists() else {}
nc_target=core.get('ncBankInputPoll',n['mainLoop'])
nc_page=0
local=(BIN/'banked/LOCALBLOCK.bin').read_bytes()
overlay_file=BIN/'BIOS.vectors.bin'
overlays=tuple(runpy.run_path(str(ROOT/'scripts/tests/mem-image.py'))['read_fixed_bios_vectors'](BIN)) if overlay_file.exists() else ()
main_profile=tuple(runpy.run_path(str(ROOT/'scripts/tests/mem-image.py'))['read_main_copy_profile'](BIN,b)) if 'MAIN_CLIENT_PATCH_BYTES' in b else ()
def verify_overlays(*, before_bios=False):
 if not overlays:return
 page(1)
 expected=overlay_file.read_bytes()[:0x60+b['PROFILE_VECTOR_BYTES']]
 assert m.read(b['DOS_BIOS_VECTORS_ADDR'],len(expected))==expected
 if main_profile:
  assert m.read(b['MAIN_PATCH_DOS'],b['DOS_MAIN_PROFILE_SIZE'])==b''.join(body for _,body in main_profile)
 if 'DOS_LAUNCH_FONT_ADDR' in k:
  size=k['DOS_LAUNCH_FONT_SIZE']
  offset=k['DOS_LAUNCH_FONT_ADDR']-k['DOS_CODE_START']
  assert m.read(k['DOS_LAUNCH_FONT_ADDR'],size)==(BIN/'DOS.sys').read_bytes()[offset:offset+size]
 page(0)
 for address,body in main_profile:
  if before_bios and address==b.get('ramfosCompatEntry'):
   continue  # biosApplyProfile устанавливает этот код после bootDone.
  actual=m.read(address,len(body))
  # Эти два операнда меняет фиксированный экранный вызов в MAIN.
  mutable={b[name]+offset for name in ('memFixedCallerSP','memFixedVector') for offset in (1,2)}
  assert all(v==body[i] for i,v in enumerate(actual) if address+i not in mutable),hex(address)
 for address,body in overlays:
  assert m.read(address,len(body))==body,hex(address)
def nc():
 global nc_page
 m.stop_at(nc_target)
 for _ in range(120):
  state=m.until(nc_target,120)
  nc_page=m.read(b['bankPage'],1)[0]
  if nc_target!=n['mainLoop'] and nc_page>1:return state
  if nc_page==0 and m.read(0,32)==(BIN/'NC.i80').read_bytes()[:32]:return state
  m.call('debug_step',mode='into')
 raise AssertionError('NC was not restored')
owned=ExitStack()
try:
 if a.hidden:
  image=a.bundle/'System.bin' if a.bundle else ROOT/'images/C-Flash-512k-MMX-System-Emu80.bin'
  slot=owned.enter_context(lease(size=16,system=image,hidden=True,artifact_root=a.report/'slots'))
  m.url=slot.url
  m.call('debug_break')
  m.call('emu_speed',factor=32)
  nc()
 else:
  x.start('bootstrap',system=a.bundle/'System.bin' if a.bundle else None,nc_binary=BIN/'NC.i80',nc_symbols=BIN/'NC.sym',dos=BIN/'DOS.sys')
 m.call('debug_break');page(1);m.write(k['v_dosModuleReady'],b'\0');page(0)
 ramfos_range=b['mx_callPacket']-b.get('MEM_BANK_CLIENT_START',b['mx_callPacket'])
 ramfos_sentinel=bytes((0xA5^i) for i in range(ramfos_range))
 for mode in ('cold','warm'):
  if ramfos_range:
   page(2);m.write(b['MEM_BANK_CLIENT_START'],ramfos_sentinel);page(0)
  m.stop_at(s['stage'])
  m.call('emu_reset')
  m.until(s['stage'],40);ticks={}
  for label in ('stage','biosLoaded','dosLoaded','bootDone'):
   m.stop_at(s[label]);state=m.until(s[label],40);ticks[label]=state['cpu_ticks']
   if label=='biosLoaded':
    image=(BIN/'BIOS.sys').read_bytes();assert m.read(b['mon2_init'],len(image))==image
   if label=='dosLoaded':
    page(1)
    if mode=='cold':
     image=(BIN/'DOS.sys').read_bytes();assert m.read(k['DOS_BANK_CODE_ADDR'],len(image))==image
    else:
     assert m.read(dos_marker,len(dos_tag))==dos_tag
     page(2);assert m.read(0xE000,17)==b'RAM disk survives'
     if 'checkBootRam' in s:
      page(2);assert m.read(s['BOOT_RAM_PROBE'],1)==b'\xA6'
    page(0)
   if label=='bootDone':
    if ramfos_range:
     assert m.read(b['MEM_BANK_CLIENT_START'],ramfos_range)==(BIN/'BIOS.vectors.bin').read_bytes()[:ramfos_range]
     page(2);assert m.read(b['MEM_BANK_CLIENT_START'],ramfos_range)==ramfos_sentinel;page(0)
    verify_overlays(before_bios=True)
  linear=(FONT).read_bytes()
  font=bytes(linear[c*8+y] for y in range(8) for c in range(256))
  font_at=int.from_bytes(m.read(s['BOOT_FONT_RAM']+42,2),'little')
  assert m.read(font_at,len(font))==font
  state=nc();ticks['nc']=state['cpu_ticks']
  ceiling=b.get('APP_MEMORY_END',0x8c00)
  if nc_page and 'memoryPublishedEnd' in k:
   page(1);ceiling=int.from_bytes(m.read(k['memoryPublishedEnd'],2),'little')
   assert 0<ceiling<=b['APP_MEMORY_END']
  page(0);assert m.read(b['v_memTop'],2)==(ceiling-1).to_bytes(2,'little')
  # Общий код MEM и разные данные установки main/DOS; минимальный профиль данных.
  verify_mem_profiles(m,page,BIN,b,k,ls,s,h['symbols'])

  page(1);assert m.read(k['memoryRamPages'],1)==b'\x04';assert m.read(k['v_dosModuleReady'],1)==b'\1';m.write(dos_marker,dos_tag)
  page(2)
  if mode!='cold':assert m.read(0xE000,17)==b'RAM disk survives'
  m.write(0xE000,b'RAM disk survives')
  if mode=='cold' and 'checkBootRam' in s:m.write(s['BOOT_RAM_PROBE'],b'\xA6')
  page(0)
  # Следующий Reset обязан восстановить обе части внешнего шрифта.
  m.write(font_at,b'\xA5');m.write(font_at+len(font)-1,b'\x5A')
  row=dict(mode=mode,ticks=ticks,biosMs=(ticks['biosLoaded']-ticks['stage'])/2000,dosAndProbeMs=(ticks['dosLoaded']-ticks['biosLoaded'])/2000,bootMs=(ticks['nc']-ticks['stage'])/2000,dosReloaded=mode=='cold');rows.append(row);print(row,flush=True);m.screenshot(a.report/(mode+'.png'))
 # Программные входы сохраняют BIOS; выбор оболочки принадлежит DOS.
 cli=h['symbols'](BIN/'CLI.sym')
 t=h['symbols'](BIN/'banked/TRANSPORT.sym')
 marker=b['biosLoadError'];original=m.read(marker,1);m.write(marker,b'9')
 driver_address=m.main_system_driver(b)
 driver=m.read(driver_address,16)
 for shell in ('NC','CLI'):
  if shell=='CLI':
   page(nc_page)
   m.call('bp_clear');m.call('emu_run_for',ms=500)
   m.stop_at(cli['cliPrompt']);m.tap('f10');m.until(cli['cliPrompt'],120)
  target=nc_target if shell=='NC' else cli['cliPrompt']
  binary=(BIN/f'{shell}.i80').read_bytes()[:32]
  page(1);shell_depth=m.read(t['bankDepth'],1);page(0)
  for entry,std in ((b['mon2_init'],False),(b['mon2_init'],False),(b['mon2_init'],True)):
   # Изолированная проверка ABI; возврат реального COM проверяет system-019.
   m.stop_at(target);start=m.call('cpu_state')['cpu_ticks']
   page(0)
   for address,body in (*overlays,*main_profile):
    m.write(address,bytes(value^0xff for value in body))
   if std:m.write(0xFFFF,b'\0')
   m.call('regs_set',pc=entry,sp=0x8FDF)
   if shell=='NC':state=nc()
   else:
    state=m.until(target,120,page=0)
    assert m.read(0,32)==binary
   page(0)
   assert m.read(marker,1)==b'9','Software restart reloaded BIOS'
   assert m.main_system_driver(b)==driver_address and m.read(driver_address,16)==driver
   verify_overlays()
   page(1);assert m.read(k['v_shell'],1)==bytes([shell=='CLI'])
   assert m.read(dos_marker,len(dos_tag))==dos_tag
   assert m.read(t['bankDepth'],1)==shell_depth
   assert m.read(b['LOCAL_BLOCK_ENTRY'],ls['localDriverKind']-b['LOCAL_BLOCK_ENTRY'])==local[b['LOCAL_BLOCK_ENTRY']-b['MEM_IMAGE_LOCAL_START']:ls['localDriverKind']-b['MEM_IMAGE_LOCAL_START']]
   assert int.from_bytes(m.read(t['bankServiceSP'],2),'little') <= b['DOS_BANK_STACK_TOP']
   page(2);assert m.read(0xE000,17)==b'RAM disk survives';page(0)
   row=dict(mode=f'{entry:04X}',std=std,shell=shell,biosReloaded=False,dosReloaded=False,returnMs=(state['cpu_ticks']-start)/2000)
   rows.append(row);print(row,flush=True)
  m.screenshot(a.report/('software-'+shell+'.png'))
 # После аппаратного Reset штатный AUTOEXEC явно запускает NC.COM.
 # Архивные комплекты без банкового NC возвращаются в выбранную CLI.
 reset_shell='NC' if core else 'CLI'
 m.write(driver_address,b'\x76')
 m.stop_at(nc_target if core else cli['cliPrompt']);m.call('emu_reset')
 if core:nc()
 else:
  m.until(cli['cliPrompt'],120,page=0)
  assert m.read(0,32)==(BIN/'CLI.i80').read_bytes()[:32]
 page(0);assert m.read(marker,1)==original and m.read(m.main_system_driver(b),16)==driver
 page(1);assert m.read(k['v_shell'],1)==bytes([reset_shell=='CLI'])
 assert m.read(dos_marker,len(dos_tag))==dos_tag
 page(2);assert m.read(0xE000,17)==b'RAM disk survives';page(0)
 rows.append(dict(mode='reset-corrupt-main',shell=reset_shell,biosRestored=True,driverRestored=True,dosReloaded=False))
 print('RESET RESTORED BIOS/DRIVER; DOS/F: PRESERVED',flush=True)
 # Старое ядро нельзя сохранять при несовместимой версии транспорта.
 page(1);m.write(b['MEM_RUNTIME_REVISION_ADDR'],b'\0\0')
 m.write(k['kernelVersion'],b'\0');page(0)
 m.stop_at(s['dosLoaded']);m.call('emu_reset');m.until(s['dosLoaded'],120)
 page(1);image=(BIN/'DOS.sys').read_bytes()
 assert m.read(k['DOS_BANK_CODE_ADDR'],len(image))==image
 page(2);assert m.read(0xE000,17)==b'RAM disk survives';page(0)
 nc();page(1)
 assert int.from_bytes(m.read(b['MEM_RUNTIME_REVISION_ADDR'],2),'little')==b['MEM_RUNTIME_REVISION']
 page(0);rows.append(dict(mode='reset-incompatible-MEM',dosReloaded=True,ramDataPreserved=True))
 print('INCOMPATIBLE MEM RELOADS DOS; RAM DATA PRESERVED',flush=True)
 (a.report/'result.json').write_text(json.dumps(rows,indent=2)+'\n',encoding='utf-8')
finally:
 x.stop()
 owned.close()
