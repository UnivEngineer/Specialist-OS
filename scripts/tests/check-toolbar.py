"""8080: цвет заливки, итоговые глифы и границы панели кнопок на двух высотах."""
from pathlib import Path
import json,re,struct,subprocess

R=Path(__file__).resolve().parents[2]
O=R/'.local/toolbar-cpu';O.mkdir(parents=True,exist_ok=True)
def symbols(name):
    return {k:int(v,16) for k,v in re.findall(r'^([\w.]+): EQU 0x([0-9A-Fa-f]+)',(R/'bin'/name).read_text(),re.M)}
s=symbols('DOS.sym');d=symbols('BIOS.sym');n=symbols('NC.sym');W=lambda x:struct.pack('<H',x)
# В тестовой памяти запись фона ячейки заменена на RST 5. Обвязка
# выполняет её, записывает адрес/байт/цвет и сохраняет регистры и флаги.
asm=O/'trace.asm';asm.write_text(''' ORG 06800h
 ld (hl),a
 push af
 push bc
 push de
 push hl
 ld b,a
 ld d,h
 ld e,l
 ld hl,(06900h)
 ld (hl),e
 inc hl
 ld (hl),d
 inc hl
 ld (hl),b
 inc hl
 ld a,(0FFF8h)
 ld (hl),a
 inc hl
 ld (06900h),hl
 pop hl
 pop de
 pop bc
 pop af
 ret
''',encoding='utf-8')
subprocess.run([str(R/'tasm/sjasmplus.exe'),'--i8080','--raw='+str(O/'trace.bin'),str(asm)],check=True,capture_output=True)
m=bytearray(65536)
for path,at in [(R/'bin/NC.i80',0),(R/'bin/BIOS.boot.bin',0xc000),
                (R/'bin/IO.main.bin',0xf000),(R/'bin/fonts/Rotate.i80',n['FONT_ENGINE_BASE']),
                (O/'trace.bin',0x6800)]:
    b=path.read_bytes()
    m[at:at+len(b)]=b
vectors=n['FONT_VECTOR_TABLE']
size=n['FONT_ENGINE_TEXT_LIM']-vectors
m[vectors:vectors+size]=m[n['FONT_ENGINE_BASE']:n['FONT_ENGINE_BASE']+size]
m[n['bios_upper.charGen']:n['bios_upper.charGen']+2]=W(n['FONT_ADDR'])
fullfont=(R/'assets/system-rom/fonts/6x8-KOI8.pf').read_bytes()
m[s['FONT_ADDR']:s['FONT_ADDR']+2048]=bytes(fullfont[c*8+y] for y in range(8) for c in range(256))
assert m[n['toolbarNativeFillRow']]==0x77
m[n['toolbarNativeFillRow']]=0xEF;m[0x28:0x2B]=b'\xC3'+W(0x6800)
m[0x9000:0xC000]=bytes((i*37+(i>>8)*13)&255 for i in range(0x3000))
m[s['mx_cursorY']:s['mx_cursorY']+2]=W(0x3543)
m[s['mx_vars.inverse']]=0xA5
font=(R/'assets/system-rom/fonts/6x8-KOI8.pf').read_bytes()

def expected(at, top):
    result={};column=0
    while m[at]:
        flags=m[at];at+=1;width=flags&7;inverse=bool(flags&0x80)
        end=m.index(0,at);text=m[at:end];at=end+1
        assert 1<=width<=4 and len(text)*6<=width*8
        pixels=[[inverse]*(8*width) for _ in range(9)]
        origin=2*((8*width-6*len(text))//4)
        for i,char in enumerate(text):
            for y,row in enumerate(font[char*8:char*8+8]):
                for x in range(6):
                    if row&(32>>x):pixels[y+1][origin+i*6+x]=not inverse
        for x in range(width):
            for y in range(9):
                value=sum(128>>bit for bit in range(8) if pixels[y][x*8+bit])
                result[0x9000+256*(column+x)+top+y]=(value,n['COLOR_HELP_TEXT'] if inverse else n['COLOR_HELP_F'])
        column+=width
    assert column==48
    return result

results=[]
for name,top in [('ncToolbarNormal8',247),('ncToolbarShift8',178),('ncToolbarNormal8',247)]:
    before=bytes(m);want=expected(n[name],top);m[0x6900:0x6902]=W(0x7000)
    code=b'\x31\x00\x8F\x21'+W(n[name])+b'\x01'+W((n['COLOR_HELP_F']<<8)|n['COLOR_HELP_TEXT'])
    code+=b'\x11'+W(0x9000+top)+b'\xCD'+W(n['uiToolbar' if top==247 else 'uiToolbarAt'])+b'\xC3'+W(0x6b00)
    m[0x6a00:0x6a00+len(code)]=code;(O/'in.bin').write_bytes(m)
    run=subprocess.run(['D:/Projects/RetroPC/Specialist/MySoft/z88dk/bin/z88dk-ticks.exe','-m8080','-pc','6a00','-end','6b00','-counter','2000000','-output',str(O/'out.bin'),str(O/'in.bin')],check=True,capture_output=True,text=True)
    out=(O/'out.bin').read_bytes();assert int.from_bytes(out[65542:65544],'little')==0x6b00
    m=bytearray(out[:65536]);end=int.from_bytes(m[0x6900:0x6902],'little')
    records=list(struct.iter_unpack('<HBB',m[0x7000:end]))
    assert len(records)==432 and len({r[0] for r in records})==432
    for addr,value,color in records:
        assert want[addr][1]==color and value==(255 if color==n["COLOR_HELP_TEXT"] else 0),(name,hex(addr),value,color)
    for addr in range(0x9000,0xC000):
        assert m[addr]==(want[addr][0] if addr in want else before[addr]),(name,hex(addr),m[addr],want.get(addr))
    assert m[s['mx_cursorY']:s['mx_cursorY']+2]==W(0x3543)
    assert m[s['mx_vars.inverse']]==0xA5
    results.append(dict(layout=name,writes=len(records),uniqueAddresses=True,finalPixelsAndColors=True,modelLog=run.stdout.strip()))
(O/'result.json').write_text(json.dumps(results,indent=2)+'\n')
print('Toolbar CPU PASS: normal -> Shift -> normal; 432 field fills per frame; height/colors/BIOS state')
