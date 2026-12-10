"""Сверка собранного растра 8080 с попиксельным эталоном и подсчёт тактов."""
import argparse
import math
from pathlib import Path
import subprocess
import tempfile
from build import read_symbols

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "bin/scorched-earth"
SCREEN = slice(0x9000, 0xC000)
HUD = 24


def word(value):
    return value.to_bytes(2, "little")


def pixel(x, y):
    at = (x // 8) * 256 + y
    return at, 0x80 >> (x % 8)


def reference_line(p, q):
    if p[0] > q[0]:
        p, q = q, p
    x, y = p
    dx, dy = q[0] - x, abs(q[1] - y)
    direction = 1 if y < q[1] else -1
    major, minor = max(dx, dy), min(dx, dy)
    error = major // 2
    for _ in range(major + 1):
        yield x, y
        error -= minor
        advance = error < 0
        if advance:
            error += major
        x += dx >= dy or advance
        y += direction * (dy > dx or advance)


def reference_circle(cx, cy, r):
    # Независимое округление sqrt(r²-y²) к ближайшему целому в первом октанте.
    for y in range(r + 1):
        x = int(math.sqrt(r * r - y * y) + 0.5)
        if y > x:
            break
        for dx, dy in ((x, y), (y, x)):
            for sx in (-1, 1):
                for sy in (-1, 1):
                    px, py = cx + sx * dx, cy + sy * dy
                    if 0 <= px < 384 and HUD <= py < 256:
                        yield px, py


def checks(ticks, temp, profile):
    sym = read_symbols(OUT / f"sc-earth-{profile}.sym")
    body = (OUT / f"sc-earth-{profile}.i80").read_bytes()
    base = bytearray(65536)
    origin = sym["APP_ORIGIN"]
    base[origin:origin+len(body)] = body
    mask_base = sym["terrainMask"]
    physics = slice(mask_base, mask_base + 12288)
    start, stop = 0x100, 0x300
    src, dst = temp / "input.bin", temp / "output.bin"

    def run(mem, calls, *, end=stop, full=False):
        prog = bytearray(b"\x31\x00\x80")
        for name, a, bc, de, hl in calls:
            prog += b"\x3e" + bytes([a]) + b"\x01" + word(bc) + b"\x11" + word(de)
            prog += b"\x21" + word(hl) + b"\xcd" + word(sym[name])
        prog += b"\xc3" + word(stop)
        mem[start:start + len(prog)] = prog
        src.write_bytes(mem)
        result = subprocess.run([ticks, "-m8080", "-pc", f"{start:x}", "-end", f"{end:x}",
                                 "-counter", "80000000", "-output", dst, src],
                                capture_output=True, check=True, timeout=10)
        state = dst.read_bytes()
        assert state[65542:65544] == word(end), calls
        return (state if full else state[SCREEN]), int(result.stdout)

    # На каждом углу корпуса касание засчитывается, промах на пиксель проходит мимо.
    for left, y in ((24, 98), (296, 196)):
        for dx, dy, radius, hit in ((0, 0, 0, True), (7, 3, 0, True), (8, 3, 0, False),
                                    (-3, -4, 5, True), (-4, -4, 5, False),
                                    (10, 7, 5, True), (11, 7, 5, False)):
            mem = base[:]
            mem[sym["tankPage"]] = 0x90 + left//8
            mem[sym["tankY"]] = y-1
            mem[sym["playerNumber"]] = 2
            mem[sym["ringRadius"]] = radius
            mem[sym["impactX"]:sym["impactX"]+2] = word(left+dx)
            mem[sym["circleY"]] = y+dy
            state, _ = run(mem, [("blastHits", 0, 0, 0, 0)], full=True)
            assert state[sym["deadMask"]] == 2*hit, (left, dx, dy, radius)

    for dead, scores in ((1, ("  99", " 100")), (2, (" 100", "  99")), (3, ("  99", "  99"))):
        mem = base[:]
        mem[sym["playerNumber"]] = 1
        for name in ("scoreOne", "scoreTwo"):
            mem[sym[name]:sym[name]+4] = b"  99"
        pause, _ = run(mem, [("drawPanels", 0, 0, 0, 0), ("roundResult", dead, 0, 0, 0)],
                       end=sym["roundResult.pause"], full=True)
        for col, y, label in ((0, 16, "SCORE: "+scores[0]), (37, 16, "SCORE: "+scores[1]),
                              (22, 124, "DRAW") if dead == 3 else (17, 124, f"PLAYER {3-dead} WIN!")):
            for i, char in enumerate(label):
                glyph = sym["loader_font"] + 8*(ord(char)-32)
                addr = 0x9000 + (col+i)*256 + y
                mask = 0xee if profile == "std" and col == 37 else 0xff
                for row, v in enumerate(pause[glyph:glyph+8]):
                    assert pause[addr+row] == (v*2)&mask, (col, row, label)
                    mask = ((mask << 1) | (mask >> 7)) & 255
        state, _ = run(mem, [("roundResult", dead, 0, 0, 0)], end=sym["controls"], full=True)
        assert tuple(state[sym[n]:sym[n]+4].decode() for n in ("scoreOne", "scoreTwo")) == scores
        assert state[sym["deadMask"]] == 0 and state[sym["playerNumber"]] == 1

    # При двойной гибели оба корпуса вспыхивают в одном кадре. Проверяем
    # восстановление произвольного грунта и отсечение возле HUD и нижней границы.
    mem = base[:]
    mem[SCREEN] = bytes((n * 67) & 255 for n in range(12288))
    for tank, page, y, number in (("tankPage", 0x90, 28, 1), ("otherTank", 0xBF, 250, 2)):
        record = sym[tank]
        mem[record:record+2] = bytes((page, y))
        mem[record+sym["playerNumber"]-sym["tankPage"]] = number
    mem[sym["burstPending"]] = 3
    visible, _ = run(mem, [("animateTankBursts", 0, 0, 0, 0)], end=sym["animateTankBursts.visible"])
    assert visible[:256] != mem[SCREEN][:256] and visible[-256:] != mem[SCREEN][-256:]
    for col in range(48):
        start_at = col*256
        assert visible[start_at:start_at+HUD] == mem[SCREEN][start_at:start_at+HUD]
    restored, _ = run(mem, [("animateTankBursts", 0, 0, 0, 0)], full=True)
    assert restored[SCREEN] == mem[SCREEN] and restored[sym["burstPending"]] == 0

    # Оба танка над пустотой. При неподвижном грунте всё равно нужен кадр
    # на каждую строку. Посадка должна дать в точности растр исходных спрайтов.
    mem = base[:]
    mem[sym["firstPage"]], mem[sym["lastPage"]], mem[sym["lastRow"]] = 0x92, 0xBC, 130
    for name, page, y, number in (("tankPage", 0x92, 101, 1), ("otherTank", 0xBC, 122, 2)):
        addr = sym[name]
        mem[addr:addr+9] = bytes((page, y, 18, 10, 0, 0, 0, number, 1))
        mem[mask_base+(page-0x90)*256+130:mask_base+(page-0x8f)*256] = bytes([255])*126
    next_frame, _ = run(mem, [("terrainClose", 0, 0, 0, 0)], end=sym["terrainClose.wait"], full=True)
    for name, y in (("tankPage", 102), ("otherTank", 123)):
        page = next_frame[sym[name]]
        assert next_frame[sym[name]+1] == y and next_frame[page*256+y+1:page*256+y+5] == bytes([255])*4
    landed, _ = run(mem, [("terrainClose", 0, 0, 0, 0)], full=True)
    expected, _ = run(mem, [("placeBoth", 0, 0, 0, 0)], full=True)
    assert landed[SCREEN] == expected[SCREEN]
    for name in ("tankPage", "otherTank"):
        assert landed[sym[name]:sym[name]+9] == expected[sym[name]:sym[name]+9]
    print(f"{profile}: tank bursts restore terrain, both falling tanks reach support")

    # Последовательные автоматические смены карт с одним начальным зерном.
    state, _ = run(base[:], [("newRound", 0, 0, 0, 0)], end=sym["controls"], full=True)
    colors, night_clouds, star_tiles = set(), set(), set()
    for _ in range(256):
        previous = state[sym["sceneTheme"]], state[sym["weather"]]
        state, _ = run(bytearray(state[:65536]), [("roundResult", 3, 0, 0, 0)],
                       end=sym["controls"], full=True)
        current = state[sym["sceneTheme"]], state[sym["weather"]]
        assert current[0] != previous[0] and current[1] != previous[1]
        colors.add(current)
        sky = set(state[sym["skyTiles"]:sym["skyTiles"]+48*32]) - {0}
        pens = {state[sym["skyPens"]+tile-sym["FIRST_SKY_TILE"]] for tile in sky}
        if current[1] == 0:
            night_clouds.add(3 in pens)
            star_tiles.update(sky.intersection(sym[f"STAR_ID{n}"] for n in range(5)))
            assert 2 in pens and 1 not in pens
        else:
            assert {1, 3} <= pens
    assert night_clouds == {True, False} and len(star_tiles) == 5
    assert len(colors) == 15, colors
    print(f"{profile}: 256 round transitions, {len(colors)} palettes")

    # В заведомо пустом небе тестируем видимые пиксели каждого вида декора.
    # В заполненной нижней половине проверяем тёмные точки и состав палитры.
    for seed in range(1, 13):
        mem = base[:]
        mem[sym["seed"]:sym["seed"]+2] = word(1373*seed)
        mem[physics] = (bytes(128) + bytes([255])*128)*48
        state, _ = run(mem, [("sceneNew", 0, 0, 0, 0)], full=True)
        assert state[physics] == mem[physics]
        tiles = state[sym["sceneTiles"]:sym["sceneTiles"]+48*32]
        sky = state[sym["skyTiles"]:sym["skyTiles"]+48*32]
        for col in range(48):
            for y in range(256):
                tile = (tiles if y >= 128 else sky)[col*32+y//8]
                expected = state[sym["tileBits"]+tile*8+y%8] if y >= 128 or tile else 0
                assert state[0x9000+col*256+y] == expected, (seed, col, y)
        assert sum(b.bit_count() for b in state[SCREEN]) > 20000
        assert len({b//2 for b in tiles if b < sym["FIRST_SKY_TILE"]}) >= 3
        for solid in (False, True):
            at = next(i for i, b in enumerate(state[SCREEN]) if
                      (i%256 >= 128 and b != 255 if solid else HUD <= i%256 < 128 and b))
            bit = (255 ^ state[SCREEN][at]) if solid else state[SCREEN][at]
            x = (at//256)*8 + 8-bit.bit_length()
            y = at%256
            mem = bytearray(state[:65536])
            mem[sym["pixelX"]:sym["pixelX"]+2] = word(x)
            mem[sym["pixelY"]:sym["pixelY"]+2] = word(y)
            sampled, _ = run(mem, [("testGround", y, 0, 0, 0)], full=True)
            assert sampled[sym["circleY"]] == (y if solid else 0)
            drawn, _ = run(mem, [("shotDraw", 0, 0, 0, 0)], full=True)
            assert drawn[physics] == mem[physics]
            erased, _ = run(bytearray(drawn[:65536]), [("shotErase", 0, 0, 0, 0)], full=True)
            assert erased[SCREEN] == state[SCREEN]
    print(f"{profile}: sky and terrain patterns, collision independence and projectile restoration OK")

    # Два независимых дескриптора в памяти вызываются тем же входом, что и оружие.
    def ring(mem, addr, radius, period):
        mem[addr:addr+4] = word(sym["ringEffect"]) + bytes((radius, period))
        return addr

    # Вскрываем текстурированный склон поверх декора, затем осаживаем его.
    # Конечную маску строим независимо, складывая каждый столбик к нижней границе.
    mem = base[:]
    mem[physics] = (bytes(64)+bytes([255])*192)*48
    mem, _ = run(mem, [("sceneNew", 0, 0, 0, 0)], full=True)
    mem = bytearray(mem[:65536])
    cx, cy, radius = 150, 73, 16
    expected = bytearray(mem[physics])
    for r in range(radius+1):
        for x, y in reference_circle(cx, cy, r):
            at, bit = pixel(x, y)
            expected[at] &= 255 ^ bit
    floor = cy+radius
    for x in range(cx-radius, cx+radius+1):
        col, bit = pixel(x, 0)
        total = sum(bool(expected[col+y] & bit) for y in range(HUD, floor+1))
        for y in range(HUD, floor+1):
            if y > floor-total:
                expected[col+y] |= bit
            else:
                expected[col+y] &= 255 ^ bit
    desc = ring(mem, 0x480, radius, 0)
    state, _ = run(mem, [("runEffect", cy, 0, cx, desc)], full=True)
    assert state[physics] == expected
    for at, solid in enumerate(expected):
        col, y = divmod(at, 256)
        tile_map = sym["sceneTiles" if solid else "skyTiles"]
        tile = state[tile_map+col*32+y//8]
        if solid == 255 or (not solid and tile):
            visible = state[sym["tileBits"]+tile*8+y%8]
        else:
            visible = solid
        assert state[0x9000+at] == visible, ("crater restoration", profile, col, y)
    print(f"{profile}: decorated crater and settled terrain match the independent raster")

    mem = base[:]
    times = []
    for period in (0, 5, 40, 100, 255):
        desc = ring(mem, 0x480, 3, period)
        state, count = run(mem, [("runEffect", 135, 0, 170, desc)],
                           end=sym["ringEffect.ringsDone"], full=True)
        assert state[sym["ringPeriod"]] == period
        assert (state[sym["noiseState"]] == base[sym["noiseState"]]) == (period == 0)
        times.append(count)
    assert times == sorted(set(times)) and times[0] < times[2] // 4, times

    # Тестовый нерегулярный эффект принимает DE=X, A=Y и хвост HL (смещение X);
    # родитель вызывает его дважды за один приём, без полёта и передачи хода.
    point, parent, handler, group = 0x500, 0x520, 0x600, 0x620
    mem[point:point+3] = word(handler) + bytes([3])
    mem[parent:parent+2] = word(group)
    # MOV C,M / MVI B,0 / XCHG / DAD B / JMP pointXor
    mem[handler:handler+8] = bytes.fromhex("4e 06 00 eb 09 c3") + word(sym["pointXor"])
    twice = bytearray()
    for x in (37, 305):
        twice += b"\x11" + word(x) + b"\x3e\x40\x21" + word(point) + b"\xcd" + word(sym["runEffect"])
    twice += b"\xc9"
    mem[group:group+len(twice)] = twice
    actual, _ = run(mem, [("runEffect", 0, 0, 0, parent)])
    expected = bytearray(12288)
    for x in (40, 308):
        at, bit = pixel(x, 64)
        expected[at] = bit
    assert actual == expected

    # Полная быстрая серия на границе экрана. HUD служит сторожевой областью.
    radius = sym["MAX_RADIUS"]
    cx, cy = 378, 38
    mem = base[:]
    pattern = bytearray(255 if y < HUD or y >= 55 + col % 9 else 0
                        for col in range(48) for y in range(256))
    mem[physics] = pattern
    mem[SCREEN] = pattern
    desc = ring(mem, 0x480, radius, 0)
    state, count = run(mem, [("runEffect", cy, 0, cx, desc)],
                       end=sym["ringEffect.ringsDone"], full=True)
    assert state[sym["noiseState"]] == base[sym["noiseState"]]
    if profile != "std":
        state, _ = run(bytearray(state[:65536]), [("finishRings", 0, 0, 0, 0)], full=True)
    for r in range(radius+1):
        for x, y in reference_circle(cx, cy, r):
            at, bit = pixel(x, y)
            pattern[at] &= 255 ^ bit
    assert state[physics] == pattern
    print(f"{profile}: ring periods 0/5/40/100/255 ms, composite handler, clipped fast R={radius}: {count} T")

    # Полностью видимая широкая окружность: прямые и зеркальные точки,
    # переходы 63/64 и 255/256, фактическое содержимое цветного контура.
    for r in (25, 63, 64, 96, radius):
        cx, cy = 190, 135
        mem = base[:]
        screen = bytearray(12288)
        mem[SCREEN] = screen
        calls = [("circleCenter", cy, r << 8, 0, cx)]
        if profile == "std":
            mem[physics] = b"\xff" * 12288
            mem[SCREEN] = b"\xff" * 12288
            screen[:] = mem[SCREEN]
            calls.append(("circleClear", r, 0, 0, 0))
            for x, y in reference_circle(cx, cy, r):
                at, bit = pixel(x, y)
                screen[at] &= 255 ^ bit
        else:
            calls = [("prepareRings", cy, r << 8, 0, cx), ("animationRing", r, 0, 0, 0)]
            rows = {}
            for x, y in reference_circle(cx, cy, r):
                rows[y] = max(rows.get(y, 0), abs(cx-x))
            for y, extent in rows.items():
                lo, hi = cx-extent, cx+extent
                for col in {lo//8, hi//8}:
                    screen[col*256+y] = sum(128 >> i for i in range(8) if not lo <= 8*col+i <= hi)
        actual, _ = run(mem, calls)
        assert actual == screen, ("large ring", profile, r)

    if profile != "std":
        noise_cost = [run(base[:], [("noiseBurst", 0, 160 - 6*r, 0, 0)])[1] for r in range(25)]
        for cx, cy in ((167, 130), (0, HUD), (383, 255), (254, 248), (120, 45)):
            mem = base[:]
            logical = bytearray(12288)
            if cy != 45:
                for x in range(384):
                    for y in range(max(HUD, cy + (x - cx) // 2), 256):
                        at, bit = pixel(x, y)
                        logical[at] |= bit
            mem[physics] = logical
            mem[SCREEN] = logical
            mem, _ = run(mem, [("prepareRings", cy, 24 << 8, 0, cx)], full=True)
            longest = peak = with_sound = 0
            for radius in range(25):
                for x, y in reference_circle(cx, cy, radius):
                    at, bit = pixel(x, y)
                    logical[at] &= 255 ^ bit
                # Внешний контур строим на поле, где он не обрезается.
                bounds = {}
                for x, y in reference_circle(100, 100, radius):
                    dy = y - 100
                    bounds[dy] = max(bounds.get(dy, 0), abs(x - 100))
                expected = logical[:]
                records = {}
                for dy, extent in bounds.items():
                    y = cy + dy
                    if not HUD <= y < 256:
                        continue
                    left, right = cx - extent, cx + extent
                    for col in {left // 8, right // 8}:
                        if not 0 <= col < 48:
                            continue
                        outside = sum(128 >> i for i in range(8) if not left <= 8*col+i <= right)
                        at = col * 256 + y
                        if outside & ~logical[at]:
                            expected[at] = outside
                            records[0x9000 + at] = logical[at]
                mem, count = run(bytearray(mem[:65536]), [("animationRing", radius, 0, 0, 0)], full=True)
                assert mem[physics] == logical
                assert mem[SCREEN] == expected, ("rim", cx, cy, radius)
                peak = max(peak, len(records))
                longest = max(longest, count)
                with_sound = max(with_sound, count + noise_cost[radius])
            mem = bytearray(mem[:65536])
            for n, v in (("firstPage", max(0, cx-24)//8+144), ("lastPage", min(383, cx+24)//8+144),
                         ("topRow", max(HUD, cy-24)), ("lastRow", min(255, cy+24))):
                mem[sym[n]] = v
            mem, _ = run(bytearray(mem[:65536]), [("finishRings", 0, 0, 0, 0)], full=True)
            assert mem[physics] == logical
            assert with_sound < 80000, (cx, cy, with_sound)
            print(f"MX rim at {(cx, cy)}: max {peak} mixed bytes, draw {longest} T, draw + noise {with_sound} T")
        return

    _, delay = run(base[:], [("frameWait", 0, 0, 0, 0)])
    print(f"STD frame delay incl. call: {delay} T ({delay / 2000:.2f} ms)")
    for samples in (1, 8, 56, 160):
        state, noisy_delay = run(base[:], [("frameNoiseWait", samples, 0, 0, 0)], full=True)
        lfsr = base[sym["noiseState"]]
        for _ in range(samples):
            lfsr = (lfsr >> 1) ^ (0xB8 if lfsr & 1 else 0)
        assert state[sym["noiseState"]] == lfsr and state[sym["PC5_MODE"]] == 10
        assert state[sym["seed"]:sym["seed"]+2] == base[sym["seed"]:sym["seed"]+2]
        assert abs(noisy_delay - delay) < 400, (samples, noisy_delay, delay)
    print(f"STD frame delay with 160 noise samples: {noisy_delay} T ({noisy_delay / 2000:.2f} ms)")
    for x, y in ((0, 0), (7, 255), (8, 8), (255, 0), (256, 200), (383, 255)):
        expected = bytearray(12288)
        at, bit = pixel(x, y)
        expected[at] = bit
        actual, _ = run(base[:], [("pointXor", y, 0, 0, x)])
        assert actual == expected, (x, y)

    lines = [((0, 0), (383, 255)), ((383, 0), (0, 255)), ((256, 250), (254, 0)),
             ((2, 15), (5, 15)), ((6, 15), (10, 15)), ((4, 17), (260, 16)),
             ((0, 3), (383, 3)), ((3, 0), (3, 255)), ((0, 255), (0, 255)),
             ((43, 175), (50, 169)), ((383, 255), (130, 1))]
    for p, q in lines:
        for start_pos, end_pos in ((p, q), (q, p)):
            x, y = start_pos
            ex, ey = end_pos
            actual, count = run(base[:], [("lineXor", 0, y * 256 + ey, ex, x)])
            expected = bytearray(12288)
            for px, py in reference_line(start_pos, end_pos):
                at, bit = pixel(px, py)
                expected[at] ^= bit
            assert actual == expected, (start_pos, end_pos)
        print(f"line {p} .. {q}: {count}")

    for cx, cy in ((167, 130), (0, HUD), (383, 255), (254, 248)):
        for r in range(25):
            mem = base[:]
            mem[physics] = b"\xff" * 12288
            mem[SCREEN] = b"\xff" * 12288
            actual, count = run(mem, [("circleCenter", cy, 24 << 8, 0, cx),
                                      ("circleClear", r, 0, 0, 0)])
            expected = bytearray(mem[SCREEN])
            for px, py in reference_circle(cx, cy, r):
                at, bit = pixel(px, py)
                expected[at] &= 255 ^ bit
            assert actual == expected, (cx, cy, r)
        print(f"circle center {(cx, cy)}, R=24 incl. setup: {count}")

    for pattern in ("stable", "bands", "noise"):
        mem = base[:]
        first, last, bottom = 10, 16, 215
        mem[sym["firstPage"]] = 0x90 + first
        mem[sym["lastPage"]] = 0x90 + last
        mem[sym["lastRow"]] = bottom
        screen = bytearray(12288)
        for col in range(first, last + 1):
            for y in range(HUD, 256):
                if pattern == "stable":
                    value = 255 if y >= 130 else 0
                elif pattern == "bands":
                    value = (y % 2) * 255
                else:
                    value = ((col * 583 + y * 147) ^ (y * 33)) & 255
                screen[col * 256 + y] = value
        mem[physics] = screen
        before = sum(b.bit_count() for b in screen)
        for x in range(first * 8, (last + 1) * 8):
            for y in range(bottom - 1, HUD-1, -1):
                at, bit = pixel(x, y)
                if (screen[at] & bit) and not (screen[at + 1] & bit):
                    screen[at] ^= bit
                    screen[at + 1] |= bit
        call = ("fallStep", 0, 0, 0, 0)
        state, _ = run(mem, [("findFallTops", 0, 0, 0, 0), call], full=True)
        actual = state[physics]
        assert actual == screen and sum(b.bit_count() for b in actual) == before, pattern
        for col in range(first, last + 1):
            mem[sym["fallTops"] + col] = next((y for y in range(HUD, bottom)
                                              if mem[mask_base + col * 256 + y]), 0)
        state, count = run(mem, [call], full=True)
        assert state[physics] == screen
        print(f"settle {pattern}, 7 bands, floor Y=215: {count} T ({count / 2000:.2f} ms)")

    def put(mem, name, value):
        mem[sym[name]:sym[name]+2] = word(value & 65535)

    def get(mem, name):
        return int.from_bytes(mem[sym[name]:sym[name]+2], "little", signed=True)

    state, _ = run(base[:], [("newRound", 0, 0, 0, 0)], end=sym["controls"], full=True)
    mem = bytearray(state[:65536])
    opponent = sym["otherTank"]
    target = (mem[opponent] - 0x90)*8 + 3
    target_y = mem[opponent+1] + 2
    put(mem, "pixelX", target)
    state, _ = run(mem, [("testGround", target_y, 0, 0, 0)], full=True)
    assert get(state, "impactX") == target and state[sym["circleY"]] == target_y
    state, _ = run(bytearray(state[:65536]),
                   [("runEffect", target_y, 0, target, sym["normalBlast"])], full=True)
    assert state[sym["playerNumber"]] == 1 and state[opponent+8] == 0
    assert state[sym["deadMask"]] == 2
    assert state[opponent+1] == mem[opponent+1]
    left = mem[sym["tankPage"]] * 256
    assert mem[left-256:left+512] == state[left-256:left+512]
    print("Direct hit on player 2: own tank intact, opponent destroyed, effect leaves turn to caller")

    for angle in range(37):
        mem = base[:]
        mem[sym["tankY"]], mem[sym["angleIndex"]] = 140, angle
        rad = math.radians(5 * (angle - 18))
        for page in (0x95, 0xB7):
            mem[sym["tankPage"]] = page
            pivot = (page-0x90)*8 + 3
            end = pivot + round(9 * math.sin(rad)), 140 - round(9 * math.cos(rad))
            draw = ("drawTank", 0, 0, 0, 0)
            state, _ = run(mem, [draw], full=True)
            assert (get(state, "muzzleX"), state[sym["muzzleY"]]) == end
            expected = bytearray(12288)
            for x, y in reference_line((pivot, 140), end):
                addr, bit = pixel(x, y)
                expected[addr] |= bit
            at = (page-0x90)*256 + 141
            expected[at:at+4] = bytes([255])*4
            assert state[SCREEN] == expected
            erased, _ = run(mem, [draw, ("eraseTank", 0, 0, 0, 0)])
            assert erased == bytes(12288)
        state, _ = run(mem, [("showValues", 0, 0, 0, 0)], full=True)
        degrees = (angle - 18) * 5
        label = f"{degrees:+3}" if degrees else "  0"
        for col, char in enumerate(label):
            font = sym["loader_font"] + 8*(ord(char)-32)
            dest = 0x9000 + 256*(sym["ANGLE_COL"]+6+col)
            assert state[dest:dest+8] == bytes((v*2)&255 for v in state[font:font+8]), degrees
        for power in (0, 10, 18):
            mem = base[:]
            mem[sym["angleIndex"]], mem[sym["powerIndex"]] = angle, power
            put(mem, "muzzleX", 59)
            mem[sym["muzzleY"]] = 124
            state, _ = run(mem, [("fire", 0, 0, 0, 0)], end=sym["flightFrame"], full=True)
            speed = 64 * (10 + 5 * power) / 100
            assert abs(get(state, "speedX") - speed * math.sin(rad)) < 0.500001
            assert abs(get(state, "speedY") + speed * math.cos(rad)) < 0.500001
            assert (get(state, "shotX"), get(state, "shotY")) == (59*64, 124*64)

    for x, y, vx, vy, hit in ((255, 124, 64, 128, (256, 125)), (310, 176, 0, -64, (310, 175)),
                              (180, -10, 64, 2, None), (382, 14, 64, 27, None),
                              (256, 150, -32, 0, (255, 150)), (1, HUD, -64, 0, (0, HUD))):
        mem = base[:]
        for name, value in (("shotX", x*64), ("shotY", y*64), ("pixelY", y),
                            ("speedX", vx), ("speedY", vy)):
            put(mem, name, value)
        if hit:
            at, bit = pixel(*hit)
            mem[mask_base + at] = bit
        state, _ = run(mem, [("stepShot", 0, 0, 0, 0)], full=True)
        assert get(state, "pixelX") == (x*64 + vx) // 64
        assert get(state, "pixelY") == (y*64 + vy) // 64
        assert get(state, "impactX") == (hit[0] if hit else 0)
        assert state[sym["circleY"]] == (hit[1] if hit else 0)
    mem = base[:]
    put(mem, "speedX", -1)
    put(mem, "pixelX", 123)
    state, _ = run(mem, [("stepShot", 0, 0, 0, 0)], full=True)
    assert get(state, "shotX") == -1
    assert get(state, "pixelX") == 123 and state[SCREEN] == bytes(12288)
    print("74 tank rasters and 37 HUD labels, 111 velocities, 7 trajectory edge cases OK")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--ticks", type=Path, default=Path("D:/Projects/RetroPC/Specialist/MySoft/z88dk/bin/z88dk-ticks.exe"))
    with tempfile.TemporaryDirectory() as directory:
        ticks = parser.parse_args().ticks
        for profile in ("std", "mx"):
            checks(ticks, Path(directory), profile)
