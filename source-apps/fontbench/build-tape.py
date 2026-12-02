"""Сборка автономного FontBen для RAMFOS с таймером Специалиста-МХ."""
from pathlib import Path
import subprocess
import sys

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
BIN = ROOT / "bin"
sys.path.insert(0, str(ROOT / "scripts/build"))
sys.path.insert(0, str(ROOT / "scripts/images"))
from build_cache import python_build
from cpu import format_cpu


def build():
    BIN.mkdir(exist_ok=True)
    font = (ROOT / "assets/system-rom/fonts/4x8-KOI8.pf").read_bytes()
    assert len(font) == 2048 and max(font) < 16
    packed = bytes((font[i + row] << 4) | font[i + 8 + row]
                   for i in range(0, len(font), 16) for row in range(8))
    (BIN / "FontBen-tape.4bit").write_bytes(packed)
    subprocess.run([ROOT / "tasm/sjasmplus.exe", '--i8080', f'--inc={ROOT / "bin"}', "-Wno-rdlow", "-DFONT_TAPE",
                    "--raw=../../bin/FontBenRF.i80", "--sym=../../bin/FontBen-tape.sym",
                    "--lst=../../bin/FontBen-tape.lst", "STANDALONE.asm"], cwd=HERE, check=True)
    descriptor = format_cpu(0, monitor="ramfos.mon", fields={"MODE": "RF"})
    (BIN / "FontBenRF.cpu").write_text(descriptor, encoding="ascii")


if __name__ == "__main__":
    inputs = [HERE / name for name in ("STANDALONE.asm", "tape.inc", "ZIDANE.asm",
              "engines/historical-scalar.inc", "engines/paged.inc", "engines/font4.inc",
              "corpus.inc", "corpus.koi8")]
    sys.exit(python_build(__file__, "FontBenTape", build, inputs=inputs + [
        "scripts/images/cpu.py", "sdk/asm/hardware/spec_mx.inc",
        "sdk/asm/lib/timing-counter.inc", "sdk/asm/lib/timing.inc",
        "assets/system-rom/fonts/4x8-KOI8.pf",
        "assets/system-rom/fonts/6x8-KOI8.pf"], outputs=[BIN / name for name in (
        "FontBenRF.i80", "FontBenRF.cpu", "FontBen-tape.sym",
        "FontBen-tape.lst", "FontBen-tape.4bit")]))
