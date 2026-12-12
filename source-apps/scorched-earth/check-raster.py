"""Сверка собранного растра 8080 с попиксельным эталоном и подсчёт тактов."""
import argparse
import math
from pathlib import Path
import subprocess
import tempfile
from build import read_symbols
from scene_reference import scene_bits, sky_address, soil_source

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "bin/scorched-earth"
SCREEN = slice(0x9000, 0xC000)
HUD = 24


FONT = (ROOT / "assets/system-rom/fonts/6x8-KOI8.pf").read_bytes()


def glyph_bits(char):
    return bytes(2*v for v in FONT[8*ord(char):8*ord(char)+8])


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
    base[sym["keyScan"]:sym["keyScan"]+3] = bytes.fromhex("3e ff c9")  # Отпущенная клавиатура ПЗУ.
    mask_base = sym["terrainMask"]
    physics = slice(mask_base, mask_base + 12288)
    sky_cells = [sky_address(sym, col, row) for col in range(48) for row in range(sym["SKY_ROWS"])]
    ground_rows = sym.get("SOIL_ROWS", 32)
    start, stop = 0x100, 0x300
    src, dst = temp / "input.bin", temp / "output.bin"

    def run(mem, calls, *, end=stop, full=False):
        prog = bytearray(b"\x31\x00\xd8")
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

    # Первый импульс старого HEAVY занимал 61 квант 12-мс интервала.
    # Проверяем тот же сдвиг регистра у SHELL до начала порохового хвоста.
    mem = base[:]
    mem[sym["weaponIndex"]] = 1
    seed = mem[sym["noiseState"]] = 0xa7
    for _ in range(61):
        seed = (seed >> 1) ^ (0xb8 if seed & 1 else 0)
    fired, _ = run(mem,[("shotSound",0,0,0,0)],end=sym["shotSound.sample"],full=True)
    assert fired[sym["noiseState"]] == seed

    # На одинаковом грунте от SHELL и HEAVY динамик получает одну и ту же
    # последовательность вплоть до конца. Считаем вызовы генератора и его состояние.
    pulses = 0xda80
    audio_runs = []
    for warhead in ("normalBlast","heavyBlast"):
        mem = base[:]
        body = sym["nukePulse"]
        trampoline = pulses+2
        # Сохраняем флаги, увеличиваем счётчик и исполняем исходную команду LDA.
        assert mem[body] == 0x3a
        code = b"\xe5\x2a"+word(pulses)+b"\x23\x22"+word(pulses)+b"\xe1"+mem[body:body+3]+b"\xc3"+word(body+3)
        mem[trampoline:trampoline+len(code)] = code
        mem[body:body+3] = b"\xc3"+word(trampoline)
        mem[sym["impactSound"]] = 0x76   # HLT выдаст ошибку при прежнем отдельном ударе.
        mem[physics] = (bytes(150)+bytes([255])*106)*48
        state, _ = run(mem,[("runEffect",150,0,180,sym[warhead])],end=sym["ringEffect.ringsDone"],full=True)
        audio_runs.append((int.from_bytes(state[pulses:pulses+2],"little"),state[sym["noiseState"]]))
    assert audio_runs[0][0] > 100 and audio_runs[0] == audio_runs[1], audio_runs

    # Заставка содержит только фон и надписи, поверхность меняется с зерном.
    previews = []
    for seed in (0x1234, 0x5678):
        mem = base[:]
        mem[sym["seed"]:sym["seed"]+2] = word(seed)
        state, _ = run(mem, [("titleScreen", 0, 0, 0, 0)], end=sym["titlePoll"], full=True)
        assert state[sym["playerNumber"]] == 0
        previews.append(state[physics])
        clean, _ = run(bytearray(state[:65536]), [("paintRect", 0, 255, 0xbf00, 0x9000)])
        for at, (before, after) in enumerate(zip(state[SCREEN], clean)):
            col, y = divmod(at, 256)
            if not (8 <= y < 24 or 9 <= col < 39 and 99 <= y < 171):
                assert before == after, ("title landscape", col, y)
        for label, y, col in (("Left / Right - Change angle", 108, 10),
                              ("Up / Down    - Change power", 120, 10),
                              ("Space        - Fire", 132, 10), ("0...9  choose weapon", 144, 10), ("Press space to start!", 158, 13)):
            for i, char in enumerate(label):
                dest = 0x9000 + (col+i)*256+y
                assert state[dest:dest+8] == glyph_bits(char)
    assert previews[0] != previews[1]

    # Исполняем все обработчики на 8080. Зонд вместо кольца записывает точку,
    # радиус и цвет каждого подрыва до осыпания, отдельно проверенного ниже.
    log, cursor = 0xd650, 0xd640
    def weapon_trial(number, *, chain=False):
        mem = base[:]
        for label in ("frameWait", "frameBegin", "shotSound", "toneStop"):
            mem[sym[label]] = 0xc9
        # PUSH PSW / MOV B,M / LHLD cursor; пять байтов записи; SHLD cursor / RET.
        stub = (bytes.fromhex("f5 46 2a")+word(cursor)+bytes.fromhex("73 23 72 23 f1 77 23 70 23 3a")
                +word(sym["flashColor"])+bytes.fromhex("77 23 22")+word(cursor)+b"\xc9")
        mem[sym["ringEffect"]:sym["ringEffect"]+len(stub)] = stub
        mem[cursor:cursor+2] = word(log)
        mem[physics] = (bytes(150)+bytes([255])*106)*48
        if number == 4:
            mem[mask_base+32*256+150:mask_base+32*256+152] = bytes(2)
        if number == 6:
            mem[mask_base+24*256+HUD:mask_base+25*256] = bytes([255])*(256-HUD)
        for label, page, player in (("tankPage", 0x94, 1), ("otherTank", 0xbc, 2)):
            at = sym[label]
            mem[at:at+10] = bytes((page, 100, 36 if number == 6 else 27, 4,
                                    40 if player == 1 else 105, player-1, 96, player, 0, number))
        mem[sym["keyScan"]:sym["keyScan"]+3] = bytes([0x3e,0,0xc9])
        if chain:
            mem[sym["deadMask"]] = 3
            mem[sym["otherTank"]+9] = 0
            calls = [("cookOff", 0, 0, 0, 0)]*2
            result, _ = run(mem, calls, full=True)
            assert result[sym["spentMask"]] == 3 and result[sym["playerNumber"]] == 1
        else:
            result, _ = run(mem, [("fire", 0, 0, 0, 0)], end=sym["controls"], full=True)
            assert result[sym["playerNumber"]] == 2
        end = int.from_bytes(result[cursor:cursor+2], "little")
        assert log <= end < log+100
        rings = [(int.from_bytes(result[i:i+2], "little"), *result[i+2:i+5]) for i in range(log,end,5)]
        if number in (7,8):
            for i in range(result[sym["effectCount"]]):
                at = sym["effectsList"]+7*i
                rings.append((int.from_bytes(result[at:at+2],"little"),result[at+2],result[at+5],12))
        return rings
    hits = [weapon_trial(n) for n in range(10)]
    assert [len(row) for row in hits] == [1,1,1,1,1,0,1,5,4,1], hits
    assert [row[0][2] for row in hits if row] == [76,24,38,24,19,12,6,12,38], hits
    assert hits[2][0][3] == 14 and hits[0][0][3] == 15
    assert hits[4][0][:2] == (263,151)
    assert hits[3] == hits[1]
    assert len({x for x,*_ in hits[7][1:]}) == 4
    assert hits[8][0][:2] == hits[1][0][:2] and all(h[2] == 12 for h in hits[8])
    assert hits[6][0][:2] == (192,96)
    assert [r for x,y,r,color in weapon_trial(2,chain=True)] == [38,76]
    cookoff = weapon_trial(8,chain=True)
    assert cookoff[0][2] == 76 and any(r == 12 and x != 35 for x,y,r,color in cookoff), cookoff
    # На первом кадре CLUSTER сравниваем все три смещения с кадром родителя.
    for vx, vy in ((51,-36),(-51,36),(6,0),(0,-6),(-3,4)):
        mem = base[:]
        for name, val in (("speedX", vx), ("speedY", vy)):
            mem[sym[name]:sym[name]+2] = word(val & 65535)
        calls = [("setLaunch", 110, 0, 172, 0)]
        parent, _ = run(mem, calls + [("shotAdvance", 0, 0, 0, 0)], full=True)
        children, _ = run(mem, calls + [("splitFlight", 0, 0, 0, 0)],
                          end=sym["seedPieces.wait"], full=True)
        def delta(state, address):
            x = int.from_bytes(state[address:address+2], "little") - 172*64
            y = int.from_bytes(state[address+2:address+4], "little") - 110*64
            return x, y
        travel = delta(parent, sym["shotX"])
        parts = [delta(children, sym["flightSlots"] + i*sym["PIECE_SIZE"]) for i in range(3)]
        assert len(set(parts)) == 3 and parts[0][0]+parts[2][0] == 2*parts[1][0]
        assert all(math.hypot(*p) <= math.hypot(*travel) for p in parts), (travel, parts)
    # Холм слева перехватывает один осколок раньше остальных. Оба исходных
    # направления ствола дают один и тот же разлёт погибшего танка.
    landings = []
    for aim in (0,36):
        mem = base[:]
        for x in range(384):
            at,bit = pixel(x,0)
            for y in range(154 if x < 149 else 215,256):
                mem[mask_base+at+y] |= bit
        mem[sym["angleIndex"]] = aim
        mem[sym["powerIndex"]] = 18 if aim else 0
        mem[sym["intervalNoiseWait"]] = 0xc9
        call = [("splitFromTank",140,0,150,0)]
        frame,_ = run(mem,call,end=sym["updateFlashes.bounds"],full=True)
        fx = sym["effectsList"]
        assert frame[sym["effectCount"]] == frame[sym["piecesFlying"]] == 1
        assert frame[fx+2] == 154 and frame[fx+4] == 3
        final,_ = run(mem,call,full=True)
        landings.append([final[fx+7*i:fx+7*i+3] for i in range(3)])
    assert landings[0] == landings[1]
    # Лазер попадает в противника. Тот взрывается нюкой и убивает стрелка,
    # находящегося за пределами исходного взрыва. Очки решаются после всей цепи.
    mem = base[:]
    mem[physics] = (bytes(145)+bytes([255])*111)*48
    for label in ("frameWait", "frameBegin", "frameNoiseWait", "intervalNoiseWait", "shotSound",
                  "blastSound", "toneStop"):
        mem[sym[label]] = 0xc9
    for label,page,y,x,num,weapon in (("tankPage",0x98,140,72,1,6),("otherTank",0x9e,139,112,2,0)):
        at = sym[label]
        mem[at:at+10] = bytes((page,y,36,6,x,0,140,num,0,weapon))
    chain, _ = run(mem, [("fire",0,0,0,0)], end=sym["roundResult"], full=True)
    assert chain[sym["deadMask"]] == chain[sym["spentMask"]] == 3
    assert chain[sym["playerNumber"]] == 1 and chain[physics] != mem[physics]
    print(f"{profile}: ten weapons, submunitions, roller, flow, beam and magazine chain OK")

    # Правый игрок раскрывает парашют над левым танком с боекомплектом SCATTER.
    # Опрос клавиш возвращает сначала отпускание, со второго кадра — пробел.
    mem = base[:]
    mem[physics] = (bytes(165)+bytes([255])*91)*48
    for label in ("frameBegin","frameWait","intervalNoiseWait","toneStop","shotSound"):
        mem[sym[label]] = 0xc9
    scan = sym["keyScan"]
    mem[scan:scan+3] = bytes([0xc3])+word(0xd500)
    mem[0xd500:0xd50d] = bytes.fromhex("3a 20 d5 3c 32 20 d5 fe 02 3e 20 d0 af")
    mem[0xd50d] = 0xc9
    for label,page,y,x,n,weapon in (("tankPage",0xb8,160,52,2,9),("otherTank",0x96,160,56,1,7)):
        p = sym[label]
        mem[p:p+10] = bytes([page,y,18,0,x,0,118,n,0,weapon])
    result,_ = run(mem,[("fire",0,0,0,0)],end=sym["roundResult"],full=True)
    fx = sym["effectsList"]
    origin = (0x96-0x90)*8+3
    assert (result[sym["deadMask"]],result[sym["spentMask"]],result[sym["effectCount"]]) == (1,1,5)
    landing = result[sym["otherTank"]+1]
    assert landing > 160
    assert result[fx:fx+3] == word(origin)+bytes([landing+2])
    for i in range(1,5):
        x = int.from_bytes(result[fx+7*i:fx+7*i+2],"little")
        assert abs(x-origin)<40, (i,x,origin)
    # Детонация боекомплекта лазера завершается на обычных осколках корпуса.
    mem = base[:]
    mem[sym["playerNumber"]] = mem[sym["deadMask"]] = 1
    mem[sym["weaponIndex"]] = 6
    mem[sym["beamEffect"]] = 0x76
    result,_ = run(mem,[("cookOff",0,0,0,0)],full=True)
    assert result[sym["spentMask"]] == 1

    # Близкие центры пересекают байтовую границу. Каждая точка проверяется
    # по объединению дисков, включая участок, ранее затиравшийся соседней сферой.
    mem = base[:]
    centers = ((80,120,9),(86,122,6),(90,125,12))
    mem[sym["effectCount"]] = len(centers)
    mem[sym["dirtyTop"]],mem[sym["dirtyBottom"]] = 108,137
    for i,(x,y,r) in enumerate(centers):
        addr = sym["effectsList"]+7*i
        mem[addr:addr+7] = word(x)+bytes([y,0,r,r,0])
    ground = bytes([255])*12288
    mem[physics] = ground
    stage, _ = run(mem, [("renderFlashes",0,0,0,0)], full=True)
    for x in range(64,112):
        for y in range(106,141):
            inside = any(abs(y-cy)<=r and abs(x-cx)<=round(math.sqrt(r*r-(y-cy)**2))
                         for cx,cy,r in centers)
            at,bit = pixel(x,y)
            assert bool(stage[mask_base+at]&bit) != inside, (x,y,inside)
            if inside:
                assert bool(stage[0x9000+at]&bit) == (profile=="std"), (x,y,profile)
    # При уменьшении первого диска второй по-прежнему закрашивает перекрытие.
    # Эталон восстановления берётся из уже вырезанного кратера.
    mem = bytearray(stage[:65536])
    for i,(_,_,r) in enumerate(centers):
        addr = sym["effectsList"]+7*i+3
        mem[addr:addr+2] = bytes([r,(0,3,9)[i]])
    stage,_ = run(mem,[("renderFlashes",0,0,0,0)],full=True)
    for x in range(75,101):
        for y in range(117,130):
            if (x-90)**2+(y-125)**2 <= 8**2:
                at,bit = pixel(x,y)
                assert bool(stage[0x9000+at]&bit) == (profile=="std")
    # Знаковые компоненты скорости по обе стороны от зенита и горизонта.
    for degrees in (-15,-7,0,1,44,45,46,89,90,91,134,135,136,179,180,185,195):
        mem = base[:]
        coarse,fine = divmod(degrees,5)
        mem[sym["angleIndex"]],mem[sym["angleFine"]] = coarse&255,fine
        aim, _ = run(mem, [("aimVelocity",0,64<<8,0,0)], full=True)
        for label, func in (("speedX",math.sin),("speedY",lambda x: -math.cos(x))):
            actual = int.from_bytes(aim[sym[label]:sym[label]+2], "little", signed=True)
            assert abs(actual-64*func(math.radians(degrees-90))) <= 0.75, (degrees,label,actual)

    # Начальный горизонтальный луч проходит над танком. Его достаёт край
    # развёртки в 1° на расстоянии 280 точек (перепад в пять строк).
    mem = base[:]
    mem[sym["angleIndex"]] = 36
    mem[sym["otherTank"]:sym["otherTank"]+4] = bytes([0xb6,104,36,0])
    mem[sym["otherTank"]+7] = 2
    mem[sym["tankPage"]] = 0x92
    mem[sym["playerNumber"]] = 1
    mem[sym["satelliteSound"]] = mem[sym["frameWait"]] = 0xc9
    state,_ = run(mem,[("beamEffect",100,0,24,0)],end=sym["ringEffect"],full=True)
    assert state[sym["beamHit"]] == 2 and state[sym["beamHitY"]] == 104, (state[sym["beamHit"]],state[sym["beamHitY"]],state[sym["beamEnds"]:sym["beamEnds"]+9].hex())
    ends = sym["beamEnds"]
    assert [state[ends+i] for i in (2,5,8)] == [100,103,104]
    # Предельные наклоны с обеих сторон дают диагонали вниз.
    for index,start_x,wall,expected in ((45,80,120,120),(247,200,159,121)):
        mem = base[:]
        mem[sym["angleIndex"]] = index
        mem[sym["satelliteSound"]] = mem[sym["frameWait"]] = 0xc9
        col = mask_base+(wall//8)*256
        mem[col:col+256] = bytes([255])*256
        state,_ = run(mem,[("beamEffect",80,0,start_x,0)],end=sym["ringEffect"],full=True)
        assert state[sym["beamHitY"]] == expected,(index,state[sym["beamHitY"]])
    # Смена двух длинных наклонных линий во время звучания, без подготовки трасс.
    mem = base[:]
    mem[sym["launchY"]] = 40
    addr = sym["beamEnds"]
    mem[addr:addr+6] = word(383)+bytes([180])+word(383)+bytes([184])
    mem[sym["beamCursor"]:sym["beamCursor"]+2] = word(addr)
    _, ticks_switch = run(mem,[("beamAdvance",0,0,0,0)])
    print(f"{profile}: 383-pixel laser sweep redraw {ticks_switch} T ({ticks_switch/2000:.1f} ms)")
    # На ровном грунте и крутом склоне бюджет даёт 25 смоченных столбцов.
    # Чаша шириной пять точек удерживает весь объём слоем в десять пикселей.
    volume, film = sym["FLOW_VOLUME"], sym["FLOW_FILM"]
    cases = [(origin, [160]*384, "film") for origin in (0, 190, 383)]
    cases += [(190, [max(96, min(235, 160+sign*3*(x-190))) for x in range(384)], "film")
              for sign in (-1, 1)]
    cases.append((190, [180 if abs(x-190) <= 2 else 148 for x in range(384)], "bowl"))
    cases.append((190, [166 if abs(x-190) <= 1 else 158 for x in range(384)], "spill"))
    for offset in (-5, 5):
        cases.append((190, [max(96, 180-abs(x-190-offset)*3) for x in range(384)], "slope-bowl"))
    for origin, heights, shape in cases:
        mem = base[:]
        ground = bytearray(12288)
        for x, height in enumerate(heights):
            at, bit = pixel(x, 0)
            for y in range(height, 256):
                ground[at+y] |= bit
        mem[physics] = ground
        fire = [("runEffect", heights[origin], 0, origin, sym["fireTrail"])]
        pool,_ = run(mem, fire, end=sym["flowEffect.lit"], full=True)
        start_x = int.from_bytes(pool[sym["flowStart"]:sym["flowStart"]+2], "little")
        width = pool[sym["flowWidth"]]
        floors = pool[sym["flowFloor"]+1:sym["flowFloor"]+1+width]
        levels = pool[sym["flowLevel"]+1:sym["flowLevel"]+1+width]
        wet = {start_x+i: f-y for i,(f,y) in enumerate(zip(floors,levels)) if y < f}
        assert sum(wet.values()) == volume and pool[physics] == ground, (shape,origin,wet)
        assert origin in wet and len(wet) == max(wet)-min(wet)+1 and min(wet.values()) >= film
        if shape == "film":
            span = volume//film
            left = max(0, min(384-span, origin-span//2))
            assert wet == dict.fromkeys(range(left, left+span), film), (origin,wet)
        elif shape == "bowl":
            assert wet == dict.fromkeys(range(origin-2,origin+3), volume//5), wet
        elif shape == "spill":
            assert min(wet) < origin-1 and max(wet) > origin+1
            assert all(wet[x] >= 8 for x in range(origin-1,origin+2)), wet
        else:
            assert wet[heights.index(max(heights))] > wet[origin] and wet[origin] == film, wet
        for x in wet:
            at, bit = pixel(x, heights[x])
            for k in range(3):
                ground[at+k] &= 255^bit
        end,_ = run(mem, fire, full=True)
        assert end[physics] == ground, (shape,origin)

    # В каждом видимом кадре записываем X/Y, подрыв перехватываем до изменения грунта.
    def roll(x, y, vx, heights, tank=None, side=1):
        mem = base[:]
        ground = bytearray(12288)
        for col in range(384):
            height = heights(col)
            at, bit = pixel(col, 0)
            for row in range(height, 256):
                ground[at+row] |= bit
        mem[physics] = mem[SCREEN] = ground
        mem[sym["playerNumber"]] = side
        mem[sym["otherTank"]+7] = 3-side
        mem[sym["deadMask"]] = 3
        if tank:
            label, page, pivot = tank
            owner = mem[sym[label]+7]
            mem[sym["deadMask"]] ^= owner
            mem[sym[label]:sym[label]+3] = bytes((page, pivot, 18))
        mem[sym["speedX"]:sym["speedX"]+2] = word(vx & 65535)
        head, trace, blast, hook = 0xd100, 0xd200, 0xd110, 0xd120
        mem[head:head+2] = word(trace)
        # HL=указатель журнала, DE=координата X. Записать X, затем Y, увеличить указатель.
        record = (b"\x2a"+word(sym["pixelX"])+b"\xeb\x2a"+word(head)+bytes.fromhex("73 23 72 23 3a")
                  +word(sym["pixelY"])+bytes.fromhex("77 23 22")+word(head)+b"\xc9")
        mem[hook:hook+len(record)] = record
        mem[sym["intervalNoiseWait"]:sym["intervalNoiseWait"]+3] = b"\xc3"+word(hook)
        detonate = b"\x32"+word(blast+2)+b"\xeb\x22"+word(blast)+b"\xc9"
        mem[sym["ringEffect"]:sym["ringEffect"]+len(detonate)] = detonate
        state, _ = run(mem, [("runEffect", y, 0, x, sym["rollContact"])], full=True)
        end = int.from_bytes(state[head:head+2], "little")
        assert trace <= end < 0xd800 and state[physics] == ground
        if not tank:
            assert state[SCREEN] == ground
        def point(addr):
            return int.from_bytes(state[addr:addr+2], "little"), state[addr+2]
        return [point(p) for p in range(trace,end,3)], point(blast) if state[blast+2] else None

    for direction in (-1, 1):
        origin = 255
        def valley(x):
            d = (x-origin)*direction
            return 150 + max(-3, min(3,d)) - (d > 6)
        frames, hit = roll(origin, 150, -32*direction, valley)
        assert hit == (origin+6*direction,152)
        assert frames[0] == (origin,149) and frames[-1] == hit
        assert all(abs(x-u)+abs(y-v) == 1 and y >= v for (u,v),(x,y) in zip(frames,frames[1:]))
        # Плоское дно, резкая стенка и посадка точно в однопиксельном минимуме.
        assert roll(190,150,direction,lambda x: 150 if x == 190 else 148) == ([(190,149)],(190,149))
        edge = 2 if direction < 0 else 381
        for vx in (direction, 0):
            frames, hit = roll(edge,150,vx,lambda x: 150,side=2 if direction < 0 else 1)
            assert frames == [(edge+i*direction,149) for i in range(3)] and hit is None
        # Живой танк с любой стороны, включая собственный. Первый бит нижней строки корпуса.
        tank = ("tankPage" if direction < 0 else "otherTank",0xa1,145)
        start_x, contact_x = (151,142) if direction < 0 else (125,137)
        frames, hit = roll(start_x,150,direction,lambda x: 150,tank)
        assert hit == (contact_x,149) and frames[-1] == (contact_x-direction,149)
        assert roll(138,147,direction,lambda x: 150,tank) == ([],(138,147))
    frames, hit = roll(200,150,32,lambda x: 148 if x >= 204 else 150 if x >= 198 else 152 if x == 197 else 149)
    assert max(x for x,y in frames) == 203 and hit == (197,151)
    frames, hit = roll(190,150,32,lambda x: 100 if x >= 190 else 170 if x >= 188 else 160)
    assert frames[0] == (189,149) and hit == (188,169)
    # Открытая к краю полка имеет выход обратно, замкнутая впадина — два подъёма.
    frames, hit = roll(3,150,32,lambda x: 148 if x >= 7 else 150)
    assert [x for x,y in frames] == [3,4,5,6,5,4,3,2,1,0] and hit is None
    assert roll(201,255,1,lambda x: 256) == ([],None)
    frames, hit = roll(200,250,1,lambda x: 256 if x == 201 else 250)
    assert frames[-1] == (201,255) and hit is None

    # При стирании нюки внутренний радиус доходит до нуля. Проверяем всю
    # область временных таблиц, включая маски точки, осыпи и частицы ветра.
    mem = base[:]
    begin, end = sym["wideOctant"], sym["gameEnd"]
    guard = bytearray((i*37+91)&255 for i in range(end-begin))
    mem[begin:end] = guard
    for name in ("wideOctant","wideWidths"):
        off = sym[name]-begin
        guard[off:off+2] = bytes((0,255))
    point,_ = run(mem,[("makeOctant",0,0,0,0)], full=True)
    assert point[begin:end] == guard
    for center in (0, 191, 383):
        mem = base[:]
        mem[physics] = (bytes(128)+bytes([255])*128)*48
        blast,_ = run(mem,[("runEffect",170,0,center,sym["nukeBlast"])], full=True)
        for label, size in (("xMasks",8),("weaponShots",20),("weaponNames",20),("burstFrames",26),("canopyShape",37)):
            off = sym[label]
            assert blast[off:off+size] == base[off:off+size], (profile,center,label)
    # После ядерного взрыва результат ускоренного падения каждой битовой вертикали
    # должен совпасть с равновесием, включая граничные Y=24 и Y=255.
    mem = base[:]
    mem[sym["firstPage"]], mem[sym["lastPage"]], mem[sym["lastRow"]] = 0x90,0x93,255
    ground = bytearray((i*73 ^ i//7)&255 for i in range(12288))
    mem[physics] = ground
    for x in range(32):
        at, bit = pixel(x,0)
        count = sum(bool(ground[at+y]&bit) for y in range(HUD,256))
        for y in range(HUD,256):
            ground[at+y] = (ground[at+y] & (255^bit)) | (bit if y >= 256-count else 0)
    # Сторож за последней рабочей полосой должен пережить все кадры.
    mem[sym["fallTops"]+4] = HUD
    guard = mask_base+4*256
    outside = bytes(mem[guard:guard+256])
    packed, ticks_used = run(mem, [("settleNuke",0,0,0,0)], full=True)
    assert packed[guard:guard+256] == outside
    assert packed[physics] == ground
    print(f"{profile}: downhill trails, roller contacts and exact fast settlement OK ({ticks_used} T)")
    # В одном укрупнённом кадре точка может пройти k строк. В эталоне
    # повторяем ровно k однопиксельных шагов независимо для всех битовых колонок.
    for stride in (8,16):
        for hole in (stride-1,stride,stride+1):
            mem = base[:]
            mem[sym["firstPage"]], mem[sym["lastPage"]], mem[sym["lastRow"]] = 0x90,0x92,255
            mem[sym["fallMultiStep.stride"]+1] = stride
            masks = bytearray(12288)
            for xcol in range(3):
                for y in range(145,256):
                    empty = 182 <= y < 182+hole and (xcol != 2 or y%5 != 0)
                    masks[xcol*256+y] = 0 if empty else (255 if y > 218 or y%3 else (0xa5^y))
            mem[physics] = masks
            state,_ = run(mem,[("findFallTops",0,0,0,0),("fallMultiStep",0,0,0,0)], full=True)
            for _ in range(stride):
                for xcol in range(3):
                    for y in range(254,HUD-1,-1):
                        pos = 256*xcol+y
                        moving = masks[pos] & ~masks[pos+1]
                        masks[pos] ^= moving
                        masks[pos+1] |= moving
            assert state[physics] == masks,(stride,hole)

    # При стирании ядерной вспышки сначала возвращается внешняя полоса,
    # при стирании обычной цветной вспышки — центр. Сверяем пиксели после полосы.
    for color, stage in ((14,"outerStep"), (15,"innerStep")):
        mem = base[:]
        if profile == "mx":
            tile = mem[sym["storm0"]+2]
            for pos in sky_cells:
                mem[pos] = tile
            mem[SCREEN] = bytes([255])*12288
        mem[0xd480:0xd485] = word(sym["tintedRing"])+bytes([color,24,0])
        wave, _ = run(mem, [("runEffect",128,0,195,0xd480)], end=sym["finishRings."+stage], full=True)
        for x, inner in ((195,True),(219,False)):
            at, bit = pixel(x,128)
            clean = bool(wave[0x9000+at]&bit) == bool(mem[0x9000+at]&bit)
            assert clean == (inner == (color==14)), (profile,color,x)
        # Две соседние точки в одном аппаратном байте по разные стороны кромки.
        boundary = ((195,True),(194,False)) if color == 14 else ((174,True),(175,False))
        for x,restored in boundary:
            at,bit = pixel(x,128)
            assert bool((wave[0x9000+at] ^ mem[0x9000+at]) & bit) != restored, (profile,color,x)
        done, _ = run(mem, [("runEffect",128,0,195,0xd480)], full=True)
        assert done[SCREEN] == mem[SCREEN], (profile,color,[(i//256,i%256,v,mem[0x9000+i]) for i,v in enumerate(done[SCREEN]) if v != mem[0x9000+i]][:20])

    # Настоящий верхний материал каждой темы и оба типа тяжёлых вспышек.
    mem = base[:]
    themes = set()
    for _ in range(64):
        state,_ = run(mem,[("sceneMaterials",0,0,0,0)],full=True)
        mem = bytearray(state[:65536])
        theme = mem[sym["sceneTheme"]]
        themes.add(theme)
        for standard in (14,15):
            flash,_ = run(mem,[("setFlash",standard,0,0,0)],full=True)
            clash = (standard == 14 and theme in (2,3)) or (standard == 15 and theme == 4)
            assert flash[sym["flashKind"]] == standard
            assert flash[sym["flashColor"]] == standard ^ int(clash), (profile,theme,standard)
        if len(themes) == 5:
            break
    assert len(themes) == 5

    # Полностью занятый байт на MX вмещает оба цвета. На границе с небом
    # красные и жёлтые маски чередуются по строкам и сохраняют свои координаты.
    mem = base[:]
    for row, red, yellow, expected in ((168,0x30,0,0x30), (168,0,0x42,0x42),
                                       (168,0xf0,0x0f,0x0f), (169,0xf0,0x0f,0x0f if profile=="mx" else 0xf0),
                                       (168,0x30,0x03,0x03), (169,0x30,0x03,0x30)):
        addr = 0xa000+row
        state,_ = run(mem,[("flowByte",0,0,red*256+yellow,addr)],full=True)
        assert state[addr] == expected, (profile,row,red,yellow,state[addr])
        if profile == "mx" and red|yellow == 255:
            assert state[sym["IO_COLOR"]] == sym["SPARK_YELLOW"] | sym["BLAST_BG"]

    # При стирании часть одного байта содержит грунт, часть — воздух, а в
    # оставшейся части ещё горит вспышка. Проверяем и биты земли, и её атрибут.
    mem = base[:]
    x,y = 190,168
    at,_ = pixel(x,y)
    addr = 0x9000+at
    mem[mask_base+at] = 0xb0
    mem,_ = run(mem,[("sceneMaterials",0,0,0,0),("sceneSky",0,0,0,0),("paintByte",0,0,0,addr)],full=True)
    mem = bytearray(mem[:65536])
    ink_reg = sym["IO_COLOR" if profile != "std" else "STD_KEYB_C"]
    for mode in (1,2):
        mem[sym["eraseMode"]] = mode
        mem[sym["remainLeft"]] = mem[sym["remainRight"]] = addr>>8
        mem[sym["remainLM"]] = 0 if mode==1 else 0xe7
        mem[sym["remainRM"]] = 0
        edge,_ = run(mem,[("eraseFlashByte",0x18,0,0,addr)],full=True)
        assert edge[ink_reg] == mem[ink_reg] and edge[addr]&0xe7 == mem[addr]&0xe7,(profile,mode)
        if profile == "std":
            shifted,_ = run(mem,[("nextFlashPhase",0,0,0,0),("eraseFlashByte",0x18,0,0,addr)],full=True)
            assert shifted[addr] == edge[addr] and shifted[ink_reg] == sym["SPARK_RED"]

    # Один и тот же кратер, одна и та же исходная маска. Измеряем
    # попиксельное осыпание без ожиданий и укрупнённые шаги ядерного.
    mem = base[:]
    mem[sym["firstPage"]], mem[sym["lastPage"]], mem[sym["lastRow"]] = 0x94,0x9b,212
    for col in range(4,12):
        at = mask_base+col*256
        mem[at+145:at+163] = bytes([255])*18
        mem[at+163:at+196] = bytes([0x08,0x41,0x12])*11
        mem[at+196:at+256] = bytes([255])*60
    first_frame, _ = run(mem, [("settleNuke",0,0,0,0)], end=sym["fallMultiStep.frameDone"], full=True)
    assert first_frame[physics] != mem[physics]
    slow, old_ticks = run(mem, [("terrainClose",0,0,0,0)], full=True)
    fast, new_ticks = run(mem, [("settleNuke",0,0,0,0)], full=True)
    assert fast[physics] != first_frame[physics]
    assert slow[physics] == fast[physics] and new_ticks < old_ticks, (old_ticks,new_ticks,[(i//256,i%256,a,b) for i,(a,b) in enumerate(zip(slow[physics],fast[physics])) if a!=b][:12])
    print(f"{profile}: settlement on same 8 columns {old_ticks} -> {new_ticks} T")
    # Запись на порт цвета в модели одновременно протоколируем по адресу VRAM.
    # Сравниваем с самими исходными байтами и цветами до падения плиты на 19 строк.
    col, top, height, distance = 9, 134, 27, 19
    floor = top+height+distance
    page = 0x90+col
    mem = base[:]
    for xcol in (col, col+1):
        addr = mask_base+256*xcol
        mem[addr+top:addr+top+height] = bytes([255])*height
        mem[addr+floor:addr+256] = bytes([255])*(256-floor)
    mem,_ = run(mem,[("sceneMaterials",0,0,0,0),("sceneSky",0,0,0,0)],full=True)
    mem = bytearray(mem[:65536])
    for y in range(top//8, (floor+7)//8):
        tile = sym[("MAT_GRASS","MAT_LOAM","MAT_SNOW","MAT_ICE")[y%4]]
        mem[sym["sceneTiles"]+col*ground_rows+y-(32-ground_rows)] = tile
    mem[sym["selectTile.lastY"]+1] = 1
    # Подмена только OUT в обеих процедурах вывода: исходная запись в порт
    # сохраняется, в свободной памяти модели остаётся теневая карта атрибутов.
    port = sym["IO_COLOR" if profile == "mx" else "STD_KEYB_C"]
    probe = 0xd900
    hook = b"\x32"+word(port)+bytes.fromhex("e5 f5 7c c6 30 67 f1 77 e1 c9")
    mem[probe:probe+len(hook)] = hook
    for name in ("paintByte","paintMaskByte"):
        at = mem.index(b"\x32"+word(port),sym[name],sym[name]+100)
        mem[at:at+3] = b"\xcd"+word(probe)
    # В быстрой ветке SET_INK выполняется ещё при HL=таблица цвета, поэтому
    # для неё протоколируем по восстановленным координатам сразу при записи VRAM.
    direct = mem.index(bytes.fromhex("7e 2c 77 62"),sym["fallStep.fullPage"])
    mem[direct:direct+3] = b"\xcd"+word(probe+32)
    write = bytes.fromhex("7e 2c 77 e5 f5 7c c6 30 67 3a")+word(port)+bytes.fromhex("77 f1 e1 c9")
    mem[probe+32:probe+32+len(write)] = write
    # Время и положение тени проверяем на двух соседних полосах после вытеснения кэша.
    mem[sym["firstPage"]], mem[sym["lastPage"]], mem[sym["lastRow"]] = page,page+1,220
    field = ("paintRect",0,255,(page+1)*256,page*256)
    initial,_ = run(mem,[field],full=True)
    initial = bytearray(initial[:65536])
    pixels = initial[page*256+top:page*256+top+height]
    inkpage = (page+0x30)*256
    colors = initial[inkpage+top:inkpage+top+height]
    assert len(set(colors)) >= 3 and len(set(pixels)) >= 3
    for entry in ("terrainClose","settleNuke"):
        moved,cycles = run(initial[:],[(entry,0,0,0,0)],full=True)
        for again in (False,True):
            if again:
                moved = bytearray(moved[:65536])
                moved[page*256+top:page*256+floor] = bytes([0x55])*(floor-top)
                moved,_ = run(moved,[field],full=True)
            assert moved[page*256+top+distance:page*256+floor] == pixels, (entry,again,"texture")
            assert moved[inkpage+top+distance:inkpage+floor] == colors, (entry,again,"palette")
            assert [soil_source(moved,sym,col,y+distance) for y in range(top,top+height)] == list(range(top,top+height))
            for y in range(top,top+distance):
                assert moved[page*256+y] == scene_bits(initial,sym,col,y,0)
        print(f"{profile}: {entry}, slab 2x27 bytes, 19-row fall, original bitmap and ink: {cycles} T")

    # При смешении строк левый занятый пиксель задаёт общий атрибут.
    # За ним по-прежнему следуют биты всех восьми независимых вертикалей.
    for incoming, retained, source_y in ((0xf0,0x0f,150),(0x0f,0xf0,151)):
        mem = base[:]
        p = mask_base+col*256
        mem[p+150:p+153] = bytes((incoming,retained,255))
        mem[sym["firstPage"]] = mem[sym["lastPage"]] = page
        mem[sym["lastRow"]] = 152
        for entry in ("terrainClose","settleNuke"):
            mixed,_ = run(mem[:],[(entry,0,0,0,0)], full=True)
            assert mixed[p+151] == 255 and soil_source(mixed,sym,col,151) == source_y

    # Многократно нарушенные слои принудительно проходят через плотный формат.
    # Идентичность после смены рабочей полосы и сброс на новой карте.
    mem = base[:]
    mem[sym["soilOpen.cached"]+1] = page
    origin_rows = bytes(y & 254 for y in range(sym["SOIL_TOP"],256))
    p = sym["soilRows"]+sym["SOIL_TOP"]
    mem[p:p+len(origin_rows)] = origin_rows
    packed,_ = run(mem,[("soilSave",0,0,0,0),("soilOpen",page+1,0,0,0),("soilOpen",page,0,0,0)],full=True)
    assert packed[sym["soilTouched"]+col] == 2 and packed[p:p+len(origin_rows)] == origin_rows
    assert bytes(soil_source(packed,sym,col,y) for y in range(sym["SOIL_TOP"],256)) == origin_rows
    mem = bytearray(packed[:65536])
    mem[sym["soilOpen.cached"]+1] = page+1
    probe = 0xd900
    sym["sampleSource"] = probe
    # MOV A,L / STA probe+16: читаем результат удалённой полосы, сохраняя владельца кэша.
    mem[probe:probe+8] = b"\xcd"+word(sym["soilLookup"])+b"\x7d\x32"+word(probe+16)+b"\xc9"
    for row in (96,127,183,254,255):
        sample,_ = run(mem,[("sampleSource",0,0,0,page*256+row)],full=True)
        assert sample[probe+16] == row & 254 and sample[sym["soilOpen.cached"]+1] == page+1
    clean,_ = run(bytearray(packed[:65536]),[("terrainNew",0,0,0,0)],full=True)
    assert not any(clean[sym["soilTouched"]:sym["soilTouched"]+48])

    # Минимальное окно у правого нижнего края: обрезка, повторная запись и отказ.
    mem = base[:]
    mem[SCREEN] = bytes([0x55])*12288
    mem[0xd500:0xd507] = b"ABCDEF\0"
    box = ("menuBox", 0x70, 5*256+10, 0, 0xbbf6)
    window, _ = run(mem, [box], full=True)
    for col in range(5):
        edge = 128 if col == 0 else 1 if col == 4 else 0
        addr = 0xbbf6+256*col
        assert window[addr:addr+10] == bytes([255]+[edge]*8+[255])
    invalid, _ = run(mem, [("menuBox", 0, 5*256+11, 0, 0xbbf6)], full=True)
    assert invalid[SCREEN] == mem[SCREEN] and invalid[sym["menuWidth"]] == 0
    printed, _ = run(mem, [box, ("menuText", 0x70, 257, 0xd500, 0)], full=True)
    assert printed[0xbff6:0xc000] == window[0xbff6:0xc000]
    erased, _ = run(mem, [box, ("menuText", 0x70, 257, 0xd500, 0),
                          ("menuText", 0x70, 257, 0xd506, 0)], full=True)
    assert erased[SCREEN] == window[SCREEN] and erased[physics] == mem[physics]

    # Линзы породы присутствуют в карте материалов и сохраняют исходную физику.
    mem = base[:]
    mem[physics] = (bytes(160)+bytes([255])*96)*48
    rocky, _ = run(mem, [("sceneMaterials", 0, 0, 0, 0)], full=True)
    tiles = rocky[sym["sceneTiles"]:sym["sceneTiles"]+48*ground_rows]
    edges = set(range(sym["ROCK_EDGE"], sym["FIRST_SKY_TILE"]))
    if profile == "std":
        assert max(tiles) < sym["FADE_BASE"]  # Границы из обычных тайлов, включая скалы.
    else:
        assert edges.intersection(tiles) and any(t in tiles for t in range(sym["ROCK_EDGE"]+3, sym["FIRST_SKY_TILE"]))
        top = sym["soilNodes"]
        low = sym["subsoilNodes"]
        assert len({rocky[low+i]-rocky[top+i] for i in range(49)}) >= 8
        # Наклонный стык глины. Проверяем каждый пиксель четырёх полос:
        # сплошной жёлтый на 10 строк, затем проявляется красный дизеринг.
        test = bytearray(rocky[:65536])
        tiles_y = sym["FIRST_SOIL_ROW"]
        lut = sym["FADE_BASE"]
        clay = sym["MAT_CLAY"]
        for col in range(5):
            test[top+col] = 90+4*col
            test[low+col] = 192
            test[sym["roofNodes"]+col] = test[sym["floorNodes"]+col] = 42
        for col in range(4):
            addr = sym["sceneTiles"]+col*ground_rows
            for row in range(20,25):
                test[addr+row-tiles_y] = lut+clay+((col^row)&1)
        screen, _ = run(test, [("paintRect",0,160*256+199,0x9300,0x9000)])
        for col in range(4):
            for y in range(160,200):
                actual = screen[col*256+y]
                assert actual == scene_bits(test,sym,col,y,255), ("clay fade",col,y,actual)
                for x in range(8):
                    dist = y-(154+col*4+(x+1)//2)
                    if abs(dist) <= 9:
                        assert actual & (128 >> x)
        assert any(screen[3*256+y] != 255 for y in range(182,194))
    assert rocky[physics] == mem[physics]
    # При сдвиге всей поверхности на 32 строки границы почвы следуют за ней.
    lower = base[:]
    lower[physics] = (bytes(192)+bytes([255])*64)*48
    deeper,_ = run(lower,[("sceneMaterials",0,0,0,0)],full=True)
    other = deeper[sym["sceneTiles"]:sym["sceneTiles"]+48*ground_rows]
    theme = int.from_bytes(rocky[sym["themeTable"]:sym["themeTable"]+2], "little")
    surface, subsoil = rocky[theme:theme+2]
    moved = [(a,b) for a,b in zip(tiles,other) if a != b]
    assert moved
    if profile == "std":
        assert any((a & ~1,b & ~1) == (subsoil,surface) for a,b in moved)
    else:
        assert any(a == sym["SOIL_JOIN"] and b != a for a,b in moved)
    print(f"{profile}: menu bounds, rock lenses and layers following the surface OK")

    # От одного края до другого: последний пиксель противоположной стенки
    # поднимается со строки 224 до 96. Цель в её верхних 24 пикселях.
    probe = 0xd600
    sym["untilContact"] = probe
    flight = b"\xcd"+word(sym["shotAdvance"])+b"\xca"+word(probe)+b"\xc9"
    for origin_x, direction in ((0, 1), (383, -1)):
        mem = base[:]
        mem[probe:probe+len(flight)] = flight
        mem[sym["wind"]] = (-4*direction) & 255
        mem[sym["powerIndex"]] = 18
        mem[sym["angleIndex"]] = 18+direction*11
        target = 383-origin_x
        at, bit = pixel(target, 96)
        mem[mask_base+at:mask_base+at+160] = bytes([bit])*160
        state, _ = run(mem, [("shotInit", 224, 0, origin_x, 0), ("untilContact", 0, 0, 0, 0)], full=True)
        assert int.from_bytes(state[sym["impactX"]:sym["impactX"]+2], "little") == target
        assert 96 <= state[sym["circleY"]] < 120, (target, state[sym["circleY"]])
        print(f"{profile}: max headwind, X={origin_x} -> {target}, impact Y={state[sym['circleY']]}")
    # Один и тот же кадр с противоположными знаками, включая перенос через края.
    for wind, x in ((4, 383), (-4, 0), (0, 120)):
        mem = base[:]
        record = sym["flakes"]
        mem[sym["flakeCount"]] = 1
        mem[sym["wind"]] = wind & 255
        mem[record:record+4] = word(x)+bytes((71, 2))
        drawn, _ = run(mem, [("windMove", 0, 0, 0, 0)], full=True)
        assert int.from_bytes(drawn[record:record+2], "little") == (x+wind)%384
        assert drawn[record+2] == 72 and sum(v.bit_count() for v in drawn[SCREEN]) == 1
        erased, _ = run(bytearray(drawn[:65536]), [("windHide", 0, 0, 0, 0)], full=True)
        assert erased[SCREEN] == mem[SCREEN] and erased[physics] == mem[physics]
    mem = base[:]
    mem[sym["flakeCount"]] = 1
    mem[record:record+4] = word(1)+bytes((70,2))
    mem[sym["pixelX"]:sym["pixelX"]+2] = word(1)
    mem[sym["pixelY"]:sym["pixelY"]+2] = word(71)
    frame, _ = run(mem, [("shotDraw", 0, 0, 0, 0), ("windMove", 0, 0, 0, 0)], full=True)
    assert frame[0x9000+71] == 64 and frame[record+6] == 0
    mem[mask_base+71] = 64
    landed, _ = run(mem, [("windMove", 0, 0, 0, 0)], full=True)
    assert landed[record+2] == 70 and landed[record+4] == 8
    reborn, _ = run(bytearray(landed[:65536]), [("windMove", 0, 0, 0, 0)]*8, full=True)
    assert reborn[record+2] == HUD and reborn[physics] == mem[physics]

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
                addr = 0x9000 + (col+i)*256 + y
                assert pause[addr:addr+8] == glyph_bits(char)
        state, _ = run(mem, [("roundResult", dead, 0, 0, 0)], end=sym["controls"], full=True)
        assert tuple(state[sym[n]:sym[n]+4].decode() for n in ("scoreOne", "scoreTwo")) == scores
        assert state[sym["deadMask"]] == 0 and state[sym["playerNumber"]] == 2

    for shooter in (1, 2):
        for dead in (1, 2, 3):
            mem = base[:]
            mem[sym["playerNumber"]] = shooter
            mem[sym["scoreTwo"]:sym["scoreTwo"]+4] = b" 120"
            state, _ = run(mem, [("roundResult", dead, 0, 0, 0)], end=sym["controls"], full=True)
            assert state[sym["playerNumber"]] == 3-shooter
            assert state[sym["angleIndex"]] == (9 if shooter == 1 else 27)

    # В табличках и за их границами пролёт меняет ровно один бит.
    # При снятии восстанавливаются и исходные пиксели, и атрибут записи.
    for number in (1, 2):
        mem = bytearray(state[:65536])
        mem[sym["playerNumber"]] = number
        mem[sym["hintVisible"]] = sym["HINT_INK"] if number == 2 else 0
        for col, y, owner in ((0, 0, 1), (7, 7, 1), (8, 0, 0), (10, 23, 1),
                              (13, 0, number), (18, 0, 0), (19, 7, number),
                              (25, 3, number), (33, 7, number), (31, 8, 0),
                              (37, 0, 2), (47, 7, 0), (47, 23, 2)):
            at, bit = pixel(8*col+3, y)
            mem[sym["pixelX"]:sym["pixelX"]+2] = word(8*col+3)
            mem[sym["pixelY"]:sym["pixelY"]+2] = word(y)
            mem[0x9000+at] = 0x55
            drawn, _ = run(mem, [("shotDraw", 0, 0, 0, 0)], full=True)
            assert drawn[0x9000+at] == 0x55 ^ bit
            if owner:
                ink = mem[sym["playerOneInk" if number == 1 else "playerTwoInk"]] if owner == number else sym["INACTIVE_INK"]
                if profile != "std":
                    ink = (ink & 240) | mem[sym["panelBg"]]
            else:
                weather = mem[sym["weather"]]
                ink = ((0x81 if profile != "std" else 0) if weather == 3 else mem[sym["skyInk"]])
            if profile == "std" and mem[sym["weather"]] == 3:
                ink = 0
            if 13 <= col < 35 and 8 <= y < 16 and mem[sym["hintVisible"]]:
                ink = sym["HINT_INK"]
            assert drawn[sym["underShotInk"]] == ink, (number, col, y, ink)
            restored, _ = run(bytearray(drawn[:65536]), [("shotErase", 0, 0, 0, 0)], full=True)
            assert restored[SCREEN] == mem[SCREEN] and restored[physics] == mem[physics]
            assert restored[sym["STD_KEYB_C" if profile == "std" else "IO_COLOR"]] == ink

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
    mem[sym["otherTank"]+sym["tankChute"]-sym["tankPage"]] = 1
    next_frame, _ = run(mem, [("terrainClose", 0, 0, 0, 0)], end=sym["frameWait"], full=True)
    for name, y in (("tankPage", 102), ("otherTank", 123)):
        page = next_frame[sym[name]]
        assert next_frame[sym[name]+1] == y and next_frame[page*256+y+1:page*256+y+5] == bytes.fromhex("3c ff ff 7e")
    landed, _ = run(mem, [("terrainClose", 0, 0, 0, 0)], full=True)
    assert landed[sym["deadMask"]] == 1 and landed[sym["burstPending"]] == 0
    assert landed[sym["tankY"]] == landed[sym["otherTank"]+1] == 125
    assert landed[sym["otherTank"]+sym["tankChute"]-sym["tankPage"]] == 0
    assert landed[0x927e:0x9282] == bytes(4)
    assert landed[0xbc7e:0xbc82] == bytes.fromhex("3c ff ff 7e")
    print(f"{profile}: landing destroys the unequipped tank and consumes the other tank's parachute")

    # Вспышка первого кадра должна накрывать корпус на его окончательной высоте.
    # Проверяем касание сверху на целой опоре, попадание в упор и ядерный кратер.
    for warhead, impact_y, falls in (("normalBlast",132,False),("heavyBlast",157,True),("nukeBlast",157,True)):
        mem = base[:]
        page, old_y = 0xa8,155
        mem[physics] = (bytes(160)+bytes([255])*96)*48
        p = sym["tankPage"]
        mem[p:p+10] = bytes([page,old_y,18,0,0,0,0,1,0,6])
        mem[sym["tankChute"]] = 1      # Прямое попадание остаётся смертельным.
        x = (page-0x90)*8+3
        effect = [("runEffect",impact_y,0,x,sym[warhead])]
        flash,_ = run(mem,effect,end=sym["animateTankBursts.visible"],full=True)
        after,_ = run(mem,effect,full=True)
        y = flash[sym["tankY"]]
        assert flash[sym["burstPending"]] == 1 and not flash[sym["spentMask"]]
        assert (y>old_y) == falls and after[sym["tankY"]] == y and after[sym["deadMask"]] == 1
        assert flash[mask_base+(page-0x90)*256+y+5]
        assert flash[page*256+y+2] ^ after[page*256+y+2] == 255, (warhead,old_y,y)
    print(f"{profile}: tank flash at final hull after supported hit, fall and nuclear blast")

    # Последовательные автоматические смены карт с одним начальным зерном.
    state, _ = run(base[:], [("newRound", 0, 0, 0, 0)], end=sym["controls"], full=True)
    colors, night_clouds, star_tiles = set(), set(), set()
    heights = [0, 0, 0]
    kills = [[0]*3 for _ in range(2)]
    winds, gaps = set(), []
    if profile == "std":
        # CALL shotAdvance / JZ цикл / CPI 1 / RNZ. При контакте проверяем
        # поражение второго корпуса штатным кругом; карта между пробами исходная.
        probe = 0xd600
        sym["probeShot"] = probe
        trial = (b"\xcd"+word(sym["shotAdvance"])+b"\xca"+word(probe)+bytes.fromhex("fe 01 c0")
                 +b"\xcd"+word(sym["swapTanks"])+b"\xc3"+word(sym["blastHits"]))
    last_wind = 0
    storms = set()
    for _ in range(256):
        previous = state[sym["sceneTheme"]], state[sym["weather"]]
        state, _ = run(bytearray(state[:65536]), [("roundResult", 3, 0, 0, 0)],
                       end=sym["controls"], full=True)
        current = state[sym["sceneTheme"]], state[sym["weather"]]
        assert current[0] != previous[0] and current[1] != previous[1]
        colors.add(current)
        wind = int.from_bytes(state[sym["wind"]:sym["wind"]+1], signed=True)
        winds.add(wind)
        if wind:
            assert not last_wind or wind*last_wind < 0
            last_wind = wind
        assert state[sym["flakeCount"]] == (8 if current[1] == 3 else 4 if wind else 0)
        assert state[sym["playerOneInk"]] != state[sym["playerTwoInk"]]
        gaps.append(8*abs(state[sym["tankPage"]]-state[sym["otherTank"]]))
        left, right = (state[sym[t]+1] for t in ("tankPage", "otherTank"))
        if state[sym["playerNumber"]] == 2:
            left, right = right, left
        heights[(left > right) - (left < right) + 1] += 1
        if profile == "std":
            for tank, other in (("tankPage", "otherTank"), ("otherTank", "tankPage")):
                mem = bytearray(state[:65536])
                size = sym["TANK_SIZE"]
                for dst_name, src_name in (("tankPage", tank), ("otherTank", other)):
                    mem[sym[dst_name]:sym[dst_name]+size] = state[sym[src_name]:sym[src_name]+size]
                shooter = mem[sym["playerNumber"]]
                mem[probe:probe+len(trial)] = trial
                mem[sym["ringRadius"]] = sym["NORMAL_RADIUS"]
                x = int.from_bytes(mem[sym["muzzleX"]:sym["muzzleX"]+2], "little")
                for i, power in enumerate((75, 80, 85)):
                    mem[sym["powerIndex"]] = (power-10)//5
                    hit, _ = run(mem, [("shotInit", mem[sym["muzzleY"]], 0, x, 0),
                                       ("probeShot", 0, 0, 0, 0)], full=True)
                    kills[shooter-1][i] += hit[sym["deadMask"]] == 3-shooter
        for t in ("tankPage", "otherTank"):
            page, pivot = state[sym[t]:sym[t]+2]
            col = mask_base + (page-0x90)*256
            assert not any(state[col+HUD:col+pivot+5]) and state[col+pivot+5] == 255
        sky = set(bytes(state[pos] for pos in sky_cells)) - {0}
        pens = {state[sym["skyPens"]+tile-sym["FIRST_SKY_TILE"]] for tile in sky}
        assert current[1] in (0, 1, 3)
        if current[1] == 0:
            night_clouds.add(3 in pens)
            star_tiles.update(sky.intersection(sym[f"STAR_ID{n}"] for n in range(5)))
            assert 2 in pens and 1 not in pens
        elif current[1] == 3:
            assert pens == {3}
            sky_map = bytes(state[pos] for pos in sky_cells)
            storms.add(bytes(sky_map))
            bottoms = []
            for col in range(48):
                rows = sym["SKY_ROWS"]
                ids = sky_map[rows*col:rows*(col+1)]
                last = max(i for i,tile in enumerate(ids) if tile)
                glyph = sym["skyGlyphs"]+8*(ids[last]-sym["FIRST_SKY_TILE"])
                for bit in (128,64,32,16,8,4,2,1):
                    bottoms.append(8*last+max(i for i,row in enumerate(state[glyph:glyph+8]) if row & bit))
                for row in range(3):
                    glyph = sym["skyGlyphs"]+8*(ids[row]-sym["FIRST_SKY_TILE"])
                    assert state[glyph:glyph+8] == bytes([255])*8
            assert HUD <= min(bottoms) and max(bottoms) - min(bottoms) == 6
            assert all(abs(a-b) <= 1 for a,b in zip(bottoms,bottoms[1:]))
        else:
            assert {1, 3} <= pens
    assert night_clouds == {True, False} and len(star_tiles) == 5
    assert len(colors) == 15, colors
    if profile == "std":
        print(f"Opening kills at 75/80/85 percent, 256 maps per side: {kills}")
    assert len(storms) >= 20
    assert winds == set(range(-4, 5)), winds
    print(f"Spawn distance {min(gaps)}..{max(gaps)} pixels")
    assert abs(heights[0]-heights[2]) < 48, heights
    print(f"{profile}: left higher / equal / right higher {heights}")
    print(f"{profile}: 256 round transitions, {len(colors)} palettes")

    # В заведомо пустом небе тестируем видимые пиксели каждого вида декора.
    # В заполненной нижней половине проверяем тёмные точки и состав палитры.
    for seed in range(1, 13):
        mem = base[:]
        mem[sym["seed"]:sym["seed"]+2] = word(1373*seed)
        mem[physics] = (bytes(128) + bytes([255])*128)*48
        state, _ = run(mem, [("sceneMaterials", 0, 0, 0, 0), ("sceneSky", 0, 0, 0, 0)], full=True)
        for col in range(48):
            p = mask_base+col*256
            assert state[p+HUD:p+256] == mem[p+HUD:p+256]
        tiles = state[sym["sceneTiles"]:sym["sceneTiles"]+48*ground_rows]
        for col in range(48):
            for y in range(256):
                expected = scene_bits(state, sym, col, y, 255 if y >= 128 else 0)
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

    # Чистое время роста обычного взрыва в сплошной земле, включая подготовку центра.
    mem = base[:]
    mem[SCREEN] = mem[physics] = bytes([255])*12288
    sym["shellGrowth"] = 0xd500
    code = bytearray(b"\x21" + word(190) + bytes.fromhex("3e 8c 06 18 cd") + word(sym["prepareRings"]))
    for r in range(25):
        code += bytes((0x3e, r, 0xcd)) + word(sym["drawRing"])
    mem[0xd500:0xd501+len(code)] = code + b"\xc9"
    _, growth = run(mem, [("shellGrowth", 0, 0, 0, 0)])
    _, geometry = run(mem, [("makeOctant", r, 0, 0, 0) for r in range(9,25)])
    print(f"{profile}: growth R=0..24 {growth} T, octants R=9..24 {geometry} T incl. caller")

    # Два независимых дескриптора в памяти вызываются тем же входом, что и оружие.
    def ring(mem, addr, radius, period):
        mem[addr:addr+4] = word(sym["ringEffect"]) + bytes((radius, period))
        return addr

    # Вскрываем текстурированный склон поверх декора, затем осаживаем его.
    # Конечную маску строим независимо, складывая каждый столбик к нижней границе.
    mem = base[:]
    mem[physics] = (bytes(64)+bytes([255])*192)*48
    mem, _ = run(mem, [("sceneMaterials", 0, 0, 0, 0), ("sceneSky", 0, 0, 0, 0)], full=True)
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
    desc = ring(mem, 0xd480, radius, 0)
    state, _ = run(mem, [("runEffect", cy, 0, cx, desc)], full=True)
    assert state[physics] == expected
    for at, solid in enumerate(expected):
        col, y = divmod(at, 256)
        visible = scene_bits(state, sym, col, y, solid)
        assert state[0x9000+at] == visible, ("crater restoration", profile, col, y)
    print(f"{profile}: decorated crater and settled terrain match the independent raster")

    mem = base[:]
    times = []
    for period in (0, 5, 40, 100, 255):
        desc = ring(mem, 0xd480, 3, period)
        state, count = run(mem, [("runEffect", 135, 0, 170, desc)],
                           end=sym["ringEffect.ringsDone"], full=True)
        assert state[sym["ringPeriod"]] == period
        assert (state[sym["noiseState"]] == base[sym["noiseState"]]) == (period == 0)
        times.append(count)
    assert times == sorted(set(times)) and times[0] < times[2] // 4, times
    mem = base[:]
    # Считаем реальные вызовы общей паузы вплоть до окончания осыпания.
    # Граница в 12 пикселей относится ко всему взрыву уже с первого кольца.
    waits = 0xda80
    hook = waits+1
    mem[hook:hook+7] = b"\xe5\x21"+word(waits)+bytes.fromhex("34 e1 c9")
    mem[sym["intervalNoiseWait"]:sym["intervalNoiseWait"]+3] = b"\xc3"+word(hook)
    mem[physics] = (bytes(150)+bytes([255])*106)*48
    for radius, expected in ((12,40),(13,0),(38,0),(84,0)):
        desc = ring(mem, 0xd480, radius, 40)
        state, _ = run(mem, [("runEffect",151,0,170,desc)], end=sym["tanksFall"],full=True)
        assert state[sym["ringPeriod"]] == expected
        assert state[waits] == (radius+1 if expected else 0), (radius,state[waits])

    # Тестовый нерегулярный эффект принимает DE=X, A=Y и хвост HL (смещение X);
    # родитель вызывает его дважды за один приём, без полёта и передачи хода.
    point, parent, handler, group = 0xd500, 0xd520, 0xd600, 0xd620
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
    desc = ring(mem, 0xd480, radius, 0)
    state, count = run(mem, [("runEffect", cy, 0, cx, desc)],
                       end=sym["ringEffect.ringsDone"], full=True)
    assert state[sym["noiseState"]] != base[sym["noiseState"]]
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
    final_y = state[opponent+1]
    floor = mask_base+(state[opponent]-0x90)*256+final_y+5
    assert final_y > mem[opponent+1] and (final_y == 250 or state[floor])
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
            end = pivot + round(5 * math.sin(rad)), 140 - round(5 * math.cos(rad))
            draw = ("drawTank", 0, 0, 0, 0)
            state, _ = run(mem, [draw], full=True)
            assert (get(state, "muzzleX"), state[sym["muzzleY"]]) == end
            expected = bytearray(12288)
            for x, y in reference_line((pivot, 140), end):
                addr, bit = pixel(x, y)
                expected[addr] |= bit
            at = (page-0x90)*256 + 141
            expected[at:at+4] = bytes.fromhex("3c ff ff 7e")
            assert state[SCREEN] == expected
            erased, _ = run(mem, [draw, ("eraseTank", 0, 0, 0, 0)])
            assert erased == bytes(12288)
        state, _ = run(mem, [("showValues", 0, 0, 0, 0)], full=True)
        degrees = 90 - abs(angle-18)*5
        label = f"{degrees:3}"
        for col, char in enumerate(label):
            dest = 0x9000 + 256*(sym["ANGLE_COL"]+6+col)
            assert state[dest:dest+8] == glyph_bits(char), degrees
        for power in (0, 10, 18):
            mem = base[:]
            mem[sym["angleIndex"]], mem[sym["powerIndex"]] = angle, power
            put(mem, "muzzleX", 59)
            mem[sym["muzzleY"]] = 124
            state, _ = run(mem, [("fire", 0, 0, 0, 0)], end=sym["flightFrame"], full=True)
            percent = 10 + 5*power
            speed = 64*percent/100 + max(0, percent-60)*0.6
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
