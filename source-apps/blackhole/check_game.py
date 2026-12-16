"""Побайтовая сверка поля и граничных состояний игрового EXE в модели 8080."""
from pathlib import Path
import re
import struct
import subprocess

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "bin/blackhole"


def check(ticks):
    symbols = (ROOT / "bin/BLKHOLE.sym").read_text()
    s = {k: int(v, 16) for k, v in re.findall(r"^([\w.]+): EQU 0x([\dA-Fa-f]+)", symbols, re.M)}
    n = s["BH_N"]
    word = lambda i: struct.pack("<H", i)
    mem = bytearray([0xA5])*65536
    raw = (ROOT / "bin/BLKHOLE.EXE").read_bytes()[32:]
    mem[:len(raw)] = raw
    mem[0xffe1] = 255
    mem[0xc000:0xff00] = bytes([0x55]) * 0x3f00
    stars = bytearray(12288)
    for line in (OUT / "stars.inc").read_text().splitlines():
        if "ld b," in line:
            ink = int(line.split(",")[1])
        elif "ld hl," in line:
            stars[int(line.split(",")[1].split("h")[0], 16)-0x9000] |= ink
    ring = (OUT / "ring.bin").read_bytes()

    def run(state, code, stop=0x8900, temporary=False):
        ram = bytearray(state)
        program = b"\x31\x00\x8a" + code + b"\xc3" + word(stop)
        ram[0x8800:0x8800+len(program)] = program
        (OUT / "scene.bin").write_bytes(ram)
        r = subprocess.run([ticks, "-m8080", "-pc", "8800", "-end", f"{stop:x}",
                            "-counter", "140000000", "-output", "painted.bin", "scene.bin"],
                           cwd=OUT, check=True, capture_output=True, timeout=10)
        data = (OUT / "painted.bin").read_bytes()
        assert data[65542:65544] == word(stop)
        assert data[0xc000:0xff00] == ram[0xc000:0xff00]
        if code != call("prepare") and stop != s["titleWait"]:
            end = 0x8000 if temporary else 0x8800
            assert data[0x4000:end] == ram[0x4000:end]
        return bytearray(data[:65536]), int(r.stdout.strip())

    def call(name):
        return b"\xcd" + word(s[name])

    def set_xy(state, i, x, y):
        for axis, coord in enumerate((x, y)):
            struct.pack_into("<H", state, 0x3000+axis*256+2*i, coord*64)

    def xy(state, i):
        return [struct.unpack_from("<H", state, 0x3000+a*256+2*i)[0]//64 for a in range(2)]

    def counts(state):
        return tuple(state[s[k]] for k in ("remaining", "score", "lost"))

    def verify(state, level):
        cx, cy = [state[s[k]]*4 for k in ("cameraX", "cameraY")]
        x, y = xy(state, n)
        x, y = x-cx, y-cy
        origin = ((x-11)//8)*256+y-8
        offset = (level*8+((x-11) % 8))*72
        expected = stars.copy()
        for col in range(4):
            addr = origin + col*256
            expected[addr:addr+18] = ring[offset+18*col:offset+18*(col+1)]
        for i in range(n):
            x, y = xy(state, i)
            if x == y == 0:
                continue
            x, y = x-cx, y-cy
            if 0 <= x < 384 and 16 <= y < 256:
                for x1 in range(x, min(384, x+2)):
                    for y1 in (min(254, y), min(254, y)+1):
                        expected[(x1//8)*256+y1] |= 128 >> (x1 % 8)
            else:
                col, row = min(47, max(0, x//8)), min(251, max(16, y//4*4))
                if 0 <= x < 384:
                    direction = int(y >= 256)
                else:
                    direction = (2 if 16 <= y < 256 else 4 if y < 16 else 6)+int(x >= 384)
                for j in range(5):
                    expected[col*256+row+j] |= state[s["arrows"]+direction*5+j]
        bad = [i for i in range(12288) if i % 256 >= 14 and expected[i] != state[0x9000+i]]
        assert not bad, (level, bad[:8])

    title, _ = run(mem, b"\xc3"+word(s["splash"]), s["titleWait"])
    points = s["TITLE_COUNT"]
    assert points == 138
    x0, y0 = s["TITLE_X"], s["TITLE_Y"]
    def page(address):
        return title[address:address+points]
    assert page(x0+256)+page(y0+256) == (OUT / "title.bin").read_bytes()
    assert title[s["oldRing"]:s["oldRing"]+2] == word(0xa78c)
    for j in range(64):
        for i in range(64):
            x, y = 4*i-126, 4*j-126
            r2 = x*x+y*y
            a = -256*1600/(r2+16)**1.5
            expect = (-32768, -32768) if r2 <= 64 else (round(a*x), round(a*y))
            assert struct.unpack_from("<hh", title, 0x4000+256*j+4*i) == expect, (i, j)
    def vector(i):
        return [title[p+i]+256*title[p+i+256] for p in (x0, y0, s["TITLE_VX"], s["TITLE_VY"])]
    probes = [vector(i) for i in range(points)]
    fly = call("titleMove")+call("titleErase")+call("titleDraw")
    for steps in (1, 200, 200):
        for _ in range(steps):
            for p in probes:
                x, y, vx, vy = p
                if y < 256:
                    continue
                ax, ay = struct.unpack_from("<hh", title, 0x4000+(y//1024)*256+(x//1024)*4)
                if ax == -32768:
                    p[1] &= 255
                    continue
                vx, vy = (vx+ax) & 65535, (vy+ay) & 65535
                x, y = (x+vx) & 65535, (y+vy) & 65535
                if not 256 <= x < 253*256 or y >= 235*256:
                    y = 0
                p[:] = x, y, vx, vy
        code = b"\x06"+bytes([steps])+b"\xc5"+fly+b"\xc1\x05\xc2\x05\x88"
        title, t = run(title, code, temporary=True)
        for i, p in enumerate(probes):
            if p[1] >= 256:
                assert p == vector(i), (i, p, vector(i))
            else:
                assert vector(i)[1] < 256
        active = sum(bool(v) for v in page(y0+256))
        print("title", steps, active, t)
        assert active > points//2
    mem, cycles = run(title, call("prepare"))
    print("prepare", cycles-37)
    assert mem[s["ringBits"]:s["ringBits"]+3456] == ring
    assert mem[0x3900:0x3d00] == (OUT / "cloud.bin").read_bytes()
    force = bytearray(18432)
    for y in range(-12, 13):
        for x in range(-12, 13):
            force[9216+96*y+x] = round(64*x/(x*x+y*y+9)**1.5) & 255
    assert mem[0x4000:0x8800] == force
    scene, _ = run(mem, b"\xc3"+word(s["newGame"]), s["frame"]-6)
    assert counts(scene) == (n, 0, 0)
    assert scene[0x3000:0x3400] == (OUT / 'cloud.bin').read_bytes()
    verify(scene, 0)
    base = scene.copy()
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
                    v += (2 if j == n else 1)*round(64*dx/(dx*dx+dy*dy+9)**1.5)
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
        verify(scene, min(5, (n+1).bit_length()-1) if name == "burst" else 0)
    for alive in (n//2, 8, 1):
        scene = base.copy()
        for i in range(alive, n):
            for p in range(0x3000, 0x3400, 256):
                struct.pack_into("<H", scene, p+2*i, 0)
        scene[s["remaining"]] = alive
        scene[s["score"]] = n-alive
        scene, _ = run(scene, call("eraseField")+call("drawField"))
        scene, cycles = run(scene, b"\xc3"+word(s["frame"]), s["frameReady"])
        print(alive, "active", cycles-20, counts(scene))
    # Одновременный вылет и захват, затем повторная проверка неактивных слотов.
    scene = base.copy()
    set_xy(scene, 0, 744, 648)
    set_xy(scene, 1, 141, 200)
    struct.pack_into("<h", scene, 0x3202, -200)
    scene, _ = run(scene, call("collect")*2)
    assert counts(scene) == (n-2, 1, 1)
    for _ in range(k):
        scene, _ = run(scene, call("gravityStep")+call("collect"))
        assert counts(scene) == (n-2, 1, 1)
        assert all(not any(scene[p:p+4]) for p in range(0x3000, 0x3400, 256))

    if n in (32, 40, 48):
        # Реальный код 1200 шагов при неподвижной дыре, без периферии.
        code = (b"\x01"+word(1200)+b"\xc5"+call("gravityStep")+call("collect")
                +b"\xc1\x0b\x78\xb1\xc2\x06\x88")
        starts = set()
        for phase in range(8 if n == 40 else 1):
            fresh = mem.copy()
            fresh[s["phaseSeed"]] = phase
            start, _ = run(fresh, b"\xc3"+word(s["newGame"]), s["frame"]-6)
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
    scene, _ = run(scene, call("importScores"))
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

    # Мелкая точка затрагивает ровно один экранный байт при стирании.
    scene = base.copy()
    old = s["TITLE_OLD"]
    scene[old:old+4] = word(0x2112)+word(0)
    scene[0xa112:0xa214] = bytes([255])*258
    erased, _ = run(scene, call("titleErase"))
    scene[0xa112] = 0
    assert erased[0x9000:0xc000] == scene[0x9000:0xc000]

    for slot in range(10):
        scene = base.copy()
        scene[s["slot"]] = slot
        scene[s["titlePlot.x"]+1] = scene[s["titlePlot.y"]+1] = 0
        scene[s["screenX"]:s["screenX"]+2] = word(115*128)
        scene[0x9000:0xc000] = bytes(12288)
        cy = 51+16*slot
        # Мало точек и предельное заполнение 256, в том числе у краёв.
        for col in range(18, 30):
            for dy in range(-3, 4):
                scene[0x9000+256*col+cy+dy] = 255 if slot % 2 == 0 else 8
        code = call("positionCursor")+b"\xc3"+word(s["flyScores"])
        flying, _ = run(scene, code, s["flyFrame"], temporary=True)
        amount = flying[s["flyMove.count"]+1] or 256
        if slot % 2 == 0:
            assert amount == 256
        else:
            assert 84 <= amount < 256
        pairs = [(flying[x0+256+i], flying[y0+256+i]) for i in range(amount)]
        assert len(set(pairs)) == amount
        assert all((x-115)**2+(y-cy)**2 <= 127**2 for x, y in pairs)
        small = flying[s["flyDraw.small"]+1] or 256
        assert small == (256 if slot % 2 == 0 else 84)
        expected = stars.copy()
        for col in range(4):
            addr = (13+col)*256+cy-8
            expected[addr:addr+18] = ring[col*18:col*18+18]
        for i, (x, y) in enumerate(pairs):
            size = 1 if i < small else 2
            for xx in range(x, x+size):
                for yy in range(y, y+size):
                    expected[(xx//8)*256+yy] |= 128 >> (xx%8)
        assert expected == flying[0x9000:0xc000]
        after, _ = run(flying, b"\xc3"+word(s["flyFrame"]), s["takeTimer"], temporary=True)
        assert after[0x4000:0x8800] == force
    print("Проверены 48 битмапов, границы камеры, стрелки, удаление частиц, рекорды и точки 1×1 и 2×2.")
