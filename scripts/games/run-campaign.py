"""Возобновляемая кампания через NC и RUN в отдельных видимых Emu80."""
import argparse
from concurrent.futures import ThreadPoolExecutor, as_completed
from datetime import datetime, timezone
import json
import msvcrt
import os
from pathlib import Path
import sys
import tempfile
import threading
import traceback
import uuid

from campaign_media import ROOT, SYSTEM, DISK, read_tree, sha, trial_disk
from campaign_guest import Guest, Observation
from campaign_play import play
from campaign_abi_report import write_abi_report
from campaign_platform import choose_platform, load_attribution
from campaign_review import registered_baseline

sys.path[:0] = [str(ROOT / "scripts/images"), str(ROOT / "scripts/emu80")]
from game_inventory import build_route
from executable import decode
from mcp_pool import FLASH_PROTECTION, INSTALL, WorkerMachine, lease

DEFAULT = ROOT / "docs/compat/game-campaign"
PILOT = ("families/budi/originals/Budi2-std.rks",
         "families/almaz-2/originals/Almaz2-ramfos-original-broken.cpu", "std/Ochko.rks")


def write(path, obj):
    tmp = path.with_suffix("." + uuid.uuid4().hex + ".tmp")
    tmp.write_text(json.dumps(obj, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    tmp.replace(path)


def jobs(records, cards):
    queue = {}
    for r in records:
        for route in r["routes"]:
            for profile in r["profiles"]:
                key = f'{route["id"]}-{profile}'
                path = r["file"].removeprefix("assets/games/")
                card = control_card(cards, path, profile)
                job = queue.setdefault(key, dict(id=key, record=r, route=route, profile=profile,
                                                  card=card, aliases=[]))
                if not job["card"] and card:
                    job.update(record=r, card=card)
                job["aliases"].append(path)
    return list(queue.values())


def control_card(cards, path, profile):
    profiles = {"STD": "MON", "MXRF": "RF", "MXOS": "MX"}
    for candidate in (profile, profiles.get(profile)):
        card = next((c for c in cards if path in c["files"] and candidate in c["profiles"]), None)
        if card:
            return card
    return None


def installed_jobs(records, cards, image, compare=False, *, manifest="H-Flash-2M-Games.txt", matrix_dir=None):
    files, _ = read_tree(image)
    queue = []
    prefix = matrix_dir.replace("\\", "/").strip("/").upper()+"/" if matrix_dir else None
    for record in records:
        path = record["file"].removeprefix("assets/games/")
        for route in record["routes"]:
            for disk in route["disk_names"]:
                if disk["manifest"] != manifest:
                    continue
                name = disk["name"]
                if prefix and not name.upper().startswith(prefix):
                    continue
                packed = files[name]
                if sha(packed) != route["sha256"]:
                    raise ValueError(f"H: и инвентаризация расходятся для {name}")
                program = decode(packed, route["kind"])
                profile = "STD" if route["kind"] == "rks" else (
                    ("NATIVE" if program.flags else "MXOS") if program.mode < 2 else
                    ("STD", "MON", "RF", "MXRF")[program.mode - 2])
                alternate = ({"STD":"MON", "MON":"STD", "MXRF":"RF", "RF":"MXRF"}.get(profile)
                             if compare and not program.monitor else None)
                modes = ("MXOS", "MXRF", "STD") if prefix else ((profile, alternate) if alternate else (profile,))
                for mode in modes:
                    key = f'{route["id"]}-{mode}-h-{sha(name.encode())[:12]}'
                    command = f"run H:{name}" + (" -" + mode.lower() if prefix or mode != profile else "")
                    queue.append(dict(id=key, record=record, route=route, profile=mode,
                                      card=control_card(cards, path, mode), aliases=[path], installed=name, installed_manifest=manifest,
                                      command=command))
    if prefix:
        expected = {(name, mode) for name in files if name.upper().startswith(prefix) and name.upper().endswith((".EXE", ".RKS"))
                    for mode in ("MXOS", "MXRF", "STD")}
        actual = {(j["installed"], j["profile"]) for j in queue}
        if actual != expected or len(queue) != len(expected):
            raise ValueError(f"Матрица отличается от каталога FAT: нет {sorted(expected-actual)}, лишние {sorted(actual-expected)}, всего {len(queue)}/{len(expected)}")
    return queue


def research_jobs(records, cards, attribution, *, image=None, manifest=None, folder=None):
    """Составить пары исходная среда → резидент по одному и тому же маршруту RUN."""
    contents = read_tree(image)[0] if image is not None else None
    prefix = folder.replace("\\", "/").strip("/").upper() + "/" if folder else ""
    seen = set()
    queue, pending = {}, []
    for r in records:
        path = r["file"].removeprefix("assets/games/")
        decision = choose_platform(r, attribution)
        source = decision["source"]
        for route in r["routes"]:
            names = [None] if contents is None else [
                d["name"] for d in route["disk_names"] if d["manifest"] == manifest and d["name"].upper().startswith(prefix)]
            for name in names:
                if name:
                    if sha(contents[name]) != route["sha256"]:
                        raise ValueError(f"H: и инвентаризация расходятся для {name}")
                    seen.add(name)
                if source not in ("RF", "MON", "NATIVE"):
                    pending.append(dict(file=path, installed=name, route=route["id"],
                                        payload=r["payload_sha256"], **decision))
                    continue
                cohort = "system-copy" if decision.get("self_installs") else "ordinary"
                modes = [source] if source == "NATIVE" else [source, {"MON":"STD", "RF":"MXRF"}[source]]
                card = control_card(cards, path, source) or control_card(cards, path, modes[-1])
                baseline = None
                for mode in modes:
                    key = f'{route["id"]}-{mode}' + (f'-h-{sha(name.encode())[:12]}' if name else "")
                    target = "H:" + (name or "PROBE." + route["kind"].upper())
                    command = "run " + target + (" -" + mode.lower() if mode != "NATIVE" else "")
                    job = queue.setdefault(key, dict(id=key, record=r, route=route, profile=mode, aliases=[],
                        installed=name, installed_manifest=manifest, card=card, command=command, cohort=cohort,
                        baseline=baseline, decision=decision))
                    if job["cohort"] != cohort or job["baseline"] != baseline:
                        raise ValueError(f"Расходятся маршруты одного контейнера: {path}")
                    if not job["card"] and card:
                        job.update(record=r, card=card, decision=decision)
                    job["aliases"].append(path)
                    baseline = key
    if folder:
        expected = {name for name in contents if name.upper().startswith(prefix) and name.upper().endswith((".EXE", ".RKS"))}
        if expected - seen:
            raise ValueError(f"В инвентаризации нет файлов H: {sorted(expected - seen)}")
    return list(queue.values()), pending


def build_context(args):
    seed = args.system.read_bytes()
    files = {k.upper():v for k,v in read_tree(seed)[0].items()}
    build = args.build
    binaries = {"DOS/BIOS.SYS":"BIOS.sys"}
    monitors = {"DOS/RAMFOS.MON": ("RamfosX.mon", "RAMFOS.mon"),
                "DOS/MONITOR2.MON": ("Monitor2X.mon", "Monitor2.mon")}
    if "DOS/SP580.MON" in files and (build / "SP580.mon").is_file():
        monitors["DOS/SP580.MON"] = ("SP580.mon",)
    for filename, candidates in monitors.items():
        for candidate in candidates:
            local = build / candidate
            if local.is_file() and local.read_bytes() == files[filename]:
                binaries[filename] = candidate
                break
        else:
            raise ValueError(f"Системный образ и каталог сборки расходятся: {filename}")
    for filename, local in binaries.items():
        if files[filename] != (build/local).read_bytes():
            raise ValueError(f"Системный образ и каталог сборки расходятся: {filename}")
    base = getattr(args, "games", DISK)
    floppy = getattr(args, "floppy", ROOT/"images/A-Floppy-720k-Programs.img")
    template = Path(os.environ.get("SPECIALIST_EMU80_POOL_TEMPLATE", INSTALL/"pool-template"))
    inputs = ("NC.i80","NC_CORE.i80","CLI.i80","RUN.i80","RUN.sym","NC.sym","NC_CORE.sym","CLI.sym","BIOS.sym","RAMFOS.sym","banked/KERNEL.sym")
    for filename in monitors:
        map_file = Path(binaries[filename]).with_suffix(".sym").name
        if files[filename][-8:-4] == b"MXM\x01" and (build / map_file).is_file():
            inputs += (map_file,)
    if (build/"BIOS.vectors.bin").is_file():
        inputs += ("BIOS.vectors.bin",)
    bundle = {"C.bin":seed,"H.bin":base.read_bytes(),"A.img":floppy.read_bytes()}
    for name in [*inputs,*binaries.values()]:
        bundle["build/"+name] = (build/name).read_bytes()
    ctx = dict(system_sha256=sha(seed), disk_seed_sha256=sha(bundle["H.bin"]), floppy_seed_sha256=sha(bundle["A.img"]),
               emulator_sha256=sha((template/"Emu80qt-mcp.exe").read_bytes()),
               profile_sha256=sha((ROOT/"scripts/emu80/specialist-mx2.conf").read_bytes()),
               flash_protection=FLASH_PROTECTION, runtime_scripts={name:sha((ROOT/"scripts/emu80"/name).read_bytes())
                   for name in ("mcp_pool.py","run.ps1")},
               kernels={k:sha(files[k]) for k in binaries},
               build_inputs={f:sha(bundle["build/"+f]) for f in inputs},
               harness={p.name:sha(p.read_bytes()) for p in (
                   Path(__file__), Path(__file__).with_name("campaign_guest.py"),
                   Path(__file__).with_name("campaign_play.py"), Path(__file__).with_name("campaign_media.py"),
                   Path(__file__).with_name("campaign_abi_trace.py"), Path(__file__).with_name("campaign_evidence.py"),
                   Path(__file__).with_name("game_abi.py"))})
    fixture_id = sha(json.dumps({k:sha(v) for k,v in bundle.items()},sort_keys=True).encode())
    fixture = args.out.resolve()/"fixtures"/fixture_id
    fixture.mkdir(parents=True, exist_ok=True)
    with (fixture/"build.lock").open("a+b") as lock:
        lock.seek(0)
        msvcrt.locking(lock.fileno(), msvcrt.LK_LOCK, 1)
        for rel,data in bundle.items():
            path = fixture/rel
            if path.is_file() and path.read_bytes()==data:
                continue
            path.parent.mkdir(parents=True,exist_ok=True)
            tmp = path.with_suffix("."+uuid.uuid4().hex+".tmp")
            try:
                tmp.write_bytes(data)
                tmp.replace(path)
            finally:
                tmp.unlink(missing_ok=True)
    ctx["fixture"] = fixture_id
    for source in ("sdk/asm/abi/bios.inc", "sdk/asm/abi/memory.inc"):
        ctx["harness"][source] = sha((ROOT/source).read_bytes())
    args.system,args.games,args.floppy,args.build = fixture/"C.bin",fixture/"H.bin",fixture/"A.img",fixture/"build"
    return files, ctx


def trial_recipe(job, context):
    record, route, scenario = job["record"], job["route"], job["card"]
    keys = {k:scenario[k] for k in ("start_keys","action_keys","exit_keys")} if scenario else None
    recipe = dict(profile=job["profile"], route=route["id"], payload=record["payload_sha256"], command=job.get("command"),
                  start=record["load"], entry=record["entry"], keys=keys, context=context)
    if "cohort" in job:
        recipe.update(cohort=job["cohort"], baseline=job["baseline"])
        if job["cohort"] == "system-copy":
            recipe.update(embedded_monitor=job["decision"].get("embedded_monitor"),
                          system_ranges=job["decision"].get("system_ranges", []))
    version = sha(json.dumps(recipe, sort_keys=True, ensure_ascii=False).encode())
    return recipe, version


def trial(args, job, system_files, context, worker):
    key = job["id"]
    directory = args.out / "trials" / key
    directory.mkdir(parents=True,exist_ok=True)
    with (directory/"work.lock").open("a+b") as lock:
        lock.seek(0)
        try:
            msvcrt.locking(lock.fileno(), msvcrt.LK_NBLCK, 1)
        except OSError:
            return key, "busy"
        result_path = directory/"result.json"
        record, profile, route = job["record"], job["profile"], job["route"]
        installed = job.get("installed")
        _, version = trial_recipe(job, context)
        if result_path.exists() and not args.force:
            old = json.loads(result_path.read_text("utf-8"))
            trace_ok = (not getattr(args, "require_abi_trace", False) or
                        old.get("abi_trace", {}).get("status") in ("complete", "entry_not_reached"))
            if old["version"] == version and old["outcome"] != "infrastructure_error" and trace_ok:
                return key, "cached"
        packed = build_route(record,route)
        disk,marker = trial_disk(packed,route["kind"],args.games,installed=installed)
        attempts = []
        for attempt in range(2):
            evidence = directory / ("attempt-" + uuid.uuid4().hex[:12])
            evidence.mkdir()
            result = dict(id=key, version=version, file=record["file"], aliases=job["aliases"],
                          profile=profile, installed=installed, installed_manifest=job.get("installed_manifest"),
                          container_sha256=route["sha256"], payload_sha256=record["payload_sha256"],
                          source_sha256=record["sha256"], recipe=route["recipe"], game_disk_sha256=sha(disk),
                          started_utc=datetime.now(timezone.utc).isoformat(), evidence=evidence.name, context=context,
                          scenario=job["card"], launch="unconfirmed", playable="unconfirmed", input="unconfirmed",
                          graphics="needs_review", palette="needs_review", sound_quality="needs_listening",
                          control_file=False, exit="unobserved", outcome="completed",
                          abi_trace=dict(status="entry_not_reached"))
            if "cohort" in job:
                result.update(cohort=job["cohort"], baseline=job["baseline"], platform_hypothesis=job["decision"])
            try:
                with tempfile.TemporaryDirectory(prefix="mxos-game-") as tmp:
                    seed = Path(tmp)/"H.bin"
                    seed.write_bytes(disk)
                    slot = worker.start(disk=seed, system=args.system, floppy=args.floppy)
                    result.update(port=slot.port,pid=slot.pid,hwnd=slot.hwnd,boot_on_lease=slot.cold_boots+1,
                                  platform=slot.platform,initial_flash_protection=slot.protection,
                                  slot_log=slot.artifacts.relative_to(args.out).as_posix(),
                                  emulator_sha256=sha((slot.runtime/"Emu80qt-mcp.exe").read_bytes()))
                    write(evidence/"session.json",{k:result[k] for k in ("pid","hwnd","port","slot_log","boot_on_lease")})
                    if result["emulator_sha256"] != context["emulator_sha256"]:
                        raise RuntimeError("Сборка MCP изменилась после постановки пробы в очередь")
                    guest = Guest(slot, evidence, args.build, profile, system_files, result)
                    try:
                        guest.launch(job, packed, command=job.get("command"))
                        with guest.trace_game(record, required=getattr(args, "require_abi_trace", False)):
                            play(guest, record, job["card"])
                    except Observation as reason:
                        result["obstacle"] = str(reason)
                        guest.frame("obstacle")
                    if "integrity" in result and "playing" not in result["integrity"] and not guest.exit_seen:
                        guest.integrity("last_observation")
                    guest.recovery(marker)
                    block = job.get("decision", {}).get("embedded_monitor")
                    if block:
                        playing = result["system_copy"]["snapshots"].get("playing")
                        matches = (playing["sha256"] == block["sha256"] and playing["address"] == block["start"]
                                   and playing["size"] == block["end"] - block["start"] + 1) if playing else None
                        result["system_copy"]["embedded_monitor"] = dict(**block, matches_playing=matches)
                    result["media_after"] = {f:sha((slot.media_dir/f).read_bytes()) for f in
                        ("system-flash.bin", "flash-disk.bin", "floppy720-test.img")}
            except Exception as error:
                worker.close()
                result.update(outcome="infrastructure_error", error=str(error), traceback=traceback.format_exc())
            write(evidence/"observation.json", result)
            attempts.append(dict(evidence=evidence.name, outcome=result["outcome"], error=result.get("error")))
            if result["outcome"] != "infrastructure_error":
                break
        result["attempts"] = attempts
        write(result_path, result)
        return key, result["outcome"]


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--inventory", type=Path, default=ROOT/"docs/compat/game-inventory.json")
    p.add_argument("--out", type=Path)
    p.add_argument("--system", type=Path, default=SYSTEM)
    p.add_argument("--build", type=Path, default=ROOT/"bin")
    p.add_argument("--games", type=Path, default=DISK)
    p.add_argument("--floppy", type=Path, default=ROOT/"images/A-Floppy-720k-Programs.img")
    p.add_argument("--pilot", action="store_true")
    p.add_argument("--installed", action="store_true", help="Запуск путей Games2M с режимом из файла")
    p.add_argument("--installed-dir", "--installed-matrix", dest="installed_matrix", metavar="DIR",
                   help="Исследовать файлы каталога установленного образа H:")
    p.add_argument("--attribution", type=Path, help="Заключения по SHA-256 нагрузок (platforms.json)")
    p.add_argument("--cohort", choices=("ordinary", "system-copy"), help="Выбор группы, отдельно от игр с заменой системного кода")
    p.add_argument("--plan-only", action="store_true", help="Сохранить план с причинами отложенных проб без запуска Emu80")
    p.add_argument("--diagnostic", action="store_true", help="Воспроизвести прежнюю диагностическую очередь и явные матрицы профилей")
    p.add_argument("--compare-resident", action="store_true", help="Добавить пары STD/MON и MXRF/RF для Games2M")
    p.add_argument("--file", action="append", default=[], help="Точный путь из CSV или его окончание")
    p.add_argument("--profile", action="append", choices=("MON","RF","STD","MX","MXOS","MXRF","NATIVE"))
    p.add_argument("--trial", help="Точный ID пары из таблицы")
    p.add_argument("--port", type=int, choices=range(19781,19797))
    p.add_argument("--pool-size", type=int, choices=range(1,17), default=8)
    p.add_argument("--workers", type=int, choices=range(1,17), help="Ограничить число занятых окон внутри пула")
    p.add_argument("--force", action="store_true", help="Повторить с сохранением предыдущих свидетельств")
    p.add_argument("--hidden", action="store_true", help="Запустить тестовые экземпляры без окон")
    p.add_argument("--require-abi-trace", action="store_true", help="Считать отсутствие или потери трассы ABI ошибкой стенда")
    args = p.parse_args()
    args.out = (args.out or (DEFAULT if args.diagnostic else ROOT/"docs/compat/game-research")).resolve()
    records = json.loads(args.inventory.read_text("utf-8"))
    if records["catalog_sha256"] != sha((ROOT/"assets/games/catalog.csv").read_bytes()):
        p.error("После изменения catalog.csv запустите аудит заново")
    cards = json.loads((ROOT/"assets/games/controls.json").read_text("utf-8"))["cards"]
    if args.compare_resident and not (args.installed or args.installed_matrix):
        p.error("--compare-resident требует --installed")
    if args.diagnostic and (args.cohort or args.attribution):
        p.error("--cohort и --attribution применимы к исследованию исходной платформы")
    image = args.games.read_bytes() if args.installed or args.installed_matrix else None
    unresolved = []
    if not args.diagnostic:
        queue, unresolved = research_jobs(records["files"], cards, load_attribution(args.attribution),
            image=image, manifest=args.games.with_suffix(".txt").name if image is not None else None,
            folder=args.installed_matrix)
        args.require_abi_trace = True
    elif image is not None:
        queue = installed_jobs(records["files"], cards, args.games.read_bytes(), args.compare_resident,
                               manifest=args.games.with_suffix(".txt").name, matrix_dir=args.installed_matrix)
    else:
        queue = jobs(records["files"], cards)
    all_jobs = {j["id"]:j for j in queue}
    selectors = list(PILOT) if args.pilot else args.file
    if selectors:
        queue = [j for j in queue if any(s == n or n.endswith("/"+s) for n in j["aliases"] for s in selectors)]
        unresolved = [r for r in unresolved if any(r["file"] == s or r["file"].endswith("/"+s) for s in selectors)]
    if args.cohort:
        queue = [j for j in queue if j["cohort"] == args.cohort]
        unresolved = [r for r in unresolved if bool(r.get("self_installs")) == (args.cohort == "system-copy")]
    if args.trial:
        queue = [j for j in queue if j["id"] == args.trial]
    if args.profile:
        queue = [j for j in queue if j["profile"] in args.profile]
    if not queue and (not unresolved or args.profile or args.trial):
        p.error("Нет пар с такими условиями")
    files, context = build_context(args)
    planned, ready = [], []
    for job in queue:
        recipe, version = trial_recipe(job, context)
        recipe.pop("context")
        status, reason = "ready", ""
        if job.get("baseline"):
            base = all_jobs[job["baseline"]]
            accepted, reason = registered_baseline(args.out/"trials"/base["id"], trial_recipe(base, context)[1],
                                                    base["record"], base["decision"]["catalog_platform"])
            if not accepted or (args.force and base in queue):
                status = "awaiting_baseline"
                if accepted:
                    reason = "Назначена новая попытка исходной пробы"
        if status == "ready":
            ready.append(job)
        planned.append(dict(**recipe, version=version, id=job["id"], installed=job.get("installed"),
                            file=job["record"]["file"], aliases=job["aliases"], decision=job.get("decision"),
                            status=status, reason=reason, container_sha256=job["route"]["sha256"]))
    write(args.out/"context.json", context)
    write(args.out/"plan.json", dict(protocol="diagnostic" if args.diagnostic else "historical-first",
                                     jobs=planned, unresolved=unresolved))
    print(f"Готовы {len(ready)}, ожидают родной пробы {len(queue)-len(ready)}, на разборе {len(unresolved)}", flush=True)
    if args.plan_only or not ready:
        return 0
    queue = ready
    workers = 1 if args.port else min(args.pool_size,args.workers or args.pool_size)
    print(f"Очередь: {len(queue)} пар, работников {workers}", flush=True)
    errors = 0
    state = threading.local()
    machines = []
    def run(job):
        if not getattr(state,"machine",None):
            state.machine = WorkerMachine(args.pool_size,args.port,args.out/"slots",hidden=args.hidden)
            machines.append(state.machine)
        return trial(args,job,files,context,state.machine)
    pool = ThreadPoolExecutor(max_workers=workers)
    try:
        idx = 0
        for cohort in ("ordinary", "system-copy"):
            futures = {pool.submit(run,j):j["id"] for j in queue if j.get("cohort","ordinary") == cohort}
            for f in as_completed(futures):
                idx += 1
                try:
                    name, status = f.result()
                except Exception as error:
                    name, status = futures[f], "infrastructure_error"
                    print(f"{name}: {error}", file=sys.stderr, flush=True)
                print(f"{idx}/{len(queue)} {cohort} {name} {status}", flush=True)
                errors += status == "infrastructure_error"
    finally:
        pool.shutdown(wait=True,cancel_futures=True)
        for machine in machines:
            machine.close()
    write_abi_report(args.out)
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
