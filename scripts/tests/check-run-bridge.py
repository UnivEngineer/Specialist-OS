"""CPU 8080: установка/релокация переходника и завершение смены ядра."""
from pathlib import Path
import re,subprocess,json
root=Path(__file__).resolve().parents[2];out=root/'docs/compat/sector-load-001/bridge-cpu';out.mkdir(parents=True,exist_ok=True)
def symbols(name):return {k:int(v,16) for k,v in re.findall(r'^([\w.]+): EQU 0x([0-9A-Fa-f]+)',(root/'bin'/name).with_suffix('.sym').read_text(),re.M)}
ds=symbols('BIOS');rs=symbols('RUN');results=[]
inp=out/'input.bin';target=out/'output.bin'
def tick(memory,start,end):
 inp.write_bytes(memory[:65536])
 proc=subprocess.run(['D:/Projects/RetroPC/Specialist/MySoft/z88dk/bin/z88dk-ticks.exe','-m8080','-pc',f'{start:x}','-end',f'{end:x}','-counter','10000000','-output',str(target),str(inp)],capture_output=True,text=True,check=True,timeout=15)
 state=bytearray(target.read_bytes())
 assert int.from_bytes(state[65542:65544],'little')==end,(hex(start),hex(end),state[65542:65544].hex(),proc.stdout[-200:])
 return state
def word(number):return number.to_bytes(2,'little')
def args_packet(source_bank,source,destination_bank,destination):
 return bytes([source_bank])+word(source)+bytes([destination_bank])+word(destination)+word(128)
def mock_far_copy(m):
 # В плоской модели D700h представляет отдельный буфер DOS; переходы
 # используют настоящий примитив копирования 8080 в BIOS.
 shadow=0xd700
 stub=0xf5a0
 copy=lambda source,end,destination:(b'\x21'+word(source)+b'\x11'+word(end)+b'\x01'+word(destination)+b'\xc3\x2d\xc4')
 save=copy(rs['appArgs'],rs['appArgs']+128,shadow)
 restore=copy(shadow,shadow+128,rs['MAIN_COMMAND_ADDR'])
 code=b'\x7e\xb7\xc2'+word(stub+5+len(save))+save+restore
 m[stub:stub+len(code)]=code
 address=rs['mx_memcpyFar']
 m[address:address+3]=b'\xc3'+word(stub)
cases=((0,False,False),(0,True,False),(1,False,False),(2,False,False),(3,False,False),(3,True,False),(0,False,True),(0,True,True),(1,False,True),(2,False,True),(3,False,True))
for mode,staged,returning,exclusive in [(*case,False) for case in cases]+[(0,False,False,True),(1,False,False,True)]:
 m=bytearray(65536);d=(root/'bin/BIOS.sys').read_bytes();m[0xc000:0xc000+len(d)]=d;io=(root/'bin/IO.main.bin').read_bytes();m[0xf000:0xf000+len(io)]=io;r=(root/'bin/RUN.i80').read_bytes();m[:len(r)]=r
 # Text ABI belongs to the installed font DLL after its extraction from BIOS.
 font=(root/'bin/fonts/Rotate.i80').read_bytes();m[0xd800:0xd800+len(font)]=font
 # В плоской модели пропускаем банковые запросы при переключении профиля.
 abi=rs['mx_callRegs']
 m[abi:abi+6]=bytes.fromhex('E3 23 23 E3 B7 C9')
 if mode<2:
  save=rs['residentArgsSave']
  assert m[save:save+8]==args_packet(0,rs['appArgs'],rs['DOS_BANK_PAGE'],rs['DOS_RUN_ARGS'])
  mock_far_copy(m)
 load=0 if exclusive else 0xd300 if staged and mode==3 else 0xe600 if staged else 0x3000
 size=0xc000 if exclusive else 513
 # RET in MXOS2 enters C000h. After replacement RET enters the foreign shell.
 payload=bytearray((i*19+7)&255 for i in range(size));payload[:3]=bytes.fromhex('C3 00 83')
 if exclusive:payload[:3]=bytes.fromhex('CD 00 83')
 if returning:payload[0]=0xC9
 caller_sp=0x8800  # The application stack must lie below the resident font DLL.
 m[caller_sp:caller_sp+2]=bytes.fromhex('00 83')
 body_at=0 if staged and mode==3 else load
 if not exclusive:m[body_at:body_at+size]=payload
 for field,val in [('callerSP',caller_sp),('appEntry',load),('appLoad',load),('appSize',size),('monSP',0x8FDF),('monInit',0xC444)]:m[rs[field]:rs[field]+2]=val.to_bytes(2,'little')
 arguments=b'HELLO '+bytes(0x41+i%26 for i in range(121))+b'\0'
 m[rs['mode']]=mode;m[rs['staged']]=staged;m[rs['callerDrive']]=1;m[rs['callerKoi']]=255 if returning else 0
 m[rs['appArgs']:rs['appArgs']+len(arguments)]=arguments
 m[rs['residentExclusive']]=exclusive;m[rs['residentUpper']]=staged and mode==0
 if mode>=2:
  kernel=(root/('bin/RAMFOS.mon' if mode==3 else 'bin/Monitor2.mon')).read_bytes();m[0x9000:0x9000+len(kernel)]=kernel
 setup=rs['installResident' if mode<2 else 'install']
 prepared=tick(m,setup,rs['runBodyReady'])
 if mode==0 and not (staged or returning or exclusive):
  rejected=bytearray(m);far=rs['mx_memcpyFar'];rejected[far:far+2]=b'\x37\xc9'
  outcome=tick(rejected,setup,rs['badImage'])
  command=slice(rs['MAIN_COMMAND_ADDR'],rs['MAIN_COMMAND_ADDR']+rs['CMD_LINE_SIZE'])
  assert outcome[command]==m[command]
  results.append(dict(case='FAR args save refused before load',entry=rs['badImage']))
  rejected=bytearray(prepared);rejected[far:far+2]=b'\x37\xc9';rejected[0xfffe]=0xa5
  outcome=tick(rejected,rs['RUN_RESIDENT_FINISH'],0)
  assert outcome[0xfffe]==0,'После ошибки восстановления аргументов должна выбираться ROM-страница 0'
  results.append(dict(case='FAR args restore refused after load',reset=True))
 base=rs['RUN_RESIDENT_FINISH'] if mode<2 else int.from_bytes(prepared[rs['bridgeBase']:rs['bridgeBase']+2],'little')
 if mode<2:
  restore=rs['residentArgsRestore']
  assert prepared[restore:restore+8]==args_packet(rs['DOS_BANK_PAGE'],rs['DOS_RUN_ARGS'],0,rs['MAIN_COMMAND_ADDR'])
 if exclusive:prepared[:size]=payload
 end=0x8300
 if returning:end=rs['RAMFOS_MONITOR'] if mode==3 else 0xc800 if mode==2 else ds['mon2_init']
 got=tick(prepared,base,end)
 # Upper legacy payload can occupy glyph pages. KOI restoration after RET
 # rearranges those pages; only an executing payload must remain byte-exact.
 if not returning or load<0xd800:assert got[load:load+size]==payload,(mode,staged,'payload')
 args=rs['MAIN_COMMAND_ADDR'] if mode<2 else rs['RAMFOS_ARGS'];assert got[args:args+len(arguments)]==arguments,(mode,staged,got[args:args+len(arguments)])
 if not returning:assert int.from_bytes(got[65548:65550],'little')==args,(mode,staged,'DE arguments')
 if mode==2:
  assert got[0xc000:0xd000]==kernel
  # Очистка экрана Monitor-2 уже уничтожила переходник, но вход достигнут.
  assert got[0xab00:0xab20]==bytes(32)
 if mode==3:
  assert got[0xf800:0xf803]==kernel[0x1300:0x1303]
 if mode<2:
  assert got[0x9000:0xc000]==prepared[0x9000:0xc000], 'native screen modified'
  assert rs['RUN_BODY_HANDLE']>=0xc000 and rs['RUN_STAGE_SP']<0xf000
  if mode==1:assert got[0xffff]==3 and got[0xf7fa]==3, 'STD hardware not selected'
  if exclusive:
   stack=rs['RUN_STAGE_SP'] if mode else rs['RUN_FILE_SP']
   assert int.from_bytes(got[65544:65546],'little')==stack-2, (mode, got[65544:65546].hex())
 results.append(dict(mode=mode,staged=staged,returning=returning,exclusive=exclusive,entryReached=True,args=args,screenUnchanged=mode<2))
(out/'results.json').write_text(json.dumps(results,indent=2)+'\n');print('OK:',len(results),'bridge mode/relocation cases')
