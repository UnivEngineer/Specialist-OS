"""Независимые признаки одной игровой пробы."""

BUS_CHANNELS = ("color_register", "vi53", "dozu_direct")
RAMFOS_MEMORY_VECTORS = {"j_pageReadAny", "j_pageWriteAny"}


def initialize(result):
    result["measurements"] = {name: dict(status="not_measured")
                              for name in ("menu", "level", "action", "exit")}
    result["hardware"] = {name: dict(status="not_measured") for name in
                          (*BUS_CHANNELS, "frame_color", "dozu_ramfos_vectors")}
    result["system_copy"] = {name: dict(status="not_measured")
                             for name in ("writes", "execution", "recovery")}
    result["system_copy"]["snapshots"] = {}


def measured(observed, complete=True, **details):
    return dict(status="observed" if observed else "not_observed" if complete else "not_measured", **details)


def milestone(result, name, observed=True, **details):
    result.setdefault("measurements", {})[name] = measured(observed, **details)


def frame_color(result):
    names = ("title", "before", "idle", "after", "dealt", "moved")
    frames = {name: result["frames"][name] for name in names if name in result.get("frames", {})}
    frames = {name: meta for name, meta in frames.items()
              if meta["rgb_sha256"] != result.get("frames", {}).get("command", {}).get("rgb_sha256")}
    if frames:
        # Белый, чёрный и оттенки серого не подтверждают цвет кадра.
        chromatic = {name: any(len({rgb[i:i+2] for i in (1, 3, 5)}) > 1 for rgb, _ in meta["palette"])
                     for name, meta in frames.items()}
        result["hardware"]["frame_color"] = measured(any(chromatic.values()), frames=chromatic)


def trace_hardware(result, trace, *, complete, profile):
    hardware = result["hardware"]
    bus = trace.get("mx_hardware", {})
    if bus:
        continuous = not any(trace.get(key) for key in ("hook_count", "interrupt_count"))
        continuous &= trace.get("stopped_by") == "stop"
        for name in BUS_CHANNELS:
            if bus.get(name) is None:
                continue
            counts = bus[name]
            covered = continuous and (name != "dozu_direct" or
                                      not (trace.get("writes_dropped") or trace.get("incomplete_mapping")))
            count = counts.get("reads", 0) + counts["writes"]
            hardware[name] = measured(count, covered, count=count, **counts)
    if profile in ("RF", "MXRF", "MXOS"):
        entries = [event for event in trace["events"] if event["assessment"] == "standard_abi"
                   and event["firmware_match_at_launch"] and event["entry"]["name"] in RAMFOS_MEMORY_VECTORS]
        count = sum(event["count"] for event in entries)
        # Покрытие векторов на входе обязательно даже для нулевого результата.
        verified = all(any(start <= address < end for start, end in trace["verified_ranges"])
                       for address in (0xF836, 0xF839))
        hardware["dozu_ramfos_vectors"] = measured(
            count, complete and verified, count=count,
            vectors={f"{address:04X}": sum(event["count"] for event in entries if event["target_pc"] == address)
                     for address in sorted({event["target_pc"] for event in entries})})


def trace_system_copy(result, trace, *, complete):
    copy = result["system_copy"]
    watched = [0xC000, 0xD000]
    requested = result.get("platform_hypothesis", {}).get("system_ranges")
    ranges = [(start, end + 1) for start, end in requested] if requested else [watched]
    covered = complete and all(watched[0] <= start < end <= watched[1] for start, end in ranges)
    for kind in ("writes", "execution"):
        rows = trace.get("overlay_" + kind)
        if rows is None:
            continue
        upper = [row for row in rows if row["device"].endswith(".upperRam")
                 and any(start <= row["address"] < end for start, end in ranges)]
        copy[kind] = measured(upper, covered, count=len(upper), devices=sorted({row["device"] for row in upper}),
                              file=trace["file"], range=watched, requested_ranges=ranges,
                              below_c800=sum(row["address"] < 0xC800 for row in upper))
