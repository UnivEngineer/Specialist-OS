"""Холодное сравнение Exolon на одном H: уничтожение пушки ракетой на первом экране."""
import argparse
import base64
import cmath
import json
from itertools import groupby
from pathlib import Path
import struct
import sys
import tempfile
import wave

from campaign_guest import Guest, symbols
from campaign_media import DISK, ROOT, SYSTEM, read_tree, sha

sys.path[:0] = [str(ROOT / "scripts/emu80"), str(ROOT / "scripts/images")]
from executable import decode
from mcp_pool import WorkerMachine

FRAME, WAIT, READY = 0x79FE, 0x7557, 0x7560
DETAIL = {48, 62, 70, 76, 77, 78, 80, 84}
FAMILY = ROOT / "assets/games/families/exolon"
CONTROL = "EXOLON/EXRF.BAT"
FRAME_SHOTS = (47, 62, 70, 76, 77, 78, 80, 84, 99)


def go(g, ms=2000):
    s = g.call("emu_run_for", ms=ms)
    return s["registers"]["pc"]["dec"], g.call("cpu_state")["cpu_ticks"]


def emit_reference_particles(g, queue, quota):
    # Эталон MX получает исходные DE/C в порядке поступления. Для одной порции
    # исполняем до шести авторских вызовов, затем возвращаем контекст кадра.
    saved = g.regs()
    ink = g.read(0x1a5,1)
    code = bytearray()
    for de, color in queue[:quota]:
        code += bytes((0x11,de & 255,de >> 8,0x0e,color,0xcd,0xf1,0x1d))
    del queue[:quota]
    scratch = 0x8510
    before = g.read(scratch,len(code))
    g.write(scratch,code)
    end = scratch+len(code)
    g.points(end)
    g.call("regs_set",pc=scratch)
    assert g.advance(2000) == end
    g.write(scratch,before)
    g.call("regs_set",pc=0x7500,**{k:saved[k] for k in ("af","bc","de","hl","sp")})
    g.write(0x1a5,ink)


def measure_frame(g, i, pit, syms, reference_queue=None, *, detail=True):
    # Чистые подпрограммы вывода включают подготовку спрайтов и запись атрибутов.
    # Время вложенных вызовов уже входит в интервал до адреса возврата.
    spans = {}
    if detail and i in DETAIL and reference_queue is None:
        spans = {pc: "draw" for pc in (0x0960, 0x01A9, 0x16C1, 0x3AD5, 0x3BA2, 0x211D, 0x20F4)}
        spans.update({0x1E2F: "sound", 0x7A38: "sound"})
        if pit:
            spans.update({syms[name]: "sound" for name in
                          ("audio_particle", "audio_frame", "audio_grenade", "end_flight")})
    points = (FRAME, WAIT, READY, 0x7500, *spans)
    if reference_queue is not None:
        points += (0x1df9,0x7005)
    g.points(*points)
    start = g.call("cpu_state")["cpu_ticks"]
    counts = dict(draw=0, sound=0)
    calls = {}
    new_explosion = False
    while True:
        pc, tick = go(g)
        if pc == FRAME:
            break
        if reference_queue is not None and pc == 0x1df9:
            regs = g.regs()
            if len(reference_queue) < 50:
                reference_queue.append((regs["de"],regs["bc"] & 255))
                new_explosion = True
            g.call("regs_set",pc=0x067a)  # RET вместо конструктора
            continue
        if reference_queue is not None and pc == 0x7005:
            if reference_queue:
                emit_reference_particles(g,reference_queue,2 if new_explosion else 6)
                g.points(*points)
                tail = g.call("cpu_state")["cpu_ticks"]
            continue
        if pc == WAIT:
            wait = tick
        elif pc == READY:
            ready = tick
        elif pc == 0x7500:
            tail = tick
        elif pc in spans:
            if pit and pc == syms["end_flight"]:
                ret = 0x5730
            else:
                sp = g.regs()["sp"]
                ret = int.from_bytes(g.read(sp, 2), "little")
            if ret not in points:
                g.call("bp_set", addr=ret, type="exec")
            end_pc, end = go(g)
            while end_pc in spans and end_pc != ret:
                end_pc, end = go(g)
            if end_pc != ret:
                raise RuntimeError(f"{pc:04X}: ожидался возврат в {ret:04X}, PC={end_pc:04X}")
            if pc == 0x3AD5 and i == 77:
                tiles = g.result.setdefault("destruction_tiles", [])
                tiles.append(dict(start=tick-start, end=end-start))
            calls[f"{pc:04X}"] = calls.get(f"{pc:04X}", 0) + 1
            counts[spans[pc]] += end-tick
            if ret not in points:
                g.call("bp_remove", addr=ret, type="exec")
        else:
            raise RuntimeError(f"Потеряна граница кадра {i}: PC={pc:04X}")
    period = tick-start
    row = dict(frame=i, start=start, end=tick, period=period, wait=ready-wait,
               xy=g.read(0x2090, 2).hex(), rocket=g.read(0x5683, 5).hex(),
               turret=g.read(0x578F, 7).hex(), ammo=g.read(0x3ED1, 1)[0],
               rockets=g.read(0x3EDD, 1)[0], lives=g.read(0x3EF1, 1)[0])
    particles = g.read(0x6F6, 6*syms.get("EXPLOSION_POOL",100)+1)
    types = particles[::6]
    row["particles"] = sum(t == 1 for t in types[:types.index(255)])
    row["vram"] = sha(g.read(0x9000, 0x3000))
    if spans:
        counts["draw"] += wait-tail
        counts["logic_other"] = period-row["wait"]-sum(counts.values())
        row.update(ticks=counts, calls=calls)
    return row


def audio_end(g, name):
    capture = g.call("mx_audio", action="stop")
    pcm = base64.b64decode(capture["pcm_base64"])
    with wave.open(str(g.out/(name+".wav")), "wb") as wav:
        wav.setparams((1, 2, capture["rate"], 0, "NONE", ""))
        wav.writeframes(pcm)
    if not pcm or capture.get("truncated"):
        raise RuntimeError(f"Неполная запись {name}")
    g.result.setdefault("audio", {})[name] = dict(samples=len(pcm)//2, rate=capture["rate"], speed=1,
                                                  varied=len(set(zip(pcm[::2], pcm[1::2]))) > 1)
    g.speed(32)
    return pcm, capture["rate"]


def start_game(g, pit):
    native = g.profile=="NATIVE"
    syms = symbols(ROOT/"bin","Exolon-mxos2-optimized" if native else "Exolon-mx-optimized")
    assert g.seek(syms.get("music_loop",0x7AAB),20000)
    g.points()
    g.sample_audio("intro", 150)
    assert g.seek(syms.get("music_b_minus",0x7B00),20000)
    g.frame("menu")
    g.points(FRAME)
    g.call("kbd_send", keys=["1"], action="press")
    assert g.advance(16000) == FRAME
    g.call("kbd_send", keys=["1"], action="release")
    dest = int.from_bytes(g.read(0x1E30, 2), "little")
    assert dest == (syms["audio_start"] if pit else syms.get("zx_noise",0x7A0D))
    if pit:
        start, end = syms["audio_free"], syms["audio_free_end"]
        assert g.read(start, end-start) == bytes(end-start)
        g.result["audio_free"] = dict(start=start, end=end, bytes=end-start)
    g.frame("first-level")
    return syms


def check_music(g, pit):
    syms = start_game(g, pit)
    if "zx_noise" in syms:
        assert g.read(0x767a,3) == bytes.fromhex("cd407a")
        start, stop = 0x8500,0x8520
        saved = g.read(start,36)
        jump = b"\xc3"+stop.to_bytes(2,"little")
        g.write(stop,jump)
        notes = g.result["music_notes"] = []
        for name,duration,left,right in (("intro",18,19,43),("low",36,7,19),("game-over",15,28,40),("rest",18,0,0)):
            div = g.read(0x7300,53)
            code = bytes((0x3e,duration,0x32,0x72,0x7b,0x16,div[left],0x1e,div[right],0xcd))
            address = syms["music_note" if left else "music_rest"]
            g.write(start,code+address.to_bytes(2,"little")+jump)
            g.points()
            g.call("regs_set",pc=stop,sp=0x8700)
            g.speed(1)
            g.call("mx_audio",action="start")
            g.advance(3)
            g.call("regs_set",pc=start)
            t = g.call("cpu_state")["cpu_ticks"]
            assert g.seek(stop,2000)
            elapsed = g.call("cpu_state")["cpu_ticks"]-t
            audio_end(g,"music-"+name)
            notes.append(dict(name=name,duration=duration,left=left,right=right,mx_ticks=elapsed))
        g.write(start,saved)
        g.call("regs_set",pc=FRAME)
        return
    effect, bridge = syms["audio_start"], syms["audio_music"]
    start, finish = 0x8500, 0x850B
    music_call = g.read(0x767A,3)
    assert music_call == b"\xcd"+bridge.to_bytes(2,"little")
    stub = b"\x06\x3c\xcd"+effect.to_bytes(2,"little")+bytes.fromhex("217970")+music_call+bytes.fromhex("c3fe79")
    original = g.read(start, len(stub))
    # Диагностический переход активный эффект → штатная мелодия → игровой цикл.
    # Замеры ракеты и взрыва выполняются отдельным проходом.
    g.write(start, stub)
    g.call("regs_set", pc=start)
    assert g.seek(bridge, 1000)
    active = g.read(syms["effect_ticks"],1)[0]
    assert active == 84
    stop = syms["audio_stop"]
    pc5 = stop+g.read(stop,24).index(bytes.fromhex("32e3ff"))
    assert g.seek(pc5, 1000) and g.regs()["af"] >> 8 == 10
    assert g.seek(0x7A40, 1000) and g.read(syms["effect_ticks"],1) == b"\0"
    before = g.call("cpu_state")["cpu_ticks"]
    assert g.seek(finish, 25000)
    elapsed = g.call("cpu_state")["cpu_ticks"]-before
    assert elapsed > 65536*16
    assert g.seek(FRAME, 1000)
    g.write(start, original)
    rows = [measure_frame(g, i, True, syms) for i in range(4)]
    assert all(101000 < row["period"] < 105000 for row in rows)
    g.result["music_handoff"] = dict(active_before=active, active_at_music=0, pc5_command=10,
                                    music_ticks=elapsed, periods=[row["period"] for row in rows])


def check_clicks(g, pit):
    syms = start_game(g, pit)
    g.points(FRAME)
    assert g.advance(2000) == FRAME
    if "zx_noise" in syms:
        return check_ear_effects(g)
    if pit:
        return check_pit_effects(g, syms)
    start = 0x8500
    idle = start+11
    saved = g.read(start,14)
    play_effect = 0x1E2F
    jump = b"\xc2"+(start+2).to_bytes(2,"little")
    ret = b"\xc3"+idle.to_bytes(2,"little")
    cases = (("shot",60,1), ("hit",20,20), ("turret",30,10))
    widths = {}
    for name, parameter, repeats in cases:
        stub = bytes((0x0E,repeats,0x06,parameter,0xCD))+play_effect.to_bytes(2,"little")+b"\x0d"+jump+ret
        g.write(start,stub)
        initial = g.read(0x7A17,1)[0]
        g.points()
        g.call("regs_set", pc=idle)
        g.speed(1)
        g.call("mx_audio", action="start")
        g.advance(4)
        g.call("regs_set", pc=start)
        g.advance(60)
        pcm, rate = audio_end(g,name)
        samples = struct.unpack(f"<{len(pcm)//2}h",pcm)
        baseline = samples[10]
        changed = [i for i,v in enumerate(samples) if abs(v-baseline)>4000]
        assert changed and min(changed)>100
        width = (max(changed)-min(changed)+1)*1000/rate
        widths[name] = dict(pcm_ms=width)
        half = (parameter+1)//2
        steps = (half+half//2)*repeats
        value = initial
        pulses = 0
        for _ in range(steps):
            value = ((value<<1)&255) ^ (7 if value&128 else 0)
            pulses += value&1
        assert g.read(0x7A17,1)[0] == value
        widths[name].update(steps=steps, pulses=pulses, seed=initial)
    g.write(start,saved)
    g.call("regs_set", pc=FRAME)
    g.result["click_widths"] = widths


def check_ear_effects(g):
    start, idle = 0x8500,0x8520
    original_regs = g.regs()
    jump = b"\xc3"+idle.to_bytes(2,"little")
    saved = g.read(start,40)
    g.write(idle,jump)
    cases = (("shot",0x485f,60,24),("hit",0x497b,20,60),("turret",0x43a6,30,60),
             ("ammo",0x55cc,1,300),("grenades",0x561f,1,300),("score",0x3e8c,40,16),
             ("menu",0x76f4,200,160),("object",0x4046,18,12))
    for name,site,parameter,duration in cases:
        instruction = g.read(site,3)
        assert instruction[0] in (0xc3,0xcd)
        g.write(start,bytes((6,parameter,0xcd))+instruction[1:]+jump)
        g.points()
        g.call("regs_set",pc=idle)
        g.speed(1)
        g.call("mx_audio",action="start")
        g.advance(3)
        g.call("regs_set",pc=start)
        assert g.advance(duration) == idle,name
        pcm,rate=audio_end(g,name)
        samples=struct.unpack(f"<{len(pcm)//2}h",pcm)
        signals=[abs(v-samples[30])>4000 for v in samples]
        on=[i for i,v in enumerate(signals) if v]
        assert on,name
        g.result.setdefault("ear",{})[name]=dict(duration_ms=1000*(on[-1]-on[0]+1)/rate,
                pulses=sum(a and not b for a,b in zip(signals[1:],signals)))
    syms=symbols(ROOT/"bin","Exolon-mxos2-optimized")
    for name,symbol in (("shot","ZX_SHOT_CODE"),("hit","ZX_HIT_CODE"),("turret","ZX_GUN_CODE"),("score","ZX_SCORE_CODE"),("menu","ear_b40"),("object",None)):
        pc=syms[symbol] if symbol else 0x8b00
        code=g.read(pc,2000)
        tick=0
        edges=[]
        pos=0
        level=0
        while code[pos]!=0xc9:
            op=code[pos]
            if op in (0x70,0x71):
                tick+=7
                if op&1 != level:
                    level=op&1
                    edges.append(tick)
            elif op==0:
                tick+=4
            elif op==0xcd:
                addr=int.from_bytes(code[pos+1:pos+3],"little")
                steps=syms["zx_delay_end"]-addr
                assert 0<=steps<=240
                tick+=27+4*steps
                pos+=2
            else:
                raise AssertionError((name,hex(pc+pos),hex(op)))
            pos+=1
        g.result["ear"][name]["pc5_ticks"]=edges
    tick = 0
    edges = [tick]
    for delay in g.read(syms["ear_box"],799):
        tick += 66 + 15*delay
        edges.append(tick)
    for name in ("ammo","grenades"):
        g.result["ear"][name]["pc5_ticks"] = edges
    # Пройти все 80 штатных начислений с обновлением цифр и шумом B=60.
    before = int(g.read(0x3e2c,6))
    addend = int(g.read(0x3e45,6))
    g.points(0x6b64)
    g.speed(1)
    g.call("mx_audio",action="start")
    g.call("regs_set",pc=0x6b4e,sp=0x8700)
    assert g.advance(4000) == 0x6b64
    pcm,rate = audio_end(g,"bonus-batch")
    after = int(g.read(0x3e2c,6))
    assert after == (before+80*addend)%1000000
    g.result["bonus_batch"] = dict(before=before,after=after,addend=addend,count=80,duration_ms=len(pcm)*500/rate)
    g.write(start,saved)
    g.call("regs_set",pc=FRAME,sp=original_regs["sp"])


def check_pit_effects(g, syms):
    # Временная площадка с обычным стеком. После каждого вызова процессор
    # обслуживает тот же автомат, что и игра между обработчиками объектов.
    start, idle, quiet = 0x8500, 0x8520, 0x8528
    saved = g.read(start, 48)
    scratch_sp = 0x8600
    saved_stack = g.read(scratch_sp-128,128)
    original_regs = g.regs()
    def call(addr):
        return b"\xcd"+addr.to_bytes(2,"little")
    def jump(addr):
        return b"\xc3"+addr.to_bytes(2,"little")
    g.write(idle, call(syms["audio_poll"])+jump(idle))
    g.write(quiet, call(syms["audio_stop"])+jump(idle))
    probes = g.result["effects"] = {}
    def capture(name, code, duration=25):
        g.points()
        g.write(start, code+jump(idle))
        g.call("regs_set", pc=quiet, sp=scratch_sp)
        g.speed(1)
        g.advance(2)
        g.call("mx_audio", action="start")
        g.advance(2)
        g.call("regs_set", pc=start, sp=scratch_sp)
        g.advance(duration)
        pcm, rate = audio_end(g, name)
        samples = struct.unpack(f"<{len(pcm)//2}h",pcm)
        low = [s < samples[20]-4000 for s in samples]
        ranges = []
        i = 0
        for level, group in groupby(low):
            n = sum(1 for _ in group)
            if level:
                ranges.append((i,n))
            i += n
        assert ranges and ranges[0][0] > rate*0.001, name
        row = probes[name] = dict(pulses=len(ranges), duration_ms=round(
            1000*(sum(ranges[-1])-ranges[0][0])/rate,3))
        return row, low, ranges, rate

    for name, site, parameter in (("shot",0x485F,60), ("hit",0x497B,20), ("turret",0x43A6,30),
                                  ("object",0x4046,24), ("menu",0x76F4,200)):
        limits = {"shot":(8,12), "hit":(32,38), "turret":(32,38), "object":(0,4), "menu":(116,123)}
        lo, hi = limits[name]
        row, _, pulses, _ = capture(name,bytes((6,parameter))+g.read(site,3),hi+8)
        assert 1 < len(pulses) and lo < row["duration_ms"] < hi, (name,row)
    for name, site in (("ammo",0x55CC), ("rockets",0x561F), ("bonus",0x6B5A), ("score",0x3E8C)):
        instruction = g.read(site,3)
        pickup = name in ("ammo","rockets")
        target = syms["audio_pickup" if pickup else "audio_score"]
        assert int.from_bytes(instruction[1:],"little") == target
        argument = g.read(site-2,2)
        if pickup:
            assert argument == b"\x06\x01"
        row, _, pulses, _ = capture(name,argument+call(target),255 if pickup else 24)
        if pickup:
            assert 214 <= row["duration_ms"] <= 224 and 380 <= len(pulses) <= 420, (name,row)
        else:
            lo, hi = (8,12) if name == "bonus" else (3,5)
            assert len(pulses) > 1 and lo < row["duration_ms"] < hi, (name,row)

    # Пуля и шар №7 в одной точке. Штатный 49C4h сам обнаруживает попадание,
    # убирает оба объекта, создаёт облачко и прибавляет 50 очков.
    ball, bullet = 0x05B1, 0x48D9
    old_ball, old_bullet = g.read(ball,6), g.read(bullet,4)
    score = int(g.read(0x3E2C,6))
    g.write(ball,bytes.fromhex("3850010000ff"))
    g.write(bullet,bytes.fromhex("385001ff"))
    row, _, pulses, _ = capture("ball-pop",call(0x49C4),40)
    assert g.read(ball+2,1) == g.read(bullet+2,1) == b"\0"
    assert bytes.fromhex("38500a") in g.read(0x25E6,28)
    assert int(g.read(0x3E2C,6)) == score+50
    assert pulses and 0.3 < row["duration_ms"] < 5, row
    g.write(ball,old_ball)
    g.write(bullet,old_bullet)

    duties = []
    for phase in (32,24,16,8):
        row, low, pulses, rate = capture(f"rocket-{phase}",bytes((0x3E,phase))+call(syms["audio_flight"]),80)
        # Последние импульсы уже не зависят от фазы запуска записи.
        lo,hi = rate//100, len(low)-rate//100
        duty = sum(low[lo:hi])/(hi-lo)
        edges = [p/rate for p,_ in pulses if lo<=p<hi]
        frequency = max(range(550,801), key=lambda hz: abs(sum(
            cmath.exp(2j*cmath.pi*hz*t) for t in edges)))
        row.update(duty=round(duty,4), frequency_hz=frequency)
        assert 0.005 < duty < 0.045 and 650 <= frequency <= 710, row
        duties.append(duty)
    assert duties == sorted(duties, reverse=True), duties

    # Исполнить все 80 итераций штатной прибавки, включая перерисовку цифр.
    g.points(0x6B64)
    before = int(g.read(0x3E2C,6))
    addend = int(g.read(0x3E45,6))
    g.speed(1)
    g.call("mx_audio", action="start")
    g.call("regs_set", pc=0x6B4E, sp=scratch_sp)
    assert g.advance(4000) == 0x6B64
    pcm, rate = audio_end(g,"bonus-batch")
    after = int(g.read(0x3E2C,6))
    assert after == (before+80*addend)%1000000
    g.result["bonus_batch"] = dict(before=before, after=after, addend=addend, count=80,
                                   duration_ms=round(len(pcm)*500/rate,1))
    g.write(start,saved)
    g.write(scratch_sp-128,saved_stack)
    g.call("regs_set", **{r:original_regs[r] for r in ("pc","sp","af","bc","de","hl")})
    # Штатный обработчик 557Ah подбирает ящик у стартующего героя.
    g.write(0x5627,bytes((4,16)))
    g.write(0x3ED1,b"\x32")
    assert g.seek(0x55CC,2000)
    assert g.read(0x3ED1,1) == b"\x63" and g.read(0x5627,1) == b"\xff"
    g.speed(1)
    g.call("mx_audio", action="start")
    assert g.seek(0x55CF,500)
    assert g.seek(syms["audio_stop"],500) and g.read(syms["effect_mode"],1) == b"\x80"
    pcm, rate = audio_end(g,"ammo-in-game")
    samples = struct.unpack(f"<{len(pcm)//2}h",pcm)
    midpoint = (min(samples)+max(samples))/2
    periods = sum(a < midpoint <= b for a,b in zip(samples,samples[1:]))
    elapsed = len(samples)*1000/rate
    g.result["pickup_in_game"] = dict(duration_ms=round(elapsed,3),periods=periods,ammo=99)
    assert 212 < elapsed < 227 and 320 < periods < 450, (elapsed, periods)



def play(g, pit, *, raster_reference=None, capture=True, frames=100):
    syms = start_game(g, pit)
    initial_xy = g.read(0x2090,2).hex()
    queue_syms = syms if (pit or g.profile == "NATIVE") else {}
    if raster_reference:
        # Очередь ведёт сценарий. Координаты и цвета передаются авторскому
        # конструктору, вывод берётся из исходной программы.
        assert g.read(0x1df9,3) == bytes.fromhex("c31f06")
        g.write(0x3c57,b"\xc9")
        g.write(0x4ac7,bytes(3))
        g.result["raster_reference"] = raster_reference
    if raster_reference == "transparent":
        # Цвет прозрачного байта сохраняется как в нативном выводе.
        stub = 0x8500
        g.write(stub,bytes.fromhex("1ab7c8ae77c9"))
        for pc in range(0x74C9,0x74F1,5):
            assert g.read(pc,3) == bytes.fromhex("1aae77")
            g.write(pc,b"\xcd"+stub.to_bytes(2,"little"))
    # Штатный счётчик защиты героя после появления. Правка только для этой пробы.
    g.result["protection"] = dict(address=0x4161, before=g.read(0x4161, 1)[0], after=255)
    g.write(0x4161, b"\xff")
    rows = g.result["timings"] = []
    queue = [] if raster_reference else None
    if queue_syms:
        read = g.read(syms["explosion_read"],1)[0]
    for i in range(frames):
        if i in (0, 48, 77):
            g.call("kbd_reset")
            if i != 77:
                g.call("kbd_send", keys=["right"] if i == 0 else ["down","space"], action="press")
        if capture and not raster_reference and i in (48, 62, 77):
            g.speed(1)
            g.call("mx_audio", action="start")
        row = measure_frame(g, i, pit, queue_syms,queue,detail=capture)
        if raster_reference:
            for field in ("start","end","period","wait"):
                del row[field]
        if queue_syms:
            new_read = g.read(syms["explosion_read"],1)[0]
            row["emitted"] = (new_read-read) % syms["EXPLOSION_CAPACITY"]
            row["pending"] = g.read(syms["explosion_pending"],1)[0]
            assert row["emitted"] <= 6
            read = new_read
        rows.append(row)
        if capture and not raster_reference and i in (50, 75, 83):
            audio_end(g, {50:"shot", 75:"rocket", 83:"blast"}[i])
        if i in FRAME_SHOTS and capture:
            g.frame(f"frame-{i:02}")
    g.result["xy"] = [initial_xy, rows[4]["xy"]]
    assert g.result["xy"] == ["1070","1570"]
    assert rows[47]["xy"] == "4070" and rows[62]["rockets"] == 9
    assert rows[76]["turret"].startswith("13") and rows[77]["turret"].startswith("80")
    assert max(r["particles"] for r in rows) > 8
    burst = rows[77:81]
    if queue_syms:
        emitted = [r["emitted"] for r in burst]
        pending = [r["pending"] for r in burst]
        assert emitted == [2,6,6,4], emitted
        assert pending == [16,10,4,0], pending
        g.result["explosion_burst"] = dict(impact_frame=77, emitted=emitted, pending=pending)
    if queue_syms or raster_reference:
        assert [r["particles"] for r in burst] == [2,8,14,18]


def play_from_start(g, pit):
    start_game(g, pit)
    xy = g.read(0x2090,2)
    assert xy == b"\x10\x70"
    assert g.read(0x578F,1) == b"\x13"
    count = g.read(0x3EDD,1)
    lives = g.read(0x3EF1,1)
    launch = None
    g.points(FRAME)
    g.call("kbd_send", keys=["space"], action="press")
    try:
        for frame in range(100):
            assert g.advance(2000) == FRAME
            if launch is None and g.read(0x3EDD,1) != count:
                launch = frame
                g.speed(1)
                g.call("mx_audio", action="start")
            if g.read(0x578F,1) == b"\x80":
                assert launch is not None
                assert g.read(0x2090,2) == xy and g.read(0x3EF1,1) == lives
                g.result["start_shot"] = dict(xy=list(xy), launch=launch, impact=frame, lives=lives[0])
                audio_end(g,"flight-from-start")
                g.frame("start-shot-impact")
                return
    finally:
        g.call("kbd_reset")
    raise RuntimeError("Пушка не разрушена за 100 кадров удержания пробела со старта")


def check_overlap(g, pit):
    """Две прорисовки штатного шара №7 поверх известного двухцветного фона."""
    start_game(g, pit)
    from PIL import Image, ImageChops
    start, hold = 0x8500, 0x85C0
    saved = g.read(start,0xC3)
    jump = bytes.fromhex("c3c085")
    g.write(hold,jump)
    def run(code):
        g.write(start,code+jump)
        g.call("regs_set",pc=start,sp=0x8600)
        assert g.seek(hold,500)
        g.points()
        g.advance(50)
    cols = (0xA860,0xA960)
    def capture(name):
        g.frame(name)
        with Image.open(g.out/(name+".png")) as image:
            return image.convert("RGB")
    ball = bytes.fromhex("1140403e07cda901")
    for tile in (0,0x30):
        init = bytearray((0x3e,0x30,0x32,0xf8,0xff,0x3e,0x55))
        for col in cols:
            for y in range(8):
                init.extend(bytes((0x32,y+(col&255),col>>8)))
            g.write((col&0xff00)+8,bytes([tile]))
        g.write(0x01a5,b"\xc0")
        run(init)
        label = "object" if tile == 0 else "tile"
        before = capture(label+"-before")
        run(ball)
        drawn = capture(label+"-drawn")
        mask = g.read(0x01FF+7*64,16)
        assert b"".join(g.read(p,8) for p in cols) == bytes(0x55^v for v in mask)
        run(ball)
        after = capture(label+"-erased")
        assert all(g.read(p,8) == bytes([0x55])*8 for p in cols)
        diff = ImageChops.difference(before, after)
        adjacent = diff.crop((200,96,208,104))
        changed_neighbor = sum(n for n,color in adjacent.getcolors() if color != (0,0,0))
        native = g.profile == "NATIVE"
        assert changed_neighbor == (0 if native or tile else 32), (label, changed_neighbor)
        g.result.setdefault("overlap",{})[label] = dict(
            changed_neighbor=changed_neighbor,
            restored_bits=128, different_pixels=sum(n for n,color in diff.getcolors(diff.width*diff.height) if color != (0,0,0)),
            diff_box=diff.getbbox(), sprite_box=ImageChops.difference(before,drawn).getbbox())
    g.write(start,saved)
    g.call("regs_set",pc=FRAME)


def trial(slot, out, system, packed, name, marker, pit, hashes, action):
    out.mkdir()
    image = decode(packed, "exe")
    result = dict(media=hashes, payload_sha256=sha(image.data), container_sha256=sha(packed))
    native = name.endswith("/EXMXOS2.EXE")
    g = Guest(slot, out, ROOT/"bin", "NATIVE" if native else "MX", system, result)
    try:
        assert result["cpu"]["frequency_hz"] == 2000000
        assert g.shell(reset=True)
        if native:
            g.line("H:/"+name, "command")
            g.points(0)
            g.tap("enter")
        else:
            g.line("run H:/"+name+" -mx", "command")
            g.points(g.run_syms["start"])
            g.tap("enter")
            prefix = (ROOT/"bin/RUN.i80").read_bytes()[:32]
            start = g.run_syms["start"]
            def in_run():
                return g.read(g.k["bankPage"],1) == b"\0" and g.read(start,32) == prefix
            if g.regs()["pc"] != start or not in_run():
                assert g.loader_stop({start:in_run}, 12000) == start
            g.snapshot_mx_vectors()
        g.points(0)
        def loaded():
            return g.read(0, len(image.data)) == image.data
        if g.regs()["pc"] != 0 or not loaded():
            assert g.loader_stop({0:loaded}, 12000) == 0
        if native:
            g.snapshot_mx_vectors()
        result["entry"] = True
        action(g, pit)
        if native:
            g.call("kbd_send", keys=["1","2"], action="press")
            try:
                assert g.seek(symbols(ROOT/"bin","Exolon-mxos2-optimized")["native_reboot"])
            finally:
                g.call("kbd_reset")
        g.recovery(marker, check_path="H:/"+CONTROL)
        assert result["control_file"] and all(not row["differences"]
            for spans in result["integrity"].values() for row in spans)
    finally:
        (out/"result.json").write_text(json.dumps(result, ensure_ascii=False, indent=2)+"\n", encoding="utf-8")
    return result


def compare_raster(reference, game, *, before_burst=False):
    rows = zip(reference["timings"], game["timings"], strict=True)
    for a,b in rows:
        if before_burst and a["frame"] >= 77:
            break
        for field in ("xy","rocket","turret","ammo","rockets","lives","particles","vram"):
            if a[field] != b[field]:
                raise AssertionError(f"Кадр {a['frame']}, {field}: {a[field]} / {b[field]}")
    for frame in FRAME_SHOTS:
        if before_burst and frame >= 77:
            break
        name = f"frame-{frame:02}"
        assert reference["frames"][name]["rgb_sha256"] == game["frames"][name]["rgb_sha256"], name


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("-hidden","--hidden", action="store_true", help="Запустить Qt без экранного окна")
    scene = parser.add_mutually_exclusive_group()
    scene.add_argument("--music-only", action="store_true")
    scene.add_argument("--clicks-only", action="store_true", help="Записать шум, хлопок шара, подбор, счёт и четыре ступени ШИМ")
    scene.add_argument("--overlap", action="store_true", help="Проверить XOR и цвет на пересечении шара с фоном")
    scene.add_argument("--from-start", action="store_true", help="Проверить попадание со стартовой позиции без правок RAM")
    parser.add_argument("--cached", action="store_true", help="Сравнить MX с ВИ53 и нативную MXOS2 с кэшем и бипером Spectrum 48K")
    args = parser.parse_args()
    out = args.out.resolve()
    out.mkdir(parents=True, exist_ok=False)
    disk = DISK.read_bytes()
    files = {k.upper():v for k,v in read_tree(disk)[0].items()}
    mx, reference = "EXOLON/EXMXPIT.EXE", "EXOLON/EXMXREF.EXE"
    packed, original = files[mx], files[reference]
    assert decode(original,"exe").data == (FAMILY/"originals/exolonmx.i80.bin").read_bytes()
    assert decode(packed,"exe").data == (FAMILY/"builds/Exolon-mx-optimized.exe").read_bytes()[32:]
    marker = files[CONTROL]
    floppy = ROOT/"images/A-Floppy-720k-Programs.img"
    hashes = dict(H=sha(disk), C=sha(SYSTEM.read_bytes()), A=sha(floppy.read_bytes()))
    system = {k.upper():v for k,v in read_tree(SYSTEM.read_bytes())[0].items()}
    worker = WorkerMachine(8, None, out/"slots", hidden=args.hidden)
    try:
        with tempfile.TemporaryDirectory() as temp:
            seed = Path(temp)/"H.bin"
            seed.write_bytes(disk)
            results = {}
            variants = [("pit",True,mx,packed)]
            if args.cached:
                name = "EXOLON/EXMXOS2.EXE"
                variants.append(("cached",False,name,files[name]))
            elif not args.music_only:
                variants.insert(0, ("reference",False,reference,original))
            action = play_from_start if args.from_start else play
            if args.music_only:
                action = check_music
            if args.overlap:
                action = check_overlap
            if args.clicks_only:
                action = check_clicks
            for label, pit, file, data in variants:
                slot = worker.start(disk=seed, system=SYSTEM, floppy=floppy)
                results[label] = trial(slot, out/label, system, data, file, marker, pit, hashes, action)
            if action is play:
                modes = [("queued-reference","original")]
                if args.cached:
                    modes.append(("transparent-mx","transparent"))
                for label, mode in modes:
                    slot = worker.start(disk=seed, system=SYSTEM, floppy=floppy)
                    results[label] = trial(slot, out/label, system, original, reference, marker, False, hashes,
                                           lambda g,pit: play(g,pit,raster_reference=mode))
    finally:
        worker.close()
    if args.music_only or args.clicks_only or args.overlap:
        return
    if args.from_start:
        other = results["cached" if args.cached else "reference"]
        assert other["start_shot"] == results["pit"]["start_shot"]
        return
    if "reference" in results:
        compare_raster(results["reference"], results["pit"], before_burst=True)
    compare_raster(results["queued-reference"], results["pit"])
    if args.cached:
        compare_raster(results["transparent-mx"], results["cached"])


if __name__ == "__main__":
    main()
