"""Проверить выбор движка при запуске MAIN и восстановление всех его плоскостей после RET."""
from pathlib import Path
import argparse
import sys
import runpy

ROOT = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(ROOT/'scripts/emu80'), str(ROOT/'scripts/games')]
from campaign_guest import Guest, symbols
from campaign_media import read_tree
from mcp_pool import lease

build = ROOT/'bin'
system = ROOT/'images/C-Flash-512k-MMX-System-Emu80.bin'
disk = ROOT/'images/H-Flash-2M-Games.bin'
artifacts = ROOT/'.local/font-policy'
font = symbols(build, 'FONT')
b = symbols(build, 'BIOS')
fmt = runpy.run_path(str(ROOT/'scripts/images/executable.py'))
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--port', type=int, choices=range(19782,19797), default=19794)
args = parser.parse_args()
artifacts.mkdir(parents=True,exist_ok=True)
media=system.read_bytes()
assert media.count(b'EDIT_MN COM')==1
system=artifacts/'policy-test.bin'
entries={}
files,_=read_tree(media,entries)
# Копия образа сохраняет длину и цепочку кластеров каждого файла. Имя EDTEST позволяет набрать команду обычными клавишами NC.
media=bytearray(media.replace(b'EDIT_MN COM',b'EDTEST  COM'))
for name,new,end in [('DOS/MKEXE.COM','FITTEST',0x7000),('DOS/CHKDSK.COM','ALLTEST',0x8b00)]:
    payload=bytes([0,0xc9])+files[name][34:]
    block=fmt['encode'](fmt['Image'](data=payload,load=0x2bad,entry=0x2bad,flags=4,bss=end-0x2bad-len(payload)),'com')
    at=media.index(entries[name])
    media[at:at+8]=new.encode().ljust(8,b' ')
    media[at+28:at+32]=len(block).to_bytes(4,'little')
    start=media.index(files[name][:48])
    media[start:start+34]=block[:34]
system.write_bytes(media)
with lease(port=args.port,system=system,disk=disk,artifact_root=artifacts) as slot:
    g=Guest(slot,slot.artifacts,build,'MAIN',{}, {})
    with g.keep_alive():
        assert g.shell(reset=True)
        runpy.run_path(str(Path(__file__).with_name("check-edram-files.py")))["keyboard_for_test"](g)
        def main_bytes(at, count):
            page = g.read(g.k['bankPage'], 1)[0]
            if page:
                g.write(0xfffc, bytes(1))
            try:
                return g.read(at, count)
            finally:
                if page:
                    g.write(0xfffd, bytes([page-1]))

        def engine():
            return main_bytes(b['io_vars.fontName'], 8).strip().upper()

        for width,small,medium in [(6,'Rotate','Packed'),(4,'Packed','Packed'),(8,'Rotate','Packed')]:
            g.line(f'C:/FONTS/FONT.COM {width}x8',f'width-{width}')
            g.points(font['fontExportReady'],font['error'])
            g.tap('enter')
            if g.regs()['pc']!=font['fontExportReady']:g.advance(15000)
            assert g.regs()['pc']==font['fontExportReady'],(width,g.regs())
            assert g.shell()
            size = {4:2048, 6:10240, 8:12288}[width]
            lower = b['LEGACY_APP_MEMORY_END'] - size
            before = main_bytes(lower,size), main_bytes(b['FONT_ADDR'],2048)
            for program,expect in [('FITTEST',medium),('ALLTEST',small)]:
                g.line('C:/DOS/'+program+'.COM',program)
                entry=0x2bad
                g.points(entry)
                g.tap('enter')
                if g.regs()['pc']!=entry:g.advance(15000)
                current=engine().decode()
                if width==4 and program=='FITTEST':expect='Fast'
                print(width,program,current,flush=True)
                assert g.regs()['pc']==entry and current==expect.upper(),g.regs()
                assert g.shell()
                assert engine()==b'FAST'
                assert before == (main_bytes(lower,size), main_bytes(b['FONT_ADDR'],2048)), (width, program)
        g.line('C:/DOS/RUN.COM C:/DOS/FITTEST.COM -MX','run-fit')
        entry = 0x2bad
        g.points(entry)
        g.tap('enter')
        if g.regs()['pc'] != entry:
            g.advance(15000)
        assert g.regs()['pc'] == entry and engine() == b'PACKED'
        assert g.shell() and engine() == b'FAST'
        g.line('C:/DOS/EDTEST.COM','policy')
        ed=symbols(build,'EDIT')
        entry=ed['openCommandLineFile']
        g.points(entry)
        g.tap('enter')
        if g.regs()['pc']!=entry:g.advance(15000)
        print('editor',hex(g.regs()['pc']),engine(),flush=True)
        assert g.regs()['pc']==entry and engine()==b'ROTATE'
        g.points()
        g.advance(1200)
        g.tap('f10')
        assert g.shell()
        print('return',engine(),flush=True)
        assert engine()==b'FAST'

        # Банковый EDIT запрашивает Fastest после печати баннера. При выходе
        # FILE_EXEC должен восстановить тот шрифт, с которым пришла оболочка.
        g.line('FONT 8x8/Rotate','before-editor')
        g.tap('enter')
        assert g.shell() and engine() == b'ROTATE'
        core=symbols(build,'EDITCORE')
        g.line('EDIT','banked-editor')
        g.points(core['editorStatusLoop'])
        g.tap('enter')
        if g.regs()['pc'] != core['editorStatusLoop']:
            assert g.advance(18000) == core['editorStatusLoop']
        assert engine() == b'FAST'
        g.points()
        g.advance(1200)
        g.tap('f10')
        assert g.shell() and engine() == b'ROTATE'
        print('EDIT Fastest после баннера, Rotate после выхода',flush=True)
