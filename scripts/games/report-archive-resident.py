"""Сводка трёх резидентных режимов для фактического каталога ARCHIVE на Games-Extra."""
import argparse
from collections import Counter, defaultdict
import json
import os
from pathlib import Path
import runpy
import sys
from urllib.parse import quote

from campaign_media import ROOT, read_tree, sha, trial_disk
helpers = runpy.run_path(str(Path(__file__).with_name("report-campaign.py")))
document, read, save, table = (helpers[name] for name in ("document", "read", "save", "table"))

sys.path.insert(0, str(ROOT / "scripts/images"))
from executable import decode


PROFILES = ("MXOS", "MXRF", "STD")
EARLIER_PROFILES = {"MXOS": "MX", "MXRF": "RF", "STD": "MON"}
DEFAULT = ROOT / "docs/compat/archive-resident-2026-12-04"
GAME_FRAMES = ("after", "idle", "before", "wait-12000", "wait-5500", "title")
VISUAL_LABELS = {
    "game_scene": "игровая сцена", "menu": "меню", "text": "текстовый экран",
    "blank": "пустой экран", "corrupt": "искажённый кадр", "shell": "экран оболочки",
    "indistinct": "содержание не определено",
}
LABELS = {
    "entry_and_payload_verified": "достигнут",
    "rejected_header_or_range": "ошибка заголовка или диапазона",
    "rejected_body": "ошибка чтения тела",
    "unexpected_profile": "другой профиль",
    "unconfirmed": "не подтверждён",
    "game_exit": "без сброса",
    "reset": "через сброс",
    "reset_failed": "сброс не вернул NC",
    "no_shell": "NC не обнаружен",
    "unobserved": "не замечен",
    "missing": "нет пробы",
    "stale": "расхождение с планом",
    "infrastructure_error": "ошибка стенда",
}
PAIRED_LABELS = {
    "object_verified": "подтверждено действие объекта",
    "repeatable_visual_effect": "воспроизводимый отклик экрана",
    "prestate_mismatch": "исходные состояния различаются",
    "baseline_unconfirmed": "воспроизводимость контроля не подтверждена",
    "stage_unconfirmed": "этап игры не подтверждён",
    "exit_observed": "зафиксирован выход",
    "no_repeatable_visual_effect": "отклик экрана не подтверждён",
    "no_effect": "реакция объекта не подтверждена",
    "inconclusive": "проверка объекта требует уточнения",
}


def version(job, context):
    fields = ("profile", "route", "payload", "command", "start", "entry", "keys")
    recipe = {key: job[key] for key in fields} | {"context": context}
    return sha(json.dumps(recipe, sort_keys=True, ensure_ascii=False).encode())


def validate_plan(out, jobs, context):
    fixture = out / "fixtures" / context["fixture"]
    disk = fixture / "H.bin"
    original = disk.read_bytes()
    system = (fixture / "C.bin").read_bytes()
    media = {"disk_seed_sha256": original, "system_sha256": system,
             "floppy_seed_sha256": (fixture / "A.img").read_bytes()}
    system_files = {name.upper(): data for name, data in read_tree(system)[0].items()}
    kernels = {key: sha(system_files[key]) for key in context["kernels"]}
    inputs = {key: sha((fixture / "build" / key).read_bytes()) for key in context["build_inputs"]}
    if (any(sha(data) != context[key] for key, data in media.items())
            or kernels != context["kernels"] or inputs != context["build_inputs"]):
        raise ValueError(f"Носители или сборка в снимке расходятся с контекстом: {fixture}")
    files = read_tree(original)[0]
    archive = {name: data for name, data in files.items() if name.upper().startswith("ARCHIVE/")}
    if not archive:
        raise ValueError("Каталог ARCHIVE пуст")
    expected = {(name, profile) for name in archive for profile in PROFILES}
    pairs = {(job["installed"], job["profile"]) for job in jobs}
    counts = Counter(job["id"] for job in jobs)
    if pairs != expected or len(jobs) != len(pairs) or any(count != 1 for count in counts.values()):
        raise ValueError(f"План расходится с каталогом FAT: пропуски {sorted(expected - pairs)}, лишние {sorted(pairs - expected)}, возможны повторы ID или пар")
    disks = {}
    for name, data in archive.items():
        program = decode(data, Path(name).suffix[1:].lower())
        probe, _ = trial_disk(data, Path(name).suffix[1:].lower(), disk, installed=name)
        disks[name] = dict(container_sha256=sha(data), payload=sha(program.data), start=program.load,
                           entry=program.entry, game_disk_sha256=sha(probe))
    for job in jobs:
        item = disks[job["installed"]]
        command = f"RUN H:{job['installed']} -{job['profile']}"
        if (any(job[key] != item[key] for key in ("container_sha256", "payload", "start", "entry"))
                or job["command"].upper() != command.upper() or job["version"] != version(job, context)):
            raise ValueError(f"Не совпадают контейнер, адреса, команда или версия пробы {job['id']}")
    return archive, disks


def relative(path, out):
    return Path(os.path.relpath(path, out)).as_posix()


def link(label, path):
    return f"[{label}]({quote(path, safe='/')})"


def previous_observations(out, jobs, context):
    inventory = read(ROOT / "docs/compat/game-inventory.json")["files"]
    addresses = {}
    for record in inventory:
        for route in record["routes"]:
            key = record["file"], route["sha256"], record["payload_sha256"]
            addresses.setdefault(key, set()).add((record["load"], record["entry"]))
    signatures = {(job["payload"], job["start"], job["entry"], profile)
                  for job in jobs for profile in (job["profile"], EARLIER_PROFILES[job["profile"]])}
    found = defaultdict(list)
    for path in sorted(out.parent.glob("*/trials/*/result.json")):
        if out in path.parents:
            continue
        result = read(path)
        if result.get("outcome") != "completed":
            continue
        payload = result.get("payload_sha256")
        key = result.get("file"), result.get("container_sha256"), payload
        address = addresses.get(key, set())
        if "load" in result and "entry" in result:
            address = {(result["load"], result["entry"])}
        if len(address) != 1:
            continue
        start, entry = next(iter(address))
        signature = payload, start, entry, result.get("profile")
        if signature in signatures:
            old = result.get("context", {})
            found[signature].append(dict(protocol=relative(path, out), profile=result["profile"], launch=result.get("launch"),
                                         playable=result.get("playable"), recovery=result.get("recovery"),
                                         system_sha256=old.get("system_sha256"), kernels=old.get("kernels"),
                                         same_context=old == context))
    return found


def paired_trial(out, row, context, disk):
    path = out / "paired" / row["id"] / "result.json"
    if not path.is_file():
        return None
    result = read(path)
    summary = dict(protocol=relative(path, out), status=result["status"])
    expected = dict(id=row["id"], profile=row["profile"], primary_version=row["version"], fixture=context["fixture"],
                    game_disk_sha256=disk["game_disk_sha256"], container_sha256=row["container_sha256"],
                    payload_sha256=row["payload"], emulator_sha256=context["emulator_sha256"],
                    load=row["start"], entry=row["entry"])
    discrepancies = [key for key, value in expected.items() if result.get(key) != value]
    paired_context = result.get("context", {})
    if paired_context != {k: v for k, v in context.items() if k not in ("harness", "fixture")}:
        discrepancies.append("context")
    evidence = path.parent / result["evidence"] / "result.json"
    if not evidence.is_file() or read(evidence) != result:
        discrepancies.append("evidence")
    initial_media = {"system-flash.bin": context["system_sha256"], "flash-disk.bin": disk["game_disk_sha256"],
                     "floppy720-test.img": context["floppy_seed_sha256"]}
    if result["status"] in ("object_verified", "repeatable_visual_effect", "no_repeatable_visual_effect"):
        if len(result["arms"]) != 4 or any(
                arm.get("initial_media") != initial_media or arm.get("emulator_sha256") != context["emulator_sha256"]
                or arm.get("initial_flash_protection") != context["flash_protection"]
                or arm.get("command", "").upper() != row["command"].upper() for arm in result["arms"]):
            discrepancies.append("arms")
    if discrepancies:
        return dict(summary, status="stale", discrepancies=discrepancies)
    return dict(summary, **{key: result[key] for key in ("version", "object_proof", "visual_phases", "reason") if key in result})


def index_cases(path, key):
    if not path.is_file():
        return {}
    items = read(path)[key]
    index = {(item["installed"], item["profile"]): item for item in items}
    if len(index) != len(items):
        raise ValueError(f"Повторяется пара в индексе {path}")
    return index


def object_review(out, case, row, context):
    if case is None:
        return None
    expected = dict(installed=row["installed"], profile=row["profile"], fixture=context["fixture"],
                    payload_sha256=row["payload"], container_sha256=row["container_sha256"])
    review = dict(status=case["status"], proof=case.get("proof"), protocols={})
    for arm in ("input", "idle"):
        path = out / "play-review" / case[arm]
        review["protocols"][arm] = relative(path, out)
        if not path.is_file():
            return dict(review, status="stale")
        observed = read(path)
        if any(observed.get(key) != value for key, value in expected.items()):
            return dict(review, status="stale")
        if case["status"] == "object_verified" and (observed.get("error")
                or observed.get("launch") != "entry_and_payload_verified"
                or observed.get("command", "").upper() != row["command"].upper()):
            return dict(review, status="stale")
    return review


def visual_review(case, row):
    if case is None:
        return None
    if (case["primary_version"] != row["version"] or case["category"] not in VISUAL_LABELS
            or case["frame"] not in {frame["path"] for frame in row["frames"].values()}):
        return dict(case, status="stale")
    return dict(case, status="reviewed")


def action_review(out, case, row):
    if case is None:
        return None
    pair = row.get("paired") or {}
    directory = out / "play-review"
    expected = dict(version=pair.get("version"), primary_version=row["version"], payload_sha256=row["payload"],
                    container_sha256=row["container_sha256"])
    if (pair.get("status") not in ("repeatable_visual_effect", "object_verified")
            or any(case.get(key) != value for key, value in expected.items())
            or (directory / case["result"]).resolve() != (out / pair["protocol"]).resolve()
            or case["phase"] not in pair.get("visual_phases", [])):
        return dict(case, status="stale")
    frames = {}
    for arm, image in case["frames"].items():
        path = (directory / image["path"]).resolve()
        if not path.is_file() or sha(path.read_bytes()) != image["sha256"]:
            return dict(case, status="stale")
        frames[arm] = dict(image, path=relative(path, out))
    return dict(case, status="reviewed", frames=frames)


def recovery_review(out, case, row, context, disk):
    if case is None:
        return []
    primary = (out / "recovery-review" / case["primary"]).resolve()
    if (case["id"] != row["id"] or case["primary_version"] != row["version"]
            or primary != (out / row["protocol"]).resolve()):
        raise ValueError(f"Исходная проба повтора восстановления изменилась: {row['id']}")
    expected = dict(id=row["id"], version=row["version"], context=context, profile=row["profile"],
                    installed=row["installed"], container_sha256=row["container_sha256"],
                    payload_sha256=row["payload"], game_disk_sha256=disk["game_disk_sha256"])
    repeats = []
    for location in case["repeats"]:
        path = out / "recovery-review" / location
        repeat = read(path)
        if any(repeat.get(key) != value for key, value in expected.items()):
            raise ValueError(f"Повтор восстановления расходится с исходной пробой: {path}")
        report = {key: repeat[key] for key in ("launch", "exit", "control_file", "recovery", "boot_on_lease",
                                               "shell_stops", "integrity_view", "media_after") if key in repeat}
        repeats.append(dict(report, protocol=relative(path, out)))
    return repeats


def monitor_review(out, archive, context):
    scan = out / "monitors/findings.json"
    if not scan.is_file():
        return None
    result = read(scan)
    if result["image_sha256"] != context["disk_seed_sha256"] or set(result["games"]) != archive.keys():
        raise ValueError(f"Сканирование обращений к мониторам проведено по другому набору игр: {scan}")
    return dict(records=relative(scan, out), notes="monitors/README.md",
                external_targets=len(result["external_high_targets"]), games=len(result["games"]))


def collect(out, job, context, disk, historical):
    path = out / "trials" / job["id"] / "result.json"
    row = dict(job, status="missing", previous=historical)
    if not path.is_file():
        return row
    result = read(path)
    row["protocol"] = relative(path, out)
    expected = {key: job[key] for key in ("id", "version", "profile", "installed", "container_sha256")}
    expected.update(payload_sha256=job["payload"], context=context, game_disk_sha256=disk["game_disk_sha256"])
    problems = [key for key, value in expected.items() if result.get(key) != value]
    if result.get("outcome") == "completed":
        if result.get("command", "").upper() != job["command"].upper():
            problems.append("command")
        for key in ("emulator_sha256", "flash_protection"):
            field = "initial_flash_protection" if key == "flash_protection" else key
            if result.get(field) != context[key]:
                problems.append(field)
    directory = path.parent / result["evidence"]
    observation = directory / "observation.json"
    if not observation.is_file() or read(observation) != {k: v for k, v in result.items() if k != "attempts"}:
        problems.append("observation")
    if problems:
        return dict(row, status="stale", discrepancies=problems)
    row.update(status=result["outcome"], **{key: result[key] for key in (
        "launch", "input", "playable", "exit", "control_file", "recovery",
        "obstacle", "error", "resident_profile", "action_proof", "scenario", "started_utc",
        "graphics", "palette", "sound_quality", "integrity_unavailable", "integrity_view", "attempts") if key in result})
    row["game_key_events"] = [event for event in result.get("events", []) if "key" in event and "command" not in event]
    row["observed_integrity_changes"] = {
        phase: changed for phase, spans in result.get("integrity", {}).items()
        if (changed := [span for span in spans if span["sha256"] != span["expected_sha256"]])
    }
    media = {"system-flash.bin": context["system_sha256"], "flash-disk.bin": disk["game_disk_sha256"],
             "floppy720-test.img": context["floppy_seed_sha256"]}
    row["changed_media"] = {
        name: {"initial": media[name], "final": digest}
        for name, digest in result.get("media_after", {}).items() if digest != media[name]
    }
    row["frames"] = {name: dict(frame, path=relative(directory / frame["file"], out))
                     for name, frame in result.get("frames", {}).items() if (directory / frame["file"]).is_file()}
    row["audio"] = {name: dict(audio, path=relative(directory / audio["file"], out))
                    for name, audio in result.get("audio", {}).items() if (directory / audio["file"]).is_file()}
    screen = [frame["rgb_sha256"] for name, frame in row["frames"].items() if name in GAME_FRAMES]
    command = row["frames"].get("command", {}).get("rgb_sha256")
    row["screen_differs_from_command"] = any(digest != command for digest in screen) if screen and command else None
    row["paired"] = paired_trial(out, row, context, disk)
    return row


def describe(row):
    status = row["status"]
    if status != "completed":
        summary = LABELS.get(status, status)
        if status == "stale":
            summary += " (" + ", ".join(row["discrepancies"]) + ")"
        if "protocol" in row:
            summary += " · " + link("протокол", row["protocol"])
        return summary
    entry = LABELS.get(row["launch"], row["launch"])
    parts = [link(entry, row["protocol"])]
    visual = row.get("visual_review") or {}
    if visual.get("status") == "reviewed":
        parts.append(link(VISUAL_LABELS[visual["category"]], visual["frame"]))
    else:
        frame = next((row["frames"][name] for name in GAME_FRAMES if name in row["frames"]), None)
        if frame:
            parts.append(link("экран" if row["screen_differs_from_command"] else "кадр", frame["path"]))
    input_status = row["input"]
    parts.append({"verified": "действие подтверждено", "needs_review": "ввод подан, реакция требует просмотра",
                  "unconfirmed": "ввод не подтверждён"}.get(input_status, input_status))
    if pair := row.get("paired"):
        parts.append(link(PAIRED_LABELS.get(pair["status"], LABELS.get(pair["status"], pair["status"])), pair["protocol"]))
    if proof := row.get("object_review"):
        label = PAIRED_LABELS.get(proof["status"], LABELS.get(proof["status"], proof["status"]))
        parts.append(link(label, proof["protocols"]["input"]))
    if (action := row.get("action_review")) and action["status"] == "reviewed":
        label = "игровое действие на кадре" if action["stage"] == "level" else "переход сцены на кадре"
        parts.append(link(label, action["frames"]["input-1"]["path"]))
    recovery = row.get("recovery", "unobserved")
    parts.append(LABELS.get(recovery, recovery) + (", H: читается" if row["control_file"] else ", H: не подтверждён"))
    if row["exit"] != "unobserved":
        observed = row["exit"]
        parts.append(observed.removeprefix("vector_") + "h" if observed.startswith("vector_") else observed)
    if row["observed_integrity_changes"]:
        parts.append("расхождения кода/векторов")
    if row["changed_media"]:
        parts.append("изменились носители")
    return " · ".join(parts)


def diagnostic_links(out):
    sources = (
        ("flash-protection", "Защита системной flash", "result.json"),
        ("xonix-trace", "Трассировка XONIX", "watch-xonix.py"),
        ("zoo-trace", "Трассировка ZOO_2", "incomplete-trace.json"),
    )
    diagnostics = []
    for folder, label, fallback in sources:
        for name in ("README.md", fallback):
            path = out / folder / name
            if path.is_file():
                diagnostics.append(dict(label=label, path=relative(path, out), build="campaign"))
                break
    for path, label in (("poker-fixed/README.md", "Проверка POKER"),
                        ("zoo-fixed/README.md", "Проверка внутреннего входа ZOO")):
        if (out / path).is_file():
            diagnostics.append(dict(label=label, path=path, build="fixed"))
    return diagnostics


def render(out, archive, rows, unknown, context, monitors, diagnostics):
    mode_rows = []
    audio_rows = []
    gameplay_totals = {}
    for profile in PROFILES:
        group = [row for row in rows if row["profile"] == profile]
        mode_rows.append((profile, len(group), sum(row["status"] == "completed" for row in group),
                          sum(row.get("launch") == "entry_and_payload_verified" for row in group),
                          sum(row.get("screen_differs_from_command") is True for row in group),
                          sum((row.get("visual_review") or {}).get("category") == "game_scene"
                              and row["visual_review"]["status"] == "reviewed" for row in group),
                          sum(row.get("input") == "verified" for row in group),
                          sum((row.get("paired") or {}).get("status") == "repeatable_visual_effect" for row in group),
                          sum((row.get("paired") or {}).get("status") == "object_verified" for row in group),
                          sum((row.get("object_review") or {}).get("status") == "object_verified" for row in group),
                          sum(row.get("recovery") == "game_exit" for row in group),
                          sum(row.get("recovery") == "reset" for row in group),
                          sum(bool(row.get("control_file")) for row in group)))
        varied = sum(any(window["varied"] and window["speed"] == 1 for window in row.get("audio", {}).values())
                     for row in group)
        audio_rows.append((profile, sum(bool(row.get("audio")) for row in group), varied))
        gameplay_totals[profile] = sum(
            row.get("input") == "verified"
            or (row.get("paired") or {}).get("status") == "object_verified"
            or (row.get("object_review") or {}).get("status") == "object_verified"
            or ((row.get("action_review") or {}).get("status") == "reviewed" and row["action_review"]["stage"] == "level")
            for row in group
        )
    index = {(row["installed"], row["profile"]): row for row in rows}
    pairs = [row for row in rows if row.get("paired")]
    pair_counts = Counter(row["paired"]["status"] for row in pairs)
    paired_summary = " · ".join(f"{PAIRED_LABELS.get(status, LABELS.get(status, status))} — {n}"
                                for status, n in sorted(pair_counts.items()))
    actions = [(f'`H:/{row["installed"]}`', row["profile"], action["keys"],
                "Игровое действие" if action["stage"] == "level" else "Переход сцены", action["proof"],
                link("ввод", action["frames"]["input-1"]["path"]) + " · " + link("контроль", action["frames"]["idle-1"]["path"]))
               for row in rows if (action := row.get("action_review")) and action["status"] == "reviewed"]
    poker_notes = out / "poker-review/README.md"
    poker = (["`POKER.EXE` в MXOS и MXRF записывает в C65Ch, который в текущем BIOS содержит операнд перехода keyDecode. При запуске с историческим RAMFOS по `-RF` по этому адресу находится рабочая переменная `v_inverse`. [Трасса записи и проверка восстановления](poker-review/README.md).", ""]
             if poker_notes.is_file() else [])
    history = [(f'`H:/{row["installed"]}`', row["profile"], " · ".join(
        link(f"{item['profile']} · {item['launch']} / {item['playable']}", item["protocol"]) for item in row["previous"]))
        for row in rows if row["previous"]]
    alerts = []
    for row in rows:
        if row["status"] != "completed":
            continue
        issues = []
        recovery = row.get("recovery")
        if recovery in ("reset_failed", "no_shell") or not row["control_file"]:
            issues.append(LABELS.get(recovery, recovery) + ", H: не подтверждён")
        for phase, spans in row["observed_integrity_changes"].items():
            differences = sum(len(span["differences"]) for span in spans)
            bank = row.get("integrity_view", {}).get(phase)
            snapshot = f"{phase}, банк {bank}" if bank is not None else phase
            exact = ", ".join(f"{address:04X}h" for span in spans for address in span["differences"]) if differences <= 4 else ""
            detail = f" ({exact})" if exact else ""
            issues.append(f"{snapshot}, участков с расхождениями {len(spans)}, отличающихся байтов {differences}{detail}")
        if row["changed_media"]:
            issues.append("изменились " + ", ".join(row["changed_media"]))
        visual = row.get("visual_review") or {}
        if visual.get("status") == "reviewed" and visual["category"] in ("blank", "corrupt", "shell"):
            issues.append(link(VISUAL_LABELS[visual["category"]], visual["frame"]))
        for repeat in row.get("recovery_review", []):
            issues.append(link("повтор — " + LABELS.get(repeat["recovery"], repeat["recovery"]), repeat["protocol"]))
        if issues:
            alerts.append((f'`H:/{row["installed"]}`', row["profile"], " · ".join(issues),
                           link("протокол", row["protocol"])))
    completed = sum(row["status"] == "completed" for row in rows)
    lines = ["# Игры H:/ARCHIVE на Games-Extra", "",
             f"В каталоге FAT — {len(archive)} файл. Проверено пар — {completed} из {len(rows)}. [Машиночитаемая сводка](report.json) · [план](plan.json) · [контекст сборки](context.json).", "",
             f"SHA-256 образа Games-Extra `{context['disk_seed_sha256']}`, системного образа `{context['system_sha256']}`.", "",
             "Из корня репозитория отчёт пересобирает команда `python -X utf8 scripts/games/report-archive-resident.py`.", "",
             "Достижение точки входа проверяется вместе с телом программы. Изменение экрана считается по отличию пикселей от командной строки до запуска. Сцена, меню, текст и признаки искажения — оценки сохранённых кадров. Парная проба сравнивает повторяемость кадров с вводом и без него. Подтверждение действия объекта требует целевой проверки игровой реакции. Чтение контрольного файла H: проверяется после возвращения в NC и входа в CLI.", "",
             *table(("Режим", "Пар", "Завершено", "Точка входа", "Экран изменился", "Видна сцена", "Действие в основной пробе",
                     "Отклик экрана в парной пробе", "Объект в парной пробе", "Объект в целевой пробе",
                     "Возврат без сброса", "Возврат через сброс", "Чтение H:"), mode_rows), "",
             f"Опубликовано парных протоколов — {len(pairs)}. {paired_summary}".rstrip(), "",
             "Конкретное игровое действие подтверждено в следующих парах (сумма по трём способам проверки, каждая пара учтена один раз). "
             + ", ".join(f"{mode} — {n}" for mode, n in gameplay_totals.items()) + ".", "",
             "В таблице звука подсчитаны короткие окна PCM на скорости 1×. Постоянное значение в обоих окнах характеризует только эти моменты исполнения.", "",
             *table(("Режим", "Пар с записью", "Пар с переменным сигналом"), audio_rows), "",
             "## Результаты по играм", "",
             *table(("Путь FAT", *PROFILES), [(f"`H:/{name}`", *(describe(index[name, m]) for m in PROFILES))
                                            for name in sorted(archive)]), "",
             *(["## Разобранные реакции на ввод", "",
                *table(("Путь FAT", "Режим", "Клавиши", "Этап", "Реакция", "Кадры"), actions), ""]
               if actions else []),
             "## Наблюдаемые отклонения", "",
             *poker,
             "Сравнение кода и векторов учитывает адреса и банк, видимые в момент остановки. Фазы playing, last_observation и recovered соответствуют наблюдению в игре, последней остановке и проверке после восстановления. Возврат через сброс указан в матрице для каждой пробы.", "",
             *(table(("Путь FAT", "Режим", "Наблюдение", "Ссылка"), alerts) if alerts else ["Отклонений по этим признакам нет."]), "",
             "## Прежние протоколы", "",
             "Совпадения по SHA-256 тела, адресу загрузки и точке входа среди опубликованных протоколов стандартной кампании. Для справки включены совместимые по назначению прежние профили MX, RF и MON. Обозначение фактического профиля дано в ссылке, SHA-256 прежней системы и ядер — в машиночитаемой сводке.", "",
             *(table(("Путь FAT", "Режим", "Прежняя проба"), history) if history else ["Совпадений нет."])]
    if monitors:
        lines += ["", "## Признаки исторических мониторов", "",
                  f"Статический обход выявил {monitors['external_targets']} внешние цели в области C000h–FFFFh по набору из {monitors['games']} игр. Таблица F800h и адреса ВВ55/ВИ53 указывают на исходный SP-580 в WERTOLET и дают аналогичную гипотезу для KOSMBOJ. В ZOO и ZOO_2 найдены обращения к функциям семейства Monitor-2. В BEAT2, BEAT_3 и ALMAZ_2 найдены обращения к переменным и сервисам RAMFOS. [Разбор](monitors/README.md) · [адреса и контрольные суммы](monitors/findings.json)."]
    if unknown:
        lines += ["", "## Протоколы вне плана", "", *["- " + link(path, path) for path in unknown]]
    for path, label in (("paired/index.json", "Индекс парных проб"), ("visual/review.json", "Оценки кадров"),
                        ("play-review/README.md", "Проверки игровых объектов"),
                        ("recovery-review/README.md", "Повторные проверки восстановления"),
                        ("monitors/original-sp580/result.json", "Отдельные пробы в исходном SP-580")):
        if (out / path).is_file():
            lines += ["", link(label, path)]
    old_links = [link(item["label"], item["path"]) for item in diagnostics if item["build"] == "campaign"]
    if old_links:
        lines += ["", "## Дополнительная диагностика", "",
                  "Материалы пробы на прежней сборке BIOS из основной матрицы. " + " · ".join(old_links) + "."]
    fixed_links = [link(item["label"], item["path"]) for item in diagnostics if item["build"] == "fixed"]
    if fixed_links:
        lines += ["", "Отдельные проверки на исправленном BIOS используют новый снимок C: и исходный Games-Extra. "
                  + " · ".join(fixed_links) + "."]
    save(out / "README.md", lines)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, default=DEFAULT)
    args = parser.parse_args()
    out = args.out.resolve()
    context = read(out / "context.json")
    jobs = read(out / "plan.json")["jobs"]
    archive, disks = validate_plan(out, jobs, context)
    historical = previous_observations(out, jobs, context)
    visual = index_cases(out / "visual/review.json", "files")
    review = index_cases(out / "play-review/index.json", "cases")
    actions_path = out / "play-review/visual-actions.json"
    action_cases = {(f"ARCHIVE/{case['file']}", case["profile"]): case for case in read(actions_path)["cases"]} if actions_path.is_file() else {}
    recovery = index_cases(out / "recovery-review/index.json", "cases")
    monitors = monitor_review(out, archive, context)
    diagnostics = diagnostic_links(out)
    rows = [collect(out, job, context, disks[job["installed"]], [
        item for profile in (job["profile"], EARLIER_PROFILES[job["profile"]])
        for item in historical.get((job["payload"], job["start"], job["entry"], profile), [])])
            for job in jobs]
    for row in rows:
        if row["status"] == "completed":
            key = row["installed"], row["profile"]
            row["visual_review"] = visual_review(visual.get(key), row)
            row["object_review"] = object_review(out, review.get(key), row, context)
            row["action_review"] = action_review(out, action_cases.get(key), row)
            row["recovery_review"] = recovery_review(out, recovery.get(key), row, context, disks[row["installed"]])
    planned = {job["id"] for job in jobs}
    unknown = [relative(p, out) for stage in ("trials", "paired")
               for p in sorted(out.glob(f"{stage}/*/result.json")) if p.parent.name not in planned]
    counts = dict(Counter(row["status"] for row in rows))
    supplements = {
        stage: dict(Counter((row.get(stage) or {}).get("status", "missing") for row in rows))
        for stage in ("paired", "visual_review", "object_review", "action_review")
    }
    document(out / "report.json", dict(context=context, files=sorted(archive), counts=counts,
                                       supplements=supplements, monitors=monitors, diagnostics=diagnostics,
                                       unplanned=unknown, trials=rows))
    render(out, archive, rows, unknown, context, monitors, diagnostics)
    print(f"{len(archive)} файлов, {len(jobs)} пар: {counts}")
    return int(bool(unknown or any(row["status"] != "completed" for row in rows)
                    or any("stale" in stages for stages in supplements.values())))


if __name__ == "__main__":
    raise SystemExit(main())
