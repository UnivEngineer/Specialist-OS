"""Запуск COPYBEN.COM из NC, проверка измерений и восстановления памяти в Emu80."""
import argparse
import json
from pathlib import Path
import runpy
import sys

ROOT = Path(__file__).resolve().parents[2]
EMU = ROOT / "scripts/emu80"
sys.path.insert(0, str(EMU))
from mcp_pool import lease

nc = runpy.run_path(str(EMU / "check-run-monitor-adapters.py"))


def bank_snapshot(machine, pages, symbols):
    """Снимок источников, назначений, защитных байтов и хвостов всех участников."""
    state = {}
    for bank in range(1, pages + 1):
        machine.write(symbols["IO_PAGE_RAMD"], bytes([bank - 1]))
        start = symbols["BACKUP"] - 1
        end = symbols["EXPECTED"] + symbols["LENGTH"] + 1
        state[bank] = (machine.read(start, end - start), machine.read(0xff00, 192))
    machine.write(symbols["IO_PAGE_RAM"], b"\0")
    return state


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--report", type=Path, default=ROOT / "docs/bench/copyben-system")
    parser.add_argument("--runtime", type=Path, help="шаблон Emu80 для собственного слота")
    args = parser.parse_args()
    args.report.mkdir(parents=True, exist_ok=True)
    s = nc["layout"]("COPYBEN")
    binary = (ROOT / "bin/COPYBEN.i80").read_bytes()
    with lease(disk=nc["DISK"], system=nc["SYSTEM"], template=args.runtime) as slot:
        assert slot.verify_owner() and slot.hwnd
        m = nc["Bench"](slot.url)
        m.call("emu_speed", factor=1)
        nc["enter_command"](m, "H:/BENCH/COPYBEN/COPYBEN.COM", args.report, "copyben")
        m.call("emu_speed", factor=32)
        m.stop_at(s["entry"])
        m.tap("enter")
        nc["stop_and_match"](m, s["entry"], 0, binary[:32])
        m.stop_at(s["byteMode"])
        m.until(s["byteMode"], page=0)
        pages = m.read(s["bios_upper.ramPageCount"], 1)[0]
        window = m.read(s["COPYBEN_READ"], 32)
        main_tail = m.read(0xff00, 192)
        banks = bank_snapshot(m, pages, s)

        historical = {}
        m.stop_at(s["printRow"])
        while True:
            m.until(s["printRow"], 180, page=0)
            descriptor = int.from_bytes(m.read(s["descriptor"], 2), "little")
            label = int.from_bytes(m.read(descriptor + 8, 2), "little")
            name = m.read(label, 10).decode("ascii").strip()
            direction = m.read(s["readDirection"], 1)[0]
            assert direction in (0, 1) and m.read(s["lastOK"], 1) == b"\0", name
            route = ("MAIN-RAMD", "RAMD-MAIN")[direction]
            ticks = int.from_bytes(m.read(s["v_elapsed"], 4), "little")
            pair = historical.setdefault(name, {})
            assert route not in pair and ticks > 0, (name, route, ticks)
            pair[route] = ticks
            if descriptor == s["cpmDesc"] and direction == 1:
                break
            m.call("debug_step", mode="into")
        assert len(historical) == 10 and all(len(pair) == 2 for pair in historical.values())

        rows = []
        m.stop_at(s["systemPrint"])
        for name in ("memcpy MAIN", "memcpy DOS", "memcpy EXEC", "memcpy DATA",
                     "CPM32 ROM-RAMD", "CPM32 MAIN-RAMD", "CPM32 RAMD-MAIN", "CPM32 RAMD-RAMD",
                     "memcpyFar MAIN-RAMD", "memcpyFar RAMD-MAIN", "memcpyFar RAMD-RAMD"):
            m.until(s["systemPrint"], 180, page=0)
            status = m.read(s["engineStatus"], 1)[0]
            ticks = int.from_bytes(m.read(s["v_elapsed"], 4), "little")
            assert status == 0 and ticks > 0, (name, status, ticks)
            rows.append(dict(name=name, ticks=ticks))
            print(name, ticks, flush=True)
            m.call("debug_step", mode="into")

        m.stop_at(s["restored"])
        m.until(s["restored"], page=0)
        assert m.read(s["COPYBEN_READ"], 32) == window
        assert m.read(0xff00, 192) == main_tail
        after = bank_snapshot(m, pages, s)
        for bank in banks:
            assert banks[bank] == after[bank], ("bank", bank)
        errors = ("directOK", "blockOK", "byteOK", "timerError", "ramErrors",
                  "engineErrors", "systemErrors")
        assert all(m.read(s[key], 1) == b"\0" for key in errors)
        assert m.read(s["systemCount"], 1)[0] == len(rows)
        result = {key: int.from_bytes(m.read(s[key], 4), "little")
                  for key in ("directTicks", "blockTicks", "byteTicks")}
        result["engineTicks"] = [int.from_bytes(m.read(s["engineTimings"] + 4*i, 4), "little")
                                 for i in range(12)]
        result["historical"] = historical
        result["system"] = rows
        m.stop_at(s["waitKey"])
        m.until(s["waitKey"], page=0)
        m.screenshot(args.report / "results.png")
        m.call("bp_clear")
        m.call("emu_run_for", ms=500)
        poll = nc["layout"]("NC_CORE")["ncBankInputPoll"]
        m.stop_at(poll)
        m.tap("space")
        core = (ROOT / "bin/NC_CORE.i80").read_bytes()
        nc["stop_and_match"](m, poll, poll, core[poll-0x100:poll-0x100+16])
        m.screenshot(args.report / "returned.png")
        (args.report / "result.json").write_text(json.dumps(result, indent=2) + "\n")
        print(f"PASS: {len(rows)} system timings, {pages} RAM banks restored, returned to NC")


if __name__ == "__main__":
    main()
