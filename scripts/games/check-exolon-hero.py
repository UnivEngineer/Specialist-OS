"""Сверить прямой вывод и историю каждой фазы с авторским кодом на 8080."""
import argparse
import json
from pathlib import Path
import runpy
import shutil
import subprocess
import tempfile

from campaign_guest import ROOT, symbols


def images():
    raw = runpy.run_path(str(ROOT/"scripts/games/exolon-maps.py"))["unpack"]()
    stock = bytearray(65536)
    stock[:len(raw)] = raw
    native = stock.copy()
    s = symbols(ROOT/"bin","Exolon-mxos2-optimized")
    exe = (ROOT/"bin/Exolon-mxos2-optimized.i80").read_bytes()
    native[s["zx_noise"]:s["core_end"]] = exe[s["core_blob"]:]
    data = (ROOT/"bin/exolon-hero.bin").read_bytes()
    for i in range(12):
        p = s["MED_PLANES"]+256*i
        native[p:p+224] = data[224*i:224*i+224]
    for name,begin,end in (("MED_ROWS",2688,3408),("HERO_ROWS",3408,4208)):
        p = s[name]
        native[p:p+end-begin] = data[begin:end]
    for i in range(15):
        p = s["HERO_FIRST"] if i==0 else s["HERO_REST"]+256*(i-1)
        native[p:p+236] = data[4208+236*i:4208+236*(i+1)]
    for p,name in ((0x967,"native_hero"),(0x16c8,"native_sprite"),(0x15a9,"flip_hero_pages")):
        native[p:p+3] = bytes([0xc3])+s[name].to_bytes(2,"little")
    return stock,native


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out",type=Path,required=True)
    args = parser.parse_args()
    ticks = shutil.which("z88dk-ticks") or "D:/Projects/RetroPC/Specialist/MySoft/z88dk/bin/z88dk-ticks.exe"
    stock,native = images()
    report = []
    with tempfile.TemporaryDirectory() as tmp:
        tmp = Path(tmp)
        for size,count,entry,length in ((24,25,0x960,128),(16,45,0x16c1,48)):
            for facing in range(2 if size==24 else 1):
                for edge,masked,ink in ((False,False,0xa0),(False,True,0xa0),(True,True,0xa0),(True,True,0xc0)):
                    row = dict(width=size,facing=facing,edge=edge,masked=masked,ink=ink)
                    # После каждого вызова записать маску в непрерывный протокол.
                    # Он размещается в области уже не исполняемого кода комнаты.
                    # Программа стартует сразу с игровым стеком.
                    source = ["    org 08500h","    ld sp,08F00h"]
                    if facing:
                        source.append("    call 0159dh")
                    for frame in range(count):
                        for phase in range(4):
                            x=(0x74+frame%3*4 if edge else 0x20)+phase
                            y=0x50+(phase+frame)%8
                            source.extend((f"    ld a,{frame}",f"    ld de,{y*256+x}",
                                           f"    ld bc,{(y+1)*256+x-1}","    ld hl,083B0h",
                                           f"    call {entry}","    call save"))
                    source.extend(("    jp 08401h","save:","    ld de,083B0h","dst: ld hl,02000h",
                                   f"    ld b,{length}","copy: ld a,(de)","    ld (hl),a",
                                   "    inc hl","    inc de","    dec b","    jp nz,copy",
                                   "    ld (dst+1),hl","    ret"))
                    # Драйвер может занять больше 0800h. Используем свободный блок
                    # исходных таблиц комнат, оставляя под протокол 2000h–63FFh.
                    source[0]="    org 05300h"
                    (tmp/"p.asm").write_text("\n".join(source),"utf8")
                    subprocess.run([ROOT/"tasm/sjasmplus.exe","--i8080","--raw="+str(tmp/"p.bin"),tmp/"p.asm"],capture_output=True,check=True)
                    for name,m in (("original",stock.copy()),("direct",native.copy())):
                        m[0x8900:0x8a00]=bytes(int(f"{v:08b}"[::-1],2) for v in range(256))
                        m[0x1a5]=ink
                        m[0x8a00:0x8d00]=bytes(0 if masked and i%3==0 else 255 for i in range(768))
                        m[0x9000:0xc000]=bytes((i*17+i//256)%256 for i in range(0x3000))
                        probe=(tmp/"p.bin").read_bytes()
                        m[0x5300:0x5300+len(probe)]=probe
                        (tmp/"in.bin").write_bytes(m)
                        run=subprocess.run([ticks,"-m8080","-pc","5300","-end","8401","-counter","20000000",
                            "-output",str(tmp/"out.bin"),str(tmp/"in.bin")],capture_output=True,text=True,check=True)
                        out=(tmp/"out.bin").read_bytes()
                        result=(out[0x2000:0x2000+count*4*length],out[0x9000:0xc000],out[0x8021:0x8022])
                        if name=="original":
                            original=result
                        else:
                            for part,(a,b) in enumerate(zip(original,result)):
                                assert a==b,(row,part,next((i,x,y) for i,(x,y) in enumerate(zip(a,b)) if x!=y))
                            assert out[0x7d2d:0x7d30] == m[0x7d2d:0x7d30] == bytes.fromhex("32f8ff")
                            assert out[0xba9:0xc29]==m[0xba9:0xc29]
                        row[name]=int(run.stdout.split()[-1])
                    report.append(row)
    args.out.write_text(json.dumps(report,indent=2)+"\n","utf8")
    print(len(report),"сценариев, маски и экран совпали")


if __name__=="__main__":
    main()
