"""Холодный запуск из NC и самостоятельного RAMFOS, игровой ввод и файловая проба из MAIN."""
import argparse
import json
from pathlib import Path
import runpy
import subprocess
import sys
import tempfile

from campaign_guest import Bench, Guest, symbols
from campaign_media import DISK, ROOT, SYSTEM, read_tree, sha

sys.path[:0] = [str(ROOT/"scripts/emu80"), str(ROOT/"scripts/images")]
from executable import decode
from mcp_pool import lease

family = ROOT/"assets/games/families/exolon/builds"
play = runpy.run_path(str(Path(__file__).with_name("profile-exolon.py")))["play"]


def key(machine, name, action):
    machine.call("kbd_send", keys=[name], action=action)


def point(machine, pc):
    machine.call("bp_clear")
    machine.call("bp_set", addr=pc, type="exec")


def arrive(machine, pc, ms=12000):
    point(machine, pc)
    s = machine.call("emu_run_for", ms=ms)
    actual = s["registers"]["pc"]["dec"]
    if actual != pc:
        raise RuntimeError(f"Ожидался PC={pc:04X}, получен {actual:04X}")
    return s


def move(machine, out, result, music=0x7AAB):
    # Один и тот же вход меню и опрос игрока во всех редакциях.
    arrive(machine, music, 24000)
    machine.screenshot(out/"menu.png")
    key(machine, "1", "press")
    arrive(machine, 0x6F74, 18000)
    key(machine, "1", "release")
    before = machine.read(0x2090, 2)
    machine.screenshot(out/"before.png")
    key(machine, "right", "press")
    for _ in range(5):
        arrive(machine, 0x6F74)
    key(machine, "right", "release")
    after = machine.read(0x2090, 2)
    machine.screenshot(out/"after.png")
    result["xy"] = [before.hex(), after.hex()]
    assert before == bytes((16,112)) and after == bytes((21,112))


def next_room(machine, out, result):
    rooms = runpy.run_path(str(ROOT/"scripts/games/exolon-maps.py"))["zones"]()
    assert machine.read(0x1FFB,1) == b"\x00"
    arrive(machine, 0x5941)
    # После проверки ввода задаём состояние, оставляемое переходом 1FE5h.
    # Весь путь от 5941h через перестроение комнаты выполняет сам гость.
    changes = {0x208D: b"\x70", 0x208F: b"\x70", 0x2091: b"\x70", 0x1FFB: b"\x01\xff"}
    for address, value in changes.items():
        machine.write(address, value)
    arrive(machine, 0x59A2)
    zone = machine.regs()["af"] >> 8
    assert zone == 1
    arrive(machine, 0x59A5)
    expected = list(rooms)[zone]
    room_buffer = machine.regs()["hl"]
    assert machine.read(room_buffer,len(expected)) == expected
    arrive(machine, 0x6F74)
    machine.screenshot(out/"next-room.png")
    result["room_transition"] = dict(zone=zone, read_bytes=len(expected), buffer=room_buffer,
                                     data_sha256=sha(expected), injected={str(a):b.hex() for a,b in changes.items()})


def fill_explosion_queue(g, syms, *, after_turret=False):
    """Переполнить кольцо, выпустить шесть частиц и добавить вторую порцию."""
    area = 0x8500
    hold = area+32
    saved = g.read(area,36)
    regs = g.regs()
    ink = g.read(0x01a5,1)
    first = syms["EXPLOSION_FIRST"]
    state = syms["explosion_pending"]
    capacity = syms["EXPLOSION_CAPACITY"]
    pool = syms["EXPLOSION_POOL"]
    assert (capacity,pool) == (50,50)
    assert g.read(syms["EXPLOSION_POOL_END"],1) == b"\xff"
    if after_turret:
        # Убрать выпущенные в предыдущей пробе частицы штатным сбросом.
        reset = syms["explosion_reset"].to_bytes(2,"little")
        g.write(area,b"\xcd"+reset+b"\xc3"+hold.to_bytes(2,"little"))
        g.call("regs_set",pc=area)
        assert g.seek(hold)
    assert g.read(state,3) == bytes((0,first,first))
    def enqueue(count,x,y,color):
        # B заявок через настоящий вход 1DF1h. Для каждой следующей
        # меняются координата X (0..15) и цвет, чтобы проверить порядок.
        code = bytes((0x06,count,0x11,x,y,0x0e,color))
        loop = (area+len(code)).to_bytes(2,"little")
        code += bytes.fromhex("cdf11d7b3ce60f5f0c05c2")+loop
        code += b"\xc3"+hold.to_bytes(2,"little")
        g.write(area,code)
        g.call("regs_set",pc=area)
        assert g.seek(hold)
    enqueue(capacity+1,0,10,0)
    assert g.read(state,3) == bytes((capacity,first,first))
    assert g.read(syms["EXPLOSION_X"],capacity) == bytes(i%16 for i in range(capacity))
    assert g.read(syms["EXPLOSION_COLOR"],capacity) == bytes(range(capacity))
    g.call("regs_set",pc=syms["explosion_frame"])
    assert g.seek(0x7500)
    assert g.read(state,3) == bytes((capacity-2,first+2,first))
    g.call("regs_set",pc=syms["explosion_frame"])
    assert g.seek(0x7500)
    assert g.read(state,3) == bytes((capacity-8,first+8,first))
    live = g.read(0x06f6,6*6)
    for i in range(6):
        assert live[6*i:6*i+3] == bytes((1,4*i,80)) and live[6*i+5] == i
    enqueue(2,12,13,7)
    assert g.read(state,3) == bytes((capacity-6,first+8,first+2))
    assert g.read(syms["EXPLOSION_Y"],2) == bytes((13,13))
    # Заполненный пул сохраняет заявку. При одном свободном слоте
    # выпускается только следующий осколок, очередь сдвигается на один.
    active = g.read(0x06f6,6*pool)
    full = bytearray(active)
    full[::6] = bytes([1])*pool
    g.write(0x06f6,bytes(full))
    g.call("regs_set",pc=syms["explosion_frame"])
    assert g.seek(0x7500) and g.read(state,3) == bytes((capacity-6,first+8,first+2))
    g.write(0x06f6,b"\x00")
    g.call("regs_set",pc=syms["explosion_frame"])
    assert g.seek(0x7500) and g.read(state,3) == bytes((capacity-7,first+9,first+2))
    assert g.read(0x06f6,3) == bytes((1,32,80))
    g.write(0x06f6,active)
    # Второй вход идёт через участок разрушаемого вертикального объекта.
    g.call("regs_set",pc=0x4ac4,de=0x0a0c,bc=7)
    assert g.seek(0x4aca)
    assert g.read(state,3) == bytes((capacity-6,first+9,first+3))
    assert g.read(syms["EXPLOSION_X"]+2,1) == bytes((12,))
    assert g.read(syms["EXPLOSION_COLOR"]+2,1) == bytes((7,))
    g.write(area,saved)
    g.write(0x01a5,ink)
    g.call("regs_set",**{k:regs[k] for k in ("pc","sp","af","bc","de","hl")})
    return dict(capacity=capacity, dropped=1, emitted=[2,6], full_pool_emitted=0,
                freed_slot_emitted=1, wrapped=True)


def check_room_queue(g, out, result, syms, *, after_turret=False):
    result["full_explosion_queue"] = fill_explosion_queue(g,syms,after_turret=after_turret)
    next_room(g, out, result)
    first = syms["EXPLOSION_FIRST"]
    assert g.read(syms["explosion_pending"],4) == bytes((0,first,first,0))
    assert g.read(syms["EXPLOSION_POOL_END"],1) == b"\xff"
    result["room_transition"]["cleared_explosion_queue"] = True


def mxos(out, disk, file, profile, result, stem=None, *, hidden=False, short_grant=False):
    files = {k.upper(): v for k,v in read_tree(disk.read_bytes())[0].items()}
    name = "EXOLON/"+file
    packed = files[name]
    kind = Path(name).suffix[1:].lower()
    image = decode(packed, kind)
    if stem and image.data != (ROOT/"bin"/(stem+".i80")).read_bytes():
        raise RuntimeError(f"{name} на выбранном H: отличается от сборки {stem}")
    result["payload_sha256"] = sha(image.data)
    record = dict(entry=image.entry, load=image.load, payload_bytes=len(image.data), payload_sha256=sha(image.data))
    system = {k.upper():v for k,v in read_tree(SYSTEM.read_bytes())[0].items()}
    control = "EXOLON/EXRF.BAT"
    with lease(size=8, disk=disk, system=SYSTEM, artifact_root=out/"slots", hidden=hidden) as slot:
        g = Guest(slot, out, ROOT/"bin", profile, system, result)
        music_entry = 0x7AAB
        if profile == "NATIVE":
            assert g.shell(reset=True)
            result["command"] = "H:/"+name
            g.line(result["command"], "command")
            g.points(image.entry)
            g.tap("enter")
            matches = lambda: g.read(image.load,len(image.data)) == image.data
            if not (g.regs()["pc"] == image.entry and matches()):
                if g.loader_stop({image.entry:matches}, 12000) != image.entry:
                    g.frame("load-failed")
                    raise RuntimeError("DOS не загрузила нативный EXE")
            result["entry"] = True
            g.snapshot_mx_vectors()
            syms = symbols(ROOT/"bin", stem)
            music_entry = syms.get("music_loop",music_entry)
            arrive(g,syms["native_grant"])
            grant = g.regs()
            assert grant["hl"] == 0xC000 and grant["de"] >= 0x3000
            if short_grant:
                g.call("regs_set",de=0x3000)
            received = g.regs()["de"]
            result["boot_grant"] = dict(base=grant["hl"],bios_size=grant["de"],tested_size=received)
        else:
            command = "H:/"+control if profile == "RF" else "run H:/"+name+" -"+profile.lower()
            g.launch(dict(route=dict(kind=kind), record=record), packed, command=command)
        if file == "EXMXPIT.EXE":
            stem_mx = "Exolon-mx-optimized"
            assert image.data == (ROOT/"bin"/(stem_mx+".i80")).read_bytes()
            play(g, True, capture=False, frames=81)
            check_room_queue(g, out, result, symbols(ROOT/"bin", stem_mx), after_turret=True)
        else:
            move(g, out, result, music_entry)
        if stem:
            raw = runpy.run_path(str(ROOT/"scripts/games/exolon-maps.py"))["unpack"]()
            tables = (ROOT/"bin/exolon-hero.bin").read_bytes()
            assert b"".join(g.read(syms["MED_PLANES"]+256*i,224) for i in range(12)) == tables[:2688]
            assert g.read(syms["MED_ROWS"],720) == tables[2688:3408]
            assert g.read(syms["HERO_ROWS"],800) == tables[3408:4208]
            hook = g.read(0x0967,3)
            if received >= 0x3FC0:
                assert hook == b"\xc3"+syms["native_hero"].to_bytes(2,"little")
                actual = g.read(syms["HERO_FIRST"],236)+b"".join(g.read(syms["HERO_REST"]+256*i,236) for i in range(14))
                assert actual == tables[4208:]
            else:
                assert hook == raw[0x0967:0x096a]
            assert g.read(syms["REVERSE_BITS"],256) == bytes(int(f"{x:08b}"[::-1],2) for x in range(256))
            result["phase_cache"] = dict(medium_frames=45,hero_frames=25,phases=4)
            result["boot_grant"]["hero_cache"] = received >= 0x3FC0
            particles = g.read(syms["particle_test"],0x9000-syms["particle_test"])
            check_room_queue(g, out, result, syms)
            assert g.read(syms["particle_test"],len(particles)) == particles
            g.call("kbd_send", keys=["1","2"], action="press")
            assert g.seek(syms["native_reboot"])
            g.call("kbd_reset")
            assert g.seek(0) and g.read(0,3) == SYSTEM.read_bytes()[:3]

        g.recovery(files[control], check_path="H:/"+control)
        if stem:
            assert result["recovery"] == "game_exit"
        assert result["control_file"]
        assert all(not row["differences"] for phase in ("recovered","dos_after")
                   for row in result["integrity"][phase])


def ramfos(out, probe, result, *, hidden=False):
    rom = ROOT/"images/RAMFOS-system.bin"
    seed = (ROOT/"images/RAMFOS-games.ramdisk").read_bytes()
    manifest = json.loads((ROOT/"images/RAMFOS-games.json").read_text("utf-8"))
    assert sha(seed) == manifest["ram_sha256"] and sha(rom.read_bytes()) == manifest["system_sha256"]
    assert not any(seed[-65536:])
    if probe:
        prefix = ROOT/"bin/Exolon-rftest"
        subprocess.run([ROOT/"tasm/sjasmplus.exe", "--i8080", "--raw="+str(prefix)+".i80",
                        "--sym="+str(prefix)+".sym", (ROOT/"source-apps/exolon/check-ramfos.asm").as_posix()], check=True)
        body = prefix.with_suffix(".i80").read_bytes()
        addr, name = 0x6000, "XFSTEST"
    else:
        body = decode((family/"Exolon-ramfos-optimized.rks").read_bytes(), "rks").data
        addr, name = 0, "EXOLON"
    record = runpy.run_path(str(ROOT/"scripts/images/build-ramfos.py"))["record"]
    private = record(name, "EXE", addr, body, 0).ljust(65536,b"\0")+seed[:-65536]
    result.update(rom_sha256=manifest["system_sha256"], original_disk=sha(seed),
                  private_disk=sha(private), payload_sha256=sha(body))
    with lease(size=8, artifact_root=out/"slots", hidden=hidden) as slot, tempfile.TemporaryDirectory() as temp:
        data = Path(temp)
        (data/"system.bin").write_bytes(rom.read_bytes())
        (data/"ram.bin").write_bytes(private)
        (data/"rom-disk.bin").write_bytes(bytes(65536))
        conf = (ROOT/"scripts/emu80/specialist-mx2.conf").read_text("utf-8")
        conf = conf.replace("specialist-os/", data.as_posix()+"/")
        platform = slot.runtime/"specmx"
        platform.mkdir(exist_ok=True)
        (platform/"spmx.conf").write_text("define MX2_MODELS\n"+conf+
            f'\nramDisk.fileName = "{(data/"ram.bin").as_posix()}"\n'
            'pitSoundSource.muted = yes\ntapeMonitor.muted = yes\nkbdLayout.layout = smart\n', encoding="utf-8")
        g = Bench(slot.url)
        g.call("debug_break")
        assert g.call("switch_platform", platform="spmx")["current"] == "spmx" and slot.verify_owner()
        g.call("debug_break")
        g.call("emu_speed", factor=32)
        g.call("emu_reset")
        arrive(g, 0xFA06)
        g.screenshot(out/"panel.png")
        # Панель открывается на строке свободного места, Up выбирает единственный EXE.
        g.call("bp_clear")
        g.call("emu_run_for", ms=200)
        g.tap("up")
        g.call("emu_run_for", ms=300)
        point(g, addr)
        key(g, "enter", "press")
        for _ in range(10):
            state = g.call("emu_run_for", ms=6000)
            if state["registers"]["pc"]["dec"] == addr and g.read(addr,len(body)) == body:
                break
        else:
            g.screenshot(out/"error.png")
            raise RuntimeError(f"Панель RAMFOS не запустила {name}, PC={state['registers']['pc']['hex']}")
        key(g, "enter", "release")
        result["entry"] = True
        if probe:
            s = symbols(ROOT/"bin", "Exolon-rftest")
            for label in ("saved","found","refound","loaded","done"):
                state = arrive(g, s[label])
                result[label] = dict(flags=state["flags"], header=g.read(0xD252,30).hex())
            expected = body[s["source_bytes"]-addr:s["source_end"]-addr]
            assert g.read(0x7000,len(expected)) == expected
            assert int.from_bytes(bytes.fromhex(result["refound"]["header"])[24:26],"little") == 0x6800
            result["compared_bytes"] = len(expected)
        else:
            move(g, out, result)
        g.call("bp_clear")
        g.call("emu_reset")
        arrive(g, 0xFA06)
        result["reset_panel"] = True


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("-hidden","--hidden", action="store_true", help="Запустить Qt без экранного окна")
    parser.add_argument("--disk", type=Path, default=DISK)
    parser.add_argument("cases", nargs="*", default=["reference","mx","native","rf","bw","8color","ramfos","files"])
    args = parser.parse_args()
    files = {"reference":("EXMXREF.EXE","MX"), "mx":("EXMXPIT.EXE","MX"), "rf":("EXMXPIT.EXE","RF"),
             "native":("EXMXOS2.EXE","NATIVE"), "native-12k":("EXMXOS2.EXE","NATIVE"), "native-soft":("EXMXOS2.EXE","NATIVE"),
             "bw":("EXSTDBW.RKS","STD"), "8color":("EXSTD8.RKS","STD")}
    failed = False
    for name in args.cases:
        out = args.out.resolve()/name
        out.mkdir(parents=True, exist_ok=False)
        result = {}
        try:
            if name in files:
                stem = {"native":"Exolon-mxos2-optimized", "native-12k":"Exolon-mxos2-optimized", "native-soft":"Exolon-mxos2-optimized-soft"}.get(name)
                mxos(out, args.disk, *files[name], result, stem, hidden=args.hidden, short_grant=name=="native-12k")
            elif name in ("ramfos","files"):
                ramfos(out, name == "files", result, hidden=args.hidden)
            else:
                raise ValueError(name)
        except Exception as error:
            result["error"] = repr(error)
            failed = True
        (out/"result.json").write_text(json.dumps(result, ensure_ascii=False, indent=2)+"\n", encoding="utf-8")
        print(name, result.get("error","OK"), flush=True)
    return int(failed)


if __name__ == "__main__":
    sys.exit(main())
