"""Выход STD-игр в MX: сравнение с DOS, предупреждение и восстановление MEM."""
from pathlib import Path
import runpy,json,argparse
from mcp_pool import lease
R=Path(__file__).resolve().parents[2]
parser=argparse.ArgumentParser(description=__doc__);parser.add_argument('--report',type=Path,default=R/'docs/compat/std-mx-guard')
parser.add_argument('--port',type=int);parser.add_argument('--hidden',action='store_true')
args=parser.parse_args();O=args.report.resolve();O.mkdir(parents=True,exist_ok=True)
h=runpy.run_path(str(R/'scripts/emu80/check-run-monitor-adapters.py'))
layout=h['layout'];n=layout('NC');banked=layout('NC_CORE');b=layout('BIOS');r=layout('RUN');t=layout('banked/TRANSPORT');rows=[]
main_nc=(R/'bin/NC.i80').read_bytes()[:32]
bank_nc=(R/'bin/NC_CORE.i80').read_bytes()
poll=banked['ncBankInputPoll']
mem_image=runpy.run_path(str(R/'scripts/tests/mem-image.py'))
overlays=tuple(mem_image['read_fixed_bios_vectors'](R/'bin'))+tuple(mem_image['read_main_copy_profile'](R/'bin',b))
def stop_nc():
 m.stop_at(n['mainLoop'])
 m.call('bp_set',addr=poll,type='exec')
 m.call('bp_set',addr=b['biosMemWarning'],type='exec')
def loaded_nc():
 for _ in range(120):
  state=m.call('cpu_state');pc=state['registers']['pc']['dec']
  page=m.read(t['bankPage'],1)[0]
  assert pc!=b['biosMemWarning'] or page!=0,('Unexpected MEM warning',state)
  if pc==n['mainLoop'] and page==0 and m.read(0,32)==main_nc:return page
  if pc==poll and page>1 and m.read(poll,12)==bank_nc[poll-0x100:poll-0x100+12]:return page
  if state['breaked']:m.call('debug_step',mode='into')
  m.call('emu_run_for',ms=1000)
 raise AssertionError(('NC return timeout',m.call('cpu_state')))
with lease(port=args.port,disk=R/'bin/nested-Games2M.bin',artifact_root=O/'slots',hidden=args.hidden) as slot:
 assert slot.verify_owner()
 m=h['Bench'](slot.url);m.call('emu_speed',factor=32)
 for guest,asset,warn in [('BldrDash/Almaz-2/Almaz2MN.rks','families/almaz-2/builds/Almaz2-8color.rks',True),('BldrDash/Dash2.rks','std/Dash2.rks',False)]:
  name=Path(guest).name
  h['enter_command'](m,'C:/DOS/RUN.COM -STD H:/'+guest,O,name)
  m.stop_at(r['RUN_LOAD_STAGE']);m.tap('enter');m.until(r['RUN_LOAD_STAGE'],120,page=0)
  assert r['RUN_BODY_HANDLE']>=0xc000 and r['RUN_STAGE_SP']<0xf000
  assert m.call('cpu_state')['registers']['sp']['dec']==r['RUN_FILE_SP']
  m.stop_at(0x38);m.until(0x38,120,page=0)
  payload=(R/'assets/games'/asset).read_bytes()[4:-2];assert m.read(0,32)==payload[:32]
  m.call('bp_clear');m.call('emu_run_for',ms=500);m.stop_at(b['biosBankReturn'])
  m.call('kbd_send',keys=['clear'],action='press')
  try:m.until(b['biosBankReturn'],120,page=0)
  finally:m.call('kbd_send',keys=['clear'],action='release')
  guard=b['BANK_COPY_GUARD_ADDR']
  first=m.read(guard,4);m.write(0xfffd,b'\0');reference=m.read(guard,4);code=m.read(0xfc00,t['bankPage']-0xfc00);m.write(0xfffc,b'\0')
  original_guard=first
  natural_damage=original_guard!=reference
  # Проверка ветки предупреждения воспроизводима независимо от того,
  # записывала ли сама игра в охранное слово при данном сценарии клавиш.
  injected=warn and not natural_damage
  if injected:
   first=bytes(value^0xff for value in reference);m.write(guard,first)
  assert (first!=reference)==warn,(name,first.hex(),reference.hex())
  if warn:
   # Дополнительная проверка восстановления остальных кодовых сегментов MEM.
   m.write(b['LOCAL_BLOCK_ENTRY'],b'\xa5'*12);m.write(b['mx_callPacket'],b'\xa5'*12);m.write(0xfc00,b'\xa5'*12)
   for address,body in overlays:
    m.write(address,bytes(value^0xff for value in body))
   m.stop_at(b['biosMemWarning']);m.until(b['biosMemWarning'],120,page=0)
   for address,body in overlays:
    assert m.read(address,len(body))==body,hex(address)
   assert m.read(0xfc00,len(code))==code
   prefix=b['mx_callPacket']-b['MEM_BANK_CLIENT_START']
   expected=bytearray((R/'bin/banked/CLIENT.bin').read_bytes()[prefix:])
   for address,body in overlays:
    at=address-b['mx_callPacket']
    if 0<=at<len(expected):expected[at:at+len(body)]=body
   if 'bankMxRegsRouteCall' in b:
    at=b['bankMxRegsRouteCall']+1-b['mx_callPacket']
    expected[at:at+2]=b['sysRegsEntry'].to_bytes(2,'little')
   actual=m.read(b['mx_callPacket'],b['BANK_MAIN_CLIENT_BYTES'])
   # MEM_FORWARD_RESTORE содержит живой операнд LD SP, записанный самим MOVE.
   restore_sp=b['MEM_FORWARD_RESTORE']+1-b['mx_callPacket']
   assert actual[restore_sp-1]==0x31 and expected[restore_sp-1]==0x31
   expected[restore_sp:restore_sp+2]=actual[restore_sp:restore_sp+2]
   assert actual==expected,[(hex(b['mx_callPacket']+offset),hex(a),hex(e)) for offset,(a,e) in enumerate(zip(actual,expected)) if a!=e][:16]
   start=b['LOCAL_BLOCK_ENTRY'];end=b['MEM_NATIVE_CALL']
   expected=bytearray((R/'bin/banked/LOCALBLOCK.bin').read_bytes()[start-b['MEM_IMAGE_LOCAL_START']:end-b['MEM_IMAGE_LOCAL_START']])
   checked=b['MEM_LOCAL_CHECKED']-start
   expected[checked:checked+2]=b['localBlockChecked'].to_bytes(2,'little')
   actual=m.read(start,end-start)
   assert actual==expected,[(hex(start+offset),hex(a),hex(e)) for offset,(a,e) in enumerate(zip(actual,expected)) if a!=e][:16]
   m.stop_at(b['getch']);m.until(b['getch'],120,page=0);m.call('bp_clear');m.call('emu_run_for',ms=500)
   assert m.read(0,32)!= (R/'bin/NC.i80').read_bytes()[:32],'Warning did not wait'
   m.screenshot(O/(name+'-warning.png'));stop_nc();m.tap('space')
  else:
   stop_nc()
  page=loaded_nc();tail=bytearray((R/'bin/banked/TRANSPORT.bin').read_bytes()[0x300:])
  if page:m.write(0xfffc,b'\0')
  actual=m.read(0xff00,len(tail))
  # CPM32 переписывает три операнда LD HL при каждом переключении банков.
  for field in ('bankCopySourcePair','bankCopyDestPair','bankCopyReturnPair'):
   at=t[field]-0xff00
   assert actual[at-1]==0x21 and tail[at-1]==0x21,field
   tail[at:at+2]=actual[at:at+2]
  tail[t['MEM_EXEC_READY']-0xff00]=t['MEM_EXEC_READY_VALUE']
  assert actual==tail,[(hex(0xff00+offset),hex(a),hex(e)) for offset,(a,e) in enumerate(zip(actual,tail)) if a!=e][:16]
  if page:m.write(0xfffd,bytes([page-1]))
  m.screenshot(O/(name+'-returned.png'));row=dict(file=name,exitAddress='C800h',guardBeforeInjection=original_guard.hex(),firstBytes=first.hex(),dosBytes=reference.hex(),naturalGuardDamage=natural_damage,guardDamageInjected=injected,warningAndKeyWait=warn,memRestored=True,nc=True);rows.append(row);print(row,flush=True)
 # Эмуляторный эталон сигнатуры: B на ввод, A/C=FFh, все клавиши отпущены.
 m.write(0xffe3,b'\x82');m.write(0xffe0,b'\xff');m.write(0xffe2,b'\xff')
 idle=m.read(0xffe0,4);assert idle==b'\xff'*4,idle.hex()
 rows.append(dict(case='keyboard-idle-reference',control='82h',portA='FFh',portC='FFh',readback=idle.hex(),scope='Emu80; control read undefined on hardware'))
 (O/'results.json').write_text(json.dumps(rows,indent=2)+'\n')
