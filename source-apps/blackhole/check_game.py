"""Побайтовая сверка поля и граничных состояний игрового EXE в модели 8080."""
from pathlib import Path
import struct
import subprocess

import math

import game

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "bin/blackhole"


def check(ticks, profile="mx"):
    path = ROOT / "bin/BlkHole"
    print("8080", profile, flush=True)
    s = game.symbols(OUT / "std.sym" if profile == "std" else path.with_suffix(".sym"))
    n = s["BH_N"]
    word = lambda i: struct.pack("<H", i)
    mem = bytearray([0xA5])*65536
    raw = path.with_suffix(".exe").read_bytes()[32:]
    mem[:len(raw)] = raw
    assert len(mem) == 65536
    mem[s["KEY_B"]] = 255
    mem[0xc000:0xff00] = bytes([0x55]) * 0x3f00
    stars = bytearray(12288)
    for i, (address,) in enumerate(struct.iter_unpack("<H", (OUT / "stars.bin").read_bytes())):
        stars[address-0x9000] |= 128 >> (i//8)
    ring = (OUT / "ring.bin").read_bytes()
    glints = (OUT / "glints.bin").read_bytes()

    def light(screen, level, phase, x, y):
        if phase == 255:
            return
        start = (8*level+phase)*10
        for u, v in struct.iter_unpack("BB", glints[start:start+10]):
            col, bit = divmod(x-11+u, 8)
            addr = 256*col+y-8+v
            assert screen[addr] & (128 >> bit), (level, phase, x, y, u, v)
            screen[addr] |= (0x1c0 >> bit) & 255

    # Испытательный код занимает область загрузчика за пределами игры.
    stub = 0x8c00
    def run(state, code, stop=stub+256, temporary=False):
        ram = bytearray(state)
        program = b"\x31" + word(s["STACK_TOP"]) + code + b"\xc3" + word(stop)
        ram[stub:stub+len(program)] = program
        (OUT / "scene.bin").write_bytes(ram)
        r = subprocess.run([ticks, "-m8080", "-pc", f"{stub:x}", "-end", f"{stop:x}",
                            "-counter", "210000000", "-output", "painted.bin", "scene.bin"],
                           cwd=OUT, check=True, capture_output=True, timeout=10)
        data = (OUT / "painted.bin").read_bytes()
        assert data[65542:65544] == word(stop)
        assert data[0xc000:0xff00] == ram[0xc000:0xff00]
        assert data[0x8c00:0x9000] == ram[0x8c00:0x9000]
        if n <= 40:
            assert data[0x38a0:0x38b0] == ram[0x38a0:0x38b0]
        if temporary and call("diskField") not in code:
            assert data[0x4000:0x5000] == ram[0x4000:0x5000]
        if code == platform_init and profile == "std":
            # В хвосте образа ещё лежит код монитора. Он тоже получает порты STD.
            ref = (OUT / "std.i80").read_bytes()
            assert data[0x4000:len(ref)] == ref[0x4000:]
            assert data[len(ref):s["ringBits"]] == ram[len(ref):s["ringBits"]]
        elif not temporary and code not in (call("prepare"), call("diskField")) and stop not in (s["titleWait"], s["takeTimer"]):
            assert data[0x4000:s["ringBits"]] == ram[0x4000:s["ringBits"]]
        return bytearray(data[:65536]), int(r.stdout.strip())

    def call(name):
        return b"\xcd" + word(s[name])

    def set_xy(state, i, x, y):
        for axis, coord in enumerate((x, y)):
            struct.pack_into("<H", state, 0x3000+axis*256+2*i, coord*64)

    def xy(state, i):
        return [struct.unpack_from("<H", state, 0x3000+a*256+2*i)[0]//64 for a in range(2)]

    def counts(state):
        return tuple(state[s[k]] for k in ("remaining", "eaten", "lost"))

    def mass(state):
        return struct.unpack_from("<H", state, s["holeMass"])[0]

    def check_header(state):
        index = state[s["mapIndex"]]
        name = ("GALAXY", "CLUSTER", "SOLAR SYSTEM", "TWIN GALAXY", "BINARY STAR")[index].center(12)
        text = name + f" LEFT {n:02d} EATEN 00 LOST 00 SCORE 000"
        assert len(text) == 47
        for col, letter in enumerate(text, 1):
            address = 0x9003+256*col
            assert state[address:address+7] == bytes(row << 2 for row in bytes.fromhex(game.FONT[letter]))

    def verify(state, level):
        cx, cy = [state[s[k]]*4 for k in ("cameraX", "cameraY")]
        x, y = xy(state, n)
        x, y = x-cx, y-cy
        origin = ((x-11)//8)*256+y-8
        offset = (level*8+((x-11) % 8))*72
        expected = bytearray(12288)
        for col in range(4):
            addr = origin + col*256
            expected[addr:addr+18] = ring[offset+18*col:offset+18*(col+1)]
        light(expected, level, state[s["ringPhase"]], x, y)
        for i in range(n):
            x, y = xy(state, i)
            if x == y == 0:
                continue
            x, y = x-cx, y-cy
            if 0 <= x < 384 and 16 <= y < 256:
                size = 1 if (state[s["mapIndex"]] == 2 and i >= 9 or state[s["mapIndex"]] == 4 and i >= 10) else 2
                for x1 in range(x, min(384, x+size)):
                    for y1 in range(min(254, y), min(254, y)+size):
                        expected[(x1//8)*256+y1] |= 128 >> (x1 % 8)
            else:
                col, row = min(47, max(0, x//8)), min(251, max(16, y//4*4))
                if 0 <= x < 384:
                    direction = int(y >= 256)
                else:
                    direction = (2 if 16 <= y < 256 else 4 if y < 16 else 6)+int(x >= 384)
                for j in range(5):
                    expected[col*256+row+j] |= state[s["arrows"]+direction*5+j]
        bad = []
        for i, mask in enumerate(expected):
            if i % 256 < 14:
                continue
            actual = state[0x9000+i]
            if actual != (mask or stars[i]) and actual != (mask | stars[i]):
                bad.append((hex(i+0x9000), mask, actual))
        assert not bad, (level, bad[:8])

    # Модель не отражает порт FF00h. Для STD подаём результат пробы,
    # для RAMFOS проходим распознавание MX с заведомо чужой таблицей.
    mode = s["IMAGE_MODE_MXOS"] if profile == "mx" else game.LEGACY[profile][1]
    if profile == "ramfos":
        platform_init = call("platformInit")
    else:
        platform_init = b"\x3e"+bytes([mode])+call("selectPlatform")
    if profile == "mx":
        # Одного совпадения FF00h с первой пробой 55h недостаточно для STD.
        vectors = mem.copy()
        vectors[0xff00] = 0x55
        for addr in range(s["mx_callPacket"], s["mx_setMemTop"]+1, 3):
            vectors[addr] = 0xc3
        detect = call("gameDetectPlatform")+b"\x32"+word(s["machineMode"])
        for last, expected in ((0xc3, "IMAGE_MODE_MXOS"), (0, "IMAGE_MODE_RF")):
            vectors[s["mx_setMemTop"]] = last
            result, _ = run(vectors, detect)
            assert result[s["machineMode"]] == s[expected]
            assert result[s["IO_KEYB_A"]] == 0 and result[s["IO_KEYB_MODE"]] == 0x82
    mem, _ = run(mem, platform_init)
    assert mem[s["machineMode"]] == mode
    if profile != "mx":
        alt = (OUT / "std.i80").read_bytes() if profile == "std" else raw
        start, size = s["legacyImage"], s["legacySize"]
        assert mem[s["mxOverlay"]:s["mxOverlay"]+size] == alt[start:start+size]
    title, _ = run(mem, b"\xc3"+word(s["splash"]), s["titleWait"])
    extra = (OUT / "solar.bin").read_bytes()+(OUT / "header.bin").read_bytes()
    assert title[s["solarField"]:s["solarField"]+len(extra)] == extra
    # Исключаем LD SP, вызов и конечный переход. Для бликов ещё и MVI A,0.
    _, glint_ticks = run(title, b"\x3e\x00"+call("ringGlints"))
    _, idle_ticks = run(title, call("animateRing"))
    print("ringGlints", glint_ticks-44, "animateRing", idle_ticks-37)
    points = s["TITLE_COUNT"]
    assert points == 138
    x0, y0 = s["TITLE_X"], s["TITLE_Y"]
    def page(address):
        return title[address:address+points]
    assert page(x0+256)+page(y0+256) == (OUT / "title.bin").read_bytes()
    assert not any(page(x0)+page(y0))
    for axis, center in (("screenX", 192), ("screenY", 128)):
        assert title[s[axis]:s[axis]+2] == word(center*128)
    assert title[s["oldRing"]:s["oldRing"]+2] == word(0xa678)
    for j in range(64):
        for i in range(64):
            x, y = 4*i-126, 4*j-126
            r2 = x*x+y*y
            addr = 0x4000+256*(j % 32)+128*(j//32)+2*i
            for pos, u in enumerate((x, y)):
                force = 1024*896*abs(u)/(r2+100)**1.5
                index = 128 if r2 <= 40 else round(math.sqrt(force))*(1 if u < 0 else -1)
                assert title[addr+pos] == index & 255, (i, j, pos, index, title[addr+pos])

    def disk_mass(state):
        return struct.unpack_from("<H", state, s["diskMass"])[0]

    def vector(state, i):
        return [state[p+i]+256*state[p+i+256] for p in (x0, y0, s["TITLE_VX"], s["TITLE_VY"])]

    def advance(probe, m):
        x, y, vx, vy = probe
        if y < 256:
            return False
        dx, dy = x//1024*4-126, y//1024*4-126
        r2 = dx*dx+dy*dy
        if r2 <= 40:
            probe[1] = 0
            return True
        def pull(u):
            i = round(math.sqrt(1024*896*abs(u)/(r2+100)**1.5))
            return ((i*i*m+128)//256)*(1 if u < 0 else -1)
        vx, vy = (vx+pull(dx)) & 65535, (vy+pull(dy)) & 65535
        x += (vx+32768) % 65536-32768
        y += (vy+32768) % 65536-32768
        probe[:] = x, y if 256 <= x < 255*256 and 256 <= y < 255*256 else 0, vx, vy
        return False

    def compare_disk(state, expected, m):
        assert disk_mass(state) == m, (disk_mass(state), m)
        for i, p in enumerate(expected):
            actual = vector(state, i)
            if p[1] >= 256:
                assert p == actual, (i, p, actual)
            else:
                assert actual[1] < 256, (i, p, actual)

    assert disk_mass(title) == s["DISK_MASS"] == 64
    probes = [vector(title, i) for i in range(points)]
    control = [p.copy() for p in probes]
    growing, fixed = 64, 64

    def relative(x, y, cx, cy):
        return ((x-cx+256)*128, (y-cy+256)*128)

    def toggle(screen, ring_only, x, y, side):
        if 0 <= x < 384 and 0 <= y < 256:
            for xx in range(x, min(384, x+side)):
                for yy in range(y, min(256, y+side)):
                    addr = 256*(xx//8)+yy
                    if not ring_only[addr]:
                        screen[addr] ^= 128 >> (xx % 8)

    def verify_title(prompt=False):
        screen = bytearray(12288)
        for col in range(4):
            addr = 0x1678+256*col
            src = (5*8+5)*72+18*col
            screen[addr:addr+18] = ring[src:src+18]
        ring_only = screen.copy()
        light(screen, 5, title[s["ringPhase"]], 192, 128)
        for i, mask in enumerate(stars):
            assert not mask or mask != screen[i]
            if not screen[i]:
                screen[i] = mask
        for x, y, _, _ in probes:
            if y >= 256:
                toggle(screen, ring_only, x//256+64, y//256, 2)
        if prompt:
            for col, letter in enumerate("PRESS ANY KEY TO START", 13):
                addr = 256*col+233
                assert not any(screen[addr:addr+7])
                screen[addr:addr+7] = bytes(row << 2 for row in bytes.fromhex(game.FONT[letter]))
        assert title[0x9000:0xc000] == screen

    verify_title(prompt=True)
    title[s["KEY_B"]] = 0xfb
    title, _ = run(title, b"\xc3"+word(s["titleWait"]), s["titleFrame"], temporary=True)
    title[s["KEY_B"]] = 255
    assert title[s["phaseSeed"]] == 1
    verify_title()
    fly = call("titleMove")+call("starColors")
    first, ticks_first = run(title, b"\xc3"+word(s["titleFrame"]), s["titleMove.next"], temporary=True)
    assert first[0x9000:0xc000] != title[0x9000:0xc000]
    print("title first", ticks_first-20)
    for steps in (1, 200, 200):
        for _ in range(steps):
            growing += sum(advance(p, growing) for p in probes)
            fixed += sum(advance(p, 64) for p in control)
        code = b"\x06"+bytes([steps])+b"\xc5"+fly+b"\xc1\x05\xc2"+word(stub+5)
        previous = title
        title, t = run(title, code, temporary=True)
        assert title[0x4000:0x6000] == previous[0x4000:0x6000]
        compare_disk(title, probes, growing)
        active = sum(bool(v) for v in page(y0+256))
        verify_title()
        print("title", steps, active, growing-64, fixed-64, t)
        assert 0 < active <= points-(growing-64)
    assert growing > fixed > 64
    # Максимальная масса диска больше байта. Проверяем и переход 255 → 256.
    scaled = title.copy()
    for m in (64, 255, 256, 320):
        struct.pack_into("<H", scaled, s["diskMass"], m)
        scaled, _ = run(scaled, call("scaleDisk"), temporary=True)
        for i in range(-64, 65):
            addr = s["DISK_PULL"]+(i & 255)
            actual = scaled[addr]+256*scaled[addr+256]
            value = (i*i*m+128)//256
            assert actual == ((-value if i < 0 else value) & 65535)
    mem, cycles = run(title, call("prepare"))
    print("prepare", cycles-37)
    for level, count in enumerate((0, 1, 3, 7, 15, 31)):
        temp, _ = run(mem, b"\x3e"+bytes([count])+call("setSize"))
        start = s["ringBits"]
        assert temp[start:start+576] == ring[576*level:576*(level+1)]
        # Все 384 сочетания размера, сдвига и фазы проверяем без звёзд.
        for shift in range(8):
            temp[s["screenX"]:s["screenX"]+2] = word((171+shift)*128)
            temp[s["screenY"]:s["screenY"]+2] = word(108*128)
            seen = set()
            for phase in range(8):
                drawn, _ = run(temp, call("drawRing")+b"\x3e"+bytes([phase])+call("ringGlints"))
                expected = temp[0x9000:0xc000]
                for col in range(4):
                    address = 256*(20+col)+100
                    p = (8*level+shift)*72+18*col
                    expected[address:address+18] = ring[p:p+18]
                light(expected, level, phase, 171+shift, 108)
                assert drawn[0x9000:0xc000] == expected, (level, shift, phase)
                seen.add(bytes(expected))
            assert len(seen) == 8, (level, shift, len(seen))
    flash = mem.copy()
    flash[s["flash"]] = 4
    for left, color in zip((3, 2, 1, 0, 0), (s["WHITE"], s["WHITE"], s["CYAN"], s["CYAN"], s["YELLOW"])):
        flash, _ = run(flash, call("ringInk"))
        assert flash[s["flash"]] == left and flash[s["INK_PORT"]] == color
    force = bytearray(s["CLEAR_END"]-0x4000)
    for y in range(-12, 13):
        for x in range(-12, 13):
            force[9216+96*y+x] = round(64*x/(x*x+y*y+9)**1.5) & 255
    assert mem[0x4000:s["CLEAR_END"]] == force
    # Эталон cloud.bin соответствует нулевой фазе независимо от ожидания клавиши.
    mem[s["phaseSeed"]] = 0
    scene, _ = run(mem, b"\xc3"+word(s["newGame"]), s["startFrameClock"])
    assert counts(scene) == (n, 0, 0)
    check_header(scene)
    for p in range(0x3000, 0x3400, 256):
        length = 2*(n+int(p < 0x3200))
        assert scene[p:p+length] == (OUT / 'cloud.bin').read_bytes()[p-0x3000:p-0x3000+length]
    verify(scene, 0)
    base = scene.copy()
    # Кольцо и область захвата привязаны к карте. Проверяем переходы
    # независимо от того, сколько тел было поглощено в одном кадре.
    for index in range(5 if n == 40 else 1):
        test = base.copy()
        test[s["mapIndex"]] = index
        test[s["starBytes"]] = index if index in (2, 4) else 0
        for taken in (0, 1, 2, 3, 6, 7, 14, 15, 30, 31, 39):
            test[s["eaten"]] = taken
            test, _ = run(test, b"\x3e"+bytes([taken])+call("captureSize"))
            if index in (2, 4):
                level, limit = (4, 26) if taken < 7 else (5, 37)
            else:
                level = min(5, (taken+1).bit_length()-1)
                limit = (2, 3, 4, 5, 7, 10)[level]
            assert test[s["collect.limit"]+1] == limit
            assert test[s["ringBits"]:s["ringBits"]+576] == ring[576*level:576*(level+1)]
    # Границы четырёх зон и комбинации премий, включая повторный collect.
    for dx, dy, value in ((0, 0, 1), (60, 0, 1), (0, 64, 2), (-100, -80, 3),
                          (0, -128, 3), (188, 0, 3), (-192, 0, 4), (240, 240, 4)):
        probe = base.copy()
        probe[0x3000:0x3400] = bytes(1024)
        for i in range(n+1):
            set_xy(probe, i, 512+dx, 512+dy)
        probe, _ = run(probe, call("collect")*2)
        assert counts(probe) == (0, n, 0)
        assert mass(probe) == s["CLOUD_MASS"]+n
        assert probe[s["score"]] == min(254, n*value+90)
        assert (probe[s["fullBonus"]], probe[s["timeBonus"]]) == (40, 50)
        if n == 40 and value == 4:
            assert probe[s["score"]] == 250
    probe = base.copy()
    if profile != "std":
        probe[s["clockBase"]:s["clockBase"]+2] = word(500)
        for interval, bonus in ((1000, 50), (32000, 50), (6999, 50), (1, 49), (30000, 49), (30000, 48)):
            probe, _ = run(probe, b"\x21"+word((500-interval) & 65535)+call("trackTime"))
            assert probe[s["timeBonus"]] == bonus
        probe[s["timeBonus"]] = 0
        probe, _ = run(probe, call("trackTime"))
        assert probe[s["timeBonus"]] == 0
    start_clock = (b"\x3e"+bytes([mode])+b"\x21"+word(100)
                   +b"\x06"+bytes([s["GAME_PIT_RATE"]])+call("gamePitStart"))
    # Без ВИ53 все три пути ведут к программной паузе. В MXOS2 проверяем
    # отказ TIMER_RAW и освобождение после неудачной пробы неподвижных часов.
    probe = base.copy()
    if profile == "mx":
        def service(addr, code):
            probe[s[addr]:s[addr]+len(code)] = code

        service("io_pitGetPort", b"\x21"+word(s["IO_PIT_CH0"])+b"\xb7\xc9")
        service("io_pitRead", b"\x21\x00\x00\xc9")
        for flag, expected in ((b"\x37", "TIMER_RAW"), (b"\xb7", "TIMER_RELEASE")):
            # Сохраняем номер операции и пропускаем слово после CALL.
            service("mx_callRegs", b"\x32\x90\xff\xe1\x23\x23\xe5"+flag+b"\xc9")
            step, _ = run(probe, start_clock)
            assert step[0xff90] == s[expected]
            assert not step[s["gamePitActive"]] and not step[s["gamePitOwned"]]
        # Имитация чтения CH2 с переходом через ноль. Растущий счётчик
        # и единственную загрузку регистра без дальнейшего хода отклоняем.
        for delta, active in ((b"\x2b", 1), (b"\x23", 0), (b"\x21\xff\xff", 0)):
            probe[0xff92:0xff94] = word(1)
            service("io_pitRead", b"\x2a\x92\xff"+delta+b"\x22\x92\xff\x7d\xc9")
            step, _ = run(probe, start_clock)
            assert step[s["gamePitActive"]] == step[s["gamePitOwned"]] == active
            assert step[0xff90] == (s["TIMER_RAW"] if active else s["TIMER_RELEASE"])
            stopped, _ = run(step, call("gamePitStop"))
            assert stopped[0xff90] == s["TIMER_RELEASE"]
            assert not stopped[s["gamePitOwned"]] and not stopped[s["gamePitActive"]]
            stopped[0xff90] = 0xff
            again, _ = run(stopped, call("gamePitStop"))
            assert again[0xff90] == 0xff
    else:
        probe, _ = run(probe, start_clock)
        if profile == "std":
            pit = slice(s["IO_PIT_CH0"], s["IO_PIT_CONTROL"]+1)
            assert probe[pit] == base[pit]
    assert not probe[s["gamePitActive"]]
    probe[s["collect.before"]+1] = n
    step, _ = run(probe, b"\xc3"+word(s["frameReady"]), s["frame"])
    assert step[s["elapsed"]] == 1
    _, ticks_hold = run(probe, b"\xc3"+word(s["finalFrame"]), s["roundOver"])
    assert 2950000 < ticks_hold < 3050000
    for steps, bonus in ((39, 50), (1, 49), (40, 48)):
        probe, _ = run(probe, call("softwareFrame")*steps)
        assert probe[s["timeBonus"]] == bonus
    probe[s["elapsed"]] = 39
    probe[s["timeBonus"]] = 0
    probe, _ = run(probe, call("softwareFrame"))
    assert probe[s["timeBonus"]] == 0
    print("software timer OK", ticks_hold-20)
    # СТР и Esc читаются независимо в разных колонках матрицы.
    for row, column in ((0x7f, 0xfe), (0xfb, 0xbf)):
        probe = base.copy()
        probe[s["KEY_B"]] = row
        stopped, _ = run(probe, call("controls"), s["gameExit"])
        assert stopped[s["KEY_A"]] == column
    # При неподвижной дыре стирание поля сохраняет все байты спрайта.
    # При движении общая область старого и нового кадров остаётся до копирования.
    for dx, dy in ((0, 0), (1, 0), (-6, -6), (6, 6), (-4, 3), (3, -5)):
        test = base.copy()
        set_xy(test, n, 744+dx, 648+dy)
        erased, _ = run(test, call("camera")+call("eraseField"))
        addr = struct.unpack_from("<H", test, s["oldRing"])[0]
        new = 0x9000 + ((744+dx-416-11)//8)*256+648+dy-432-8
        for col in range(4):
            for row in range(18):
                p = addr+col*256+row
                inside = 0 <= (p>>8)-(new>>8) < 4 and 0 <= (p & 255)-(new & 255) < 18
                assert erased[p] == (test[p] if inside else 0), (dx, dy, hex(p))
        updated, _ = run(erased, call("drawField"))
        verify(updated, 0)
    # Сравнение с прямой суммой по парам, в том числе у краёв мира.
    # Часть слотов выключена, дыра находится в самом скоплении.
    trial = base.copy()
    set_xy(trial, n, 523, 498)
    for i, point in enumerate(((180, 180), (840, 840), (180, 840), (840, 180))):
        set_xy(trial, i, *point)
    for i in range(4, n, 7):
        for p in range(0x3000, 0x3400, 256):
            struct.pack_into("<H", trial, p+2*i, 0)
    k, m = s["BH_K"], s["BH_M"]
    start_mass = s["CLOUD_MASS"]
    assert mass(base) == start_mass == 5*k
    for phase in range(k):
        expected = trial.copy()
        q = [xy(trial, i) for i in range(n+1)]
        for i in range(n):
            if q[i] == [0, 0]:
                continue
            for axis in (0, 1):
                at = 0x3000+axis*256+2*i
                v = struct.unpack_from("<h", trial, at+512)[0]
                for j in range(n+1):
                    if q[j] == [0, 0] or (j != n and (i//m+j//m) % k != phase):
                        continue
                    dx, dy = [q[j][a]//8-q[i][a]//8 for a in (axis, 1-axis)]
                    v += (start_mass//k if j == n else 1)*round(64*dx/(dx*dx+dy*dy+9)**1.5)
                position = struct.unpack_from("<H", trial, at)[0]
                struct.pack_into("<H", expected, at, position+v)
                struct.pack_into("<h", expected, at+512, v)
        trial, _ = run(trial, call("gravityStep"))
        assert trial[0x3000:0x3400] == expected[0x3000:0x3400], phase
    print("Сверены фазы игры с Python", k)
    for level, count in enumerate((0, 1, 3, 7, 15, 31)):
        for phase in range(8):
            set_xy(scene, n, 600+phase, 558)
            for i in range(n):
                x = (-20, 0, 63, 64, 375, 376, 382, 383, 384)[i % 9]
                y = (-1, 16, 189, 251, 252, 255, 256)[(i+phase) % 7]
                set_xy(scene, i, 416+x, 432+y)
            code = b"\x3e"+bytes([count])+call("setSize")+call("camera")+call("eraseField")+call("drawField")
            scene, _ = run(scene, code)
            verify(scene, level)
    for x, y in ((176, 176), (847, 847), (176, 847), (847, 176)):
        set_xy(scene, n, x, y)
        scene, _ = run(scene, call("camera")+call("eraseField")+call("drawField"))
        verify(scene, 5)

    for name in ("normal", "dense", "burst", "arrows", "exit", "bound"):
        scene = base.copy()
        if name != "normal":
            scene[0x3200:0x3400] = bytes(512)
            for i in range(n):
                x, y = 741+i % 7, 666+i//7
                if name == "burst":
                    x, y = 744, 648
                elif name == "arrows":
                    x, y = 805, 730
                elif name in ("exit", "bound"):
                    x, y = 847, 590
                    struct.pack_into("<H", scene, 0x3200+2*i, 192 if name == "exit" else 64)
                set_xy(scene, i, x, y)
        finish = name in ("burst", "exit")
        scene, cycles = run(scene, b"\xc3"+word(s["frame"]), s["finalFrame" if finish else "frameReady"])
        print(name, cycles-20, counts(scene))
        assert counts(scene) == ((0, n, 0) if name == "burst" else (0, 0, n) if name == "exit" else (n, 0, 0))
        if name == "exit":
            assert not scene[s["score"]] and not scene[s["timeBonus"]]
        verify(scene, min(5, (n+1).bit_length()-1) if name == "burst" else 0)
    for alive in (n//2, 8, 4, 3, 2, 1):
        scene = base.copy()
        for i in range(alive, n):
            for p in range(0x3000, 0x3400, 256):
                struct.pack_into("<H", scene, p+2*i, 0)
        scene[s["remaining"]] = alive
        scene[s["eaten"]] = n-alive
        scene, _ = run(scene, call("eraseField")+call("drawField"))
        scene, _ = run(scene, call("gravityStep"))
        scene, cycles = run(scene, b"\xc3"+word(s["frame"]), s["frameReady"])
        print(alive, "active", cycles-20, counts(scene))
    if n == 40:
        # Пробуем тот же машинный код на четыре тела, меняя лишь порог
        # перехода в тестовой копии. Отдельно меряем первый кадр.
        for alive in (1, 2, 3, 4):
            for name, center in (("near", (570, 506)), ("far", (800, 720))):
                scene = base.copy()
                scene[0x3000:0x3400] = bytes(1024)
                set_xy(scene, n, 512, 512)
                for i in range(alive):
                    set_xy(scene, n-1-i, center[0]-i*9, center[1]+i*14)
                scene[s["remaining"]] = alive
                scene[s["eaten"]] = n-alive
                scene[s["holeMass"]:s["holeMass"]+2] = word(start_mass+n-alive)
                if alive == 4:
                    scene[s["gravityStep.precision"]+1] = 5
                scene, _ = run(scene, call("camera")+call("eraseField")+call("drawField"))
                cost = []
                for _ in range(2):
                    scene, t = run(scene, b"\xc3"+word(s["frame"]), s["frameReady"])
                    cost.append(t-20)
                print("fine", alive, name, cost)
                if alive <= s["PRECISE_MAX"]:
                    assert max(cost) < 100000
                assert counts(scene) == (alive, 40-alive, 0)
    # Одновременный вылет и захват, затем повторная проверка неактивных слотов.
    scene = base.copy()
    set_xy(scene, 0, 744, 648)
    set_xy(scene, 1, 141, 200)
    struct.pack_into("<h", scene, 0x3202, -200)
    scene, _ = run(scene, call("collect")*2)
    assert counts(scene) == (n-2, 1, 1)
    assert mass(scene) == start_mass+1
    for _ in range(k):
        scene, _ = run(scene, call("gravityStep")+call("collect"))
        assert counts(scene) == (n-2, 1, 1)
        assert all(not any(scene[p:p+4]) for p in range(0x3000, 0x3400, 256))

    if n in (32, 40, 48):
        # Реальный код 1200 шагов при неподвижной дыре, без периферии.
        code = (b"\x01"+word(1200)+b"\xc5"+call("gravityStep")+call("collect")
                +b"\xc1\x0b\x78\xb1\xc2"+word(stub+6))
        starts = set()
        for phase in range(8 if n == 40 else 1):
            fresh = mem.copy()
            fresh[s["phaseSeed"]] = phase
            start, _ = run(fresh, b"\xc3"+word(s["newGame"]), s["startFrameClock"])
            positions = bytes(start[0x3000:0x3200])
            assert positions not in starts
            if n == 40:
                for offset in (0x3200, 0x3300):
                    assert sum(struct.unpack_from("<40h", start, offset)) == 0
                pts = set(zip(struct.unpack_from("<40H", start, 0x3000), struct.unpack_from("<40H", start, 0x3100)))
                assert len(pts) == 40
                assert len({(x-32768)**2+(y-32768)**2 for x, y in pts}) >= 35
            starts.add(positions)
            verify(start, 0)
            scene, _ = run(start, code)
            print("60 s", phase, counts(scene), xy(scene, 0))
            assert counts(scene) == (n, 0, 0)
            assert max((x-512)**2+(y-512)**2 for x, y in (xy(scene, i) for i in range(n))) < 100**2

    if n == 40:
        # Энергия орбит при неизменном центре. Снимаем и младшие разряды.
        for vy in (230, 290):
            probe = base.copy()
            probe[0x3000:0x3400] = bytes(1024)
            probe[s["remaining"]] = 1
            probe[s["eaten"]] = 39
            probe[s["holeMass"]:s["holeMass"]+2] = word(start_mass+n-1)
            set_xy(probe, 0, 552, 512)
            set_xy(probe, n, 512, 512)
            probe[0x3300:0x3302] = word(vy)
            probe, _ = run(probe, b"\x3e\x27"+call("setSize"))
            samples = []
            track = (b"\x06\x80\xc5\xd5\x06\x10\xc5"+call("gravityStep")+call("collect")
                     +b"\xc1\x05\xc2"+word(stub+12)+b"\xd1\xc1\xeb")
            for axis in range(4):
                track += b"\x3a"+word(s["soloFrac"]+axis)+b"\x77\x23"
                for j in range(2):
                    track += b"\x3a"+word(0x3000+axis*256+j)+b"\x77\x23"
            track += b"\xeb\x05\xc2"+word(stub+8)
            for _ in range(2):
                probe, _ = run(probe, b"\x11\x00\x90"+track)
                assert counts(probe) == (1, 39, 0)
                for pos in range(0x9000, 0x9600, 12):
                    x, y, vx, vel = (int.from_bytes(probe[pos+i:pos+i+3], "little", signed=i>=6)/16384
                                     for i in range(0, 12, 3))
                    r = math.hypot(x-512, y-512)
                    samples.append((r, (vx**2+vel**2)/2-64*(start_mass+n-1)/5/r))
            radii, energies = zip(*samples)
            print("orbit", vy, min(radii), max(radii), min(energies), max(energies))
            assert (18 if vy == 230 else 39) < min(radii) <= max(radii) < 41
            assert max(energies)-min(energies) < .15

        scene = base.copy()
        for index, initial in enumerate((game.cluster(53), game.solar(), game.twin(), game.binary()), 1):
            scene, _ = run(scene, b"\xc3"+word(s["newGame"]), s["startFrameClock"])
            assert scene[s["mapIndex"]] == index
            assert scene[s["starBytes"]] == (index if index in (2, 4) else 0)
            assert mass(scene) == (start_mass if index in (1, 3) else 1000)
            check_header(scene)
            for i, (x, y, vx, vy) in enumerate(initial):
                for page, value in zip(range(0x3000, 0x3400, 256), (32768+x, 32768+y, vx, vy)):
                    at = page+2*i
                    assert scene[at:at+2] == word(value & 65535)
            level = 4 if index in (2, 4) else 0
            verify(scene, level)
            tick, t = run(scene, b"\xc3"+word(s["frame"]), s["frameReady"])
            print("map", index, "frame", t-20)
            verify(tick, level)
            after, cycles = run(scene, code)
            print("map", index, counts(after), "1200 steps", cycles)
            assert counts(after) == (40, 0, 0)
            assert max((x-512)**2+(y-512)**2 for x, y in (xy(after, i) for i in range(n))) < 100**2
            if index == 2:
                solar_initial, solar_tick, solar_end = scene, tick, after
            if index == 3:
                # Обе спирали сохраняют разные центры на первом сближении.
                for steps in (40, 100, 200):
                    stage, _ = run(scene, code.replace(word(1200), word(steps), 1))
                    centers = [[sum(xy(stage, i)[a] for i in range(40) if i % 8//4 == half)/20
                                for a in range(2)] for half in (0, 1)]
                    assert math.dist(*centers) > 35, centers
            if index == 4:
                binary_initial = scene
                # Сохраняем координаты обеих звёзд после каждого шага в
                # свободной в этом тесте видеопамяти. Всего 1200 × 8 байт.
                track = (b"\x01"+word(1200)+b"\x21\x00\x90\xc5\xe5"
                         +call("gravityStep")+call("collect")+b"\xe1")
                for axis in (0x3000, 0x3100):
                    for j in range(4):
                        track += b"\x3a"+word(axis+j)+b"\x77\x23"
                track += b"\xc1\x0b\x78\xb1\xc2"+word(stub+9)
                traced, _ = run(scene, track)
                assert traced[0x3000:0x3400] == after[0x3000:0x3400]
                distances = []
                for x1, x2, y1, y2 in struct.iter_unpack("<4H", traced[0x9000:0x9000+1200*8]):
                    assert x1+x2 == y1+y2 == 2*512*64
                    distances.append(math.hypot(x1-x2, y1-y2)/64)
                print("binary separation", min(distances), max(distances))
                assert 16 <= min(distances) <= max(distances) <= 19
                for phase in (scene, tick, after):
                    for addr in range(0x3000, 0x3400, 256):
                        assert sum(struct.unpack_from("<hh", phase, addr)) % 65536 == 0
                assert xy(tick, 0) != xy(scene, 0) and xy(tick, 1) != xy(scene, 1)
                for i in range(10, 40):
                    r = math.dist(xy(after, i), (512, 512))
                    assert (29 < r < 56 if i < 25 else 52 < r < 67), (i, r)
        scene, tick, after = solar_initial, solar_tick, solar_end
        # Два пояса после минуты движения по-прежнему разделены.
        assert xy(after, 0) == [512, 512]
        for i in range(1, n):
            assert xy(tick, i) != xy(scene, i)
            r2 = sum((p-512)**2 for p in xy(after, i))
            if i >= 9:
                assert (27**2 < r2 < 40**2 if i < 24 else 50**2 < r2 < 66**2), (i, r2)
        opposing = scene.copy()
        set_xy(opposing, n, 572, 512)
        set_xy(opposing, 1, 540, 512)
        opposing, _ = run(opposing, call("gravityStep"))
        assert opposing[0x3202:0x3204] == scene[0x3202:0x3204]
        assert struct.unpack_from("<h", opposing, 0x3200)[0] > 0
        # При одинаковой скорости на границе система со звездой удерживает
        # тело, после потери звезды оно уходит.
        def edge(state):
            trial = state.copy()
            set_xy(trial, 39, 848, 512)
            for address, speed in ((0x3200, 64), (0x3300, 0)):
                struct.pack_into("<H", trial, address+78, speed)
            return run(trial, call("collect"))[0]
        assert counts(edge(scene)) == (40, 0, 0)
        for i, expected in ((9, 1001), (1, 1002), (0, 2002)):
            set_xy(scene, i, 744, 648)
            scene, _ = run(scene, call("collect")*2)
            assert mass(scene) == expected
        assert counts(scene) == (37, 3, 0)
        assert counts(edge(scene)) == (36, 3, 1)
        free, _ = run(scene, call("gravityStep"))
        for offset in (0x3206, 0x3306):
            assert scene[offset:offset+2] == free[offset:offset+2]
        # Действительный множитель солнечного поля за 1000 кадров.
        probe = scene.copy()
        probe[0x3000:0x3400] = bytes(1024)
        code = (b"\x01"+word(1000)+b"\x21\x00\x90\xc5\xe5"+call("solarStep")
                +b"\xe1\xc1\x3a"+word(s["solarStep.factor"]+1)
                +b"\x77\x23\x0b\x78\xb1\xc2"+word(stub+9))
        probe, _ = run(probe, code)
        factors = probe[0x9000:0x9000+1000]
        assert set(factors) == {2, 3} and sum(factors) == 2002
        # При двух звёздах порог ухода меняется при 12 и 33 живых телах.
        # Проверяем граничные скорости по обе стороны каждой смены порога.
        for alive in (11, 12, 32, 33):
            trial = binary_initial.copy()
            trial[s["remaining"]] = alive
            trial[s["lost"]] = 40-alive
            for address in range(0x3000, 0x3400, 256):
                trial[address+2*alive:address+80] = bytes(2*(40-alive))
            set_xy(trial, 2, 848, 512)
            for vx, vy in ((144, 64), (112, 112), (152, 48), (160, 0)):
                struct.pack_into("<H", trial, 0x3204, vx)
                struct.pack_into("<H", trial, 0x3304, vy)
                moved, _ = run(trial, call("collect"))
                speed = (vx//8)**2//4 + (vy//8)**2//4
                left = int(speed > 2048*(1998+alive)//(336*125))
                assert counts(moved) == (alive-left, 0, 40-alive+left)
                assert mass(moved) == 1000
        # Сначала ловим любую из двух звёзд. Вторая продолжает притягивать
        # планеты. При отсутствии обеих остаётся только гравитация ЧД.
        for first in (0, 1):
            probe = binary_initial.copy()
            set_xy(probe, first, 744, 648)
            probe, _ = run(probe, call("collect")*2)
            assert mass(probe) == 2000 and counts(probe) == (39, 1, 0)
            active, _ = run(probe, call("gravityStep"))
            assert active[0x3204:0x3250] != probe[0x3204:0x3250]
            set_xy(probe, 1-first, 744, 648)
            set_xy(probe, 10, 744, 648)
            probe, _ = run(probe, call("collect")*2)
            assert mass(probe) == 3001 and counts(probe) == (37, 3, 0)
            free, _ = run(probe, call("gravityStep"))
            assert free[0x3200:0x3400] == probe[0x3200:0x3400]
            assert probe[s["flash"]] == 4
        # В точном режиме обе звезды получают равные встречные импульсы.
        probe = binary_initial.copy()
        for addr in range(0x3000, 0x3400, 256):
            probe[addr+6:addr+80] = bytes(74)
        probe[s["remaining"]] = 3
        probe, _ = run(probe, call("gravityStep"))
        assert probe[s["fineCount"]] == 3
        assert probe[0x3200:0x3204] != binary_initial[0x3200:0x3204]
        assert probe[0x3204:0x3206] != binary_initial[0x3204:0x3206]
        scene, _ = run(binary_initial, b"\xc3"+word(s["newGame"]), s["startFrameClock"])
        assert scene[s["mapIndex"]] == 0 and mass(scene) == start_mass

    scene = base.copy()
    scene[s["board"]:s["board"]+134] = bytes(134)
    for value in (1, 7, 10, 4, 3, 8, 8, 9, 3, 2, 5, 6):
        scene[s["entry"]] = value
        scene, _ = run(scene, call("insertScore"))
    assert list(scene[s["rows"]:s["rows"]+130:13]) == [10, 9, 8, 8, 7, 6, 5, 4, 3, 3]
    # Загрузка несортированного файла сохраняет порядок равных и убирает пропуски.
    scene[s["rows"]:s["rows"]+130] = bytes(130)
    for i, value in enumerate((0, 7, 3, 10, 0, 8, 8, 9, 3, 2)):
        p = s["fileBuffer"]+4+13*i
        scene[p:p+13] = bytes([value])+bytes([65+i])*12
    if profile == "mx":
        scene, _ = run(scene, call("importScores"))
    else:
        # В автономных версиях записи добавляются прямо в оперативную память.
        for i in reversed(range(10)):
            p = s["fileBuffer"]+4+13*i
            if scene[p]:
                scene[s["entry"]:s["entry"]+13] = scene[p:p+13]
                scene, _ = run(scene, call("insertScore"))
    rows = s["rows"]
    assert list(scene[rows:rows+130:13]) == [10, 9, 8, 8, 7, 3, 3, 2, 0, 0]
    assert scene[rows+1:rows+104:13] == b"DHFGBCIJ"
    # Ноль можно записать в пустую строку. Равный или худший счёт защищён.
    for slot, score, name in ((9, 0, b"K"), (9, 1, b"L")):
        scene[s["slot"]] = slot
        scene[s["score"]] = score
        scene[s["entry"]+1:s["entry"]+13] = name*12
        scene, _ = run(scene, call("replaceSlot"))
    for i in range(10):
        scene[s["slot"]] = i
        old = scene[rows+13*i]-1
        for score in {0, old, max(0, old-1)}:
            scene[s["score"]] = score
            blocked, _ = run(scene, call("replaceSlot"))
            assert blocked[rows:rows+130] == scene[rows:rows+130]
            assert blocked[s["remember"]:s["remember"]+12] == scene[s["remember"]:s["remember"]+12]
    for old, new, value in ((9, 7, 1), (7, 2, 7), (2, 0, 10)):
        scene[s["slot"]] = old
        scene[s["score"]] = value
        p = rows+13*old+1
        scene[s["entry"]+1:s["entry"]+13] = scene[p:p+12]
        scene, _ = run(scene, call("replaceSlot")+call("findPlayer"))
        assert scene[s["slot"]] == new
        assert scene[rows+13*new] == value+1
        assert sorted(scene[rows+1:rows+130:13]) == list(b"BCDFGHIJKL")
        values = scene[rows:rows+130:13]
        assert list(values) == sorted(values, reverse=True)

    # При полной таблице сокращаем растр до 256 точек вместе с заголовком.
    font = (ROOT / "assets/system-rom/fonts/6x8-KOI8.pf").read_bytes()
    if profile != "mx":
        # Пробуем все четыре чётных сдвига, очистку пробелов и край шрифта.
        for x in (90, 108, 144, 150):
            probe = base.copy()
            label = b"Az 19_y~"
            probe[s["entry"]:s["entry"]+len(label)+1] = label+b"\0"
            expected = probe[0x9000:0xc000]
            for i, char in enumerate(label):
                for y in range(8):
                    for j in range(6):
                        column, bit = divmod(x+i*6+j, 8)
                        pos = 256*column+47+y
                        expected[pos] &= ~(128 >> bit)
                        if j < 5 and font[8*char+y] & (16 >> j):
                            expected[pos] |= 128 >> bit
            code = b"\x21"+word(x//2*256+54)+b"\x11"+word(s["entry"])+call("labelAt")
            painted, _ = run(probe, code)
            assert painted[0x9000:0xc000] == expected
    def weight(ch):
        return sum((b & 31).bit_count() for b in font[8*ch:8*ch+8])
    letter = max([*range(32, 127), *range(192, 256)], key=weight)
    digit = max(range(48, 58), key=weight)
    upper = s["SCORE_DOTS"]+10*(12*weight(letter)+3*weight(digit))
    assert s["FLOW_LIMIT"] == 256
    init = call("diskField")+call("flowPixels")+call("pairTables")
    field, _ = run(base, init, temporary=True)
    assert field[s["ringBits"]:s["ringBits"]+576] == base[s["ringBits"]:s["ringBits"]+576]
    for mask in range(256):
        bits = [1 << i for i in range(8) if mask & (1 << i)]
        assert field[s["PAIR_COUNT"]+mask] == len(bits)
        assert field[s["PAIR_ODD"]+mask] == len(bits) % 2
        for parity in range(2):
            assert field[s["PAIR_KEEP"]+256*parity+mask] == sum(bits[parity::2])

    def merge(points, cy):
        # Независимый обход непустых пикселей ячейки справа налево.
        alive = set(points)
        order = [47+16*(7*k % 10) for k in range(10)]
        while len(alive) > 256-half:
            for y in order:
                for x in range(136, 264, 16):
                    cell = [relative(x+u, y+v, 115, cy) for offset in (0, 8)
                            for v in range(8) for u in reversed(range(offset, offset+8))]
                    group = [p for p in cell if p in alive]
                    for p in group[1::2]:
                        alive.remove(p)
                        if len(alive) == 256-half:
                            return sorted(alive)
        return sorted(alive)

    heading = (OUT / "scores.bin").read_bytes()
    half = len(heading)//2
    for slot in range(10):
        scene = field.copy()
        scene[s["slot"]] = slot
        scene[s["screenX"]:s["screenX"]+2] = word(115*128)
        scene[0x9000:0xc000] = bytes(12288)
        cy = 51+16*slot
        scene, _ = run(scene, b"\x3e\x07"+call("setSize")+call("positionCursor")+call("drawRing"), temporary=True)
        backdrop = scene[0x9000:0xc000]
        expected = []
        for x, y in zip(heading[:half], heading[half:]):
            expected.append(relative(x+64, y, 115, cy))
            for dx in (64, 65):
                for dy in (0, 1):
                    scene[0x9000+((x+dx)//8)*256+y+dy] |= 128 >> ((x+dx) % 8)
        for row in range(10):
            if slot in (2, 4, 6):
                # Ровно на границе ограничения и по одной точке вокруг неё.
                for j in range(36):
                    if row*36+j >= 97+slot//2:
                        continue
                    x, y = 144+j%12, 47+row*16+j//12
                    scene[0x9000+256*(x//8)+y] |= 128 >> (x % 8)
                    expected.append(relative(x, y, 115, cy))
                continue
            if slot == 8:
                # Максимальная плотность букв и цифр штатного шрифта.
                for start, symbol, copies in ((144, letter, 12), (224, digit, 3)):
                    for j in range(copies):
                        for k, bits in enumerate(font[8*symbol:8*symbol+8]):
                            for bit in range(5):
                                if bits & (16 >> bit):
                                    x, y = start+6*j+bit, 47+row*16+k
                                    scene[0x9000+256*(x//8)+y] |= 128 >> (x % 8)
                                    expected.append(relative(x, y, 115, cy))
                continue
            mask = 0x92 if slot % 2 == 0 else (8 if row == slot else 0)
            if slot in (1, 3):
                mask = 1 if slot == 1 or row < 5 else 0
            for col in range(18, 31):
                for dy in range(-3, 4):
                    y = 51+row*16+dy
                    scene[0x9000+256*col+y] = mask
                    for bit in range(8):
                        if mask & (128 >> bit):
                            expected.append(relative(col*8+bit, y, 115, cy))
        if slot == 8:
            assert len(expected) == upper
        original = len(expected)
        expected = expected[:half]+merge(expected[half:], cy)
        assert len(expected) == min(original, 256)
        before = scene[0x9000:0xc000]
        scene[0x9eeb] = 0xff
        flying, setup = run(scene, b"\xc3"+word(s["flyScores"]), s["flyFrame"], temporary=True)
        assert before == flying[0x9000:0xc000], slot
        assert bool(flying[s["trimPending"]]) == (original > 256)
        assert flying[s["stream.last"]+1]+1 == len(expected), (slot, len(expected))
        points_now = [vector(flying, i) for i in range(len(expected))]
        assert sorted(tuple(p[:2]) for p in points_now) == sorted(expected)
        assert [tuple(p[:2]) for p in points_now[:half]] == expected[:half]
        for i, (x, y, vx, vy) in enumerate(points_now):
            dx, dy = x//256-128, y//256-128
            r = max(abs(dx), abs(dy))+min(abs(dx), abs(dy))//2
            rate = round(.94*256*math.sqrt(896/(r*r+100)**1.5))
            if i % 8 == 4:
                rate //= 8
            elif i % 4 == 1:
                rate //= 2
            elif i % 4 == 2:
                rate -= rate//4
            assert (vx, vy) == ((-dy*rate) & 65535, (dx*rate) & 65535), (slot, i, dx, dy, rate, vx, vy)
        expected = points_now
        control = [p.copy() for p in expected]
        growing = fixed = disk_mass(flying)
        assert growing == 64
        if slot == 0:
            # Все точки попадают в центр за один проход. На втором проходе
            # нет ни повторного прибавления массы, ни следов в видеопамяти.
            collapse = flying.copy()
            for ptr in (x0, y0):
                collapse[ptr+256:ptr+512] = bytes([128])*256
            collapse, _ = run(collapse, call("sweep")*2, temporary=True)
            assert disk_mass(collapse) == 320 and not any(collapse[y0+256:y0+512])
            still = backdrop.copy()
            light(still, 3, 1, 115, cy)
            assert collapse[0x9000:0xc000] == still
            # На модели 8080 последняя запись в порт цвета видна в снимке ОЗУ.
            for i in (0, 1, 2, 3, 15, 16, half-2, half-1):
                code = call("scaleDisk")+b"\x0e"+bytes([i])+b"\xc3"+word(s["stream"])
                painted, _ = run(flying, code, s["stream.after"], temporary=True)
                assert painted[s["INK_PORT"]] == (s["WHITE"] if i & 2 else s["CYAN"]), i
        # До первого опроса клавиш сдвигаются точки в разных областях экрана.
        for limit, stop in ((1, "stream.after"), (16, "stream.poll")):
            early, _ = run(flying, b"\xc3"+word(s["flyFrame"]), s[stop], temporary=True)
            moved = {(i*101) % 256 for i in range(limit)}
            partial = [p.copy() for p in expected]
            captured = sum(advance(p, 64) for i, p in enumerate(partial) if i in moved)
            compare_disk(early, partial, 64+captured)
            if limit == 1:
                assert all(early[i+47:i+199] == flying[i+47:i+199] for i in range(0xa100, 0xb100, 256))
                assert before != early[0x9000:0xc000]
            else:
                assert any(i < half for i in moved) and any(half <= i < len(expected) for i in moved)
                assert not any(i+1 in moved for i in moved)
        if slot in (0, 5, 8):
            _, repeat = run(flying, call("sweep")*2, temporary=True)
            _, opening = run(flying, call("sweep"), temporary=True)
            print("steady", slot, len(expected), repeat-opening-17)
        for passes in (1, 15, 84):
            code = b"\x06"+bytes([passes])+b"\xc5"+call("sweep")+b"\xc1\x05\xc2"+word(stub+5)
            flying, t = run(flying, code, temporary=True)
            assert not flying[s["trimPending"]]
            if passes == 1:
                elapsed = t
            for _ in range(passes):
                growing += sum(advance(p, growing) for p in expected)
                fixed += sum(advance(p, 64) for p in control)
            compare_disk(flying, expected, growing)
            visible = backdrop.copy()
            light(visible, 3, flying[s["ringPhase"]], 115, cy)
            for i, (x, y, vx, vy) in enumerate(expected):
                if y < 256:
                    continue
                side = 2 if i < half else 1
                x, y = x//128-256+115, y//128-256+cy
                toggle(visible, backdrop, x, y, side)
            assert flying[0x9000:0xc000] == visible, (slot, passes, flying[0x3100], flying[0x3400])
        print("fly", slot, original, len(expected), setup, elapsed, growing-64, fixed-64)
        assert growing > 64
        if slot == 0:
            assert growing > fixed
        after, _ = run(flying, b"\xc3"+word(s["resumeGame"]), s["takeTimer"])
        assert after[0x4000:s["CLEAR_END"]] == force
        assert after[0x3600:0x3700] == base[0x3600:0x3700]
    print("Проверены 384 кадра диска, вспышки, границы камеры, стрелки и десять строк рекордов.")
