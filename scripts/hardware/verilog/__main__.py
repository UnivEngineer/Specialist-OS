"""Генерация и функциональная проверка схем DipTrace в Icarus Verilog."""

import argparse
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
from xml.etree.ElementTree import ParseError

from scripts.hardware.diptrace.binary import check_dch
from scripts.hardware.diptrace.design import Design
from .generator import netlist
from .issues import cases

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2] / "hardware" / "boards"
# Каждая строка задаёт стенд и параметры сборки для одной схемы.
BOARDS = {
    "cpu-buffer-74245": ("cpu",),
    "cpu-buffer-BA86":  ("cpu", "BA86"),
    "cpu-buffer-BK28":  ("cpu", "BK28"),
    "crossboard":       ("crossboard",),
    "flash-disk":       ("flash",),
    "floppy":           ("floppy",),
    "mapper":           ("mapper",),
    "ram-module":       ("ram",),
    "ram-slots-rev0":   ("slots", "REV0"),
    "ram-slots-rev2":   ("slots",),
    "scart-rev0":       ("scart",),
    "sd":               ("sd",),
    "sd_pvv":           ("sd", "PVV"),
    "sd_v2":            ("sd",),
    "sd_v3":            ("sd",),
    "sd_v4":            ("sd", "DUAL_AP6"),
    "sd_v5":            ("sd", "IR34"),
    "sd_v6":            ("sd", "IR34", "C3_DIV8"),
    "sd_v7":            ("sd", "IR34", "C3_DIV8"),
    "sd_holder":        ("sd_holder",),
    "specialist-m":     ("specialist",),
}


def run(path, folder, args):
    variant = path.stem
    bench, *defines = BOARDS[variant]
    design = Design(path.with_suffix(".dchxml"))
    check = check_dch(path, design, topology=True)
    for warning in check["warnings"]:
        print(f"  WARN {variant}: {warning}")
    if check["problems"] or check["matched"] != check["total"]:
        raise ValueError(f"DCH/XML {check['matched']}/{check['total']}: {str(check['problems'])[:400]}")
    total = 0
    # У v6 без J1 обе конфигурации питаются от C3, с частотами 2 и 2,5 МГц.
    two_clocks = bench == "sd" and ("J1" in design.names or "C3_DIV8" in defines)
    for motherboard in ([False, True] if two_clocks else [False]):
        label = variant + ("_c3" if motherboard else "")
        model, boundaries = netlist(design, bench, motherboard)
        print(f"{label} DCH={check['sha256'][:8]} pins={check['matched']} "
              f"boundary={','.join(boundaries) or '-'}", flush=True)
        simulate(model, label, bench, defines, folder, args, motherboard)
        total += 1
    if args.issues:
        for issue, modified, symptom in cases(variant, design):
            print(f"{issue} {variant}", flush=True)
            try:
                model, _ = netlist(modified, bench)
            except ValueError as exc:
                if issue != "SD-XP2" or str(exc) != symptom:
                    raise
                print(f"  До симуляции: {exc}")
            else:
                if issue == "SD-XP2":
                    raise ValueError("Генератор пропустил обрыв питания")
                simulate(model, f"{variant}_{issue}", bench, defines, folder, args,
                         issue=issue, symptom=symptom)
            print(f"  Воспроизведено {issue}")
    return total


def simulate(model, label, bench, defines, folder, args, motherboard=False, issue=None, symptom=None):
    source = folder / f"{label}.v"
    source.write_text(model, encoding="utf-8")
    if args.generate:
        return
    top = "test" if bench == "sd" else "board"
    image = folder / f"{label}.vvp"
    cmd = ["iverilog", "-g2012", "-s", top, "-o", image, "-I", HERE, "-DTESTBENCH"]
    if base := os.environ.get("IVERILOG_BASE"):
        cmd += ["-B", base]
    if motherboard:
        cmd.append("-DMOTHERBOARD")
    cmd.extend("-D" + key for key in defines)
    cmd.extend([HERE / "ttl.v", HERE / "memory.v", source])
    if bench == "sd":
        cmd.append(HERE / "sd.sv")
    subprocess.run(cmd, check=True, timeout=60)
    flags = [f"+trace={folder / label}.vcd"] if args.trace else []
    if args.issues and not issue:
        flags.append("+issues")
    if issue == "SD-D7":
        flags.append("+sweep")
    proc = subprocess.run(["vvp", image, *flags], stdout=subprocess.PIPE, timeout=60)
    output = proc.stdout.decode("utf-8", errors="replace")
    lines = output.splitlines()
    expected = issue and proc.returncode == 1 and any(
        line.startswith("FATAL:") and line.endswith(symptom) for line in lines
    )
    for line in lines:
        if expected and line.lstrip().startswith(("FATAL:", "Time:")):
            continue
        if "$finish called" not in line:
            print("  " + line)
    if expected:
        print(f"  Стенд обнаружил ошибку: {symptom}")
        return
    if issue:
        raise ValueError(f"{issue}: не подтверждено «{symptom}»")
    proc.check_returncode()
    if not any(line.startswith("PASS") for line in lines):
        raise ValueError("Симулятор не подтвердил завершение стенда")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--board", choices=BOARDS, action="append", help="Можно повторять")
    output = parser.add_mutually_exclusive_group()
    output.add_argument("--trace", type=Path, help="Сохранить модели, VVP и VCD")
    output.add_argument("--generate", type=Path, help="Только создать модели, без симулятора")
    parser.add_argument("--issues", action="store_true", help="Проверить случаи rev0 и ошибки проектирования SD")
    args = parser.parse_args()
    if args.issues and args.generate:
        parser.error("--issues требует запуска симулятора")
    if not args.generate and not all(map(shutil.which, ("iverilog", "vvp"))):
        parser.error("Нужны iverilog и vvp. См. scripts/hardware/verilog/README.md")
    paths = {}
    for path in ROOT.rglob("*.dch"):
        if path.stem in paths:
            parser.error(f"Неоднозначное имя схемы {path.stem}")
        paths[path.stem] = path
    if not args.board and (diff := paths.keys() ^ BOARDS.keys()):
        parser.error(f"Список схем расходится с перечнем стендов: {sorted(diff)}")
    failed = []
    total = 0
    with tempfile.TemporaryDirectory() as tmp:
        folder = args.trace or args.generate or Path(tmp)
        folder.mkdir(parents=True, exist_ok=True)
        for variant in args.board or BOARDS:
            try:
                total += run(paths[variant], folder, args)
            except (OSError, KeyError, ValueError, ParseError, subprocess.SubprocessError) as exc:
                print(f"FAIL {variant}: {exc}", flush=True)
                failed.append(variant)
    if failed:
        raise SystemExit("Ошибки: " + ", ".join(failed))
    print(f"Схем: {len(args.board or BOARDS)}. " + (f"Моделей: {total}" if args.generate else f"PASS={total}"))


if __name__ == "__main__":
    main()
