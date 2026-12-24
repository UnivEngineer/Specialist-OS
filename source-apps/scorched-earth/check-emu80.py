"""Игровой цикл одного EXE в трёх средах через клавиатуру NC на частных носителях Emu80."""
from pathlib import Path
import array
import math
import wave
import os
import runpy
import shutil
import sys
import tempfile
from PIL import Image
from build import DIST, ICONS, EXE, TAPE
from scene_reference import scene_bits, sky_tile, sky_address

ROOT = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(ROOT / "scripts/emu80"), str(ROOT / "scripts/games")]
from campaign_guest import Guest, symbols
from campaign_media import DISK, SYSTEM, read_tree
from mcp_pool import INSTALL, WorkerMachine, lease

OUT = ROOT / "bin/scorched-earth/emu80"
HUD = 44


def original_monitor():
    """Запустить то же тело STD через штатный загрузчик ленты оригинального Монитора-2."""
    fmt = runpy.run_path(str(ROOT / "scripts/images/executable.py"))
    body = fmt["decode"]((DIST / EXE).read_bytes(), "exe")
    tape = DIST / TAPE
    layout = symbols(OUT.parent, "sc-earth")
    native = runpy.run_path(str(ROOT / "scripts/games/check-monitor-pilot.py"))["Native"]
    out = OUT / "monitor2-rom"
    out.mkdir(parents=True, exist_ok=True)
    with lease(size=8, artifact_root=OUT / "slots") as slot:
        template = Path(os.environ.get("SPECIALIST_EMU80_POOL_TEMPLATE", INSTALL / "pool-template")) / "spec"
        platform = slot.runtime / "spec"
        platform.mkdir(exist_ok=True)
        for name in ("spec_m2.rom", "spec.html"):
            shutil.copyfile(template / name, platform / name)
        config = platform / "spec.conf"
        previous = config.read_bytes() if config.exists() else None
        try:
            config.write_text((template / "spec.conf").read_text("utf-8-sig")
                              + "\nbeepSoundSource.muted = yes\ntapeSoundSource.muted = yes\n"
                              + "kbdLayout.layout = smart\n", encoding="utf-8")
            g = native(slot, out, {})
            g.call("debug_break")
            assert g.call("switch_platform", platform="spec")["current"] == "spec" and slot.verify_owner()
            g.call("debug_break")
            g.call("emu_speed", factor=32)
            g.call("emu_reset")
            g.advance(1500)
            g.key("f1")
            g.key("enter")
            result = g.call("emu_load", file=tape.as_posix(), autorun=True, break_after_load=True)
            assert result["loaded"] and g.regs()["pc"] == body.entry
            assert g.read(body.load, len(body.data)) == body.data
            assert g.seek(layout["titlePoll"])
            g.points()
            g.key("space")
            assert g.seek(layout["controls"])
            g.points()
            g.advance(180)
            g.frame("terrain")
            with Image.open(out / "terrain.png") as screen:
                palette = {color for _, color in screen.convert("RGB").getcolors()}
            assert (0, 0, 0) in palette and len(palette) >= 4, palette
            write = layout["shotSound.write"]
            assert g.read(write, 3) == bytes.fromhex("32 e3 ff")
            g.points(write)
            g.key("space", settle=0)
            assert g.seek(write) and g.regs()["af"] >> 8 in (10, 11)
            first = g.regs()["af"] >> 8
            g.call("debug_step", mode="into")
            assert g.seek(write, check=lambda: g.regs()["af"] >> 8 == (first ^ 1))
            assert g.seek(layout["ringEffect"])
            assert g.seek(layout["fallStep"])
            assert g.seek(layout["controls"])
            g.points()
            g.frame("after")
            g.key("esc",settle=500)
            g.key("up")
            g.points(0xC800)
            g.key("space", settle=0)
            assert g.regs()["pc"] == 0xC800 or g.seek(0xC800)
            print("STD ROM: tape, shot, PC5 toggles, settle, Esc OK", flush=True)
        finally:
            if previous is None:
                config.unlink(missing_ok=True)
            else:
                config.write_bytes(previous)


def original_ramfos(directory):
    """Штатный RAMFOS запускает содержимое самостоятельного RKS с RAM-диска."""
    rf = runpy.run_path(str(ROOT / "scripts/games/check-rf-ramfos.py"))
    fmt = runpy.run_path(str(ROOT / "scripts/images/executable.py"))
    tape = DIST / TAPE
    image = fmt["decode"](tape.read_bytes(), "rks")
    header, _ = rf["select_transport"]({"load": image.load, "entry": image.entry,
                                        "payload_sha256": rf["sha"](image.data)}, [], image.data)
    disk = directory / "scorch.ramdisk"
    disk.write_bytes((header + image.data + bytes((0, 0, 8))).ljust(8*65536, b"\0"))
    template = Path(os.environ.get("SPECIALIST_EMU80_POOL_TEMPLATE", INSTALL / "pool-template"))
    out = OUT / "ramfos-rom"
    out.mkdir(exist_ok=True, parents=True)
    layout = symbols(OUT.parent, "sc-earth")
    with lease(size=8, artifact_root=OUT / "slots") as slot:
        rf["prepare_platform"](slot, template / "specmx", f'ramDisk.fileName = "{disk.as_posix()}"')
        machine = rf["switch_to_native"](slot)
        machine.call("emu_reset")
        machine.call("emu_run_for", ms=1000)
        rf["list_name"](machine, header)
        assert rf["launch"](machine, {}, image.data, image.load) == "entry_and_payload_verified"
        native = runpy.run_path(str(ROOT / "scripts/games/check-monitor-pilot.py"))["Native"]
        g = native(slot, out, {})
        assert g.seek(layout["titlePoll"])
        g.points()
        g.key("space")
        assert g.seek(layout["controls"])
        g.points()
        g.advance(200)
        g.frame("terrain")
        g.points(layout["fire"])
        g.key("space", settle=0)
        assert g.regs()["pc"] == layout["fire"] or g.seek(layout["fire"])
        assert g.seek(layout["controls"], ms=20000)
        g.points()
        g.advance(180)
        g.key("esc",settle=500)
        g.key("up")
        g.points(0xF800)
        g.key("space", settle=0)
        assert g.regs()["pc"] == 0xF800 or g.seek(0xF800)
        print("RAMFOS ROM: RKS payload via native RAM disk, shot and Esc OK", flush=True)


def run(profile, machine, fixture):
    out = OUT / profile
    out.mkdir(parents=True, exist_ok=True)
    layout = symbols(OUT.parent, "palette8" if profile == "std" else "sc-earth")
    filename = EXE + {"mx":"", "ramfos":" -RF", "std":" -STD"}[profile]
    slot = machine.start(disk=DISK, system=SYSTEM, floppy=ROOT / "images/A-Floppy-720k-Programs.img")
    g = Guest(slot, out, ROOT / "bin", "MX", fixture, {})
    with g.keep_alive():
        play(g, out, layout, profile, filename)


def play(g, out, layout, profile, filename):
    assert g.shell(reset=True), "NC"
    runpy.run_path(str(ROOT / "scripts/emu80/check-edram-files.py"))["keyboard_for_test"](g)
    def launch_to_title(fixed=False):
        g.line(f"RUN H:/Scorch/{filename}", "command")
        g.points(layout["start"])
        g.key("enter", settle=0)
        code = (OUT.parent / "sc-earth.i80").read_bytes()
        assert (g.regs()["pc"] == layout["start"] and g.read(layout["APP_ORIGIN"], 24) == code[:24] or
                g.seek(layout["start"], check=lambda: g.read(layout["APP_ORIGIN"], 24) == code[:24])), ("start", g.regs())
        if fixed:
            # Для контрольного выстрела задаём карту перед рисованием заставки.
            assert g.seek(layout["terrainNew"])
            g.write(layout["seed"], (5359).to_bytes(2, "little"))
            for name in ("weather", "sceneTheme"):
                g.write(layout[name], bytes([255]))
        assert g.seek(layout["titlePoll"]), ("title", g.regs())

    launch_to_title(fixed=True)
    wind_seed = g.read(layout["seed"],2)
    title_mask = g.read(layout["terrainMask"],12288)
    g.points()
    print(profile,"8bit/MX/PIT/owned",*[g.read(layout[n],1)[0] for n in ("colors8","hardwareMX","gamePitActive","gamePitOwned")],flush=True)
    assert g.read(layout["colors8"],1)[0] == (profile == "std")
    assert g.read(layout["gamePitOwned"],1)[0] == (profile == "mx")
    title_image = g.read(0x9000, 12288)
    g.advance(12000)
    assert g.read(0x9000, 12288) == title_image, "title landscape changed while idle"
    g.frame("title")
    for key in ("esc", "clear"):
        g.key(key)
        assert title_image == g.read(0x9000,12288)
    g.key("down")
    g.key("enter",settle=400)
    g.frame("help")
    assert g.read(layout["menuWidth"],1) == bytes([32])
    g.key("esc",settle=1400)
    g.key("up")
    assert title_image == g.read(0x9000,12288)
    # Возвращаем состояние ГПСЧ перед выбором ветра, независимо от времени в меню.
    assert g.seek(layout["titlePoll"]), ("title input",g.regs())
    g.points(layout["firstRound"])
    g.key("space", settle=0)
    assert g.regs()["pc"] == layout["firstRound"] or g.seek(layout["firstRound"])
    g.write(layout["seed"],wind_seed)
    start_ticks = g.call("cpu_state")["cpu_ticks"]
    assert g.seek(layout["placeBoth"])
    assert title_mask == g.read(layout["terrainMask"],12288)
    g.frame("before-pads")
    g.points()
    assert g.seek(layout["controls"]), ("terrain", g.regs())
    print(profile,"Start to controls",g.call("cpu_state")["cpu_ticks"]-start_ticks,"T",flush=True)
    g.points()
    g.advance(150)
    assert g.read(layout["gamePitActive"], 1)[0] == (profile != "std"), "timer"
    def value(name):
        return g.read(layout[name], 1)[0]

    font_data = (ROOT / "assets/system-rom/fonts/6x8-KOI8.pf").read_bytes()
    def text_at(col, y, label):
        for offset, char in enumerate(label):
            font = ICONS[ord(char)-127] if ord(char)>=127 else bytes(v*2 for v in font_data[8*ord(char):8*ord(char)+8])
            if ord(char) in (1, 2):
                font = bytes.fromhex(("00 38 46 41 41 46 38 00","00 1c 62 82 82 62 1c 00")[ord(char)-1])
            inverse = 255 if y < HUD and not (y == 36 and col in (7, 23)) and profile == "std" and value("weather") == 3 else 0
            glyph = bytes(v ^ inverse for v in font)
            assert g.read(0x9000 + (col+offset)*256 + y, 8) == glyph, (profile, col, y, label)

    def item_at(col, y, label, index=None):
        slot = int(label[0]) if index is None else index
        gap = " " if col == 7 else ""
        text_at(col, y, label[0]+gap+chr(127+slot)+gap+label[2:])

    def turn(number, angle, power):
        assert (value("playerNumber"), value("angleIndex"), value("powerPct")) == (number, angle, power)
        assert (value("tankPage") < 0xA8) == (number == 1)
        for i, col in enumerate((0, 40), 1):
            text_at(col, 0, f"PLAYER {i}")
            label = chr(1)+chr(2)+" Shell"
            text_at(0 if i==1 else 35,9,label.ljust(13) if i==1 else label.rjust(13))
            cash = g.read(layout[("cashOne", "cashTwo")[i-1]], 2)
            text_at(10 if i==1 else 33,0,("$"+str(int.from_bytes(cash,'little'))).rjust(5))
            text_at(0 if i==1 else 45,18,"100")
            x = 0 if i==1 else 34
            text_at(x,27,f"Elevation: {90-abs(angle-18)*5:3}" if i==number else " "*14)
            text_at(x,36,f"Power:     {power:3}" if i==number else " "*14)

    def capture(phase, ms):
        pc = g.sample_audio(phase, ms)
        assert g.result["audio"][phase]["varied"], (profile, phase, "silent")
        if phase in ("power-up", "power-down", "reflect", "nuke-alarm", "shot", "parachute-open", "parachute-impact"):
            with wave.open(str(out / (phase + ".wav")), "rb") as wav:
                rate = wav.getframerate()
                samples = array.array("h", wav.readframes(wav.getnframes()))
            middle = (max(samples) + min(samples)) / 2
            edges = [i for i in range(1, len(samples)) if samples[i-1] < middle <= samples[i]]
            assert len(edges) >= 18, (profile, phase, len(edges))
            if phase in ("parachute-open", "parachute-impact"):
                return pc
            if phase == "nuke-alarm":
                # Разделяем три подъёма со спадом по длинным паузам.
                times = [i*1000/rate for i in edges]
                parts = [[]]
                for t in times:
                    if parts[-1] and t-parts[-1][-1] > 45:
                        parts.append([])
                    parts[-1].append(t)
                assert len(parts) == 3, (profile,[(p[0],p[-1]) for p in parts])
                for i, part in enumerate(parts):
                    assert 480 < part[-1]-part[0] < 545, (profile,i,part[0],part[-1])
                    if i:
                        assert 75 < part[0]-parts[i-1][-1] < 135, (profile,i,part[0])
                    # Частота в начале, на разгоне, на вершине и при спаде.
                    for offset,low,high in ((0,280,395),(135,445,565),(282,550,630),(377,365,520),(452,265,388)):
                        w = [t for t in part if offset <= t-part[0] < offset+50]
                        assert len(w)>8, (profile,i,offset,w)
                        hz = 1000*(len(w)-1)/(w[-1]-w[0])
                        assert low < hz < high, (profile,i,offset,hz)
                return pc
            if phase == "shot":
                periods = [b-a for a, b in zip(edges, edges[1:])]
                assert len(set(periods)) >= 15 and max(periods) > 3*min(periods), (profile, periods)
                return pc
            assert ((edges[-1] - edges[-5]) < (edges[4] - edges[0])) == (phase == "power-up")
        return pc

    def menu_sound(key, entry, phase):
        g.points(layout[entry])
        g.key(key,settle=0)
        assert g.regs()["pc"] == layout[entry] or g.seek(layout[entry])
        g.points()
        capture(phase, 65)

    def choose_digit(digit):
        if digit == 0:
            g.points(layout["nukeAlarm"])
            g.key("0",settle=0)
            assert g.regs()["pc"] == layout["nukeAlarm"] or g.seek(layout["nukeAlarm"])
            g.points()
            capture("nuke-alarm",1900)
            g.advance(320)
        else:
            g.key(str(digit),settle=320)
        assert value("weaponIndex") == digit, (profile,digit,value("weaponIndex"),g.regs()["pc"],value("lastKey"))

    def player_frame(label):
        if g.regs()["pc"] != layout["controls"]:
            assert g.seek(layout["controls"])
        particles = g.read(layout["flakes"], 8*value("flakeCount"))
        particle_bytes = {int.from_bytes(particles[i+5:i+7], "little")-0x9000
                          for i in range(0,len(particles),8) if particles[i+6]}
        g.points()
        g.frame(label)
        with Image.open(out / (label + ".png")) as screen:
            rgb = screen.convert("RGB")
        x = (value("tankPage") - 0x90) * 8
        hull = rgb.getpixel((x+3, value("tankY") + 2))
        other = g.read(layout["otherTank"], 2)
        second_hull = rgb.getpixel(((other[0] - 0x90) * 8+3, other[1] + 2))
        muzzle = int.from_bytes(g.read(layout["muzzleX"], 2), "little"), value("muzzleY")
        field = g.read(0x9000, 12288)
        geometry = g.read(layout["terrainMask"], 12288)
        assert sum(1 for i, b in enumerate(field) if HUD <= i%256 < 88 and b and not geometry[i]) > 12
        assert sum(1 for i,b in enumerate(field) if geometry[i] == b == 255) > 400
        # Проверяем на снимке реальные цвета нулей и единиц одного экранного байта.
        origin = layout["APP_ORIGIN"]
        scene = bytes(origin) + g.read(origin, layout["workEnd"]-origin)
        inks = g.read(layout["tileInks"], 256)
        def ink_rgb(index):
            if profile == "std":
                return tuple(0 if index & bit else 192 for bit in (128, 64, 16))
            if index == 8:
                return (128, 128, 128)
            level = 255 if index & 8 else 192
            return tuple(level if index & bit else 0 for bit in (4, 2, 1))

        value_surface = value("surfaceInk") | value("skyInk")
        samples = 0
        for col in range(0, 48, 3):
            if min(abs(col-x//8), abs(col-(other[0]-0x90))) <= 1:
                continue
            for y in range(HUD, 256, 3):
                at = col*256+y
                if at in particle_bytes:
                    continue
                tile = sky_tile(scene, layout, col, y)
                if y >= layout["MASK_TOP"] and geometry[at]:
                    assert field[at] == geometry[at], (profile,col,y,field[at],geometry[at])
                    fg = value_surface
                elif tile:
                    fg = inks[tile]
                else:
                    continue
                bg = (0, 0, 0) if profile == "std" else ink_rgb(fg & 15)
                fg = ink_rgb(fg if profile == "std" else fg >> 4)
                bits = field[at]
                if bits == 0:
                    continue
                for bit, expected in ((bits, fg), (255^bits, bg)):
                    if not bit:
                        continue
                    px = 8*col+8-bit.bit_length()
                    assert rgb.getpixel((px, y)) == expected, (profile, px, y, tile, expected)
                samples += 1
        assert samples > 50
        mx, my = muzzle
        col = mx//8
        pos = col*256+my
        mask = geometry[pos]
        if mask == 0:
            assert rgb.getpixel(muzzle) == hull, (profile, muzzle)
        else:
            under = scene_bits(scene, layout, col, my, mask)
            assert bool((field[pos] ^ under) & (128 >> (mx%8))) == (not bool(mask & (128 >> (mx%8)))), (profile, muzzle)
        g.frame(f"landscape-{value('weather')}-{value('sceneTheme')}")
        for i in (1, 2):
            inverse = profile == "std" and value("weather") == 3
            color = hull if i == value("playerNumber") and not inverse else (192, 192, 192)
            for col,y,width in ((0 if i==1 else 40,0,8),(0 if i==1 else 35,9,13),(0 if i==1 else 45,18,3)):
                colors = {c for _, c in rgb.crop((8*col, y, 8*(col+width), y+8)).getcolors()}
                assert color in colors and len(colors) == 2, (profile, i, y, colors)
        col = 0 if value("playerNumber")==1 else 34
        for y in (27,36):
            assert ((192, 192, 192) if inverse else hull) in {c for _, c in rgb.crop((8*col, y, 8*(col+14), y+8)).getcolors()}
        assert hull != second_hull
        ink = value("playerOneInk" if value("playerNumber") == 1 else "playerTwoInk")
        assert hull == ink_rgb(ink if profile == "std" else ink >> 4)

    def setting(key, var, change, effect=None):
        old = g.read(layout[var], 1)[0]
        if effect:
            entry, phase = effect
            g.points(layout[entry])
            g.key(key, settle=0)
            assert g.regs()["pc"] == layout[entry] or g.seek(layout[entry])
            g.points()
            capture(phase, 65)
            g.advance(160)
        else:
            g.key(key)
        new = g.read(layout[var], 1)[0]
        assert new == old + change, (key, old, new)
    turn(1, 27, 60)
    assert value("hintVisible") == 0
    g.points(layout["rejectSound"])
    g.key("2",settle=0)
    assert g.regs()["pc"] == layout["rejectSound"] or g.seek(layout["rejectSound"])
    g.points()
    capture("reject", 155)
    assert value("weaponIndex") == 1
    g.advance(160)
    menu_sound("enter","windowOpenSound","window-open")
    g.advance(900)
    text_at(7, 36, "Player 1     $0 Price   Pack  Own")
    for i, name in enumerate(("1 Shell","2 Heavy","3 Scatter","4 Napalm","5 Cluster","6 Roller","7 Laser","8 MLRS","9 Chute Bomb","0 Nuke")):
        item_at(7, 50+11*i, name)
    for col in (33,38):
        assert g.read(0x9000+col*256+50,8) == bytes.fromhex("00 38 46 41 41 46 38 00")
        assert g.read(0x9000+(col+1)*256+50,8) == bytes.fromhex("00 1c 62 82 82 62 1c 00")
    item_at(7, 193, "  Computer     $500      1",13)
    text_at(7, 207, "Enter/Space buy or equip Esc back")
    text_at(6, 50, ">")
    g.frame("shop")
    with Image.open(out / "shop.png") as screen:
        rgb = screen.convert("RGB")
        grey = (192,192,192)
        for y in (61,72,193):
            colors = {color for _,color in rgb.crop((56,y,320,y+8)).getcolors()}
            assert grey in colors, (profile,y,colors)
    assert value("item") == 1
    menu_sound("esc","windowCloseSound","window-close")
    assert g.seek(layout["controls"])
    g.points()
    g.advance(160)
    g.key("esc",settle=500)
    g.frame("pause")
    for i, label in enumerate((">Return"," Inventory"," Shop"," Help"," Exit")):
        text_at(18,100+12*i,label)
    menu_sound("down","cursorSound","menu-cursor")
    g.advance(160)
    g.key("enter",settle=800)
    assert value("packMode") == 1
    g.key("clear",settle=0)
    assert g.seek(layout["titlePoll"])
    g.points()
    g.advance(160)
    text_at(18,100,">Return")
    g.key("esc",settle=900)
    assert g.seek(layout["controls"])
    g.points()
    g.advance(200)
    g.key("clear",settle=600)
    text_at(18,100,">Return")
    g.key("down")
    g.key("down")
    g.key("space",settle=800)
    assert not value("packMode")
    menu_sound("2","cursorSound","shop-cursor")
    g.advance(900)
    text_at(6, 61, ">")
    g.key("space")
    assert value("stockOne") == 0 and not g.read(layout["stockOne"]+2,1)[0]
    g.write(layout["cashOne"],(100).to_bytes(2,"little"))
    g.points(layout["boltSound"])
    g.key("space",settle=0)
    assert g.regs()["pc"] == layout["boltSound"] or g.seek(layout["boltSound"])
    g.points()
    capture("bolt",75)
    assert g.seek(layout["shopSelected.wait"],ms=60000)
    g.points()
    g.advance(160)
    item_at(7,61,"2 Heavy")
    text_at(33,61," 5")
    text_at(37,61,"  5")
    g.key("esc",settle=0)
    assert g.seek(layout["titlePoll"])
    g.points()
    g.advance(160)
    g.key("esc",settle=0)
    assert g.seek(layout["controls"],ms=60000)
    g.points()
    g.advance(160)
    assert value("weaponIndex") == 2
    assert g.read(layout["stockOne"]+2,1)[0] == 5 and value("cashOne") == 0
    g.write(layout["cashOne"],(500).to_bytes(2,"little"))
    g.key("enter")
    g.advance(1000)
    text_at(7, 36, "Player 1   $500")
    for key in ("up","up"):
        g.key(key)
        g.advance(180)
    assert value("item") == 13
    g.points(layout["boltSound"])
    g.key("enter",settle=0)
    assert g.regs()["pc"] == layout["boltSound"] or g.seek(layout["boltSound"])
    g.points()
    capture("equipment",75)
    g.advance(1000)
    assert value("computer") == 1
    text_at(7, 36, "Player 1     $0")
    g.key("esc")
    assert g.seek(layout["controls"],ms=60000)
    assert value("preview") > 1
    g.frame("computer")
    g.points()
    g.advance(160)
    g.key("i")
    g.advance(900)
    g.frame("inventory")
    text_at(23,36,"Inventory     Own")
    item_at(7,50,"1 Shell")
    item_at(7,61,"2 Heavy")
    item_at(7,72,"  Computer",13)
    g.key("down")
    g.advance(180)
    assert value("item") == 1
    g.key("space",settle=0)
    assert g.seek(layout["shopSelected.wait"]) and value("weaponIndex") == 1
    g.points()
    g.advance(300)
    item_at(7,50,"1 Shell")
    g.key("esc",settle=0)
    assert g.seek(layout["controls"]) and value("weaponIndex") == 1
    g.points()
    g.advance(160)
    g.key("2")
    assert g.seek(layout["controls"],check=lambda: value("weaponIndex") == 2 and value("preview") > 1)
    g.points()
    g.advance(180)
    g.points(layout["showPath.frame"])
    g.key("right",settle=0)
    assert g.regs()["pc"] == layout["showPath.frame"] or g.seek(layout["showPath.frame"])
    size = 8*value("flakeCount")
    before = g.read(layout["flakes"],size)
    assert size and g.seek(layout["showPath.loop"])
    assert g.read(layout["flakes"],size) != before
    assert g.seek(layout["controls"],ms=60000)
    assert value("angleIndex") == 28 and value("preview") > 1
    g.points()
    g.advance(160)
    g.write(layout["computer"],b"\0")
    g.key("left")
    g.advance(1000)
    assert not value("preview")
    for name in ("stockOne","stockTwo"):
        g.write(layout[name],bytes([255])*10)
    for expected in (3,4):
        g.key("tab",settle=320)
        assert value("weaponIndex") == expected,(profile,"Tab",value("weaponIndex"),value("lastKey"))
    for digit, name in enumerate(("Nuke", "Shell", "Heavy", "Scatter", "Napalm", "Cluster", "Roller", "Laser", "MLRS", "Chute Bomb")):
        choose_digit(digit)
        text_at(0,9,(chr(1)+chr(2)+" "+name).ljust(13))
        assert bool(value("hintVisible")) == (digit == 7)
    if profile != "std":
        # Переход с 9 на 0 по Tab. Успеваем обновить частицы и сменить оружие до конца сирены.
        g.points(layout["nukeAlarm"])
        g.key("tab",settle=0)
        assert g.regs()["pc"] == layout["nukeAlarm"] or g.seek(layout["nukeAlarm"])
        assert g.seek(layout["controls"]) and value("alarmLast")
        size = 8*value("flakeCount")
        before = g.read(layout["flakes"], size)
        assert g.seek(layout["frameWait"]) and g.seek(layout["controls"])
        assert value("alarmLast") and g.read(layout["flakes"], size) != before
        g.points()
        g.advance(120)
        assert value("alarmLast")
    g.key("1",settle=320)
    if profile != "std":
        assert not value("alarmLast") and value("weaponIndex") == 1
    for arrow, coarse, fine in (("right",27,1), ("left",27,0)):
        g.call("kbd_send", keys=["shift",arrow], action="tap", duration_ms=120)
        g.advance(160)
        assert (value("angleIndex"),value("angleFine")) == (coarse,fine), (profile,arrow,value("angleIndex"),value("angleFine"))
    g.key("7",settle=320)
    text_at(13,18,"HOLD SHIFT FOR PRECISE")
    setting("up", "powerPct", 0)
    setting("down", "powerPct", 0)
    text_at(0,36," "*14)
    g.call("kbd_send", keys=["shift","right"], action="tap", duration_ms=120)
    g.advance(160)
    assert (value("angleIndex"),value("angleFine")) == (27,1)
    g.call("kbd_send", keys=["shift","left"], action="tap", duration_ms=120)
    g.advance(160)
    assert (value("angleIndex"),value("angleFine")) == (27,0)
    # От горизонтали проводим прицел вниз до предела через штатный ввод.
    g.write(layout["angleIndex"],bytes([36]))
    hull = value("tankPage")*256 + value("tankY") + 1
    for step in range(1,10):
        g.key("right")
        body = g.read(hull,4)
        assert all(bits & mask == mask for bits,mask in zip(body,bytes.fromhex("3c ff ff 7e"))), (profile, -5*step, body.hex())
    g.frame("laser-down")
    assert (value("angleIndex"),value("angleFine")) == (45,0)
    text_at(11,27,"-45")
    g.key("1",settle=320)
    assert value("angleIndex") == 36
    g.write(layout["angleIndex"],bytes([27]))
    setting("right", "angleIndex", 1, ("ratchet", "ratchet"))
    setting("left", "angleIndex", -1)
    for arrow, pct in (("up",61), ("down",60)):
        g.call("kbd_send", keys=["shift",arrow], action="tap", duration_ms=120)
        g.advance(200)
        assert value("powerPct") == pct
        text_at(11,36,f"{pct:3}")
    setting("up", "powerPct", 5, ("powerBeep", "power-up"))
    setting("down", "powerPct", -5, ("powerBeep", "power-down"))
    player_frame("terrain")
    before = g.read(layout["terrainMask"], 12288)
    g.points(layout["fire"])
    g.key("space", settle=0)
    assert g.regs()["pc"] == layout["fire"] or g.seek(layout["fire"]), "fire"
    g.points()
    capture("shot", 90)
    assert g.seek(layout["flightFrame"]), "flight"
    assert g.seek(layout["frameWait"]) and value("shotVisible")
    g.frame("flight")
    if profile != "std":
        xy = tuple(int.from_bytes(g.read(layout[name], 2), "little") for name in ("pixelX", "pixelY"))
        with Image.open(out / "flight.png") as screen:
            assert screen.convert("RGB").getpixel(xy) == (255, 255, 255), xy
    assert g.seek(layout["ringEffect"]), ("ringEffect", g.regs())
    if profile != "std":
        assert g.seek(layout["ringEffect.ring"], check=lambda: g.regs()["bc"] >> 8 == 8)
        assert g.seek(layout["blastByte.write"])
        g.call("debug_step", mode="into")
        g.frame("rings-in-progress")
        cx = int.from_bytes(g.read(layout["impactX"], 2), "little")
        cy = value("circleY")
        with Image.open(out / "terrain.png") as original_screen:
            original_pixels = original_screen.convert("RGB").load()
        with Image.open(out / "rings-in-progress.png") as screen:
            rgb = screen.convert("RGB")
            for y in range(max(HUD, cy-10), min(256, cy+11)):
                for x in range(max(0, cx-16), min(384, cx+17)):
                    if rgb.getpixel((x, y)) == (255, 0, 0) and original_pixels[x, y] != (255, 0, 0):
                        assert (x-cx)**2 + (y-cy)**2 < 8.5**2, ("red outside", x, y)
    g.points(layout["ringEffect.ringsDone"])
    assert capture("blast", 1900) == layout["ringEffect.ringsDone"], "last blast frame"
    g.frame("rings")
    assert g.seek(layout["fallStep"]), "fall"
    restored = g.read(layout["terrainMask"], 12288)
    if profile != "std":
        cx = int.from_bytes(g.read(layout["impactX"], 2), "little")
        cy = g.read(layout["circleY"], 1)[0]
        radius = g.read(layout["ringRadius"], 1)[0]
        widths = [0] * (radius + 1)
        for dy in range(radius + 1):
            dx = round(math.sqrt(radius**2 - dy**2))
            if dx < dy:
                break
            widths[dy] = max(widths[dy], dx)
            widths[dx] = max(widths[dx], dy)
        with Image.open(out / "rings.png") as screen:
            pixels = screen.convert("RGB").load()
        red = (255, 0, 0)
        assert pixels[cx, cy] == red
        for y in range(HUD, 256):
            extent = widths[abs(y-cy)] if abs(y-cy) <= radius else -1
            for x in range(384):
                at = (x//8)*256+y
                inside = abs(x-cx) <= extent
                if inside and not restored[at] & (128 >> (x%8)):
                    assert pixels[x, y] == red, ("blast", x, y, cx, cy)
                elif pixels[x, y] == red and original_pixels[x, y] != red:
                    assert inside, ("red outside", x, y)
    # На каждом проходе сравниваем видимую осыпь с одним шагом физики.
    falling = bytearray(restored)
    left, right, bottom = value("firstPage")-0x90, value("lastPage")-0x90, value("lastRow")
    ticks = []
    fall_begin = g.call("cpu_state")["cpu_ticks"]
    def physical(data):
        return b"".join(data[i+layout["MASK_TOP"]:i+256] for i in range(0,len(data),256))
    initial_mass = sum(v.bit_count() for v in physical(restored))
    for step in range(256):
        begin = g.call("cpu_state")["cpu_ticks"]
        end_pc = int.from_bytes(g.read(g.regs()["sp"], 2), "little")
        if step == 0:
            g.points(end_pc)
            assert capture("gravel", 1200) == end_pc
        else:
            assert g.seek(end_pc), "fallStep return"
        ticks.append(g.call("cpu_state")["cpu_ticks"] - begin)
        for col in range(left,right+1):
            for y in range(bottom-1,HUD-1,-1):
                at = col*256+y
                move = falling[at] & ~falling[at+1]
                falling[at] ^= move
                falling[at+1] |= move
        assert physical(g.read(layout["terrainMask"]+left*256,(right-left+1)*256)) == physical(falling[left*256:(right+1)*256]), (profile,"one-pixel fall",step)
        if step == 0:
            g.frame("fall")
        if g.regs()["af"] >> 8 == 0:
            break
        assert g.seek(layout["fallStep"]), "next fall step"
    else:
        raise AssertionError("Грунт не стабилизировался за высоту экрана")
    fall_total = g.call("cpu_state")["cpu_ticks"] - fall_begin
    assert sum(v.bit_count() for v in physical(g.read(layout["terrainMask"], 12288))) == initial_mass
    assert g.seek(layout["controls"]), "aim after settling"
    g.points()
    g.advance(160)
    after = g.read(layout["terrainMask"], 12288)
    lost = sum(v.bit_count() for v in physical(before)) - sum(v.bit_count() for v in physical(after))
    assert lost > 0, ("crater", lost)
    g.frame("after")
    turn(2, 9, 60)
    setting("up", "powerPct", 5)
    player_frame("aim-left")
    g.points(layout["flightFrame"])
    g.key("space", settle=0)
    assert g.seek(layout["flightFrame"]), "backward shot"
    signed = lambda name: int.from_bytes(g.read(layout[name], 2), "little", signed=True)
    assert signed("muzzleX") > 192 and signed("speedX") < 0 and signed("speedY") < 0
    start_x = signed("shotX")
    assert g.seek(layout["flightFrame"]) and signed("shotX") < start_x
    assert g.seek(layout["controls"], ms=60000), ("aim after backward shot",g.regs(),value("deadMask"))
    g.points()
    g.advance(160)
    turn(1, 27, 60)
    for _ in range(14):
        setting("left", "angleIndex", -1)
    for _ in range(8):
        setting("up", "powerPct", 5)
    g.points(layout["stepShot.miss"])
    g.key("space", settle=0)
    assert g.seek(layout["stepShot.miss"]), "shot leaves the left edge"
    assert g.seek(layout["controls"]), "turn after a miss"
    turn(2, 9, 65)
    g.points()
    g.advance(160)
    def still_field():
        assert g.seek(layout["controls"])
        field = bytearray(g.read(0x9000, 12288))
        records = g.read(layout["flakes"], 8*value("flakeCount"))
        for i in range(0, len(records), 8):
            addr = int.from_bytes(records[i+5:i+7], "little")
            if records[i+6]:
                field[addr-0x9000] ^= 128 >> (records[i]%8)
        g.points()
        return field
    before_unused_keys = still_field()
    for unused_key in ("n", "q"):
        g.key(unused_key)
        assert still_field() == before_unused_keys, unused_key
    turn(2, 9, 65)

    # В частной ОЗУ подменяем только четыре байта дескриптора. Пробел идёт
    # через обычный игровой вход; ни EXE, ни образ H: не меняются.
    weapon = layout["basicShot"]
    original = g.read(weapon, 4)
    scores = [0, 0]
    for radius, period in ((120, 0), (2, 13), (12, 0), (12, 0)):
        shooter = value("playerNumber")
        ground, sky = value("sceneTheme"), value("weather")
        g.write(weapon, layout["ringEffect"].to_bytes(2, "little") + bytes((radius, period)))
        if radius >= 12:
            g.write(layout["health"],bytes([10]))
        start_pc = layout["ringEffect.ring"]
        g.points(start_pc)
        g.key("space", settle=0)
        assert g.regs()["pc"] == start_pc or g.seek(start_pc)
        if radius >= 12:
            assert not value("deadMask")
            assert g.seek(layout["ringEffect.drawn"], check=lambda: value("deadMask") == shooter, ms=60000)
            assert not value("deployBurst") and not value("needsSeat")
            g.frame("tank-contact")
        assert (value("ringRadius"), value("ringPeriod")) == (radius, period)
        begin = g.call("cpu_state")["cpu_ticks"]
        assert g.seek(layout["ringEffect.ringsDone"], ms=30000)
        elapsed = g.call("cpu_state")["cpu_ticks"] - begin
        if radius == 120:
            g.frame("fast-r120")
        elif period and profile != "std":
            assert 78000 <= elapsed <= 86000, (profile, period, elapsed)
        print(f"{profile}: R={radius}, period={period} ms, rings {elapsed} T", flush=True)
        if radius >= 12:
            assert g.seek(layout["roundResult.pause"], ms=60000), ("round result", g.regs(), value("deadMask"), value("spentMask"))
            winner = 3-shooter
            scores[winner-1] += 1
            text_at(17, 124, f"PLAYER {winner} WIN!")
            text_at((0, 45)[winner-1], 18, "100")
            text_at((10, 33)[winner-1], 0, "   $0")
            g.frame(f"winner-{winner}")
        assert g.seek(layout["controls"], ms=60000)
        if radius >= 12:
            assert value("sceneTheme") != ground and value("weather") != sky
            turn(3-shooter, 9 if shooter == 1 else 27, 60)
            player_frame(f"next-map-{sum(scores)}")
        g.points()
        g.advance(160)
    # Кратер под опорой: корпус цел, а под ним остаётся тонкий слой земли.
    page, y0 = value("tankPage"), value("tankY")
    g.write(weapon, layout["ringEffect"].to_bytes(2, "little") + bytes((10, 0)))
    g.write(layout["muzzleX"], ((page-0x90)*8+3).to_bytes(2, "little"))
    g.write(layout["muzzleY"], bytes((y0+17,)))
    g.write(layout["tankChute"], bytes([1]))
    g.points(layout["terrainClose.moving"])
    g.key("space", settle=0)
    assert g.seek(layout["terrainClose.moving"])
    assert value("tankY") == y0 and g.read(page*256+y0+1, 4) == bytes.fromhex("3c ff ff 7e")
    assert g.seek(layout["frameWait"], check=lambda: value("tankY") > y0)
    y1 = value("tankY")
    assert value("deadMask") == 0 and g.read(page*256+y1+1, 4) == bytes.fromhex("3c ff ff 7e")
    assert g.read(page*256+y1-16,2) == bytes([126,255])
    g.frame("tank-fall")
    assert g.seek(layout["frameWait"], check=lambda: value("tankY") == y1+1)
    assert g.seek(layout["controls"])
    y2 = g.read(layout["otherTank"]+1, 1)[0]
    assert y2 > y1 and g.read(layout["terrainMask"]+(page-0x90)*256+y2+5, 1)[0], (y0, y1, y2)
    assert g.read(layout["tankChute"]+layout["TANK_SIZE"],1) == bytes([1])
    g.frame("tank-landed")
    g.write(weapon, original)
    g.points()
    g.advance(160)
    # Из штатного меню запускаем каждый тип. В частной машине одинаковая
    # площадка и точка пуска позволяют сравнить радиусы, цвет диска и разлёт.
    for digit, marker in ((2,"blastSound"), (5,"flightFrame"), (6,"groundImpact"),
                          (4,"groundImpact"), (7,"beamEffect.hold"), (0,"ringEffect.ring"),
                          (3,"seedPieces.frame"), (8,"seedPieces.launch"), (9,"flightFrame")):
        g.points()
        g.advance(160)
        choose_digit(digit)
        g.write(layout["angleIndex"], bytes([36]))
        g.write(layout["powerPct"], bytes([30]))
        g.write(layout["muzzleX"], (134).to_bytes(2,"little"))
        g.write(layout["muzzleY"], bytes([116]))
        # Ровный участок грунта и стенка на пути горизонтального луча.
        mask = bytearray((bytes(148)+bytes([255])*108)*24)
        mask[16*256+96:16*256+148] = bytes([255])*52
        if digit in (6,4):
            mask[:] = bytes(len(mask))
            for x in range(192):
                at, bit = x//8*256, 128 >> (x%8)
                surface = max(124, 170-abs(x-70)//2) if digit == 4 else 140+min(x//4,20)-(x >= 104)
                for y in range(surface,256):
                    mask[at+y] |= bit
        g.write(layout["terrainMask"]+16*256, bytes(mask))
        if digit in (2,0):
            g.write(layout["surfaceInk"], bytes([layout["SPARK_YELLOW" if digit == 2 else "SPARK_WHITE"]]))
        if digit in (6,4):
            # Маска искусственного склона уже загружена. Перед выстрелом
            # исполняем штатный paintRect, чтобы на снимке был этот же склон.
            g.points(layout["fire"])
            g.key("space", settle=0)
            assert g.regs()["pc"] == layout["fire"] or g.seek(layout["fire"])
            entry = layout["fire"]
            firing_point = g.read(layout["muzzleX"],3)
            original_call = g.read(entry,3)
            def call(name):
                return b"\xcd"+layout[name].to_bytes(2,"little")
            stub = (original_call + bytes.fromhex("26 a0 16 b7 06 18 0e ff") + call("paintRect") +
                    call("drawTank") + call("swapTanks") + call("drawTank") + call("swapTanks") + b"\xc9")
            g.write(layout["circlePages"],stub)
            g.write(entry,call("circlePages"))
            assert g.seek(entry+3)
            g.write(entry,original_call)
            g.write(layout["muzzleX"],firing_point)
        elif digit == 0:
            g.points(layout["frameWait"])
            g.key("space", settle=0)
            assert g.seek(layout["frameWait"],check=lambda: value("shotVisible")==2 and signed("pixelX")>=150)
            g.frame("nuke-flight")
        else:
            g.points(layout[marker])
            g.key("space", settle=0)
        assert g.regs()["pc"] == layout[marker] or g.seek(layout[marker], ms=60000), (profile,digit,marker)
        if digit == 2:
            g.points(layout["ringEffect.ringsDone"])
            capture("heavy-impact", 500)
            assert g.regs()["pc"] == layout["ringEffect.ringsDone"] or g.seek(layout["ringEffect.ringsDone"])
        if digit == 0:
            g.points()
            capture("nuke-expansion",200)
            assert g.seek(layout["ringEffect.ringsDone"],ms=60000)
        if digit == 5:
            text_at(13, 18, "PRESS SPACE TO SPLIT")
            assert g.seek(layout["flightFrame"], check=lambda: value("chuteState") == 2)
            g.points(layout["seedPieces.frame"])
            g.key("space", settle=0)
            assert g.regs()["pc"] == layout["seedPieces.frame"] or g.seek(layout["seedPieces.frame"])
            assert g.seek(layout["seedPieces.wait"])
            assert value("burstVisible") and value("groupNoise") and value("piecesFlying")
            g.points()
            capture("cluster-split", 24)
        if digit in (5,3):
            assert value("pieceCount") == (4 if digit == 3 else 3)
            for _ in range(3):
                assert g.seek(layout["seedPieces.frame"])
            if digit == 5:
                assert value("deployBurst") and g.seek(layout["seedPieces.wait"])
                assert value("burstVisible") and value("piecesFlying")
            g.frame(f"weapon-{digit}-flight")
            assert g.seek(layout["newFlash"], ms=60000)
            assert g.seek(layout["renderFlashes"], ms=60000, check=lambda:
                          value("effectCount") >= 3 and value("flashBusy") != 0)
            assert g.seek(layout["seedPieces.show"])
            g.frame(f"weapon-{digit}-blasts")
        if digit == 8:
            launches = [g.call("cpu_state")["cpu_ticks"]]
            for _ in range(3):
                assert g.seek(layout["seedPieces.launch"])
                launches.append(g.call("cpu_state")["cpu_ticks"])
            intervals = [b-a for a,b in zip(launches,launches[1:])]
            print(profile, "MLRS launch intervals (T)", intervals,flush=True)
            assert all(475000 <= t <= 525000 for t in intervals), (profile,intervals)
            assert g.seek(layout["renderFlashes"],ms=60000,check=lambda:
                          0 < value("effectCount") < 4 and value("flashBusy") and value("piecesFlying"))
            assert g.seek(layout["seedPieces.wait"])
            g.frame("mlrs-flight-and-impact")
        if digit == 9:
            text_at(13, 18, "PRESS SPACE TO DEPLOY")
            assert g.seek(layout["flightFrame"], check=lambda: value("chuteState") == 2)
            g.points(layout["flightFrame.splitNoise"])
            g.key("space", settle=0)
            assert g.regs()["pc"] == layout["flightFrame.splitNoise"] or g.seek(layout["flightFrame.splitNoise"])
            assert value("chuteState") == 3 and value("shotVisible") and value("burstVisible")
            g.points()
            capture("parachute-open", 24)
            assert g.seek(layout["canopyErase"])
            x = g.read(layout["pixelX"],2)
            y = value("pixelY")
            assert g.seek(layout["canopyErase"], check=lambda: value("pixelY") == y+2)
            assert g.read(layout["pixelX"],2) == x and value("burstVisible") and value("deployBurst")
            g.frame("parachute")
            assert g.seek(layout["blastSound"], ms=60000), (profile, "parachute impact")
            g.points(layout["ringEffect.ringsDone"])
            capture("parachute-impact", 500)
        if digit in (6,4):
            target = layout["rollerEffect.visible" if digit == 6 else "flowEffect.pooled"]
            g.points(target)
            capture("roller-impact" if digit == 6 else "napalm-impact", 10)
            assert g.regs()["pc"] == target or g.seek(target)
        if digit == 6:
            first = (signed("pixelX"), value("pixelY"))
            assert value("shotVisible") and first[1] == 139+min((first[0]-128)//4,20)
            assert g.seek(layout["rollerEffect.visible"], check=lambda: signed("pixelX") >= first[0]+5)
            assert value("pixelY") >= first[1]
            g.frame("weapon-4-rolling")
            assert g.seek(layout["ringEffect.ring"], ms=60000)
            assert (signed("impactX"),value("circleY"),value("ringRadius")) == (231,159,19)
        if digit == 4:
            assert value("flowPhase") == 0
            assert g.seek(layout["flowEffect.pooled"], check=lambda: value("flowRemaining") == 0)
            start = signed("flowStart")
            width = value("flowWidth")
            floors = g.read(layout["flowFloor"]+1, width)
            levels = g.read(layout["flowLevel"]+1, width)
            wet = [i for i in range(width) if levels[i] < floors[i]]
            assert min(wet) <= signed("impactX")-start <= max(wet)
            assert wet == list(range(min(wet),max(wet)+1))
            assert sum(floors[i]-levels[i] for i in wet) == layout["FLOW_VOLUME"]
            g.frame("weapon-5-pool")
            assert g.seek(layout["flowEffect.lit"]) and value("flowPhase") == 1
            g.frame("weapon-5-flow")
            with Image.open(out / "weapon-5-flow.png") as screen:
                rgb = screen.convert("RGB")
                level = 192 if profile == "std" else 255
                assert any(rgb.getpixel((start+i,y)) == (level,level,0)
                           for i in wet for y in range(levels[i]-5,levels[i]))
                assert any(rgb.getpixel((start+i,y)) == (level,0,0)
                           for i in wet for y in range(levels[i],floors[i]))
            g.points()
            capture("napalm-hiss", 100)

        if digit in (2,7,0):
            g.frame(f"weapon-{digit}")
        if digit in (2,0):
            assert value("flashColor") == (15 if digit == 2 else 14)
            with Image.open(out / f"weapon-{digit}.png") as frame:
                palette = dict((color,n) for n,color in frame.convert("RGB").getcolors())
                level = 192 if profile == "std" else 255
                color = (level,level,level if digit == 2 else 0)
                assert palette.get(color,0) > value("ringRadius")**2, (profile,digit,palette)
        if digit in (2,9):
            assert g.seek(layout["finishRings.outward"])
            assert g.seek(layout["nukePulse"])
            g.points()
            capture("heavy-erase" if digit == 2 else "parachute-erase", 160)
        if digit == 0:
            assert g.seek(layout["settleNuke"],ms=60000)
            assert g.seek(layout["nukePulse"])
            g.points()
            capture("nuke-gravel",250)
        assert any(g.seek(layout["controls"], ms=60000) for _ in range(3)), (profile,digit,"turn")
        assert g.read(layout["xMasks"],8) == bytes(128>>i for i in range(8)), (profile,digit,g.read(layout["xMasks"],8))
    # Добивание сплэшем у левого танка со Scatter или РСЗО.
    for weapon in (3,8):
        g.points()
        g.advance(200)
        for name,page,number,loadout in (("tankPage",0xb8,2,9),("otherTank",0x96,1,weapon)):
            g.write(layout[name],bytes([page,160,18,10,57,0,118,number,0,loadout,0,0,10 if number == 1 else 100,0,0,0,0,0,0,0]))
        g.write(layout["wind"],bytes(1))
        g.write(layout["cashTwo"],bytes(2))
        g.write(layout["terrainMask"], (bytes(165)+bytes([255])*91)*48)
        g.points(layout["flightFrame"])
        g.key("space",settle=0)
        assert g.seek(layout["flightFrame"],check=lambda: value("chuteState") == 2)
        g.points(layout["deploymentBurst"])
        g.key("space",settle=0)
        assert g.regs()["pc"] == layout["deploymentBurst"] or g.seek(layout["deploymentBurst"])
        assert g.seek(layout["ringEffect.drawn"],check=lambda: value("deadMask") == 1,ms=60000)
        assert not value("deployBurst") and not value("spentMask")
        page, hit_y = g.read(layout["otherTank"],2)
        assert (page,hit_y) == (0x96,160)
        assert g.seek(layout["terrainClose"],ms=60000)
        assert not value("deployBurst") and not value("spentMask")
        assert value("rewardCount") == 1 and g.read(layout["reward"],4) == b"+110"
        text_at(33,0," $110")
        g.frame("reward")
        assert g.seek(layout["tanksFall"],ms=60000)
        assert g.read(layout["otherTank"]+1,1)[0] == hit_y
        assert not g.read(layout["terrainMask"]+6*256+hit_y+5,1)[0]
        if weapon == 8:
            assert g.seek(layout["rocketBurst"],ms=60000)
            g.write(layout["seed"], bytes.fromhex("3d a7"))
            assert g.seek(layout["seedPieces.frame"])
            slots = layout["flightSlots"]
            size = layout["PIECE_SIZE"]
            for i in range(4):
                assert g.read(slots+i*size,4) == (51*64).to_bytes(2,"little")+((hit_y+2)*64).to_bytes(2,"little")
            speeds = []
            for tick in range(14):
                speeds.append([int.from_bytes(g.read(slots+i*size+4,2),"little",signed=True) for i in range(4)])
                assert g.seek(layout["seedPieces.frame"])
            assert len(set(speeds[0])) > 1
            assert any(abs(b-a)>2 for left,right in zip(speeds,speeds[1:]) for a,b in zip(left,right))
            assert g.seek(layout["seedPieces.wait"])
            g.frame("mlrs-cookoff")
            assert g.seek(layout["roundResult"],ms=60000)
            assert 1 <= value("effectCount") <= 4
        else:
            assert g.seek(layout["scatterEffect"],ms=60000)
            assert value("playerNumber") == 1 and value("deadMask") == 1
            assert g.seek(layout["seedPieces.frame"])
            origin = g.read(layout["effectsList"],7)
            assert origin[:3] == bytes([51,0,hit_y+2]) and origin[5] == 6, (profile,origin)
            assert g.seek(layout["roundResult"],ms=60000)
            assert value("effectCount") == 5
            for i in range(1,5):
                x = int.from_bytes(g.read(layout["effectsList"]+7*i,2),"little")
                assert abs(x-51) < 40,(profile,i,x)
        assert g.seek(layout["controls"],ms=60000)
    # Четыре контакта одного ряда. Неполный аккорд не даёт снаряжения.
    g.points()
    g.advance(180)
    g.key("1",settle=320)
    mine, theirs = ("stockOne","stockTwo") if value("playerNumber") == 1 else ("stockTwo","stockOne")
    before = g.read(layout[theirs],10)
    owned = bytes([0,255,3])+bytes(7)
    g.write(layout[mine], owned)
    player = value("playerNumber")
    gear = [value(name) for name in ("shield","shieldPower","tankChute","computer")]
    balance = layout["cashOne"]+2*(player-1)
    other_balance = layout["cashOne"]+2*(2-player)
    other_cash = g.read(other_balance,2)
    g.write(balance,(350).to_bytes(2,"little"))

    def chord(keys, duration=900, settle=900):
        g.call("kbd_send",keys=list(keys),action="tap",duration_ms=duration)
        g.advance(settle)

    # Удержание даёт одну прибавку. После отпускания можно начислить ещё.
    for expected in (1350,2350):
        chord("fywa")
        assert g.read(balance,2) == expected.to_bytes(2,"little"), (profile,"ASDF",expected)
        assert g.read(other_balance,2) == other_cash
        text_at(10 if player == 1 else 33,0,f"${expected}")
    g.call("kbd_send", keys=list("jcu"), action="tap", duration_ms=180)
    g.advance(160)
    assert value("shieldPower") != 255 and value(mine) == 0
    chord("jcuk")
    assert value("shieldPower") == 255 and g.read(layout[mine],10) == bytes([255])*10
    g.key("2",settle=900)
    assert value("weaponIndex") == 2
    old_map = g.read(layout["terrainMask"],12288)
    zxcv = ["q","caret","s","m"]
    g.call("kbd_send",keys=zxcv,action="press")
    assert g.seek(layout["skipMap"]), (profile,"ZXCV",g.regs())
    assert g.seek(layout["controls"]), (profile,"ZXCV",g.regs())
    assert g.read(layout["terrainMask"],12288) != old_map and value("playerNumber") == player
    assert value("weaponIndex") == 2 and value("shieldPower") == 255
    assert g.read(balance,2) == (2350).to_bytes(2,"little") and g.read(other_balance,2) == other_cash
    g.points()
    # Отпускание стрелки при зажатом ZXCV не должно повторно менять карту.
    new_map = g.read(layout["terrainMask"],12288)
    g.key("up",settle=2400)
    assert value("powerPct") == 65 and g.read(layout["terrainMask"],12288) == new_map
    g.key("down",settle=900)
    assert value("powerPct") == 60
    # ЯЧС ещё замкнуты. Старая версия подставляла столбец Я к строке
    # стрелок и возвращала FFh на каждую из четырёх команд.
    g.call("kbd_send",keys=zxcv[3:],action="release")
    g.advance(160)
    angle = value("angleIndex")
    for key,delta,power in (("right",1,60),("up",1,65),("left",0,65),("down",0,60)):
        g.key(key,settle=900)
        assert (value("angleIndex"),value("powerPct")) == (angle+delta,power), (profile,"ZXC",key)
    g.call("kbd_send",keys=zxcv[:3],action="release")
    g.advance(160)
    chord("jcuk")
    assert g.read(layout[mine],10) == owned and value("weaponIndex") == 1
    assert [value(name) for name in ("shield","shieldPower","tankChute","computer")] == gear
    assert bool(value("preview")) == bool(value("computer"))
    assert g.read(layout[theirs],10) == before
    chord("jcuk")
    assert value("shieldPower") == 255, (profile, "JCUK", value("shieldPower"))
    assert value("shield") == value("tankChute") == value("computer") == 1
    assert g.read(layout[mine],10) == bytes([255])*10 and g.read(layout[theirs],10) == before
    # С включённым компьютером расчёт пути не должен заглушать первый цикл сирены.
    if profile != "std":
        choose_digit(0)
        g.key("1",settle=900)
        assert value("weaponIndex") == 1
    cash = g.read(layout["cashOne"],4)
    g.key("i",settle=800)
    for expected in (13,12):
        g.key("up",settle=220)
        assert value("item") == expected, (profile,expected,value("item"))
    g.key("enter",settle=400)
    assert value("shield") == 2 and value("shieldPower") == 255
    assert g.read(layout["cashOne"],4) == cash
    g.key("esc",settle=1200)
    assert g.seek(layout["controls"]), (profile,"exit inventory",g.regs())
    assert value("weaponIndex") == 1 and value("computer") == 1
    print(f"{profile}: ASDF, ZXCV, QWER on/off/on, colored blasts and laser OK", flush=True)
    g.points()
    g.advance(160)
    g.points(layout["flightFrame"])
    g.key("space", settle=0)
    assert g.regs()["pc"] == layout["flightFrame"] or g.seek(layout["flightFrame"]), (profile, g.regs())
    # Возвращаем снаряд сверху на вершину купола и записываем свист рикошета.
    x = (value("tankPage")-0x90)*8+3
    y = value("tankY")-7
    g.write(layout["wind"],bytes(1))  # В штиль снаряд возвращается в тот же пиксель.
    for name,num in (("shotX",64*x),("shotY",64*y),("pixelX",x),("pixelY",y),
                     ("speedX",0),("speedY",64)):
        g.write(layout[name],num.to_bytes(2,"little"))
    g.write(layout["shieldPass"],bytes(1))
    assert g.seek(layout["reflectSound"]), (profile,"shield",x,y)
    assert value("pixelY") == y+1
    g.points()
    capture("reflect",65)
    assert signed("speedY") < 0 and value("shieldPower") == 255
    g.points()
    g.key("esc", settle=0)
    assert g.seek(layout["titlePoll"],ms=60000), (profile, "Esc during flight", g.regs())
    assert value("playerNumber") == 3-player and not value("deadMask")
    assert g.read(balance,2) == (2350).to_bytes(2,"little") and g.read(other_balance,2) == other_cash
    g.points()
    g.advance(300)
    g.key("up")
    g.key("space",settle=0)
    assert g.shell(), (profile, "Exit", g.regs())
    runpy.run_path(str(ROOT / "scripts/emu80/check-edram-files.py"))["keyboard_for_test"](g)
    launch_to_title()
    if profile != "std":
        timings = []
        for eight in (1,0):
            g.points()
            g.advance(160)
            g.key("down")
            g.key("down")
            assert value("menuChoice") == 2
            g.points(layout["switchColors"])
            g.key("enter",settle=0)
            assert g.regs()["pc"] == layout["switchColors"] or g.seek(layout["switchColors"])
            # Одна пасмурная карта для обеих палитр. Замер включает
            # переключение, генерацию рельефа, фон и меню до опроса клавиш.
            g.write(layout["seed"],(5359).to_bytes(2,"little"))
            for name in ("weather","sceneTheme"):
                g.write(layout[name],bytes([255]))
            start = g.call("cpu_state")["cpu_ticks"]
            assert g.seek(layout["titlePoll"])
            timings.append(g.call("cpu_state")["cpu_ticks"]-start)
            assert value("colors8") == eight and value("gamePitActive")
            if eight:
                terrain = g.read(layout["terrainMask"],12288)
            else:
                assert g.read(layout["terrainMask"],12288) == terrain
            g.frame("title-8" if eight else "title-16")
        assert abs(timings[0]-timings[1]) < 80000, (profile,"Colors 8/16",timings)
        print(f"{profile}: Colors 8/16, same map, {timings[0]} / {timings[1]} T",flush=True)
    assert g.seek(layout["gameKey"]), ("title keyboard",g.regs())
    g.points()
    g.advance(200)
    g.key("clear")
    g.key("up")
    g.points(layout["platformExit"])
    g.key("enter", settle=0)
    assert g.regs()["pc"] == layout["platformExit"] or g.seek(layout["platformExit"]), (profile, "СТР")
    g.points()
    assert g.shell(), (profile, "СТР on title", g.regs())
    print(f"{profile}: removed {lost} pixels, {len(ticks) - 1} falling frames, "
          f"settlement {fall_total} T, fallStep {min(ticks)}..{max(ticks)} T; arrows, animated fall and new round OK", flush=True)


if __name__ == "__main__":
    fixture = {k.upper(): v for k, v in read_tree(SYSTEM.read_bytes())[0].items()}
    machine = WorkerMachine(8, None, OUT / "slots")
    try:
        for profile in sys.argv[1:] or ("mx", "std", "ramfos"):
            run(profile, machine, fixture)
    finally:
        machine.close()
    if not sys.argv[1:] or "std" in sys.argv[1:]:
        original_monitor()
    if not sys.argv[1:] or "ramfos" in sys.argv[1:]:
        with tempfile.TemporaryDirectory(prefix="sc-earth-ramfos-") as directory:
            original_ramfos(Path(directory))
