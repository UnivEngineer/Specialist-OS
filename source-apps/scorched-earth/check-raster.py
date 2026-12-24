"""Сверка собранного растра 8080 с попиксельным эталоном и подсчёт тактов."""
import argparse
import math
from pathlib import Path
import subprocess
import tempfile
from build import ICONS, read_symbols
from scene_reference import scene_bits, sky_address

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "bin/scorched-earth"
SCREEN = slice(0x9000, 0xC000)
HUD = 44
MASK_TOP = 68


FONT = (ROOT / "assets/system-rom/fonts/6x8-KOI8.pf").read_bytes()


def glyph_bits(char):
    if ord(char) in (1,2):
        return bytes.fromhex(("00 38 46 41 41 46 38 00", "00 1c 62 82 82 62 1c 00")[ord(char)-1])
    if 127 <= ord(char) < 127+len(ICONS):
        return ICONS[ord(char)-127]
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


def reference_circle(cx, cy, r, top=MASK_TOP):
    # Независимое округление sqrt(r²-y²) к ближайшему целому в первом октанте.
    for y in range(r + 1):
        x = int(math.sqrt(r * r - y * y) + 0.5)
        if y > x:
            break
        for dx, dy in ((x, y), (y, x)):
            for sx in (-1, 1):
                for sy in (-1, 1):
                    px, py = cx + sx * dx, cy + sy * dy
                    if 0 <= px < 384 and top <= py < 256:
                        yield px, py


def checks(ticks, temp, profile):
    sym = read_symbols(OUT / ("palette8.sym" if profile == "std" else "sc-earth.sym"))
    body = (OUT / "sc-earth.i80").read_bytes()
    base = bytearray(65536)
    origin = sym["APP_ORIGIN"]
    assert origin == sym["start"] == 0
    base[origin:origin+len(body)] = body
    base[sym["IO_KEYB_B"]] = 255  # Отпущенная клавиатура.
    mask_base = sym["terrainMask"]
    physics = slice(mask_base, mask_base + 12288)
    sky_cells = [sky_address(sym, col, row) for col in range(48) for row in range(sym["SKY_ROWS"])]
    def physical(data):
        return b"".join(data[i+MASK_TOP:i+256] for i in range(0,len(data),256))
    start, stop = 0xc100, 0xc300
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

    # Те же инструкции, что на старте STD. Убедимся в обратимости переключения.
    swapped,_ = run(base[:],[("switchColors",0,0,0,0)],full=True)
    reference = (OUT / "palette8.i80").read_bytes()
    cut = sym["colorPatch"]
    # Первая запись меняет саму нулевую страницу, а не завершает таблицу.
    assert base[cut] == 0 and base[:256] != reference[:256]
    for p in range(origin,cut):
        assert swapped[p] == (1 if p==sym["colors8"] else reference[p-origin]), hex(p)
    restored,_ = run(bytearray(swapped[:65536]),[("switchColors",0,0,0,0)],full=True)
    assert restored[origin:cut] == base[origin:cut]
    if profile == "std":
        base[origin:cut] = swapped[origin:cut]

    # Сверяем все восемь строк с исходным шрифтом, включая нижние выносы.
    for inverse in range(1 + (profile == "std")):
        mem = base[:]
        mem[sym["weather"]] = 3 if inverse else 1
        for start_code in (32,80):
            codes = bytes(range(start_code, min(start_code+48,127)))
            mem[0xd500:0xd501+len(codes)] = codes + bytes(1)
            mem[SCREEN] = bytes([0x55])*12288
            screen,_ = run(mem,[("panelText",0,0,0xd500,0x900b)])
            for col, code in enumerate(codes):
                dest = col*256+11
                expected = bytes(b ^ (255 if inverse else 0) for b in glyph_bits(chr(code)))
                assert screen[dest-1:dest+9] == b"U"+expected+b"U", (profile,code,inverse)
    # Разность исключает инициализацию и общий выход из процедуры.
    mem = base[:]
    mem[sym["playerNumber"]] = 1
    for char in (b"A", b" "):
        mem[0xd500:0xd521] = char*32 + bytes(1)
        short, long = (run(mem,[("boundedText",0,n<<8,0xd500,0x9100)])[1] for n in (1,32))
        print(f"{profile}: {char!r} {(long-short)//31} T per glyph")
    _, opening = run(mem,[("shop",0,0,0,0)],end=sym["shopSelected.wait"])
    print(f"{profile}: all 95 ASCII glyphs OK, shop opens in {opening} T")

    # Первый импульс старого HEAVY занимал 61 квант 12-мс интервала.
    # Проверяем тот же сдвиг регистра у SHELL до начала порохового хвоста.
    mem = base[:]
    mem[sym["weaponIndex"]] = 1
    seed = mem[sym["noiseState"]] = 0xa7
    for _ in range(61):
        seed = (seed >> 1) ^ (0xb8 if seed & 1 else 0)
    fired, _ = run(mem,[("shotSound",0,0,0,0)],end=sym["shotSound.sample"],full=True)
    assert fired[sym["noiseState"]] == seed

    # У HEAVY шум следует за кольцами вплоть до полного радиуса 38.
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
    assert 100 < audio_runs[0][0] < audio_runs[1][0], audio_runs

    # Покупки проверяем через обработчик клавиши пробела в меню.
    for index,(price,count) in enumerate(zip((1000,0,100,100,200,200,200,200,500,500,200,100,200,500),
                                             (1,255,5,255,255,5,5,255,5,1,1,1,2,1))):
        mem = base[:]
        mem[sym["playerNumber"]] = 2
        mem[sym["item"]] = index
        mem[sym["cashTwo"]:sym["cashTwo"]+2] = word(price)
        slot = sym["stockTwo"]+index if index<10 else sym[("tankChute","shield","shield","computer")[index-10]]
        done = sym["shopSelected.refresh" if index>=10 else "shopSelected.balance"]
        bought,_ = run(mem,[("shopSelected.buy",0,0,0,0)],end=done,full=True)
        assert bought[slot] == count and bought[sym["cashTwo"]:sym["cashTwo"]+2] == word(0), index
        if index in (11,12):
            assert bought[sym["shieldPower"]] == 250
        if index < 10:
            assert bought[sym["weaponIndex"]] == index, index
            name = bought[sym[f"buy{index}"]+2:sym[f"buy{index}"]+12].decode().strip()
            qty = chr(1)+chr(2) if count==255 else f"{count}x"
            for i, char in enumerate(f"{qty} {name}".rjust(13)):
                at = (0x90+35+i)*256+sym["WEAPON_Y"]
                assert bought[at:at+8] == glyph_bits(char), (index,i)
        if index < 10 and count != 255:
            mem = bytearray(bought[:65536])
            used,_ = run(mem,[("spendRound",0,0,0,0)]*count,full=True)
            assert used[slot] == 0 and used[sym["weaponIndex"]] == index
            empty,_ = run(bytearray(used[:65536]),[("tryFire",0,0,0,0)],end=sym["controls"],full=True)
            assert empty[sym["playerNumber"]] == 2 and empty[slot] == 0
            for i,char in enumerate("NO AMMO"):
                at = (0x90+20+i)*256+sym["HINT_Y"]
                assert empty[at:at+8] == glyph_bits(char)
            blink = [("blinkAmmo",0,0,0,0)]*12
            off,_ = run(bytearray(empty[:65536]),blink,full=True)
            on,_ = run(bytearray(off[:65536]),blink,full=True)
            assert not off[sym["hintVisible"]] and on[SCREEN] == empty[SCREEN]
            assert all(not any(off[p:p+8]) for p in range(0xa412,0xab12,256))
            refill = bytearray(empty[:65536])
            refill[sym["cashTwo"]:sym["cashTwo"]+2] = word(price)
            again,_ = run(refill,[("shopSelected.buy",0,0,0,0)],end=done,full=True)
            assert again[slot] == count and again[sym["cashTwo"]:sym["cashTwo"]+2] == word(0)
            spent = bytearray(bought[:65536])
            spent[sym["deadMask"]] = 2
            spent[sym["tankPage"]:sym["tankPage"]+2] = bytes([0x96,150])
            spent[sym["runEffect"]] = 0xc9
            det,_ = run(spent,[("cookOff",0,0,0,0)]*2,full=True)
            assert det[slot] == count-1 and det[sym["spentMask"]] == 2
            spent[slot] = 0
            spent[sym["runEffect"]] = 0x76
            dud,_ = run(spent,[("cookOff",0,0,0,0)],full=True)
            assert dud[slot] == 0 and dud[sym["spentMask"]] == 2
    # Две строки, неполное сочетание или лишняя клавиша не дают денег.
    key_mode = sym["PC5_MODE"]
    for cols in ((255,0xef,0xf1), (255,0xcf,0xf0), (127,0xef,0xf0)):
        mem = base[:]
        mem[sym["playerNumber"]] = 1
        mem[key_mode-3:key_mode] = bytes(cols)
        idle,_ = run(mem,[("controls",0,0,0,0)],end=sym["controlIdle"],full=True)
        assert idle[sym["cashOne"]:sym["cashOne"]+4] == bytes(4)
    # PB7 вместе с PB4. После отключения букв PC3 относится к выходу.
    mem = base[:]
    mem[key_mode-3:key_mode] = bytes([255,0x6f,0xf0])
    paused,_ = run(mem,[("controls",0,0,0,0)],end=sym["pauseMenu"],full=True)
    assert paused[sym["cashOne"]:sym["cashOne"]+4] == bytes(4)
    assert paused[key_mode-2] == 0x38 and paused[key_mode] == 0x82

    # Вручную купленный запас и остаток щита переживают временный арсенал.
    for player,stock in ((1,"stockOne"),(2,"stockTwo")):
        mem = base[:]
        mem[sym["playerNumber"]] = player
        mem[sym["tankPage"]] = 0xa2
        mem[sym["tankY"]] = 150
        mem[sym["weaponIndex"]] = 2
        mem[sym[stock]+2] = 3
        mem[sym["shield"]:sym["shield"]+2] = bytes([2,150])
        mem[sym["tankChute"]] = player-1
        mem[key_mode-3:key_mode] = bytes([255,0xdf,0xf0])
        state,_ = run(mem,[("controls",0,0,0,0)],end=sym["boltSound"],full=True)
        assert state[sym[stock]:sym[stock]+10] == bytes([255])*10
        assert state[key_mode] == 0x82 and state[sym["shieldPower"]] == 255
        assert state[sym["shield"]] == 1 and state[sym["weaponIndex"]] == 2
        mem = bytearray(state[:65536])
        mem[sym["ringRadius"]] = 24
        for weapon in range(10):
            mem[sym["weaponIndex"]] = weapon
            used,_ = run(mem,[("beginAttack",0,0,0,0),("spendRound",0,0,0,0)],full=True)
            assert used[sym[stock]+weapon] == 255 and used[sym["computer"]] == 1
        absorbed,_ = run(mem,[("damageBlast",0,0x0c00,0,0)]*12,full=True)
        assert absorbed[sym["health"]] == 100 and absorbed[sym["shieldPower"]] == 255
        mem[sym["shield"]] = 2
        reflected,_ = run(mem,[("tankContact",player,150<<8,0,0)]*8,full=True)
        assert reflected[sym["shield"]] == 2 and reflected[sym["shieldPower"]] == 255
        assert reflected[sym["rebounded"]] == 1
        mem[sym["playerNumber"]+sym["TANK_SIZE"]] = 3-player
        mem[sym["frameWait"]] = 0xc9
        next_map,_ = run(mem,[("roundResult",player,0,0,0)],end=sym["terrainNew"],full=True)
        for name,expected in (("shield",2),("shieldPower",255),("computer",1),("tankChute",1)):
            assert next_map[sym[name]+(player-1)*sym["TANK_SIZE"]] == expected, (player,name)
            assert not next_map[sym[name]+(2-player)*sym["TANK_SIZE"]]
        # Пропуск карты сохраняет ход даже у второго игрока и обходит награды.
        mem[key_mode-3:key_mode] = bytes([255,0xf7,0xf0])
        skipped,_ = run(mem,[("controls",0,0,0,0)],end=sym["terrainNew"],full=True)
        assert skipped[sym["roundStarter"]] == player
        assert skipped[sym["shieldPower"]+(player-1)*sym["TANK_SIZE"]] == 255
        # Эмулируем отпускание между двумя нажатиями QWER.
        mem[key_mode-3:key_mode] = bytes([255])*3
        released,_ = run(mem,[("controls",0,0,0,0)],end=sym["controlIdle"],full=True)
        mem = bytearray(released[:65536])
        mem[key_mode-3:key_mode] = bytes([255,0xdf,0xf0])
        off,_ = run(mem,[("controls",0,0,0,0)],end=sym["boltSound"],full=True)
        assert off[sym[stock]:sym[stock]+10] == bytes([0,255,3])+bytes(7)
        assert off[sym["weaponIndex"]] == 2 and off[sym["tankChute"]] == player-1
        assert off[sym["shield"]:sym["computer"]+1] == bytes([2,150,0])
    print(f"{profile}: arsenal toggle, both shields and next round OK")
    for weapon in range(10):
        mem = base[:]
        mem[sym["munition"]] = weapon
        mem[sym["tankPage"]] = 0xa2
        mem[sym["tankY"]] = 150
        mem[sym["playerNumber"]] = mem[sym["shield"]] = 1
        mem[sym["shieldPower"]] = 250
        mem[sym["ringRadius"]] = 24
        hit,_ = run(mem,[("damageBlast",0,0x0c00,0,0)],full=True)
        assert hit[sym["health"]] == (66 if weapon in (0,4,7) else 100)
        mem[sym["shield"]] = 2
        mem[sym["speedX"]:sym["speedX"]+2] = word(41)
        mem[sym["pixelX"]:sym["pixelX"]+2] = word(137)
        hit,_ = run(mem,[("tankContact",1,154<<8,0,0)],full=True)
        assert hit[sym["shield"]] == 2 and hit[sym["shieldPower"]] == (250 if weapon in (0,7) else 200)
        if weapon not in (0,7):
            assert hit[sym["speedX"]:sym["speedX"]+2] == word(65536-29)
    # Tab идёт по личному запасу. Проверяем пустые слоты и переход 9 → 0 → 1.
    for player,stock in ((1,"stockOne"),(2,"stockTwo")):
        mem = base[:]
        mem[sym["playerNumber"]] = player
        for start_slot,slots,want in ((1,(),1),(1,(4,9),4),(4,(4,9),9),(9,(0,),0),(0,(0,),1),(7,(),1)):
            mem[sym["weaponIndex"]] = start_slot
            mem[sym[stock]:sym[stock]+10] = bytes(i == 1 or i in slots for i in range(10))
            state,_ = run(mem,[("cycleWeapon",0,0,0,0)],end=sym["showAim"],full=True)
            assert state[sym["weaponIndex"]] == want and state[sym["playerNumber"]] == player

    # Сигнал выбора NUKE работает и при покупке новой бомбы в пустой слот.
    for player in (1,2):
        mem = base[:]
        mem[sym["playerNumber"]] = player
        mem[sym["stockOne" if player==1 else "stockTwo"]] = 1
        mem[sym["weaponIndex"]] = 9
        run(mem,[("cycleWeapon",0,0,0,0)],end=sym["nukeAlarm"])
        mem[sym["item"]] = 0
        mem[sym["stockOne" if player==1 else "stockTwo"]] = 0
        cash = sym["cashOne" if player==1 else "cashTwo"]
        mem[cash:cash+2] = word(1000)
        for previous in (0,1):
            mem[sym["weaponIndex"]] = previous
            run(mem,[("shopSelected.buy",0,0,0,0)],end=sym["nukeAlarm"])
    alarm,ticks_alarm = run(base[:],[("nukeAlarm",0,0,0,0)],full=True)
    assert 3440000 < ticks_alarm < 3520000 and alarm[sym["PC5_MODE"]] == sym["PC5_LOW"]
    print(f"{profile}: nuke alarm {ticks_alarm} T")

    # Разные наборы у игроков, включая нулевой слот, щиты и инверсию на туче.
    for weather in (1,3):
        mem = base[:]
        mem[sym["weather"]] = weather
        inv = 255 if profile=="std" and weather==3 else 0
        for player,stock,selected,gear in ((1,"stockOne",0,(1,1,1)),(2,"stockTwo",9,(0,2,0))):
            offset = (player-1)*sym["TANK_SIZE"]
            for name,value in zip(("playerNumber","weaponIndex","tankChute","shield","computer"),(player,selected,*gear)):
                mem[sym[name]+offset] = value
            for index in range(10):
                mem[sym[stock]+index] = int(index%2 != player%2)
        for swap in (False,True):
            calls = [("swapTanks",0,0,0,0)] if swap else []
            state,_ = run(mem,calls+[("drawPanels",0,0,0,0)],full=True)
            assert state[sym["playerNumber"]] == 1+swap
            for col,icons in ((20,(10,11,13)),(25,(None,12,None))):
                for i,slot in enumerate(icons):
                    at = (0x90+col+i)*256
                    bits = bytes(8) if slot is None else glyph_bits(chr(127+slot))
                    assert state[at:at+8] == bytes(v^inv for v in bits)
            for col,selected in ((13,0),(25,9)):
                for i in range(10):
                    slot = (i+1)%10
                    at = (0x90+col+i)*256+sym["WEAPON_Y"]
                    bits = bytearray(glyph_bits(chr(127+slot)) if slot%2==selected%2 else bytes(8))
                    assert state[at+8] == (inv ^ (126 if slot == selected else 0))
                    assert state[at:at+8] == bytes(v^inv for v in bits), (profile,slot,selected)

        # Выбор идёт по кругу, в том числе через пустые слоты. Предыдущий
        # маркер стирается, между глифом и новой чертой остаётся строка фона.
        for selected in (*range(1,10),0):
            mem[sym["weaponIndex"]] = selected
            mem[sym["weaponIndex"]+sym["TANK_SIZE"]] = selected
            state,_ = run(mem,[("drawPanels",0,0,0,0)],full=True)
            for col in (13,25):
                for i in range(10):
                    at = (0x90+col+i)*256+sym["WEAPON_Y"]+7
                    assert state[at] == inv
                    assert state[at+1] == (inv ^ (126 if (i+1)%10 == selected else 0))
            mem = bytearray(state[:65536])

    # Смена доступности товаров не должна затронуть рамку или другие строки.
    mem = base[:]
    mem[sym["playerNumber"]] = 1
    mem[sym["weaponIndex"]] = 2
    mem[sym["cashOne"]:sym["cashOne"]+2] = word(100)
    mem[sym["tankChute"]] = 1
    shown,_ = run(mem,[("shop",0,0,0,0)],end=sym["shopSelected.wait"],full=True)
    for line, index in enumerate((*range(1,10),0,10,11,12,13)):
        y = 50 + line*11
        assert shown[0x9900+y:0x9908+y] == glyph_bits(chr(127+index))
        for col in (8,10):
            at = (0x90+col)*256+y
            assert shown[at:at+8] == bytes(8)
        price = int.from_bytes(shown[sym["prices"]+2*index:sym["prices"]+2*index+2],"little")
        label = f"${price}".rjust(5) if price else " Free"
        count = shown[sym["quantities"]+index] if index<10 else 1
        if index == 10:
            count = 255
        pack = [glyph_bits(" "),glyph_bits(str(count))] if count!=255 else [
            bytes.fromhex("00 38 46 41 41 46 38 00"), bytes.fromhex("00 1c 62 82 82 62 1c 00")]
        if index == 10:
            for col,bits in enumerate(pack,38):
                addr = (0x90+col)*256+y
                assert shown[addr:addr+8] == bits
        for col,bits in enumerate([glyph_bits(c) for c in label+"     "]+pack,23):
            addr = (0x90+col)*256+y
            assert shown[addr:addr+8] == bits, (profile,index,col)
    mem = bytearray(shown[:65536])
    mem[sym["menuBox"]] = 0x76
    for y in (50,83,94,105,116,127,138,149,160,182,193):
        mem[0x9700+y] = 0x55
    paid,_ = run(mem,[("shopSelected.buy",0,0,0,0)],end=sym["shopSelected.wait"],full=True)
    assert paid[sym["cashOne"]] == 0 and paid[sym["stockOne"]+2] == 5
    assert paid[sym["circleMasks"]+3] != shown[sym["circleMasks"]+3]
    assert all(paid[0x9700+y] == 0x55 for y in (50,83,94,105,116,127,138,149,160,182,193))

    # Пять прямых попаданий снимают только щит. Переполнение даёт оплату за броню.
    p = sym["shield"]
    mem = base[:]
    mem[sym["tankPage"]] = 0xa2
    mem[sym["tankY"]] = 150
    mem[sym["playerNumber"]] = mem[sym["directHit"]] = 2
    mem[sym["attacker"]] = 1
    mem[p:p+2] = bytes([1,250])
    for step in range(1,6):
        hit,_ = run(mem,[("damageBlast",0,0,0,0)]*step,full=True)
        assert hit[p:p+2] == bytes([step<5,250-step*50])
        assert hit[sym["health"]] == 100 and not hit[sym["cashOne"]] and not hit[sym["rewardCount"]]
    mem[sym["directHit"]] = 0
    mem[sym["ringRadius"]] = 24
    mem[p+1] = 5
    hit,_ = run(mem,[("damageBlast",0,0x0c00,0,0)],full=True)
    assert hit[p:p+2] == word(0) and hit[sym["health"]] == 76 and hit[sym["cashOne"]] == 24
    mem[p:p+2] = bytes([2,250])
    for step in range(1,7):
        hit,_ = run(mem,[("tankContact",2,150<<8,0,0)]*step,full=True)
        assert hit[p:p+2] == bytes([2 if step<5 else 0,max(0,250-step*50)])
        assert hit[sym["directHit"]] == (2 if step==6 else 0)
        assert hit[0xa200+144] == (255 if step<5 else 0)
    for model in (1,2):
        for power in (250,188,187,165,164,125,124,83,82,63,62,1):
            mem[p:p+2] = bytes([model,power])
            state,_ = run(mem,[("shieldUpdate",0,0,0,p)],full=True)
            if profile == "std":
                pen = (0 if model==1 else 0x80) if power>=165 else 0x10 if power>=83 else 0x50
            else:
                pen = (0xf0 if model==1 else 0xb0) if power>=188 else 0xe0 if power>=125 else 0xc0 if power>=63 else 0x40
            assert state[sym["shieldByte.ink"]+1] == pen
            assert state[0xa100+154] == 64 and state[0xa300+154] == 2
            assert state[physics] == mem[physics]
            clean,_ = run(bytearray(state[:65536]),[("eraseShield",0,0,0,0)])
            assert clean == mem[SCREEN]
    # Встреча с дугой на склоне. Слева выступ пересекает щит выше оси,
    # справа склон опускается на три строки ниже гусениц.
    mem = base[:]
    mem[sym["tankPage"]] = 0xa2
    mem[sym["tankY"]] = 150
    mem[sym["playerNumber"]] = 1
    mem[p:p+2] = bytes([1,250])
    mem[mask_base+17*256+148] = 16
    mem[mask_base+19*256+158] = 255
    arc,_ = run(mem,[("shieldUpdate",0,0,0,p)],full=True)
    assert arc[0xa100+147] == 8 and not any(arc[0xa100+148:0xa100+164])
    assert arc[0xa300+157] == 4 and arc[0xa300+158] == 0
    assert arc[physics] == mem[physics]
    def contact(x, y, shield=1, weapon=1, preview=0, outgoing=0):
        m = bytearray(arc[:65536])
        m[p] = shield
        m[sym["munition"]] = m[sym["weaponIndex"]] = weapon
        m[sym["preview"]] = preview
        m[sym["shieldPass"]] = outgoing
        m[sym["pixelX"]:sym["pixelX"]+2] = word(x)
        return run(m,[("testGround",y,0,0,0)],full=True)[0]
    for x,y in ((147,144),(140,147),(157,157)):
        hit = contact(x,y)
        assert hit[sym["circleY"]] == y and hit[sym["impactX"]] == x and hit[sym["directHit"]] == 1
        bounce = contact(x,y,2)
        assert bounce[sym["rebounded"]] and bounce[p+1] == 200 and bounce[sym["pixelY"]] == y
        assert bounce[sym["shotX"]:sym["shotX"]+2] == word(x*64)
        assert bounce[sym["shotY"]:sym["shotY"]+2] == word(y*64)
    # При скорости больше пикселя за шаг отражение останавливает кадр
    # ровно на вершине дуги. Следующий кадр уносит снаряд без второго списания.
    m = bytearray(arc[:65536])
    m[p] = 2
    for name,num in (("shotX",147*64),("shotY",143*64+60),("speedY",88),("pixelY",143)):
        m[sym[name]:sym[name]+2] = word(num)
    step = ("shotAdvance",0,0,0,0)
    bounce,_ = run(m,[step],full=True)
    assert bounce[sym["pixelY"]] == 144 and bounce[p+1] == 200
    away,_ = run(m,[step,step],full=True)
    assert away[sym["pixelY"]] < 144 and away[p+1] == 200
    # При вертикальном возврате в штиль бесконечный щит гасит выстрел,
    # когда округление до Q10.6 начинает повторять один и тот же отскок.
    m[p+1] = 255
    m[sym["frameWait"]] = m[sym["reflectSound"]] = 0xc9
    m[sym["speedY"]:sym["speedY"]+2] = word(64)
    stopped,_ = run(m,[("flightFrame",0,0,0,0)],end=sym["flightEnd"],full=True)
    assert stopped[p+1] == 255 and stopped[sym["rebounded"]] and not stopped[sym["directHit"]]
    assert stopped[sym["pixelY"]] == 144 and stopped[sym["speedY"]:sym["speedY"]+2] == word(1)
    for x,y in ((147,143),(139,147),(137,154),(158,157)):
        assert not contact(x,y)[sym["directHit"]], (x,y)
    for shield,weapon in ((1,0),(2,0),(1,7),(2,7),(1,4)):
        hit = contact(147,144,shield,weapon)
        assert not hit[sym["directHit"]] and not hit[sym["rebounded"]]
    assert contact(147,144,2,4)[sym["rebounded"]]
    assert contact(147,144,2,6)[sym["rebounded"]]
    assert contact(147,144,2,preview=1)[p+1] == 250
    assert not contact(147,144,2,outgoing=0xa2)[sym["rebounded"]]
    assert not contact(147,143,2,outgoing=0xa2)[sym["shieldPass"]]
    # Сверяем отражение с геометрической формулой v − 2(v·n)n
    # для обеих половин щита, включая вершину и края ниже центра.
    for side in (-1,1):
        for row in range(20):
            edge = base[sym["shieldEdges"]+row]
            nx = side*(3.5+edge) if row else 0
            ny = row-10
            x = 147-edge if side<0 else 148+edge
            vx,vy = -side*77, 42 if ny<=0 else -42
            m = base[:]
            m[sym["tankPage"]:sym["tankPage"]+2] = bytes([0xa2,150])
            for name,val in (("speedX",vx),("speedY",vy),("pixelX",x)):
                m[sym[name]:sym[name]+2] = word(val&65535)
            out,_ = run(m,[("reflectVelocity",0,(144+row)<<8,0,sym["tankPage"])],full=True)
            factor = 2*(vx*nx+vy*ny)/(nx*nx+ny*ny)
            for name,val in (("speedX",(vx-factor*nx)/math.sqrt(2)),("speedY",(vy-factor*ny)/math.sqrt(2))):
                got = int.from_bytes(out[sym[name]:sym[name]+2],"little",signed=True)
                assert abs(got-val)<1.5, (profile,row,side,name,got,val)
    # Склон обрезает правую дугу почти у вершины. HEAVY сначала летит
    # ниже видимого края, затем проходит через верхушку собственного щита.
    for model in (1,2):
        m = base[:]
        m[sym["tankPage"]] = 0x96
        m[sym["tankY"]] = 128
        m[sym["playerNumber"]] = 1
        m[sym["weaponIndex"]] = m[sym["munition"]] = 2
        m[sym["angleIndex"]],m[sym["powerPct"]] = 25,65
        m[p:p+2] = bytes([model,250])
        m[mask_base+7*256+123] = 0xc0
        tank,_ = run(m,[("drawTank",0,0,0,0)],full=True)
        assert tank[sym["shieldRight"]] == 0
        x = int.from_bytes(tank[sym["muzzleX"]:sym["muzzleX"]+2],"little")
        launch = ("shotInit",tank[sym["muzzleY"]],0,x,0)
        fired,_ = run(bytearray(tank[:65536]),[launch,step],full=True)
        assert not fired[sym["rebounded"]] and not fired[sym["directHit"]], (profile,model,x,fired[sym["pixelY"]])
        assert fired[p+1] == 250 and not fired[sym["shieldPass"]]
        # После выхода тот же снаряд должен снова встречать щит сверху.
        returning = bytearray(fired[:65536])
        returning[sym["pixelX"]:sym["pixelX"]+2] = word(51)
        hit,_ = run(returning,[("testGround",122,0,0,0)],full=True)
        assert hit[sym["directHit"]] == (model==1) and hit[sym["rebounded"]] == (model==2)
        assert hit[p+1] == (250 if model==1 else 200)
        # Грунт перед дулом остаётся твёрдым даже внутри купола.
        blocked = bytearray(tank[:65536])
        blocked[mask_base+6*256+123] = 255
        hit,_ = run(blocked,[launch,step],full=True)
        assert hit[sym["circleY"]] == 123 and hit[p+1] == 250 and not hit[sym["rebounded"]]
    # Снаряд летит слева на чужой щит за границей X=255. В одном случае
    # взрыв снимает прочность, в другом меняет знак горизонтальная скорость.
    for model in (1,2):
        m = base[:]
        m[sym["tankPage"]] = 0x94
        m[sym["playerNumber"]] = 1
        other = sym["otherTank"]
        target = other+p-sym["tankPage"]
        m[other:other+2] = bytes([0xb2,150])
        m[other+7] = 2
        m[target:target+2] = bytes([model,250])
        m[sym["speedX"]:sym["speedX"]+2] = word(64)
        calls = [("shieldUpdate",0,0,0,target),("setLaunch",154,0,262,0),step]
        hit,_ = run(m,calls,full=True)
        if model == 1:
            assert hit[sym["directHit"]] == 2
            assert hit[sym["impactX"]:sym["impactX"]+2] == word(265)
            m[sym["ringRadius"]] = 24
            hurt,_ = run(m,calls+[("contactHits",0,0,0,0)],full=True)
            assert hurt[target+1] == 200 and not hurt[sym["rewardCount"]]
        else:
            assert hit[target+1] == 200 and hit[sym["speedX"]:sym["speedX"]+2] == word(65536-45)
            assert hit[sym["pixelX"]:sym["pixelX"]+2] == word(265)
    print(f"{profile}: all shop prices, packs, shields and reflection OK")

    # Заставка содержит только фон и надписи, поверхность меняется с зерном.
    previews = []
    for seed in (0x1234, 0x5678):
        mem = base[:]
        mem[sym["seed"]:sym["seed"]+2] = word(seed)
        state, _ = run(mem, [("titleScreen", 0, 0, 0, 0)], end=sym["titlePoll"], full=True)
        assert state[sym["playerNumber"]] == 0
        # До первой выемки стартовый фон должен совпадать с чистой картой.
        title = bytearray(state[:65536])
        title[sym["terrainNew"]] = 0x76  # HLT при повторном входе в генератор.
        ready,_ = run(title,[("firstRound",0,0,0,0)],end=sym["placeBoth"],full=True)
        fresh,ticks_new = run(mem,[("newRound",0,0,0,0)],end=sym["controls"],full=True)
        fresh_map,_ = run(mem,[("newRound",0,0,0,0)],end=sym["placeBoth"],full=True)
        assert ready[physics] == state[physics] == fresh_map[physics]
        assert ready[SCREEN] == fresh_map[SCREEN]
        first,ticks_start = run(title,[("firstRound",0,0,0,0)],end=sym["controls"],full=True)
        assert first[SCREEN] == fresh[SCREEN] and first[physics] == fresh[physics]
        assert ticks_start < ticks_new
        expected = bytearray(state[physics])
        for tank in ("tankPage","otherTank"):
            page = state[sym[tank]]
            assert page == first[sym[tank]]
            start_col = (page-0x90)*256
            floor = expected.index(255,start_col+MASK_TOP,start_col+256)
            expected[start_col+MASK_TOP:floor] = bytes(floor-start_col-MASK_TOP)
        assert first[physics] == expected
        print(f"{profile}: Start from title {ticks_start} T, new round {ticks_new} T")
        previews.append(state[physics])
        clean, _ = run(bytearray(state[:65536]), [("paintRect", 0, 255, 0xbf00, 0x9000)])
        for at, (before, after) in enumerate(zip(state[SCREEN], clean)):
            col, y = divmod(at, 256)
            if not (8 <= y < 24 or 17 <= col < 31 and 92 <= y < 164):
                assert before == after, ("title landscape", col, y)
        for label, y, col in ((">Start",112,18),("Help",124,19),("Exit",136,19)):
            for i, char in enumerate(label):
                dest = 0x9000 + (col+i)*256+y
                assert state[dest:dest+8] == glyph_bits(char)
    assert previews[0] != previews[1]

    # Заполняем окно контрольным узором, чтобы заметить даже перезапись
    # неподвижных надписей. Во время движения курсора menuBox вызывать нельзя.
    for player, top, labels in ((0,112,("Start","Help","Exit")),
                                (1,100,("Return","Inventory","Shop","Help","Exit"))):
        for old in range(len(labels)):
            for step, entry in ((-1,"titlePoll.up"),(1,"titlePoll.down")):
                new = (old+step) % len(labels)
                mem = base[:]
                mem[sym["playerNumber"]] = player
                mem[sym["menuChoice"]] = old
                mem[sym["menuCount"]] = len(labels)
                mem[sym["menuBox"]] = 0x76
                mem[SCREEN] = bytes([0x55])*12288
                expected = mem[SCREEN]
                for index, cursor in ((old," "),(new,">")):
                    for col, char in enumerate(cursor+labels[index],18):
                        pos = 256*col+top+12*index
                        expected[pos:pos+8] = glyph_bits(char)
                moved,_ = run(mem,[(entry,0,0,0,0)],end=sym["titlePoll"],full=True)
                assert moved[sym["menuChoice"]] == new and moved[SCREEN] == expected, (player,old,new)
    print(f"{profile}: menu cursor updates only two rows, including wraparound")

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
        if number == 6:
            mem[mask_base+32*256+150:mask_base+32*256+152] = bytes(2)
        if number == 7:
            mem[mask_base+24*256+HUD:mask_base+25*256] = bytes([255])*(256-HUD)
        for label, page, player in (("tankPage", 0x94, 1), ("otherTank", 0xbc, 2)):
            at = sym[label]
            mem[at:at+10] = bytes((page, 100, 36 if number == 7 else 27, 30,
                                    40 if player == 1 else 105, player-1, 96, player, 0, number))
        mem[sym["keyScan"]:sym["keyScan"]+3] = bytes([0x3e,0,0xc9])
        if chain:
            mem[sym["stockOne"]+number] = 5
            mem[sym["stockTwo"]] = 1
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
        if number in (3,8):
            for i in range(result[sym["effectCount"]]):
                at = sym["effectsList"]+7*i
                rings.append((int.from_bytes(result[at:at+2],"little"),result[at+2],result[at+5],12))
        return rings
    hits = [weapon_trial(n) for n in range(10)]
    assert [len(row) for row in hits] == [1,1,1,5,0,1,1,1,4,1], hits
    assert [row[0][2] for row in hits if row] == [76,24,38,6,24,19,12,12,38], hits
    assert hits[2][0][3] == 14 and hits[0][0][3] == 15
    assert hits[6][0][:2] == (263,151)
    assert hits[5] == hits[1]
    assert len({x for x,*_ in hits[3][1:]}) == 4
    assert hits[8][0][:2] == hits[1][0][:2] and all(h[2] == 12 for h in hits[8])
    assert hits[7][0][:2] == (192,96)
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
        mem[sym["powerPct"]] = 100 if aim else 10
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
    for label,page,y,x,num,weapon in (("tankPage",0x98,140,72,1,7),("otherTank",0x9e,139,112,2,0)):
        at = sym[label]
        mem[at:at+10] = bytes((page,y,36,40,x,0,140,num,0,weapon))
    mem[sym["stockTwo"]] = 1
    mem[sym["stockOne"]+7] = 255
    chain, _ = run(mem, [("fire",0,0,0,0)], end=sym["roundResult"], full=True)
    assert chain[sym["stockTwo"]] == 0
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
    for label,page,y,x,n,weapon in (("tankPage",0xb8,160,62,2,9),("otherTank",0x96,160,56,1,3)):
        p = sym[label]
        mem[p:p+10] = bytes([page,y,18,10,x,0,118,n,0,weapon])
    mem[sym["health"]+sym["TANK_SIZE"]] = 10
    mem[sym["stockOne"]+3] = 255
    result,_ = run(mem,[("fire",0,0,0,0)],end=sym["roundResult"],full=True)
    fx = sym["effectsList"]
    origin = (0x96-0x90)*8+3
    assert (result[sym["deadMask"]],result[sym["spentMask"]],result[sym["effectCount"]]) == (1,1,5)
    assert result[sym["otherTank"]+1] == 160
    assert result[fx:fx+3] == word(origin)+bytes([162])
    for i in range(1,5):
        x = int.from_bytes(result[fx+7*i:fx+7*i+2],"little")
        assert abs(x-origin)<40, (i,x,origin)
    # Детонация боекомплекта лазера завершается на обычных осколках корпуса.
    mem = base[:]
    mem[sym["playerNumber"]] = mem[sym["deadMask"]] = 1
    mem[sym["weaponIndex"]] = 7
    mem[sym["tankPage"]:sym["tankPage"]+2] = bytes([0x96,150])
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
    stage, _ = run(mem, [("clearVolleyRows",0,0,0,0),("renderFlashes",0,0,0,0)], full=True)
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
    # Оба шага сохраняют точные проценты и ограничены диапазоном 10..100.
    for entry, pct, shift, expected in (("powerUp",61,False,66),("powerDown",61,False,56),
                                      ("powerUp",98,False,100),("powerDown",12,False,10),
                                      ("powerUp",99,True,100),("powerDown",11,True,10)):
        mem = base[:]
        mem[sym["powerPct"]] = pct
        mem[sym["IO_KEYB_B"]] = 253 if shift else 255
        after,_ = run(mem,[(entry,0,0,0,0)],end=sym["updateHud"],full=True)
        assert after[sym["powerPct"]] == expected, (entry,pct,shift)

    # Знаковые компоненты скорости по обе стороны от зенита и горизонта.
    for degrees in (-15,-7,0,1,44,45,46,89,90,91,134,135,136,179,180,185,195):
        mem = base[:]
        coarse,fine = divmod(degrees,5)
        mem[sym["angleIndex"]],mem[sym["angleFine"]] = coarse&255,fine
        aim, _ = run(mem, [("aimVelocity",0,0,0,64*25)], full=True)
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
    def roll(x, y, vx, heights, tank=None, side=1, reflect=False):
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
        calls = []
        if reflect:
            shield = sym[label]+sym["shield"]-sym["tankPage"]
            mem[shield:shield+2] = bytes([2,255])
            mem[sym["munition"]] = 6
            mem[sym["frameWait"]] = 0xc9
            # Счётчик отскоков вместо звука. Прочность чит-щита бесконечна.
            mem[sym["reflectSound"]:sym["reflectSound"]+5] = b"\x21"+word(head+2)+b"\x34\xc9"
            calls.append(("shieldUpdate",0,0,0,shield))
        state, _ = run(mem, calls+[("runEffect", y, 0, x, sym["rollContact"])], full=True)
        if reflect:
            assert not state[head+2] and not state[sym["rolling"]] and not state[sym["directHit"]]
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

    # Склон перед неразрушаемым щитом снова возвращает ROLLER к дуге.
    frames,hit = roll(164,146,-32,lambda x: 150-min(10,max(0,(x-152)//3)),
                      ("otherTank",0xa1,145),reflect=True)
    assert hit == (150,149) and frames[-1] == (151,149), (hit,frames)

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
    # должен совпасть с равновесием, включая граничные Y=68 и Y=255.
    mem = base[:]
    mem[sym["firstPage"]], mem[sym["lastPage"]], mem[sym["lastRow"]] = 0x90,0x93,255
    ground = bytearray((i*73 ^ i//7)&255 for i in range(12288))
    mem[physics] = ground
    for x in range(32):
        at, bit = pixel(x,0)
        count = sum(bool(ground[at+y]&bit) for y in range(MASK_TOP,256))
        for y in range(MASK_TOP,256):
            ground[at+y] = (ground[at+y] & (255^bit)) | (bit if y >= 256-count else 0)
    # Сторож за последней рабочей полосой должен пережить все кадры.
    mem[sym["fallTops"]+4] = HUD
    guard = mask_base+4*256
    outside = bytes(mem[guard:guard+256])
    packed, ticks_used = run(mem, [("settleNuke",0,0,0,0)], full=True)
    assert packed[guard:guard+256] == outside
    assert physical(packed[physics]) == physical(ground)
    print(f"{profile}: downhill trails, roller contacts and exact fast settlement OK ({ticks_used} T)")
    # Сразу после вывода нижней строки видны обе половины плиты.
    # Строка выше ещё не менялась. Восемь строк за кадр, без сдвига маски вне кратера.
    mem = base[:]
    mem[sym["firstPage"]], mem[sym["lastPage"]], mem[sym["lastRow"]] = 0x90,0x91,158
    for col in (0,1):
        p = mask_base+col*256
        mem[p+149:p+151] = bytes([255,255])
    stage,_ = run(mem,[("settleNuke",0,0,0,0)],end=sym["fallMultiStep.aboveRow"],full=True)
    for col in (0,1):
        p = 0x9000+col*256
        assert stage[p+157:p+159] == bytes([0,255])
        p = mask_base+col*256
        assert stage[p+157:p+159] == bytes([255,255])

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
            assert physical(state[physics]) == physical(masks),(stride,hole)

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
    assert physical(slow[physics]) == physical(fast[physics]) and new_ticks < old_ticks, (old_ticks,new_ticks,[(i//256,i%256,a,b) for i,(a,b) in enumerate(zip(slow[physics],fast[physics])) if a!=b][:12])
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
    port = sym["IO_COLOR" if profile == "mx" else "STD_KEYB_C"]
    probe = 0xd900
    hook = b"\x32"+word(port)+bytes.fromhex("e5 f5 7c c6 30 67 f1 77 e1 c9")
    mem[probe:probe+len(hook)] = hook
    for name in ("paintByte","paintMaskByte"):
        command = b"\xcd"+word(sym["ink8"]) if profile == "std" else b"\x32"+word(port)
        at = mem.index(command,sym[name],sym[name]+100)
        mem[at:at+3] = b"\xcd"+word(probe)
    # paintRect меняет цвет один раз на серию. Только в модели регистр
    # цвета доступен для чтения. Копируем его при каждой записи в VRAM.
    store = probe+32
    hook = bytes.fromhex("77 e5 7c c6 30 67 3a")+word(port)+bytes.fromhex("77 e1 2c 7d c9")
    mem[store:store+len(hook)] = hook
    for at in (sym["paintRect.groundRow"], sym["paintRect.skyRow"]+2):
        assert mem[at:at+3] == bytes.fromhex("77 2c 7d")
        mem[at:at+3] = b"\xcd"+word(store)
    mem[sym["firstPage"]], mem[sym["lastPage"]], mem[sym["lastRow"]] = page,page+1,220
    field = ("paintRect",0,255,(page+1)*256,page*256)
    initial,_ = run(mem,[field],full=True)
    initial = bytearray(initial[:65536])
    pixels = initial[page*256+top:page*256+top+height]
    inkpage = (page+0x30)*256
    colors = initial[inkpage+top:inkpage+top+height]
    assert set(colors) == {initial[sym["surfaceInk"]]|initial[sym["skyInk"]]} and set(pixels)=={255}
    for entry in ("terrainClose","settleNuke"):
        moved,cycles = run(initial[:],[(entry,0,0,0,0)],full=True)
        for again in (False,True):
            if again:
                moved = bytearray(moved[:65536])
                moved[page*256+top:page*256+floor] = bytes([0x55])*(floor-top)
                moved,_ = run(moved,[field],full=True)
            assert moved[page*256+top+distance:page*256+floor] == pixels, (entry,again,"texture")
            assert moved[inkpage+top+distance:inkpage+floor] == colors, (entry,again,"palette")
            for y in range(top,top+distance):
                assert moved[page*256+y] == scene_bits(initial,sym,col,y,0)
        print(f"{profile}: {entry}, slab 2x27 bytes, 19-row fall, original bitmap and ink: {cycles} T")

    # Две неполные строки сливаются в один сплошной байт.
    for incoming, retained in ((0xf0,0x0f),(0x0f,0xf0)):
        mem = base[:]
        p = mask_base+col*256
        mem[p+150:p+153] = bytes((incoming,retained,255))
        mem[sym["firstPage"]] = mem[sym["lastPage"]] = page
        mem[sym["lastRow"]] = 152
        for entry in ("terrainClose","settleNuke"):
            mixed,_ = run(mem[:],[(entry,0,0,0,0)], full=True)
            assert mixed[p+151] == 255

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

    # Узоры грунта сняты. Проверяем сплошную заливку на всех пяти темах.
    mem = base[:]
    mem[physics] = (bytes(160)+bytes([255])*96)*48
    for theme in range(5):
        mem[sym["sceneTheme"]] = theme
        state,_ = run(mem,[("sceneMaterials",0,0,0,0),("sceneSky",0,0,0,0)],full=True)
        assert state[sym["surfaceInk"]] == state[sym["groundColors"]+state[sym["sceneTheme"]]]
        assert physical(state[physics]) == physical(mem[physics])
        for col in range(48):
            assert state[0x90a0+256*col:0x9100+256*col] == bytes([255])*96
    print(f"{profile}: menu bounds, solid terrain OK")

    # От одного края до другого: последний пиксель противоположной стенки
    # поднимается со строки 224 до 96. Цель в её верхних 24 пикселях.
    probe = 0xd600
    sym["untilContact"] = probe
    flight = b"\xcd"+word(sym["shotAdvance"])+b"\xca"+word(probe)+b"\xc9"
    for origin_x, direction in ((0, 1), (383, -1)):
        mem = base[:]
        mem[probe:probe+len(flight)] = flight
        mem[sym["wind"]] = (-4*direction) & 255
        mem[sym["powerPct"]] = 100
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
            mem[sym["health"]] = 1
            mem[sym["playerNumber"]] = 2
            mem[sym["ringRadius"]] = radius
            mem[sym["impactX"]:sym["impactX"]+2] = word(left+dx)
            mem[sym["circleY"]] = y+dy
            state, _ = run(mem, [("blastHits", 0, 0, 0, 0)], full=True)
            assert state[sym["deadMask"]] == 2*hit, (left, dx, dy, radius)

    def check_balance(state, player, amount):
        for i, char in enumerate(f"${amount}".rjust(5)):
            at = (0x90+(10 if player==1 else 33)+i)*256
            assert state[at:at+8] == glyph_bits(char), (player,amount,i,state[at:at+8])

    # ASDF использует общий предел кошелька и обновляет только баланс владельца.
    for player in (1,2):
        cash = sym["cashOne"]+2*(player-1)
        other = sym["cashOne"]+2*(2-player)
        for balance in (0, 257, 8999, 9000, 9999):
            mem = base[:]
            mem[sym["playerNumber"]] = player
            mem[cash:cash+2] = word(balance)
            mem[other:other+2] = word(315)
            mem[key_mode-3:key_mode] = bytes([255,0xef,0xf0])
            state,_ = run(mem,[("controls",0,0,0,0)],end=sym["controlIdle"],full=True)
            expected = min(9999,balance+1000)
            assert state[cash:cash+2] == word(expected) and state[other:other+2] == word(315)
            assert not state[sym["rewardCount"]]
            check_balance(state,player,expected)

    # За фактический урон платим один раз, за добивание добавляется бонус.
    for direct, expected in ((0,200),(2,300)):
        mem = base[:]
        mem[sym["playerNumber"]] = 2
        mem[sym["attacker"]] = 1
        mem[sym["health"]] = 100
        mem[sym["directHit"]] = direct
        state,_ = run(mem,[("damageTank",37,0,0,0),("damageTank",100,0,0,0)],full=True)
        assert state[sym["cashOne"]:sym["cashOne"]+2] == word(expected)
        check_balance(state,1,expected)
        assert state[sym["health"]] == 0 and state[sym["deadMask"]] == 2
    for balance in (0,25,50,175):
        mem = base[:]
        mem[sym["playerNumber"]] = mem[sym["attacker"]] = 1
        mem[sym["cashOne"]:sym["cashOne"]+2] = word(balance)
        state,_ = run(mem,[("damageTank",100,0,0,0)],full=True)
        assert state[sym["cashOne"]:sym["cashOne"]+2] == word(max(0,balance-50))
        check_balance(state,1,max(0,balance-50))

    for shooter in (1, 2):
        for dead in (1, 2, 3):
            mem = base[:]
            mem[sym["playerNumber"]] = shooter
            mem[sym["tankChute"]] = 1
            mem[sym["weaponIndex"]] = 2
            mem[sym["otherTank"]+sym["weaponIndex"]-sym["tankPage"]] = 4
            p = sym["shield"]
            q = p + sym["TANK_SIZE"]
            mem[p:p+2] = bytes([1,73])
            mem[q:q+2] = bytes([2,150])
            mem[sym["cashTwo"]:sym["cashTwo"]+2] = word(120)
            state, _ = run(mem, [("roundResult", dead, 0, 0, 0)], end=sym["controls"], full=True)
            assert state[sym["playerNumber"]] == 3-shooter
            assert state[sym["angleIndex"]] == (9 if shooter == 1 else 27)
            assert state[sym["weaponIndex"]] == 4
            assert not state[sym["tankChute"]] and state[sym["tankChute"]+sym["TANK_SIZE"]] == 1
            assert state[p:p+2] == bytes([2,150]) and state[q:q+2] == bytes([1,73])
            assert state[sym["otherTank"]+sym["weaponIndex"]-sym["tankPage"]] == 2

    # В табличках и за их границами пролёт меняет ровно один бит.
    # При снятии восстанавливаются и исходные пиксели, и атрибут записи.
    for number in (1, 2):
        mem = bytearray(state[:65536])
        mem[sym["playerNumber"]] = number
        mem[sym["hintVisible"]] = (sym["SPARK_YELLOW"] | (mem[sym["panelBg"]] if profile!="std" else 0)) if number==2 else 0
        active = 1 if number==1 else 0
        for col, y, owner in ((0,0,1),(7,7,1),(8,0,0),(10,0,1),(14,0,1),(15,0,0),
                              (20,7,1),(22,7,1),(23,3,0),(25,3,2),(33,7,2),(31,8,0),
                              (13,16,1),(22,17,1),(23,16,0),(25,17,2),(34,9,2),
                              (11,9,1),(11,17,0),(36,0,2),(46,23,2),(47,7,2),(47,9,2),
                              (47,25,2),(0,18,1),(3,21,0),(13,18,0),(34,24,0),
                              (0,27,active),(13,34,active),(14,30,0),(33,27,0),
                              (34,27,2 if number==2 else 0),(47,43,2 if number==2 else 0)):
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
            if 13 <= col < 35 and 18 <= y < 26 and mem[sym["hintVisible"]]:
                ink = 0 if profile=="std" and weather==3 else mem[sym["hintVisible"]]
            assert drawn[sym["underShotInk"]] == ink, (number, col, y, ink)
            restored, _ = run(bytearray(drawn[:65536]), [("shotErase", 0, 0, 0, 0)], full=True)
            assert restored[SCREEN] == mem[SCREEN] and restored[physics] == mem[physics]
            assert restored[sym["STD_KEYB_C" if profile == "std" else "IO_COLOR"]] == ink

    # Квадрат NUKE пересекает границы байтов и экрана. Повторный XOR
    # восстанавливает фон, включая панель и верхние отрицательные Y.
    for x,y in [(80+i,95) for i in range(8)] + [(0,0),(383,255),(63,-1),(160,-2),(47,23)]:
        mem = base[:]
        mem[sym["munition"]] = 0
        mem[sym["pixelX"]:sym["pixelX"]+2] = word(x)
        mem[sym["pixelY"]:sym["pixelY"]+2] = word(y&65535)
        mem[SCREEN] = bytes([0x55,0,0xff,0x33])*3072
        expected = bytearray(mem[SCREEN])
        for dy in range(2):
            for dx in range(2):
                if 0 <= x+dx < 384 and 0 <= y+dy < 256:
                    at,mask = pixel(x+dx,y+dy)
                    expected[at] ^= mask
        drawn,_ = run(mem,[("drawFlyingShot",0,0,0,0)],full=True)
        assert drawn[SCREEN] == expected, (profile,x,y)
        assert drawn[physics] == mem[physics]
        restored,_ = run(bytearray(drawn[:65536]),[("shotErase",0,0,0,0)],full=True)
        assert restored[SCREEN] == mem[SCREEN] and not restored[sym["shotVisible"]]
    # Снежинка уже занимает соседний бит. Смена кадра ветра не стирает пунктир.
    mem = base[:]
    mem[sym["flakeCount"]] = mem[sym["preview"]] = 1
    mem[sym["flakes"]:sym["flakes"]+4] = word(161)+bytes((89,2))
    mem[sym["pixelX"]:sym["pixelX"]+2] = word(160)
    mem[sym["pixelY"]:sym["pixelY"]+2] = word(90)
    after,_ = run(mem,[(name,0,0,0,0) for name in ("windMove","shotDraw","windHide")],full=True)
    assert after[0xa400+90] == 128 and after[physics] == mem[physics]
    print(f"{profile}: NUKE 2x2 clipping, XOR and preview flakes OK")

    # Несколько точек вершины параболы делят один байт чистого неба.
    # Повторный вывод сохраняет и белый цвет, и все предыдущие биты.
    mem = base[:]
    mem[sym["skyInk"]] = 1 if profile != "std" else 0
    mem[sym["preview"]] = 1
    mem[sym["pixelY"]:sym["pixelY"]+2] = word(54)
    expected = 0
    for x in (160,162,165,167,167):
        mem[sym["pixelX"]:sym["pixelX"]+2] = word(x)
        mem,_ = run(mem,[("shotDraw",0,0,0,0)],full=True)
        mem = bytearray(mem[:65536])
        at,bit = pixel(x,54)
        expected |= bit
        assert mem[0x9000+at] == expected
        port = sym["STD_KEYB_C" if profile == "std" else "IO_COLOR"]
        assert mem[port] == sym["SHOT_INK"] | mem[sym["skyInk"]], (profile,x,mem[port])

    # Старая вспышка не портит фон у границ поля.
    for page, y in ((0x90, HUD+3), (0xBF, 250)):
        mem = base[:]
        mem[SCREEN] = bytes((n * 67) & 255 for n in range(12288))
        mem[sym["tankPage"]:sym["tankPage"]+2] = bytes((page, y))
        calls = [("animateTankBursts", 0, 0, 0, 0)]
        visible, _ = run(mem, calls, end=sym["animateTankBursts.visible"])
        assert visible != mem[SCREEN]
        for col in range(48):
            start_at = col*256
            assert visible[start_at:start_at+HUD] == mem[SCREEN][start_at:start_at+HUD]
        restored, _ = run(mem, calls, full=True)
        assert restored[SCREEN] == mem[SCREEN] and not restored[sym["deployBurst"]]

    # Сдвиг вниз должен совпадать с чистой отрисовкой на новой строке.
    # На обоих склонах боковые дуги укорачиваются по мере падения.
    for model,chute in ((0,0),(0,1),(1,1),(2,0),(2,1)):
        for angle in (-9,0,9,18,27,36,45):
            m = base[:]
            for name,value in (("tankPage",0xa2),("tankY",110),("playerNumber",1),
                               ("angleIndex",angle),("needsSeat",1),("shield",model),
                               ("shieldPower",250),("tankChute",chute)):
                m[sym[name]]=value&255
            if angle!=27:
                for offset,y in ((17,111),(19,115)):
                    at = offset*256+y
                    m[mask_base+at:mask_base+at+32] = bytes([255])*32
                    m[0x9000+at:0x9000+at+32] = bytes([255])*32
            start_fall = [("drawTank",0,0,0,0),("fallTankFrame",0,0,0,0)]
            mid,_ = run(m[:],start_fall,full=True)
            moved,cost = run(bytearray(mid[:65536]),start_fall[1:],full=True)
            m[sym["tankY"]] = 112
            fresh,_ = run(m,[start_fall[0],("tankCanopy",0,0,0,sym["shieldByte"])],full=True)
            assert moved[SCREEN]==fresh[SCREEN] and moved[physics]==fresh[physics], (profile,model,chute,angle)
            if (model,chute,angle)==(2,1,27):
                assert cost<35000
                print(f"{profile}: tank, shield and parachute move in {cost} T")
    # Оба танка над пустотой. При неподвижном грунте всё равно нужен кадр
    # на каждую строку. Посадка должна дать в точности растр исходных спрайтов.
    mem = base[:]
    mem[sym["firstPage"]], mem[sym["lastPage"]], mem[sym["lastRow"]] = 0x92, 0xBC, 130
    for name, page, y, number in (("tankPage", 0x92, 101, 1), ("otherTank", 0xBC, 122, 2)):
        addr = sym[name]
        mem[addr:addr+9] = bytes((page, y, 18, 10, 0, 0, 0, number, 1))
        mem[mask_base+(page-0x90)*256+130:mask_base+(page-0x8f)*256] = bytes([255])*126
    mem[sym["health"]] = 48
    mem[sym["otherTank"]+sym["tankChute"]-sym["tankPage"]] = 1
    next_frame, _ = run(mem, [("terrainClose", 0, 0, 0, 0)], end=sym["frameWait"], full=True)
    for name, y in (("tankPage", 102), ("otherTank", 123)):
        page = next_frame[sym[name]]
        assert next_frame[sym[name]+1] == y and next_frame[page*256+y+1:page*256+y+5] == bytes.fromhex("3c ff ff 7e")
    assert next_frame[0xbc00+123-16:0xbc00+123-14] == bytes([126,255])
    assert not next_frame[0x9200+102-16]
    assert next_frame[0xbc00+123-6] == 0x42
    both = mem[:]
    both[sym["tankChute"]] = 1
    both[sym["shield"]] = 2
    both[sym["shieldPower"]] = 250
    falling,_ = run(both,[("terrainClose",0,0,0,0)],end=sym["frameWait"],full=True)
    for col, y in ((0x92,102),(0xbc,123)):
        assert falling[col*256+y-16:col*256+y-14] == bytes([126,255])
    down,_ = run(both,[("terrainClose",0,0,0,0)],full=True)
    assert down[sym["deadMask"]] == 0 and down[sym["tankChute"]] == 1
    assert down[sym["otherTank"]+sym["tankChute"]-sym["tankPage"]] == 1
    assert down[sym["shieldPower"]] == 250
    assert down[0x9200+125-6] == 255
    assert not any(down[0x9200+85:0x9200+119])
    # Снова убираем опору, сохраняя инвентарь после первой посадки.
    again = bytearray(down[:65536])
    again[sym["needsSeat"]] = 1
    again[mask_base+2*256+130:mask_base+2*256+160] = bytes(30)
    landed,_ = run(again,[("tanksFall",0,0,0,0)],full=True)
    assert landed[sym["tankY"]] == 155 and landed[sym["health"]] == 48
    assert landed[sym["tankChute"]] == 1
    saved = mem[:]
    saved[sym["protectedFall"]+sym["TANK_SIZE"]] = 1
    safe,_ = run(saved,[("terrainClose",0,0,0,0)],end=sym["frameWait"],full=True)
    assert not safe[0xbc00+123-16]
    safe,_ = run(saved,[("terrainClose",0,0,0,0)],full=True)
    assert safe[sym["tankChute"]+sym["TANK_SIZE"]] == 1
    landed, _ = run(mem, [("terrainClose", 0, 0, 0, 0)], full=True)
    assert not any(landed[0xbc00+107:0xbc00+119])
    assert landed[sym["deadMask"]] == 1
    assert landed[sym["tankY"]] == landed[sym["otherTank"]+1] == 125
    assert landed[sym["otherTank"]+sym["tankChute"]-sym["tankPage"]] == 1
    assert landed[0x927e:0x9282] == bytes(4)
    assert landed[0xbc7e:0xbc82] == bytes.fromhex("3c ff ff 7e")
    print(f"{profile}: landing destroys the unequipped tank and keeps the other tank's parachute")

    # SHELL в четырёх пикселях от корпуса снимает 50 HP, падение на 19 строк ещё 38.
    # При 88 HP добивает именно посадка, с одной премией за непрямое попадание.
    for hp, payout in ((100, 88), (88, 188)):
        mem = base[:]
        mem[physics] = (bytes(160)+bytes([255])*96)*48
        p, q, template = sym["tankPage"], sym["otherTank"], sym["initialTanks"]
        mem[p:template] = mem[template:template+2*(q-p)]
        for tank, page in ((p, 0x94), (q, 0xa8)):
            mem[tank:tank+2] = bytes([page, 155])
            mem[tank+sym["needsSeat"]-p] = 0
        target_hp = q+sym["health"]-p
        mem[target_hp] = hp
        effect = [("beginAttack",0,0,0,0), ("runEffect",160,0,188,sym["normalBlast"])]
        # После касания уцелевший корпус не проступает поверх сферы и её стирания.
        drawn = [("swapTanks",0,0,0,0), ("drawTank",0,0,0,0), ("swapTanks",0,0,0,0)]
        hull = slice(0xa800+156,0xa800+160)
        for marker in ("ringEffect.ringsDone","terrainClose"):
            frame,_ = run(mem,drawn+effect,end=sym[marker],full=True)
            empty = mem[:]
            empty[q+sym["playerNumber"]-p] = 0
            reference,_ = run(empty,effect,end=sym[marker],full=True)
            assert frame[hull] == reference[hull], (marker,frame[hull],reference[hull])
        first_ring, _ = run(mem, effect, end=sym["ringEffect.ring"], full=True)
        assert not first_ring[sym["rewardCount"]] and first_ring[target_hp] == hp
        paid, _ = run(mem, effect, end=sym["addReward"], full=True)
        check_balance(paid,1,50)
        assert paid[sym["contactRadius"]] == 5  # dx=4, dy=1.
        before, _ = run(mem, effect, end=sym["tanksFall"], full=True)
        assert before[target_hp] == hp-50 and before[q+1] == 155 and not before[sym["deadMask"]]
        after, _ = run(mem, effect, full=True)
        check_balance(after,1,payout)
        assert after[target_hp] == hp-88 and after[q+1] == 174
        if hp == 100:
            assert after[0xa800+175:0xa800+179] == bytes.fromhex("3c ff ff 7e")
        assert after[sym["deadMask"]] == (2 if hp == 88 else 0)
        assert after[sym["cashOne"]:sym["cashOne"]+2] == word(payout)
        assert before[sym["rewardCount"]] == 1 and after[sym["rewardCount"]] == 2
        if hp == 88:
            for weapon, count in ((2,1),(7,255),(0,0)):
                landed = bytearray(after[:65536])
                landed[q+sym["weaponIndex"]-p] = weapon
                landed[sym["stockTwo"]+weapon] = count
                marker = "ringEffect.ring" if weapon == 2 else "animateTankBursts.visible"
                blast,_ = run(landed,[("cookOff",0,0,0,0)],end=sym[marker],full=True)
                assert blast[sym["tankY"]] == 174 and blast[sym["spentMask"]] == 2
                if weapon == 2:
                    assert blast[sym["circleY"]] == 176 and not blast[sym["stockTwo"]+weapon]
                else:
                    assert blast[sym["deployPos"]] == 178
        amounts = ((123, "+50"), (161, "+38" if hp == 100 else "+138"))
        done, _ = run(bytearray(after[:65536]), [("finishRewards",0,0,0,0)], full=True)
        for y, label in amounts:
            for i, char in enumerate(label):
                at = (0xa7+i)*256+y
                assert after[at:at+8] == glyph_bits(char), (y, label, char)
                if hp == 88:
                    assert done[at:at+8] == glyph_bits(char)
                else:
                    clean, _ = run(bytearray(after[:65536]), [("paintRect",0,256*y+y+7,at,at)], full=True)
                    assert done[at:at+8] == clean[at:at+8]

    print(f"{profile}: SHELL 50 HP + landing 38 HP, survival and lethal impact OK")

    # Сфера залпа движется шагом 3. До корпуса 5 пикселей, контакт на втором кадре.
    for shield in (0, 1):
        mem = base[:]
        p = sym["tankPage"]
        mem[p:p+10] = bytes([0xa8,155,18,10,0,0,0,2,0,1])
        mem[sym["attacker"]] = 1
        mem[sym["shield"]] = shield
        mem[sym["shieldPower"]] = 250
        calls = [("beginVolley",8,0,0,0), ("newFlash",157,12<<8,187,0)]
        for step in range(9):
            state,_ = run(mem,calls,full=True)
            loss = 24 if step >= 2 and not shield else 0
            assert state[sym["health"]] == 100-loss and state[sym["cashOne"]] == loss
            assert state[sym["rewardCount"]] == bool(loss)
            assert state[sym["shield"]] == shield and state[sym["shieldPower"]] == (238 if shield and step >= 2 else 250)
            calls.append(("updateFlashes",0,0,0,0))

    # При детонации нюки внутри залпа не теряются остальные полёты, маски и владелец.
    mem = base[:]
    p = sym["tankPage"]
    mem[p:p+10] = bytes([0xa8,155,18,10,0,0,0,2,0,0])
    mem[sym["stockTwo"]] = 1
    mem[sym["attacker"]] = mem[sym["munition"]] = 1
    mem[sym["directHit"]] = 2
    mem[physics] = (bytes(160)+bytes([255])*96)*48
    slots = slice(sym["flightSlots"],sym["flightSlots"]+4*sym["PIECE_SIZE"])
    flashes = slice(sym["effectsList"],sym["effectsList"]+40)
    mem[slots] = bytes(range(4*sym["PIECE_SIZE"]))
    calls = [("beginVolley",8,0,0,0), ("newFlash",157,12<<8,195,0)]
    calls += [("updateFlashes",0,0,0,0), ("fuseStep",0,0,0,0)]*2
    before,_ = run(mem,calls,full=True)
    assert before[sym["primed"]] == 2 and not before[sym["fuseTicks"]]
    state,_ = run(mem,calls+[("volleyBlast",0,0,0,0)],full=True)
    assert state[slots] == before[slots] and state[flashes] == before[flashes]
    assert state[sym["attacker"]] == state[sym["munition"]] == 1
    assert state[sym["spentMask"]] == 2 and not state[sym["stockTwo"]]
    assert state[sym["groupBottom"]] == 233 and not state[sym["primed"]]
    assert state[mask_base+24*256+200] == 0
    for incoming in ("scatterBlast","fireTrail"):
        state,_ = run(mem,[("runEffect",157,0,195,sym[incoming])],full=True)
        assert state[sym["spentMask"]] == 2 and not state[sym["stockTwo"]], incoming
        assert not state[sym["primed"]] and not state[sym["fuseTicks"]]

    # Прямой удар сразу снимает силуэт. Повторный взрыв разрешён только
    # для более сильного заряда, после первых четырёх колец.
    for incoming, weapon, count, secondary in (
        ("normalBlast",1,255,0), ("normalBlast",2,1,38), ("normalBlast",9,1,38),
        ("normalBlast",0,0,0), ("heavyBlast",2,1,0), ("heavyBlast",9,1,0),
        ("heavyBlast",0,1,76), ("nukeBlast",0,1,0), ("normalBlast",8,5,0)):
        mem = base[:]
        mem[physics] = (bytes(160)+bytes([255])*96)*48
        p = sym["tankPage"]
        mem[p:p+10] = bytes([0xa8,155,18,10,0,0,0,1,0,weapon])
        mem[sym["directHit"]] = 1
        mem[sym["stockOne"]+weapon] = count
        mem[sym["animateTankBursts"]] = 0x76
        calls = [("drawTank",0,0,0,0), ("runEffect",157,0,195,sym[incoming]), ("cookOff",0,0,0,0)]
        hit,_ = run(mem,calls,end=sym["ringEffect.drawn"],full=True)
        assert hit[sym["deadMask"]] == 1 and not hit[sym["needsSeat"]]
        assert not hit[0xa89e] and bool(hit[sym["primed"]]) == bool(secondary)
        if secondary:
            trigger,_ = run(mem,calls,end=sym["cookOff"],full=True)
            assert trigger[sym["contactRadius"]] == 3
        after,_ = run(mem,calls,full=True)
        assert after[sym["stockOne"]+weapon] == count-bool(secondary)
        assert after[sym["spentMask"]] == 1
        assert after[sym["ringRadius"]] == (secondary or {"normalBlast":24,"heavyBlast":38,"nukeBlast":76}[incoming])
    for weapon, count in ((7,255),(0,0),(1,255)):
        mem = base[:]
        mem[physics] = (bytes(160)+bytes([255])*96)*48
        p = sym["tankPage"]
        mem[p:p+10] = bytes([0xa8,155,18,10,0,0,0,1,0,weapon])
        mem[sym["health"]] = 10
        mem[sym["stockOne"]+weapon] = count
        calls = [("drawTank",0,0,0,0), ("runEffect",132,0,195,sym["normalBlast"])]
        edge,_ = run(mem,calls,end=sym["ringEffect.ringsDone"],full=True)
        assert edge[sym["deadMask"]] == 1 and edge[0xa89e] == 255
        assert not edge[sym["needsSeat"]] and edge[sym["tankY"]] == 155
        calls.append(("cookOff",0,0,0,0))
        target = "animateTankBursts.visible" if weapon != 1 else "attackOwner"
        state,_ = run(mem,calls,end=sym[target],full=True)
        assert state[sym["spentMask"]] == 1 and state[sym["tankY"]] == 155
    print(f"{profile}: direct hits, delayed secondary blasts and lethal splash OK")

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
                    mem[sym["powerPct"]] = power
                    hit, _ = run(mem, [("shotInit", mem[sym["muzzleY"]], 0, x, 0),
                                       ("probeShot", 0, 0, 0, 0)], full=True)
                    kills[shooter-1][i] += hit[sym["deadMask"]] == 3-shooter
        for t in ("tankPage", "otherTank"):
            page, pivot = state[sym[t]:sym[t]+2]
            col = mask_base + (page-0x90)*256
            assert not any(state[col+MASK_TOP:col+pivot+5]) and state[col+pivot+5] == 255
        sky = set(bytes(state[pos] for pos in sky_cells)) - {0}
        pens = set()
        for tile in sky:
            run_at = sym["skyPenRuns"]
            while tile >= state[run_at]:
                run_at += 2
            pens.add(state[run_at+1])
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
                for row in range(6):
                    glyph = sym["skyGlyphs"]+8*(ids[row]-sym["FIRST_SKY_TILE"])
                    assert state[glyph:glyph+8] == bytes([255])*8
            assert HUD-1 <= min(bottoms) and max(bottoms) - min(bottoms) == 6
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
    # В заполненной нижней половине проверяем сплошную заливку.
    for seed in range(1, 13):
        mem = base[:]
        mem[sym["seed"]:sym["seed"]+2] = word(1373*seed)
        mem[physics] = (bytes(128) + bytes([255])*128)*48
        state, _ = run(mem, [("sceneMaterials", 0, 0, 0, 0), ("sceneSky", 0, 0, 0, 0)], full=True)
        for col in range(48):
            p = mask_base+col*256
            assert state[p+sym["SKY_ROWS"]:p+256] == mem[p+sym["SKY_ROWS"]:p+256]
        for col in range(48):
            for y in range(256):
                expected = scene_bits(state, sym, col, y, 255 if y >= 128 else 0)
                assert state[0x9000+col*256+y] == expected, (seed, col, y)
        assert sum(b.bit_count() for b in state[SCREEN]) > 20000
        for solid in (False, True):
            at = next(i for i, b in enumerate(state[SCREEN]) if
                      (i%256 >= 128 and b == 255 if solid else HUD <= i%256 < 128 and b))
            bit = state[SCREEN][at]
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
    print(f"{profile}: sky and solid terrain, collision independence and projectile restoration OK")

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

    # Вскрываем одноцветный склон поверх декора, затем осаживаем его.
    # Конечную маску строим независимо, складывая каждый столбик к нижней границе.
    mem = base[:]
    mem[physics] = (bytes(MASK_TOP)+bytes([255])*(256-MASK_TOP))*48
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
        total = sum(bool(expected[col+y] & bit) for y in range(MASK_TOP, floor+1))
        for y in range(MASK_TOP, floor+1):
            if y > floor-total:
                expected[col+y] |= bit
            else:
                expected[col+y] &= 255 ^ bit
    desc = ring(mem, 0xd480, radius, 0)
    state, _ = run(mem, [("runEffect", cy, 0, cx, desc)], full=True)
    assert physical(state[physics]) == physical(expected)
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
    pattern = bytearray(255 if y < HUD or y >= MASK_TOP + col % 9 else 0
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
            for x, y in reference_circle(cx, cy, r, HUD):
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
                    for y in range(max(MASK_TOP, cy + (x - cx) // 2), 256):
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
            for y in range(MASK_TOP, 256):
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
            for y in range(bottom - 1, MASK_TOP-1, -1):
                at, bit = pixel(x, y)
                if (screen[at] & bit) and not (screen[at + 1] & bit):
                    screen[at] ^= bit
                    screen[at + 1] |= bit
        call = ("fallStep", 0, 0, 0, 0)
        state, _ = run(mem, [("findFallTops", 0, 0, 0, 0), call], full=True)
        actual = state[physics]
        assert physical(actual) == physical(screen) and sum(b.bit_count() for b in physical(actual)) == before, pattern
        for col in range(first, last + 1):
            mem[sym["fallTops"] + col] = next((y for y in range(MASK_TOP, bottom)
                                              if mem[mask_base + col * 256 + y]), 0)
        state, count = run(mem, [call], full=True)
        assert physical(state[physics]) == physical(screen)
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
    assert final_y == mem[opponent+1] and not state[floor]
    left = mem[sym["tankPage"]] * 256
    assert mem[left-256:left+512] == state[left-256:left+512]
    print("Direct hit on player 2: own tank intact, opponent destroyed, effect leaves turn to caller")

    for angle in range(-9, 46):
        mem = base[:]
        mem[sym["tankY"]], mem[sym["angleIndex"]] = 140, angle & 255
        if not 0 <= angle <= 36:
            mem[sym["weaponIndex"]] = sym["WPN_LASER"]
        rad = math.radians(5 * (angle - 18))
        for page in (0x95, 0xB7):
            mem[sym["tankPage"]] = page
            pivot = (page-0x90)*8 + 3
            end = pivot + round(5 * math.sin(rad)), 140 - round(5 * math.cos(rad))
            draw = ("drawTank", 0, 0, 0, 0)
            state, _ = run(mem, [draw], full=True)
            assert (get(state, "muzzleX"), state[sym["muzzleY"]]) == end
            expected = bytearray(12288)
            at = (page-0x90)*256 + 141
            expected[at:at+4] = bytes.fromhex("3c ff ff 7e")
            for x, y in reference_line((pivot, 140), end):
                addr, bit = pixel(x, y)
                expected[addr] |= bit
            assert state[SCREEN] == expected, (profile, angle, page, state[SCREEN][at:at+4].hex())
            erased, _ = run(mem, [draw, ("eraseTank", 0, 0, 0, 0)])
            assert erased == bytes(12288)
        state, _ = run(mem, [("showValues", 0, 0, 0, 0)], full=True)
        degrees = 90 - abs(angle-18)*5
        label = f"{degrees:3}"
        for col, char in enumerate(label):
            dest = 0x9000 + 256*(sym["AIM_DIGITS"]+col)+sym["ELEVATION_Y"]
            assert state[dest:dest+8] == glyph_bits(char), degrees
        if not 0 <= angle <= 36:
            continue
        for percent in (10, 59, 60, 61, 83, 100):
            mem = base[:]
            mem[sym["angleIndex"]], mem[sym["powerPct"]] = angle, percent
            put(mem, "muzzleX", 59)
            mem[sym["muzzleY"]] = 124
            state, _ = run(mem, [("fire", 0, 0, 0, 0)], end=sym["flightFrame"], full=True)
            speed = 64*percent/100 + max(0, percent-60)*0.6
            assert abs(get(state, "speedX") - speed * math.sin(rad)) < 0.500001
            assert abs(get(state, "speedY") + speed * math.cos(rad)) < 0.500001
            assert (get(state, "shotX"), get(state, "shotY")) == (59*64, 124*64)

    for x, y, vx, vy, hit in ((255, 124, 64, 128, (256, 125)), (310, 176, 0, -64, (310, 175)),
                              (180, -10, 64, 2, None), (382, 14, 64, 27, None),
                              (256, 150, -32, 0, (255, 150)), (1, MASK_TOP, -64, 0, (0, MASK_TOP))):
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
    print("110 tank rasters and 55 HUD labels, 222 velocities, 7 trajectory edge cases OK")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--ticks", type=Path, default=Path("D:/Projects/RetroPC/Specialist/MySoft/z88dk/bin/z88dk-ticks.exe"))
    with tempfile.TemporaryDirectory() as directory:
        ticks = parser.parse_args().ticks
        for profile in ("std", "mx"):
            checks(ticks, Path(directory), profile)
