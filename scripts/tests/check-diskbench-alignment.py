"""DiskBen: arbitrary buffers, complete-sector fill/compare, and -B parsing on 8080."""
from pathlib import Path
import re,struct,subprocess,json,runpy
R=Path(__file__).resolve().parents[2];O=R/'docs/diskbench/h-write-unroll-2026-11-13/alignment-cpu';O.mkdir(parents=True,exist_ok=True)
W=lambda n:struct.pack('<H',n)
sy=lambda p:{k:int(v,16) for k,v in re.findall(r'^([\w.]+): EQU 0x([0-9A-Fa-f]+)',p.read_text(),re.M)}
cpu='D:/Projects/RetroPC/Specialist/MySoft/z88dk/bin/z88dk-ticks.exe'
def run(mem,code,stub=0x1000):
 code=b'\x31'+W(0x1e00)+code+b'\xf5\xe1\x22'+W(0x1f00)+b'\xc3'+W(0x1fff)
 mem[stub:stub+len(code)]=code;(O/'in.bin').write_bytes(mem)
 subprocess.run([cpu,'-m8080','-pc',f'{stub:x}','-end','1fff','-counter','10000000','-output',str(O/'out.bin'),str(O/'in.bin')],check=True,capture_output=True)
 out=(O/'out.bin').read_bytes();assert int.from_bytes(out[65542:65544],'little')==0x1fff
 return out
rows=[]
for name in ('DISKMAIN', 'DISKDOS', 'DISKBANK'):
 s=sy(R/f'source-apps/diskbench/build/{name}.sym');origin=s['entry'];base=bytearray(65536);raw=(R/f'bin/{name}.i80').read_bytes();base[origin:origin+len(raw)]=raw
 for offset in (0,1,15,255):
  for kib in ((1,8) if name=='DISKDOS' else (1,8,24)):
   address=s['buffer']+offset;count=kib*1024
   if address+count> s['LEGACY_APP_MEMORY_END'] and name=='DISKMAIN':continue
   m=bytearray(base);m[s['dataBuffer']:s['dataBuffer']+2]=W(address);m[s['bufferAddress']:s['bufferAddress']+2]=W(address)
   m[s['config']+3]=kib*4;m[s['pass']]=3;m[s['operation']]=1
   # DOS использует один буфер дважды. Проверяем границы и номер страницы в обеих частях.
   capacity=s['DOS_BUFFER_PAGES']*256 if name=='DISKDOS' else count
   for start in range(0,count,capacity):
    size=min(capacity,count-start)
    m[address-1]=0xa5;m[address+size]=0x5a
    entry=s['prepareFileBuffer']
    if start:
     m[s['partBase']]=start//256;m[s['partEnd']]=kib*4
     entry=s['fillFilePart']
    out=run(m,b'\xcd'+W(entry)+b'\xcd'+W(s['compareFileBuffer']))
    assert not out[0x1f00]&1
    expected=bytes(3^((start+i)>>8)^((address+i)&255) for i in range(size))
    assert out[address:address+size]==expected,(name,offset,kib,start)
    assert out[address-1]==0xa5 and out[address+size]==0x5a
    bad=bytearray(out[:65536]);bad[address+size-1]^=1
    outbad=run(bad,b'\xcd'+W(s['compareFileBuffer']));assert outbad[0x1f00]&1
   rows.append(dict(worker=name,offset=offset,KiB=kib,lastByteChecked=True))
  for sector_bytes in (256,512):
   m=bytearray(base)
   m[s['bufferAddress']:s['bufferAddress']+2]=W(address)
   m[s['sectorPages']]=sector_bytes//256
   m[s['config']+3]=sector_bytes//256
   m[s['pass']]=3
   m[s['operation']]=1
   m[address-1]=0xa5
   m[address+sector_bytes]=0x5a
   out=run(m,b'\xcd'+W(s['prepareRawBuffer']))
   assert out[address:address+sector_bytes]==bytes(3^((address+i)&255) for i in range(sector_bytes))
   assert out[address-1]==0xa5 and out[address+sector_bytes]==0x5a
   m=bytearray(out[:65536])
   # Стаб уже подготовил сектор в буфере. RET с CF=0 имитирует чтение LBA.
   m[0x1010:0x1012]=bytes((0xaf,0xc9))
   m[s['rawCall']+1:s['rawCall']+3]=W(0x1010)
   out=run(m,b'\xcd'+W(s['validateRawData']))
   assert not out[0x1f00]&1
   m[address+sector_bytes-1]^=1
   out=run(m,b'\xcd'+W(s['validateRawData']))
   assert out[0x1f00]&1, (name,sector_bytes,offset)
(O/'results.json').write_text(json.dumps(rows,indent=2)+'\n')
print('DISKBEN BUFFER CPU PASS',len(rows),'whole-file fill/compare cases; 24 RAW sectors (256/512 bytes); aligned/unaligned, guards, last-byte mismatch')

front=sy(R/'source-apps/diskbench/build/DISKBEN.sym');base=bytearray(65536)
raw=(R/'bin/DISKBEN.i80').read_bytes();base[:len(raw)]=raw
runpy.run_path(str(R/'scripts/tests/mem-image.py'))['install'](base,sy(R/'bin/BIOS.sym'),main=True)
arguments=[('-B:ALIGNED',0),('-b:unaligned',1),('-B:UnAlIgNeD',1),('-B:ALIGN',None),('-B:',None),('-B:ALL',None)]
for word,expected in arguments:
 m=bytearray(base);m[0x8d00:0x8d00+len(word)]=word.encode();m[front['argAlign']]=255
 out=run(m,b'\x21'+W(0x8d00)+b'\x06'+bytes([len(word)])+b'\xcd'+W(front['argument_word']),stub=0x8c00)
 assert bool(out[0x1f00]&1)==(expected is None),(word,out[0x1f00:0x1f02].hex())
 if expected is not None:assert out[front['argAlign']]==expected
m=bytearray(base);word='-B:ALIGNED';m[0x8d00:0x8d00+len(word)]=word.encode();m[front['argAlign']]=1
out=run(m,b'\x21'+W(0x8d00)+b'\x06'+bytes([len(word)])+b'\xcd'+W(front['argument_word']),stub=0x8c00)
assert out[0x1f00]&1,'Duplicate alignment must be rejected'
print('DISKBEN ALIGNMENT ARGUMENTS PASS',len(arguments)+1,'cases')

# Stub the prompt and answer so the test can distinguish a question from a default.
base[front['puts']:front['puts']+3]=b'\xc3'+W(0x8d00)
base[0x8d00:0x8d06]=b'\x3e\x01\x32\x10\x8d\xc9'
base[front['read_choice']:front['read_choice']+2]=b'\xaf\xc9'
for drive in (front['SYSTEM_DRIVE'],front['EXTERNAL_DRIVE'],ord('F')-ord('A')):
 for technology in (0,front['DISK_TECH_MX_SYSTEM_FLASH'],front['DISK_TECH_MX_VV55_FLASH'],front['DISK_TECH_MX_VV55_ROM']):
  m=bytearray(base)
  m[front['argAlign']]=255
  m[front['v_drive']]=drive
  m[front['v_technology']]=technology
  out=run(m,b'\xcd'+W(front['choose_alignment']),stub=0x8c00)
  assert out[front['argAlign']]==0
  assert bool(out[0x8d10])==(technology in (front['DISK_TECH_MX_VV55_FLASH'],front['DISK_TECH_MX_VV55_ROM'])),(drive,technology)
print('DISKBEN alignment prompt follows VV55 driver type PASS')
