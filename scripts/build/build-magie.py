"""Собрать MAGIE для резидентного RAMFOS ABI и управляемого буфера цвета."""
import hashlib
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "scripts/images"))
from executable import Image, encode


def main():
    start = 0x0b50
    original = (ROOT / "assets/games/mx/magie_.i80").read_bytes()
    if hashlib.sha256(original).hexdigest() != "c149fe8d2d0f0fb73fbe835e0b40880e9a17b906beda6986c02f192fe6e453e0":
        raise ValueError("Неизвестная редакция MAGIE")
    out = ROOT / "bin"
    out.mkdir(exist_ok=True)
    raw, sym = out/"magie-color.bin", out/"magie-color.sym"
    subprocess.run([ROOT/"tasm/sjasmplus.exe", "--i8080", f"--raw={raw}", f"--sym={sym}",
                    (ROOT/"source-apps/magie/color.asm").as_posix()], check=True)
    labels = {k:int(v,16) for k,v in re.findall(r"(?m)^(\w+): EQU 0x(\w+)", sym.read_text())}
    body = bytearray(original)
    def patch(address, old, new):
        i = address-start
        if body[i:i+len(old)] != old or len(new) != len(old):
            raise ValueError(f"Неожиданные байты по {address:04X}h")
        body[i:i+len(old)] = new

    for address, old, label in ((0x8929,0x89ec,"colorStart"), (0x892e,0x89fe,"monoStart"),
                                (0x8913,0xf836,"readColor")):
        patch(address, old.to_bytes(2,"little"), labels[label].to_bytes(2,"little"))
    for old,new in (("  (при работе в цветном режиме будет использо-", "  (цветной режим запрашивает у MXOS2 буфер"),
                    ("   ваться буфер в 4-й странице RAM-диска)", "   12 Кбайт; без него доступен монохром)")):
        before = old.encode("koi8-r")
        patch(start+body.index(before), before, new.encode("koi8-r").ljust(len(before)))
    assert start+len(body) == labels["colorStart"]
    body.extend(raw.read_bytes())
    target = ROOT/"assets/games/families/magie/patched/Magie-mxos2.exe"
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_bytes(encode(Image(bytes(body), start, start, mode=5), "exe"))


if __name__ == "__main__":
    main()
