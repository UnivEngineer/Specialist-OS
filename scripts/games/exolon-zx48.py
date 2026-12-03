"""Снять дорожки EAR из оригинального Exolon.tap.zip с помощью SkoolKit 10.2."""
import argparse
import json
from hashlib import sha256
from pathlib import Path
from zipfile import ZipFile

from skoolkit.cmiosimulator import CMIOSimulator


class Ear:
    def __init__(self):
        self.edges = []

    def write_port(self, regs, port, value, offset):
        if port & 255 == 254 and (value >> 4 & 1) != (len(self.edges) & 1):
            self.edges.append(regs[25] + offset)


def capture(game, start, stop, count):
    mem = bytearray(65536)
    mem[0x6D60:] = game
    mem[0x6E16] = 0
    mem[0xFDF0:0xFDF2] = bytes.fromhex("fffe")
    sim = CMIOSimulator(mem, {"SP":0xFDF0, "B":count})
    ear = Ear()
    sim.set_tracer(ear)
    sim.run(start, stop)
    return [round(x*4/7) for x in ear.edges], round(sim.registers[25]*4/7)


def edge_program(edges, end):
    """Скомпилировать интервалы EAR с переносом ошибки округления (такты MX)."""
    data = bytearray()
    elapsed = 0
    size = 3
    for target in edges+[end]:
        remaining = target-elapsed-7   # MOV M,B либо MOV M,C
        size += 1
        while remaining >= 987:
            data.append(248)           # 17 CALL + 240 NOP + 10 RET
            elapsed += 987
            remaining -= 987
            size += 3
        if remaining < 26:
            n = max(0,round(remaining/4))
            data.append(n)
            elapsed += 7+4*n
            size += n
        else:
            n = max(0,round((remaining-27)/4))
            data.append(7+n)
            elapsed += 7+27+4*n
            size += 3
    assert size < 2000
    return data+b"\xff",size


def verify_edges(guest, name, original, tolerance):
    """Сравнить фронты относительно первого переключения обоих выходов."""
    if guest is None:
        return
    actual = guest[name]["pc5_ticks"]
    assert len(actual) == len(original), (name,len(actual),len(original))
    delta = max(abs((a-actual[0])-(b-original[0])) for a,b in zip(actual,original))
    assert delta <= tolerance, (name,delta,tolerance)
    print(f"{name:9} {len(actual):3} фронтов, расхождение до {delta/2:g} мкс")


def verify_music(game, notes):
    for note in notes:
        mem = bytearray(65536)
        mem[0x6d60:] = game
        mem[0xfdf0:0xfdf2] = bytes.fromhex("fffe")
        regs = {"SP":0xfdf0,"A":note["duration"],"D":mem[0x8062+note["left"]],"E":mem[0x8062+note["right"]]}
        sim = CMIOSimulator(mem, regs)
        sim.run(0x803d if note["left"] else 0x8004,0xfeff)
        zx = sim.registers[25] / 3500
        mx = note["mx_ticks"] / 2000
        print(f'{note["name"]:9} ZX {zx:.3f} мс, MX {mx:.3f} мс, {(mx/zx-1)*100:+.2f}%')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("tape",type=Path)
    parser.add_argument("output",type=Path)
    parser.add_argument("--guest", type=Path, help="result.json нативного прогона --cached --clicks-only")
    parser.add_argument("--music", type=Path, help="result.json нативного прогона --cached --music-only")
    args = parser.parse_args()
    guest = json.loads(args.guest.read_bytes())["ear"] if args.guest else None
    with ZipFile(args.tape) as archive:
        tape = archive.read("EXOLON.TAP")
    pos = 0
    while pos < len(tape):
        size = int.from_bytes(tape[pos:pos+2],"little")
        game = tape[pos+3:pos+1+size]
        pos += size+2
    assert sha256(game).hexdigest() == "3893b0841a5359c70b1826f99ae4b20c14ed39e8981816adeaa2e6a5e25e9381"
    if args.music:
        verify_music(game,json.loads(args.music.read_bytes())["music_notes"])
    lines = ["; Получено exolon-zx48.py из EAR оригинального TAP при FlagZX128=0."]
    cases = [(f"b{b}",0x7C26,0xFEFF,b) for b in (*range(1,33),40,60,200)]
    cases += [("hit",0x844E,0x8457,20), ("gun",0x9096,0x909F,10)]
    track_sizes = {}
    encoded_sizes = {}
    for name,start,stop,count in cases:
        edges,end = capture(game,start,stop,count)
        names = {"b18":"object","b40":"score","b60":"shot","b200":"menu","hit":"hit","gun":"turret"}
        if name in names:
            verify_edges(guest,names[name],edges,4)
        data,size = edge_program(edges,end)
        track_sizes[name],encoded_sizes[name] = size,len(data)
        lines.append(f"ear_{name}:")
        for i in range(0,len(data),16):
            lines.append("    db "+",".join(f"0{x:02X}h" for x in data[i:i+16]))
    edges,end = capture(game,0x9996,0x999B,5)
    assert len(edges)==800
    for box in ("ammo","grenades"):
        verify_edges(guest,box,edges,8)
    # Задержки между соседними командами PC5. Погрешность округления переносится.
    # 15 тактов DEC B / JP NZ, 66 остальных такта между записями (см. zx_box).
    data = bytearray()
    tick = edges[0]
    for target in edges[1:]+[end]:
        n = max(1,round((target-tick-66)/15))
        data.append(n)
        tick += 66+15*n
    footprint = sum(encoded_sizes[n] for n in ("b40","b60","b200","hit","gun"))
    assert track_sizes["hit"] <= 0x1330-0xc29 and track_sizes["b60"] <= 0x1420-0x1330
    assert track_sizes["b40"] <= 0x1529-0x1420 and track_sizes["gun"] <= 45*32
    assert encoded_sizes["b200"] <= 512 and max(track_sizes[f"b{i}"] for i in range(1,33)) <= 512
    if track_sizes["b200"] > footprint:
        lines.append(f"    ds {track_sizes['b200']-footprint}")
    lines.append("ear_box:")
    for i in range(0,len(data),16):
        lines.append("    db "+",".join(str(x) for x in data[i:i+16]))
    args.output.write_text("\n".join(lines)+"\n","utf8")


if __name__ == "__main__":
    main()
