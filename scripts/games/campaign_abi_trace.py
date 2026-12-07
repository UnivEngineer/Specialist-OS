"""Исполненные переходы 8080 через границу игры в интервале наблюдения."""
from collections import Counter
import json

from game_abi import classify
from campaign_evidence import trace_hardware, trace_system_copy


class GameTrace:
    def __init__(self, guest, record):
        self.guest = guest
        self.record = record
        self.active = False
        self.required = False
        self.verified_ranges = [(item["start"], item["end"])
                                for item in guest.result.get("integrity", {}).get("entry", [])
                                if item["sha256"] == item["expected_sha256"]]
        self.page_vectors = None

    def start(self, required):
        guest = self.guest
        self.required = required
        if "cpu_transition_trace" not in guest.tools:
            guest.result["abi_trace"] = dict(status="unavailable", reason="missing_cpu_transition_trace")
            if required:
                raise RuntimeError("Эта сборка Emu80 не поддерживает cpu_transition_trace")
            return
        load = self.record["load"]
        end = load + self.record["payload_bytes"]
        if guest.profile in ("MXRF", "MXOS") and all(name in guest.bios for name in (
                "ramfosReadAny", "ramfosWriteAny", "RAMFOS_WINDOW_READ", "RAMFOS_WINDOW_WRITE")):
            # DOS устанавливает оба JMP на входе в игру. При выделенной странице
            # BIOS перенаправляет пару в общее окно. Сверяем обе команды целиком.
            raw = guest.read(0xF836, 6)
            targets = [(guest.bios[left], guest.bios[right]) for left, right in (
                ("ramfosReadAny", "ramfosWriteAny"), ("RAMFOS_WINDOW_READ", "RAMFOS_WINDOW_WRITE"))]
            verified = any(raw == b"".join(b"\xc3" + target.to_bytes(2, "little") for target in pair)
                           for pair in targets)
            self.page_vectors = dict(address=0xF836, bytes=raw.hex(), verified=verified)
            if verified:
                self.verified_ranges.append((0xF836, 0xF83C))
        reply = guest.call("cpu_transition_trace", action="start", profile=guest.profile,
                           game_ranges=[dict(start=load, end=end)], capacity=8192, track_writes=True,
                           written_ranges=[dict(start=0, end=0x10000)], write_capacity=262144, track_mx_bus=True)
        self.active = True
        guest.result["abi_trace"] = dict(status="started")
        if reply["version"] not in (1, 2) or not reply["active"] or reply["entry_sp"] != guest.result["entry_sp"]:
            raise RuntimeError("Отладчик включил трассу вне ожидаемого входа игры")

    def classify_edge(self, edge):
        guest = self.guest
        dest = edge["target_pc"]
        region = edge["target_region"]
        # Даже совпадение виртуального адреса с вектором ничего не доказывает
        # при подстановке другой физической страницы или устройства.
        mapped = region == "system" and not edge["target_memory"]["truncated"]
        verified = mapped and any(start <= dest < end for start, end in self.verified_ranges)
        entry = classify(guest.profile, dest, memory_kind="monitor" if verified else None, monitor=guest.monitor_name)
        kind = entry["classification"]
        if not mapped:
            kind = "mapping_changed" if region == "external" else region
            entry.update(classification=kind, name=None, provenance=None)
        elif dest == 0xce1d and kind == "internal_compatible" and guest.profile not in ("RF", "MON"):
            firmware = guest.system["DOS/BIOS.SYS"]
            handler = guest.bios.get("printStringZ")
            if handler is None or firmware[0xe1d:0xe20] != b"\xc3" + handler.to_bytes(2, "little"):
                kind = "internal_monitor" if verified else "unclassified"
                entry.update(classification=kind, name=None, provenance=None)

        if (edge["source_sp"] is not None and edge["source_sp"] == guest.result["entry_sp"]
                and dest == guest.result["stack_return"] and mapped):
            assessment = "loader_return"
        elif edge["source_region"] != "game":
            assessment = "review_source"
        elif kind == "standard_abi":
            assessment = "standard_abi"
        elif edge["source_sp"] is not None:
            assessment = "review_return"
        elif kind in ("internal_compatible", "internal_monitor"):
            assessment = "private_entry"
        else:
            assessment = "review_target"
        return {**edge, "entry": entry, "firmware_match_at_launch": verified, "assessment": assessment}

    def finish(self, reason):
        if not self.active:
            return
        guest = self.guest
        self.active = False
        reply = guest.call("cpu_transition_trace", action="stop")
        events = [self.classify_edge(edge) for edge in reply["events"]]
        counts = Counter()
        for event in events:
            counts[event["assessment"]] += event["count"]
        if sum(counts.values()) + reply["dropped"] != reply["transitions"]:
            raise RuntimeError("Число переходов CPU расходится со счётчиками трассы")
        partial = (reply["version"] < 2 or reply["dropped"] or reply.get("writes_dropped")
                   or reply["hook_count"] or reply["interrupt_count"]
                   or reply["incomplete_mapping"] or reply["stopped_by"] != "stop")
        summary = dict(status="partial" if partial else "complete", end=reason, file="abi-trace.json",
                       instructions=reply["instructions"], transitions=reply["transitions"],
                       unique_edges=len(events), counts=dict(sorted(counts.items())), dropped=reply["dropped"],
                       writes_dropped=reply.get("writes_dropped"), trace_version=reply["version"])
        trace = {**reply, **summary, "events": events, "game_entry": self.record["entry"],
                 "game_start": self.record["load"], "game_bytes": self.record["payload_bytes"],
                 "verified_ranges": self.verified_ranges, "resident_page_vectors": self.page_vectors,
                 "payload_sha256": self.record["payload_sha256"], "command": guest.result["command"],
                 "monitor": guest.monitor_name if guest.profile == "MON" else None}
        (guest.out / summary["file"]).write_text(json.dumps(trace, indent=2, ensure_ascii=False) + "\n",
                                                 encoding="utf-8")
        guest.result["abi_trace"] = summary
        trace_hardware(guest.result, trace, complete=not partial, profile=guest.profile)
        trace_system_copy(guest.result, trace, complete=not partial)
        if partial and self.required:
            raise RuntimeError("Трасса ABI неполна. Причина сохранена в abi-trace.json")
