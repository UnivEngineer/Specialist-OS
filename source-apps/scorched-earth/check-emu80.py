"""Игровой цикл трёх EXE через клавиатуру NC на частных носителях Emu80."""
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
from build import DIST, PROFILES

ROOT = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(ROOT / "scripts/emu80"), str(ROOT / "scripts/games")]
from campaign_guest import Guest, symbols
from campaign_media import DISK, SYSTEM, read_tree
from mcp_pool import INSTALL, WorkerMachine, lease

OUT = ROOT / "bin/scorched-earth/emu80"
HUD = 24


def original_monitor():
    """Запустить то же тело STD через штатный загрузчик ленты оригинального Монитора-2."""
    fmt = runpy.run_path(str(ROOT / "scripts/images/executable.py"))
    body = fmt["decode"]((DIST / PROFILES["std"][0]).read_bytes(), "exe")
    tape = (DIST / PROFILES["std"][0]).with_suffix(".rks")
    layout = symbols(OUT.parent, "sc-earth-std")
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
            assert g.read(write, 3) == bytes.fromhex("32 03 ff")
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
            g.points(0xC800)
            g.key("esc", settle=0)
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
    tape = (DIST / PROFILES["ramfos"][0]).with_suffix(".rks")
    image = fmt["decode"](tape.read_bytes(), "rks")
    header, _ = rf["select_transport"]({"load": image.load, "entry": image.entry,
                                        "payload_sha256": rf["sha"](image.data)}, [], image.data)
    disk = directory / "scorch.ramdisk"
    disk.write_bytes((header + image.data + bytes((0, 0, 8))).ljust(8*65536, b"\0"))
    template = Path(os.environ.get("SPECIALIST_EMU80_POOL_TEMPLATE", INSTALL / "pool-template"))
    out = OUT / "ramfos-rom"
    out.mkdir(exist_ok=True, parents=True)
    layout = symbols(OUT.parent, "sc-earth-ramfos")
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
        g.points(0xF800)
        g.key("esc", settle=0)
        assert g.regs()["pc"] == 0xF800 or g.seek(0xF800)
        print("RAMFOS ROM: RKS payload via native RAM disk, shot and Esc OK", flush=True)


def run(profile, machine, fixture):
    out = OUT / profile
    out.mkdir(parents=True, exist_ok=True)
    layout = symbols(OUT.parent, f"sc-earth-{profile}")
    filename, _ = PROFILES[profile]
    slot = machine.start(disk=DISK, system=SYSTEM, floppy=ROOT / "images/A-Floppy-720k-Programs.img")
    g = Guest(slot, out, ROOT / "bin", "MX", fixture, {})
    with g.keep_alive():
        play(g, out, layout, profile, filename)


def play(g, out, layout, profile, filename):
    assert g.shell(reset=True), "NC"
    runpy.run_path(str(ROOT / "scripts/emu80/check-edram-files.py"))["keyboard_for_test"](g)
    g.line(f"RUN H:/Scorch/{filename}", "command")
    g.points(layout["start"])
    g.key("enter", settle=0)
    code = (OUT.parent / f"sc-earth-{profile}.i80").read_bytes()
    assert (g.regs()["pc"] == layout["start"] and g.read(layout["APP_ORIGIN"], 24) == code[:24] or
            g.seek(layout["start"], check=lambda: g.read(layout["APP_ORIGIN"], 24) == code[:24])), ("start", g.regs())
    assert g.seek(layout["titlePoll"]), ("title", g.regs())
    g.points()
    g.advance(300)
    g.frame("title")
    # Для сценария с кратером первый выстрел должен оставить оба танка в живых.
    # Фиксируем входы генератора в частной ОЗУ после штатного ввода пробела.
    g.points(layout["newRound"])
    g.key("space", settle=0)
    assert g.regs()["pc"] == layout["newRound"] or g.seek(layout["newRound"])
    g.write(layout["seed"], (5359).to_bytes(2, "little"))
    for name in ("weather", "sceneTheme"):
        g.write(layout[name], bytes([255]))
    g.points()
    assert g.seek(layout["controls"]), ("terrain", g.regs())
    g.points()
    g.advance(150)
    assert g.read(layout["pitActive"], 1)[0] == (profile != "std"), "timer"
    def value(name):
        return g.read(layout[name], 1)[0]

    font_data = (ROOT / "assets/system-rom/fonts/6x8-KOI8.pf").read_bytes()
    def text_at(col, y, label):
        for offset, char in enumerate(label):
            font = font_data[8*ord(char):8*ord(char)+8]
            hint = 13 <= col < 35 and y in (8,16)
            inverse = 255 if y < HUD and profile == "std" and value("weather") == 3 and not hint else 0
            glyph = bytes(((v*2) & 255) ^ inverse for v in font)
            assert g.read(0x9000 + (col+offset)*256 + y, 8) == glyph, (profile, col, y, label)

    def turn(number, angle, power):
        assert (value("playerNumber"), value("angleIndex"), value("powerIndex")) == (number, angle, power)
        assert (value("tankPage") < 0xA8) == (number == 1)
        for i, col in enumerate((0, 37), 1):
            text_at(col, 0, f"PLAYER {i}")
            text_at(col, 8, "1 SHELL    ")
            score = g.read(layout[("scoreOne", "scoreTwo")[i-1]], 4).decode()
            text_at(col, 16, "SCORE: "+score)

    def capture(phase, ms):
        pc = g.sample_audio(phase, ms)
        assert g.result["audio"][phase]["varied"], (profile, phase, "silent")
        if phase in ("power-up", "power-down", "shot"):
            with wave.open(str(out / (phase + ".wav")), "rb") as wav:
                samples = array.array("h", wav.readframes(wav.getnframes()))
            middle = (max(samples) + min(samples)) / 2
            edges = [i for i in range(1, len(samples)) if samples[i-1] < middle <= samples[i]]
            assert len(edges) >= 18, (profile, phase, len(edges))
            if phase == "shot":
                periods = [b-a for a, b in zip(edges, edges[1:])]
                assert len(set(periods)) >= 15 and max(periods) > 3*min(periods), (profile, periods)
                return pc
            assert ((edges[-1] - edges[-5]) < (edges[4] - edges[0])) == (phase == "power-up")
        return pc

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
        assert sum(1 for i, b in enumerate(field) if geometry[i] == 255 and b not in (0, 255)) > 200
        # Проверяем на снимке реальные цвета нулей и единиц одного экранного байта.
        tiles = g.read(layout["sceneTiles"], 48*32)
        sky_tiles = g.read(layout["skyTiles"], 48*32)
        inks = g.read(layout["tileInks"], 256)
        def ink_rgb(index):
            if profile == "std":
                return tuple(0 if index & bit else 192 for bit in (128, 64, 16))
            if index == 8:
                return (128, 128, 128)
            level = 255 if index & 8 else 192
            return tuple(level if index & bit else 0 for bit in (4, 2, 1))

        soil = g.read(int.from_bytes(g.read(layout["themeTable"], 2), "little"), 3)
        samples = 0
        for col in range(0, 48, 3):
            if min(abs(col-x//8), abs(col-(other[0]-0x90))) <= 1:
                continue
            for y in range(HUD, 256, 3):
                at, cell = col*256+y, col*32+y//8
                if at in particle_bytes:
                    continue
                full = geometry[at] == 255
                if not full and (geometry[at] or not sky_tiles[cell]):
                    continue
                tile = tiles[cell] if full else sky_tiles[cell]
                fg = inks[255-tile if full and y%2 else tile]
                if full and profile != "std" and layout["ROCK_EDGE"] <= tile < layout["FIRST_SKY_TILE"]:
                    layer = (y >= 176) + (y >= 232)
                    material = soil[layer]
                    fg = (fg & 240) | (inks[material] >> 4)
                bg = (0, 0, 0) if profile == "std" else ink_rgb(fg & 15)
                fg = ink_rgb(fg if profile == "std" else fg >> 4)
                bits = field[at]
                if bits in (0, 255):
                    continue
                for bit, expected in ((bits, fg), (255^bits, bg)):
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
            tile = tiles[col*32+my//8]
            under = g.read(layout["tileBits"]+8*tile+(my%8), 1)[0] if mask == 255 else mask
            assert bool((field[pos] ^ under) & (128 >> (mx%8))) == (not bool(mask & (128 >> (mx%8)))), (profile, muzzle)
        g.frame(f"landscape-{value('weather')}-{value('sceneTheme')}")
        for i, col in enumerate((0, 37), 1):
            inverse = profile == "std" and value("weather") == 3
            color = hull if i == value("playerNumber") and not inverse else (192, 192, 192)
            for y in (0, 8, 16):
                colors = {c for _, c in rgb.crop((8*col, y, 8*(col+(8 if y == 0 else 11)), y+8)).getcolors()}
                assert color in colors and len(colors) == 2, (profile, i, y, colors)
        for col in (13, 19, 25, 31):
            assert ((192, 192, 192) if inverse else hull) in {c for _, c in rgb.crop((8*col, 0, 8*(col+3), 8)).getcolors()}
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
    turn(1, 27, 10)
    assert value("hintVisible") == 0
    for digit, name in enumerate(("NUKE", "SHELL", "HEAVY", "CLUSTER", "BOUNCER", "NAPALM", "LASER", "SCATTER", "MLRS", "PARACHUTE")):
        g.key(str(digit))
        assert value("weaponIndex") == digit, (profile,digit,value("weaponIndex"),g.regs()["pc"],value("lastKey"))
        text_at(0, 8, f"{digit} {name:<9}")
        assert bool(value("hintVisible")) == (digit == 6)
    g.key("1")
    for arrow, coarse, fine in (("right",27,1), ("left",27,0)):
        g.call("kbd_send", keys=["shift",arrow], action="tap", duration_ms=120)
        g.advance(160)
        assert (value("angleIndex"),value("angleFine")) == (coarse,fine), (profile,arrow,value("angleIndex"),value("angleFine"))
    g.key("6")
    text_at(13,8,"HOLD SHIFT FOR PRECISE")
    g.call("kbd_send", keys=["shift","right"], action="tap", duration_ms=120)
    g.advance(160)
    assert (value("angleIndex"),value("angleFine")) == (27,1)
    g.call("kbd_send", keys=["shift","left"], action="tap", duration_ms=120)
    g.advance(160)
    assert (value("angleIndex"),value("angleFine")) == (27,0)
    # От горизонтали проводим прицел вниз до предела через штатный ввод.
    g.write(layout["angleIndex"],bytes([36]))
    for _ in range(9):
        g.key("right")
    assert (value("angleIndex"),value("angleFine")) == (45,0)
    text_at(layout["ANGLE_COL"]+6,0,"-45")
    g.key("1")
    assert value("angleIndex") == 36
    g.write(layout["angleIndex"],bytes([27]))
    setting("right", "angleIndex", 1, ("ratchet", "ratchet"))
    setting("left", "angleIndex", -1)
    setting("up", "powerIndex", 1, ("powerBeep", "power-up"))
    setting("down", "powerIndex", -1, ("powerBeep", "power-down"))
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
            for y in range(max(24, cy-10), min(256, cy+11)):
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
    ticks = []
    initial_mass = sum(v.bit_count() for v in restored)
    for step in range(256):
        begin = g.call("cpu_state")["cpu_ticks"]
        end_pc = int.from_bytes(g.read(g.regs()["sp"], 2), "little")
        assert g.seek(end_pc), "fallStep return"
        ticks.append(g.call("cpu_state")["cpu_ticks"] - begin)
        if step == 0:
            g.frame("fall")
        if g.regs()["af"] >> 8 == 0:
            break
        if step == 0:
            g.points(layout["fallStep"])
            assert capture("gravel", 120) == layout["fallStep"]
        else:
            assert g.seek(layout["fallStep"]), "next fall step"
    else:
        raise AssertionError("Грунт не стабилизировался за высоту экрана")
    assert sum(v.bit_count() for v in g.read(layout["terrainMask"], 12288)) == initial_mass
    assert g.seek(layout["controls"]), "aim after settling"
    g.points()
    g.advance(160)
    after = g.read(layout["terrainMask"], 12288)
    lost = sum(v.bit_count() for v in before) - sum(v.bit_count() for v in after)
    assert lost > 0, ("crater", lost)
    g.frame("after")
    turn(2, 9, 10)
    setting("up", "powerIndex", 1)
    player_frame("aim-left")
    g.points(layout["flightFrame"])
    g.key("space", settle=0)
    assert g.seek(layout["flightFrame"]), "backward shot"
    signed = lambda name: int.from_bytes(g.read(layout[name], 2), "little", signed=True)
    assert signed("muzzleX") > 192 and signed("speedX") < 0 and signed("speedY") < 0
    start_x = signed("shotX")
    assert g.seek(layout["flightFrame"]) and signed("shotX") < start_x
    assert g.seek(layout["controls"]), "aim after backward shot"
    g.points()
    g.advance(160)
    turn(1, 27, 10)
    for _ in range(14):
        setting("left", "angleIndex", -1)
    for _ in range(8):
        setting("up", "powerIndex", 1)
    g.points(layout["stepShot.miss"])
    g.key("space", settle=0)
    assert g.seek(layout["stepShot.miss"]), "shot leaves the left edge"
    assert g.seek(layout["controls"]), "turn after a miss"
    turn(2, 9, 11)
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
    turn(2, 9, 11)

    # В частной ОЗУ подменяем только четыре байта дескриптора. Пробел идёт
    # через обычный игровой вход; ни EXE, ни образ H: не меняются.
    weapon = layout["basicShot"]
    original = g.read(weapon, 4)
    scores = [0, 0]
    for radius, period in ((120, 0), (2, 13), (12, 0), (12, 0)):
        shooter = value("playerNumber")
        ground, sky = value("sceneTheme"), value("weather")
        g.write(weapon, layout["ringEffect"].to_bytes(2, "little") + bytes((radius, period)))
        start_pc = layout["ringEffect.ring"]
        g.points(start_pc)
        g.key("space", settle=0)
        assert g.regs()["pc"] == start_pc or g.seek(start_pc)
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
            assert value("deadMask") == shooter, (profile, "self hit", value("deadMask"))
            assert g.seek(layout["animateTankBursts.visible"], ms=60000)
            g.frame("tank-flash")
            assert g.seek(layout["animateTankBursts.visible"], check=lambda:
                          int.from_bytes(g.read(layout["burstData"], 2), "little") == layout["burst5"])
            g.frame("tank-fragments")
            assert g.seek(layout["roundResult.pause"], ms=60000), "round result"
            winner = 3-shooter
            scores[winner-1] += 1
            text_at(17, 124, f"PLAYER {winner} WIN!")
            text_at((0, 37)[winner-1], 16, f"SCORE: {scores[winner-1]:4d}")
            g.frame(f"winner-{winner}")
        assert g.seek(layout["controls"], ms=60000)
        if radius >= 12:
            assert value("sceneTheme") != ground and value("weather") != sky
            turn(3-shooter, 9 if shooter == 1 else 27, 10)
            player_frame(f"next-map-{sum(scores)}")
        g.points()
        g.advance(160)
    # Кратер под опорой: корпус цел, а под ним остаётся тонкий слой земли.
    page, y0 = value("tankPage"), value("tankY")
    g.write(weapon, layout["ringEffect"].to_bytes(2, "little") + bytes((10, 0)))
    g.write(layout["muzzleX"], ((page-0x90)*8+3).to_bytes(2, "little"))
    g.write(layout["muzzleY"], bytes((y0+17,)))
    g.points(layout["terrainClose.wait"])
    g.key("space", settle=0)
    assert g.seek(layout["terrainClose.wait"], check=lambda: value("tankY") > y0)
    y1 = value("tankY")
    assert value("deadMask") == 0 and g.read(page*256+y1+1, 4) == bytes.fromhex("3c ff ff 7e")
    g.frame("tank-fall")
    assert g.seek(layout["terrainClose.wait"], check=lambda: value("tankY") == y1+1)
    assert g.seek(layout["controls"])
    y2 = g.read(layout["otherTank"]+1, 1)[0]
    assert y2 > y1 and g.read(layout["terrainMask"]+(page-0x90)*256+y2+5, 1)[0], (y0, y1, y2)
    g.frame("tank-landed")
    g.write(weapon, original)
    g.points()
    g.advance(160)
    # Из штатного меню запускаем каждый тип. В частной машине одинаковая
    # площадка и точка пуска позволяют сравнить радиусы, цвет диска и разлёт.
    for digit, marker in ((2,"ringEffect.ringsDone"), (3,"flightFrame"), (4,"ricochetEffect.bounce"),
                          (5,"flowEffect.lit"), (6,"beamEffect.hold"), (0,"ringEffect.ring"),
                          (7,"seedPieces.frame"), (8,"seedPieces.launch"), (9,"flightFrame")):
        g.points()
        g.advance(160)
        g.key(str(digit))
        assert value("weaponIndex") == digit, (profile,digit,value("weaponIndex"),g.regs()["pc"],value("lastKey"))
        g.write(layout["angleIndex"], bytes([36]))
        g.write(layout["powerIndex"], bytes([4]))
        g.write(layout["muzzleX"], (134).to_bytes(2,"little"))
        g.write(layout["muzzleY"], bytes([116]))
        # Ровный участок грунта и стенка на пути горизонтального луча.
        mask = bytearray((bytes(148)+bytes([255])*108)*24)
        mask[16*256+96:16*256+148] = bytes([255])*52
        if digit == 5:
            mask[:] = bytes(len(mask))
            for x in range(192):
                at, bit = x//8*256, 128 >> (x%8)
                for y in range(134+x//4,256):
                    mask[at+y] |= bit
        g.write(layout["terrainMask"]+16*256, bytes(mask))
        if digit in (2,0):
            g.write(layout["surfaceInk"], bytes([layout["SPARK_YELLOW" if digit == 2 else "SPARK_WHITE"]]))
        g.points(layout[marker])
        g.key("space", settle=0)
        assert g.regs()["pc"] == layout[marker] or g.seek(layout[marker], ms=60000), (profile,digit,marker)
        if digit == 0:
            g.points()
            capture("nuke-expansion",200)
            assert g.seek(layout["ringEffect.ringsDone"],ms=60000)
        if digit == 3:
            text_at(13, 8, "PRESS SPACE TO SPLIT")
            assert g.seek(layout["flightFrame"], check=lambda: value("chuteState") == 2)
            g.points(layout["seedPieces.frame"])
            g.key("space", settle=0)
            assert g.regs()["pc"] == layout["seedPieces.frame"] or g.seek(layout["seedPieces.frame"])
        if digit in (3,7):
            assert value("pieceCount") == (4 if digit == 7 else 3)
            for _ in range(3):
                assert g.seek(layout["seedPieces.frame"])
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
            text_at(13, 8, "PRESS SPACE TO DEPLOY")
            assert g.seek(layout["flightFrame"], check=lambda: value("chuteState") == 2)
            g.points(layout["canopyErase"])
            g.key("space", settle=0)
            assert g.seek(layout["canopyErase"], check=lambda: value("chuteState") == 3)
            x = g.read(layout["pixelX"],2)
            y = value("pixelY")
            assert g.seek(layout["canopyErase"], check=lambda: value("pixelY") == y+2)
            assert g.read(layout["pixelX"],2) == x
            g.frame("parachute")
        if digit == 4:
            assert g.seek(layout["ricochetEffect.rebound"])
            start_y = value("pixelY")
            for _ in range(4):
                assert g.seek(layout["flightFrame"])
            assert value("pixelY") <= start_y+2
            g.frame(f"weapon-{digit}-rebound")
        if digit == 5:
            for _ in range(20):
                assert g.seek(layout["flowEffect.lit"])
            g.frame("weapon-5-flow")
        if digit in (2,6,0):
            g.frame(f"weapon-{digit}")
        if digit in (2,0):
            assert value("flashColor") == (15 if digit == 2 else 14)
            with Image.open(out / f"weapon-{digit}.png") as frame:
                palette = dict((color,n) for n,color in frame.convert("RGB").getcolors())
                level = 192 if profile == "std" else 255
                color = (level,level,level if digit == 2 else 0)
                assert palette.get(color,0) > value("ringRadius")**2, (profile,digit,palette)
        if digit == 0:
            assert g.seek(layout["settleNuke"],ms=60000)
            assert g.seek(layout["nukePulse"])
            g.points()
            capture("nuke-gravel",250)
        assert any(g.seek(layout["controls"], ms=60000) for _ in range(3)), (profile,digit,"turn")
    # Правый танк уничтожает парашютом левый со Scatter или РСЗО.
    for weapon in (7,8):
        g.points()
        g.advance(200)
        for name,page,number,loadout in (("tankPage",0xb8,2,9),("otherTank",0x96,1,weapon)):
            g.write(layout[name],bytes([page,160,18,0,52,0,118,number,0,loadout,0,0,0]))
        g.write(layout["terrainMask"], (bytes(165)+bytes([255])*91)*48)
        g.points(layout["flightFrame"])
        g.key("space",settle=0)
        assert g.seek(layout["flightFrame"],check=lambda: value("chuteState") == 2)
        g.points(layout["deploymentBurst"])
        g.key("space",settle=0)
        assert g.regs()["pc"] == layout["deploymentBurst"] or g.seek(layout["deploymentBurst"])
        if weapon == 8:
            assert g.seek(layout["rocketBurst"],ms=60000)
            g.write(layout["seed"], bytes.fromhex("3d a7"))
            assert g.seek(layout["seedPieces.frame"])
            slots = layout["flightSlots"]
            size = layout["PIECE_SIZE"]
            for i in range(4):
                assert g.read(slots+i*size,4) == (51*64).to_bytes(2,"little")+(162*64).to_bytes(2,"little")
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
            assert origin[:3] == bytes([51,0,162]) and origin[5] == 6, (profile,origin)
            assert g.seek(layout["roundResult"],ms=60000)
            assert value("effectCount") == 5
            for i in range(1,5):
                x = int.from_bytes(g.read(layout["effectsList"]+7*i,2),"little")
                assert abs(x-51) < 40,(profile,i,x)
        assert g.seek(layout["controls"],ms=60000)
    print(f"{profile}: keyboard arsenal, colored blasts and laser OK", flush=True)
    g.points()
    g.advance(160)
    # На матрице original верхняя левая клавиша RAMFOS (1Bh) соответствует F1 Emu80.
    g.key("f1" if profile == "ramfos" else "esc", settle=0)
    assert g.shell(), "return to NC"
    print(f"{profile}: removed {lost} pixels, {len(ticks) - 1} falling frames, "
          f"fallStep {min(ticks)}..{max(ticks)} T; arrows, animated fall and new round OK", flush=True)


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
