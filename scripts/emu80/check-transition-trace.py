"""Проверка журнала переходов Intel 8080 и аппаратных обращений в Emu80."""

import argparse
import json
from pathlib import Path
from unittest.mock import patch

from mcp_pool import Machine, ROOT, lease


def region(start, end):
    return {"start": start, "end": end}


def attach(machine, pc, code, target, *, flags=0x02, hl=0, stop=True, **trace_options):
    machine.call("bp_clear")
    machine.write(0xFFFC, b"\0")
    machine.write(pc, bytes.fromhex(code))
    machine.write(0x8FF0, b"\x00\xC1")
    machine.call("regs_set", pc=pc, sp=0x8FF0, af=flags, hl=hl)
    machine.call("bp_set", addr=target, type="exec")
    if "game_ranges" not in trace_options:
        trace_options["game_ranges"] = [region(pc, pc + len(bytes.fromhex(code)))]
    start = machine.call("cpu_transition_trace", action="start", profile="test", **trace_options)
    assert start["active"] and not start["events"] and start["entry_sp"] == 0x8FF0, start
    state = machine.call("emu_run_for", ms=3000)
    assert state["registers"]["pc"]["dec"] == target and not state["stoppedByTimer"], state
    return machine.call("cpu_transition_trace", action="stop" if stop else "drain")


def verify(machine):
    machine.call("debug_break")
    cases = [
        ("call", "CD 00 C1", 0xC100, 0x02, 0, "call", None),
        ("jump", "C3 00 C1", 0xC100, 0x02, 0, "jump", None),
        ("conditional-call-taken", "CC 00 C1", 0xC100, 0x42, 0, "call", True),
        ("conditional-call-fallthrough", "CC 00 C1", 0x2003, 0x02, 0, "fallthrough", False),
        ("conditional-jump-taken", "CA 00 C1", 0xC100, 0x42, 0, "jump", True),
        ("conditional-jump-fallthrough", "CA 00 C1", 0x2003, 0x02, 0, "fallthrough", False),
        ("same-address-jump-taken", "CA 03 20", 0x2003, 0x42, 0, "jump", True),
        ("same-address-jump-not-taken", "CA 03 20", 0x2003, 0x02, 0, "fallthrough", False),
        ("return", "C9", 0xC100, 0x02, 0, "return", None),
        ("conditional-return-taken", "C8", 0xC100, 0x42, 0, "return", True),
        ("conditional-return-fallthrough", "C8", 0x2001, 0x02, 0, "fallthrough", False),
        ("pchl", "E9", 0xC100, 0x02, 0xC100, "indirect_jump", None),
        ("rst", "CF", 0x0008, 0x02, 0, "restart", None),
        ("sequential", "00", 0x2001, 0x02, 0, "fallthrough", None),
    ]
    system = [region(0, 0x20), region(0xC000, 65536)]
    result = {}
    for name, code, target, flags, hl, flow, taken in cases:
        trace = attach(machine, 0x2000, code, target, flags=flags, hl=hl, system_ranges=system)
        assert trace["instructions"] == 1 and not trace["dropped"] and not trace["active"], trace
        assert len(trace["events"]) == 1, trace
        event = trace["events"][0]
        expected = (0x2000, bytes.fromhex(code)[0], target, flow, taken, 0x8FF0 if flow == "return" else None)
        assert tuple(event[key] for key in ("source_pc", "opcode", "target_pc", "flow_kind", "taken", "source_sp")) == expected, event
        assert event["source_region"] == "game"
        assert event["target_region"] == ("application_unknown" if 0x2000 <= target < 0xC000 else "system")
        result[name] = event

    # Переход на низкий код вне тела, затем вызов из него в системную область.
    machine.write(0x2100, b"\xC3\x00\xC1")
    trace = attach(machine, 0x2000, "C3 00 21", 0xC100)
    assert [(e["source_region"], e["target_region"]) for e in trace["events"]] == [
        ("game", "application_unknown"), ("application_unknown", "system")]
    result["outside-original-payload"] = trace["events"]

    # STA меняет физическую страницу при последовательном переходе через C100h.
    trace = attach(machine, 0xC0FD, "32 FD FF", 0xC100, flags=0x0202)
    event = trace["events"][0]
    assert event["source_region"] == "game" and event["target_region"] == "external", event
    assert event["source_memory"]["map"] != event["target_memory"]["map"], event
    assert event["source_memory"]["device"] != event["target_memory"]["device"], event
    result["bank-switch"] = event

    machine.write(0xFFFC, b"\0")
    machine.write(0xC100, b"\xC9")
    machine.write(0xC110, b"\xC9")
    loop = "06 02 CD 00 C1 CD 10 C1 05 C2 02 20 C3 00 C2"
    trace = attach(machine, 0x2000, loop, 0xC200, capacity=2, stop=False)
    assert trace["transitions"] == 5 and trace["dropped"] == 1, trace
    assert [e["count"] for e in trace["events"]] == [2, 2], trace
    assert all(e["last_occurrence"] > e["first_occurrence"] for e in trace["events"]), trace
    result["aggregation-and-limit"] = trace
    machine.call("emu_reset")
    final = machine.call("cpu_transition_trace", action="stop")
    assert final["stopped_by"] == "reset" and not final["active"] and not final["events"], final
    result["drained-and-reset"] = final
    return result


def verify_writes(machine):
    result = {}
    write = {"track_writes": True}
    all_write = {**write, "written_ranges": [region(0, 65536)]}
    install_jump = "3E C3 32 00 C2 3E 00 32 01 C2 3E C1 32 02 C2 C3 00 C2"

    trace = attach(machine, 0x2000, install_jump, 0xC100, **write)
    assert trace["version"] == 2 and trace["tracked_writes"] == 3 and not trace["writes_dropped"], trace
    to_written, from_written = trace["events"]
    writer = {"writer_pc": 0x2002, "writer_region": "game", "value": 0xC3}
    assert (to_written["target_region"], to_written["target_write"]) == ("written_application", writer), to_written
    assert (from_written["source_pc"], from_written["source_region"], from_written["source_write"]) == (
        0xC200, "written_application", writer), from_written
    written = trace["overlay_writes"]
    ran = trace["overlay_execution"]
    assert len(written) == 3 and len(ran) == 1, trace
    assert written[0] == ran[0] and ran[0]["device"].endswith(".upperRam"), trace
    assert (from_written["opcode"], from_written["target_pc"], from_written["target_region"]) == (
        0xC3, 0xC100, "system"), from_written
    result["installed-then-executed"] = trace

    machine.write(0x2110, bytes.fromhex(install_jump))
    trace = attach(machine, 0x2000, "C3 10 21", 0xC100, **write)
    assert trace["events"][-1]["source_write"]["writer_region"] == "application_unknown", trace
    result["writer-outside-original-payload"] = trace

    trace = attach(machine, 0x2000, "3E C3 32 08 20 C3 08 20 00 00 C1", 0xC100, **all_write)
    event = trace["events"][0]
    assert event["source_pc"] == 0x2008 and event["source_region"] == "game", event
    assert event["opcode"] == 0xC3 and event["source_write"] == writer, event
    result["self-modified-game"] = trace

    machine.write(0x2100, b"\x00")
    core = bytes.fromhex("3E 00 32 FE FF C3 00 21")
    machine.write(0xC300, core)
    ranges = [region(0x2000, 0x2008), region(0xC300, 0xC300 + len(core))]
    trace = attach(machine, 0x2000, "3E C3 32 00 21 C3 00 C3", 0x2100, game_ranges=ranges, **all_write)
    event = trace["events"][-1]
    assert trace["tracked_writes"] == 1 and event["target_region"] == "external", trace
    assert event["target_write"] is None and "systemFlash" in event["target_memory"]["device"], event
    result["written-ram-hidden-by-rom"] = trace

    machine.write(0xFFFC, b"\0")
    machine.write(0x2100, bytes.fromhex("C3 00 C1"))
    trace = attach(machine, 0xC300, "3E 00 32 FE FF 3E C3 32 00 21 3E 00 32 FC FF C3 00 21", 0xC100, **all_write)
    assert trace["tracked_writes"] == 0 and not any(e["target_write"] for e in trace["events"]), trace
    assert trace["events"][-1]["source_region"] == "application_unknown", trace
    result["write-at-rom-address-did-not-mark-shadow"] = trace

    machine.write(0xFFFD, b"\x02")
    machine.write(0xC200, bytes.fromhex("C3 00 C1"))
    machine.write(0xFFFC, b"\0")
    machine.write(0xC1FB, bytes.fromhex("3E 02 32 FD FF"))
    ranges = [region(0x2000, 0x2008), region(0xC1FB, 0xC200)]
    trace = attach(machine, 0x2000, "3E C3 32 00 C2 C3 FB C1", 0xC200, game_ranges=ranges, **write)
    event = trace["events"][-1]
    assert trace["tracked_writes"] == 1 and event["target_region"] == "external", trace
    assert event["target_write"] is None and event["target_memory"]["device"].endswith("ramDisk2"), event
    result["same-address-and-byte-in-dos-bank"] = trace

    machine.write(0xFFFC, b"\0")
    machine.write(0xC300, bytes.fromhex("3E C3 32 00 C2 C3 08 20"))
    trace = attach(machine, 0x2000, "3E C3 32 00 C2 C3 00 C3 C3 00 C2", 0xC200, **write)
    event = trace["events"][-1]
    assert trace["tracked_writes"] == 0 and event["target_write"] is None, trace
    assert event["target_region"] == "system", event
    result["system-overwrite-invalidates"] = trace

    trace = attach(machine, 0x2000, install_jump, 0xC100, **write, write_capacity=1)
    assert trace["tracked_writes"] == 1 and trace["writes_dropped"] == 2, trace
    result["write-tracking-capacity"] = trace
    return result


def verify_debug_stops(machine):
    machine.call("debug_break")
    machine.call("bp_clear")
    machine.write(0xFFFC, b"\0")
    machine.write(0x8000, b"\0")
    machine.write(0x2000, bytes.fromhex("3E 27 32 00 80 C3 00 C1"))
    machine.call("regs_set", pc=0x2000, sp=0x8FF0)
    machine.call("bp_set", addr=0x2002, type="exec")
    machine.call("bp_set", addr=0xC100, type="exec")
    machine.call("cpu_transition_trace", action="start", game_ranges=[region(0x2000, 0x2008)], track_writes=True)

    stop = machine.call("emu_run_for", ms=3000)
    assert not stop["stoppedByTimer"] and stop["registers"]["pc"]["dec"] == 0x2002, stop
    assert machine.read(0x8000, 1) == b"\0"
    first = machine.call("cpu_transition_trace", action="drain")
    assert first["active"] and first["instructions"] == 1 and not first["events"], first
    assert first["debug_stops"] == 1 and first["hook_count"] == 0, first

    resumed = machine.call("emu_run_for", ms=3000)
    assert not resumed["stoppedByTimer"] and resumed["registers"]["pc"]["dec"] == 0xC100, resumed
    assert machine.read(0x8000, 1) == b"\x27"
    final = machine.call("cpu_transition_trace", action="stop")
    assert final["instructions"] == 3 and final["debug_stops"] == 2 and final["hook_count"] == 0, final
    assert final["interrupt_count"] == 0 and final["dropped"] == 0, final
    arc, = final["events"]
    assert (arc["source_pc"], arc["opcode"], arc["target_pc"]) == (0x2005, 0xC3, 0xC100), arc
    return {"before_resume": first, "after_resume": final}


def verify_host_replacement(slot_args):
    lease_globals = lease.__wrapped__.__globals__
    original_prepare = lease_globals["prepare"]

    def prepare_with_hook(runtime, *args):
        original_prepare(runtime, *args)
        with (runtime / "specialist-os/launch.conf").open("a", encoding="utf-8") as config:
            config.write("\nRet8080Hook traceReplacement = 0x2100\ncpu.addHook = &traceReplacement\n")

    # ?????????????? ??????? ??????????????? ?????? ?? ????????? ???????????? ?????.
    with patch.dict(lease_globals, {"prepare": prepare_with_hook}):
        with lease(**slot_args) as slot:
            machine = Machine(slot.url)
            with machine.keep_alive():
                machine.call("debug_break")
                machine.write(0xFFFC, b"\0")
                machine.write(0x2100, bytes.fromhex("C3 20 C1"))
                trace = attach(machine, 0x2000, "C3 00 21", 0xC100, track_writes=True,
                               game_ranges=[region(0x2000, 0x2003), region(0x2100, 0x2103)])
                state = machine.call("cpu_state")
    assert trace["instructions"] == 1 and not trace["events"], trace
    assert trace["debug_stops"] == 1 and trace["hook_count"] == 1 and trace["interrupt_count"] == 0, trace
    assert state["registers"]["pc"]["dec"] == 0xC100 and state["registers"]["sp"]["dec"] == 0x8FF2, state
    return trace


def verify_hardware(machine):
    kwargs = dict(track_writes=True, track_mx_bus=True)
    mx = attach(machine, 0x2000, "3E 12 32 F8 FF 32 EF FF 3A EC FF C3 00 C1", 0xC100, **kwargs)
    assert mx["mx_hardware"] == dict(color_register=dict(writes=1), vi53=dict(reads=1, writes=1),
                                     dozu_direct=dict(selections=0, reads=0, writes=0)), mx

    # В STD те же адреса отданы зеркалу ВВ55. F7FCh возвращает страницу MAIN.
    std = attach(machine, 0xC200, "32 FF FF 32 F8 FF 32 EF FF 3A EC FF 32 FD FF 32 FC F7 C3 00 C1",
                 0xC100, **kwargs)
    assert std["mx_hardware"] == dict(color_register=dict(writes=0), vi53=dict(reads=0, writes=0),
                                      dozu_direct=dict(selections=0, reads=0, writes=0)), std
    std_routed = attach(machine, 0xC200, "32 FF FF 32 F8 F7 32 EF F7 3A EC F7 32 FC F7 C3 00 C1",
                        0xC100, **kwargs)
    assert std_routed["mx_hardware"] == mx["mx_hardware"], std_routed

    machine.write(0xFFFD, b"\x00")
    machine.write(0x2003, bytes.fromhex("3A 00 30 32 01 30 32 FC FF"))
    bank = attach(machine, 0x2000, "32 FD FF 00 00 00 00 00 00 00 00 00 C3 00 C1", 0xC100, **kwargs)
    counts = bank["mx_hardware"]["dozu_direct"]
    assert counts == dict(selections=1, reads=10, writes=1), bank
    return {"mx-hardware": mx, "std-mirrors": std, "std-devices": std_routed, "direct-bank-data": bank}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--template", type=Path)
    parser.add_argument("--port", type=int, default=19796)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--track-writes", action="store_true")
    parser.add_argument("--debug-stops", action="store_true")
    parser.add_argument("--hardware", action="store_true")
    args = parser.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    images = ROOT / "images"
    slot_args = dict(port=args.port, template=args.template, artifact_root=args.out / "slots",
                     disk=images / "H-Flash-2M-Games-Extra.bin", system=images / "C-Flash-512k-MMX-System-Emu80.bin",
                     floppy=images / "A-Floppy-720k-MX-System.img")
    with lease(**slot_args) as slot:
        machine = Machine(slot.url)
        with machine.keep_alive():
            result = verify(machine)
            if args.track_writes:
                result.update(verify_writes(machine))
            if args.hardware:
                result.update(verify_hardware(machine))
            if args.debug_stops:
                result["exec-breakpoints"] = verify_debug_stops(machine)
    if args.debug_stops:
        result["host-instruction-replacement"] = verify_host_replacement(slot_args)
    (args.out / "result.json").write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    print(f"Проверено наблюдений: {len(result)}")


if __name__ == "__main__":
    main()
