"""Проверка заключения о родном запуске и регистрация исходной платформы."""
import argparse
from contextlib import contextmanager
import csv
import hashlib
import io
import json
import os
from pathlib import Path, PurePosixPath
import re
import sys
import tempfile


ROOT = Path(__file__).resolve().parents[2]
CATALOG = ROOT / "assets/games/catalog.csv"
PLATFORMS = {"MON": "STD+MON", "RF": "RAMFOS", "MX": "MX"}
CHECKS = {
    "menu": "no_menu",
    "level": None,
    "action": None,
    "exit": "no_game_exit",
    "color_register": "no_color_register_use",
    "frame": None,
    "pit8253": "no_pit8253_use",
    "dos_direct": "no_direct_dos_use",
    "dos_ramfos": "no_ramfos_dos_use",
}
SYSTEM_COPY_CHECKS = {"installed_execution": None, "kernel_integrity": None}
HARDWARE_CHECKS = {
    "color_register": "color_register",
    "pit8253": "vi53",
    "dos_direct": "dozu_direct",
    "dos_ramfos": "dozu_ramfos_vectors",
}
LEVEL_FRAMES = {"before", "idle", "after", "dealt", "moved"}
MENU_FRAMES = {"title", "wait-5500", "wait-12000"}
BINDING = ("id", "file", "profile", "version", "source_sha256", "payload_sha256", "container_sha256", "evidence")
SHA = re.compile(r"[0-9a-f]{64}")
ATTEMPT = re.compile(r"attempt-[0-9a-f]{12}")


def require(condition, reason):
    if not condition:
        raise ValueError(reason)


def digest(data):
    return hashlib.sha256(data).hexdigest()


def artifact(directory, name):
    require(isinstance(name, str) and name and "\\" not in name, "Неверное имя артефакта")
    relative = PurePosixPath(name)
    require(not relative.is_absolute() and ".." not in relative.parts and relative.as_posix() == name,
            f"Неверный путь артефакта: {name}")
    path = (directory / name).resolve()
    require(path.is_relative_to(directory.resolve()) and path.is_file(), f"Нет артефакта: {name}")
    data = path.read_bytes()
    require(data, f"Пустой артефакт: {name}")
    return data


def load_trial(directory):
    result_raw = artifact(directory, "result.json")
    result = json.loads(result_raw)
    binding = {name: result[name] for name in BINDING}
    require(binding["id"] == directory.name, "Имя каталога расходится с ID пробы")
    for name in ("version", "source_sha256", "payload_sha256", "container_sha256"):
        require(SHA.fullmatch(binding[name]), f"Неверный SHA-256 в поле {name}")
    require(ATTEMPT.fullmatch(binding["evidence"]), "Неверное имя попытки")
    attempt = directory / binding["evidence"]
    require(attempt.resolve() == directory.resolve() / binding["evidence"], "Каталог попытки перенаправлен")
    observation_raw = artifact(attempt, "observation.json")
    observation = json.loads(observation_raw)
    attempts = result["attempts"]
    require(attempts and attempts[-1]["evidence"] == binding["evidence"]
            and attempts[-1]["outcome"] == result["outcome"]
            and observation == {k: v for k, v in result.items() if k != "attempts"},
            "Результат расходится с наблюдением текущей попытки")
    binding.update(cohort=result.get("cohort"), installed=result.get("installed"), baseline=result.get("baseline"),
                   result_sha256=digest(result_raw), observation_sha256=digest(observation_raw))
    return result, attempt, binding


def allowed_platforms(binding):
    profile = binding["profile"]
    if binding["baseline"] or profile not in PLATFORMS:
        return (None,)
    if profile == "MON":
        return ("STD+MON", "STD")
    return (PLATFORMS[profile],)


def checks_for(binding):
    return CHECKS | SYSTEM_COPY_CHECKS if binding["cohort"] == "system-copy" else CHECKS


def template(binding):
    return dict(schema=1, **binding, reviewer="", platform=allowed_platforms(binding)[0],
                checks={name: dict(status="unknown", note="", artifacts={}) for name in checks_for(binding)})


def validate_review(review, attempt, binding):
    require(type(review["schema"]) is int and review["schema"] == 1
            and all(review[k] == v for k, v in binding.items()),
            "Заключение относится к другому результату или попытке")
    require(review["platform"] in allowed_platforms(binding), "Платформа противоречит профилю")
    required_checks = checks_for(binding)
    require(set(review["checks"]) == set(required_checks), "Неполный набор пунктов заключения")
    verified = {}
    for name, na_reason in required_checks.items():
        check = review["checks"][name]
        status = check["status"]
        require(status in ("pass", "fail", "unknown", "not_applicable"), f"{name}: неверный статус")
        if status == "not_applicable":
            require(na_reason and check.get("reason") == na_reason, f"{name}: недопустимое основание Н/П")
        references = check["artifacts"]
        require(isinstance(references, dict), f"{name}: нужен словарь имён файлов и SHA-256")
        if status != "unknown":
            require(check["note"].strip() and references, f"{name}: нужны пояснение и доказательства")
        for path, expected in references.items():
            if path not in verified:
                require(path != "review.json", "Заключение не может ссылаться на себя")
                verified[path] = digest(artifact(attempt, path))
            require(verified[path] == expected, f"{name}: SHA-256 артефакта изменился: {path}")
    return all(c["status"] in ("pass", "not_applicable") for c in review["checks"].values())


def check_system_copy(result, checks, attempt):
    copy = result["system_copy"]
    expected = result["platform_hypothesis"].get("embedded_monitor")
    if expected:
        require(copy.get("embedded_monitor", {}).get("matches_playing") is True
                and copy["snapshots"]["playing"]["sha256"] == expected["sha256"],
                "Установленный монитор расходится с байтами внутри нагрузки")
    trace_name = result["abi_trace"]["file"]
    require(result["abi_trace"]["status"] == "complete" and trace_name in checks["installed_execution"]["artifacts"],
            "Нужна полная трасса записи и исполнения")
    trace = json.loads(artifact(attempt, trace_name))
    require(trace["status"] == "complete" and trace["payload_sha256"] == result["payload_sha256"]
            and trace["command"] == result["command"], "Трасса относится к другой нагрузке или запуску")
    physical = {}
    for kind in ("writes", "execution"):
        evidence = copy[kind]
        ranges = evidence["requested_ranges"]
        require(ranges and all(0xC000 <= start < end <= 0xD000 for start, end in ranges),
                "Перенос выходит за измеренную область трассы")
        rows = [r for r in trace["overlay_" + kind]
                if r["device"].endswith(".upperRam") and any(start <= r["address"] < end for start, end in ranges)]
        require(evidence["status"] == "observed" and evidence["file"] == trace_name
                and len(rows) == evidence["count"] and rows,
                "Нет подтверждения измерения записи или исполнения в физической RAM")
        physical[kind] = {(r["device"], r["offset"]) for r in rows}
    require(physical["writes"].intersection(physical["execution"]),
            "Запись и исполнение не совпадают по физическому адресу")
    integrity = result["integrity"]
    recovery = copy["recovery"]
    require(recovery["status"] == "observed" and recovery["method"] == result["recovery"]
            and recovery["method"] in ("game_exit", "reset")
            and all(integrity.get(phase) for phase in ("entry", "playing", "recovered", "dos_after")),
            "Нет сравнения системного ядра до и после игры или восстановления")
    for phase in ("before_run", "entry", "playing", "recovered"):
        snapshot = copy["snapshots"][phase]
        name = snapshot["file"]
        data = artifact(attempt, name)
        require(name in checks["kernel_integrity"]["artifacts"] and snapshot["address"] == 0xC000
                and snapshot["size"] == len(data) == 0x1000 and snapshot["sha256"] == digest(data),
                f"Нет подтверждённого снимка системной памяти: {phase}")


def paired_level(result, checks, attempt):
    pair_name, frame_name = "paired-result.json", "paired-level.png"
    if pair_name not in checks["action"]["artifacts"]:
        return False
    require({pair_name, frame_name} <= checks["level"]["artifacts"].keys(),
            "Нужны парная проба и её кадр управляемого экрана")
    pair = json.loads(artifact(attempt, pair_name))
    require(pair["primary_version"] == result["version"] and pair["status"] == "object_verified" and pair["object_proof"],
            "Нет подтверждённого парного действия для этой версии")
    for field in ("id", "file", "profile", "container_sha256", "payload_sha256", "game_disk_sha256", "emulator_sha256"):
        require(pair[field] == result[field], "Парная проба другого маршрута: " + field)
    require(all(result["context"].get(k) == v for k,v in pair["context"].items()), "Изменились условия парной пробы")
    arms = {arm["arm"]:arm for arm in pair["arms"]}
    require(set(arms) == {"input-1","input-2","idle-1","idle-2"}, "Неполная парная проба")
    pixels = digest(artifact(attempt, frame_name))
    return any(cp["png_sha256"] == pixels for arm in ("input-1","input-2")
               for phase,cp in arms[arm]["checkpoints"].items()
               if phase in ("first-level","before") or phase.startswith("action-"))


def confirmed(result, review, attempt, binding):
    require(validate_review(review, attempt, binding), "Есть неподтверждённые или неуспешные проверки")
    require(result["outcome"] == "completed" and result["launch"] == "entry_and_payload_verified",
            "Вход и нагрузка не подтверждены")
    require(result.get("control_file") is True and result.get("integrity", {}).get("dos_after"),
            "Нет контрольного чтения файла и проверки банкового DOS")
    integrity = result["integrity"]
    clean_phases = ("recovered", "dos_after") if binding["cohort"] == "system-copy" else integrity
    require(all(block["sha256"] == block["expected_sha256"]
                for phase in clean_phases for block in integrity.get(phase, [])),
            "Обнаружена порча кода или векторов")
    checks = review["checks"]
    if checks["exit"]["status"] == "pass":
        require(result.get("recovery") == "game_exit" and result.get("exit") != "unobserved",
                "Нет наблюдения штатного выхода")
    if binding["cohort"] is not None:
        measurements = result.get("measurements", {})
        for check in ("menu", "exit"):
            if checks[check]["status"] == "not_applicable":
                require(measurements.get(check, {}).get("status") != "observed",
                        f"{check}: неприменимость противоречит измерению")
        for check, key in HARDWARE_CHECKS.items():
            status = result.get("hardware", {}).get(key, {}).get("status")
            judgment = checks[check]["status"]
            if judgment == "pass":
                require(status == "observed", f"{check}: нет положительного измерения")
            elif check == "dos_ramfos" and binding["profile"] in ("MON", "STD", "MX"):
                require(status != "observed", f"{check}: неприменимость противоречит измерению")
            else:
                require(status == "not_observed", f"{check}: неприменимость требует измерения без обращений")
    frame_meta = result.get("frames", {})
    frames = {name: f["file"] for name, f in frame_meta.items()}
    game_frames = {path for name, path in frames.items() if name in LEVEL_FRAMES | MENU_FRAMES}
    require(any(name.endswith(".png") and artifact(attempt, name).startswith(b"\x89PNG\r\n\x1a\n")
                for name in game_frames.intersection(checks["frame"]["artifacts"])),
            "Заключение о кадре должно ссылаться на кадр из наблюдения")
    if binding["cohort"] is not None:
        names = {path for name, path in frames.items() if name in LEVEL_FRAMES}
        paired = paired_level(result, checks, attempt)
        require(paired or names.intersection(checks["level"]["artifacts"]), "Нет кадра сыгранного уровня")
        object_proof = result.get("action_proof") and "observation.json" in checks["action"]["artifacts"]
        visual_proof = set(("before", "idle", "after")) <= frames.keys() and all(
            frames[name] in checks["action"]["artifacts"] for name in ("before", "idle", "after"))
        if visual_proof:
            visual_proof = frame_meta["after"]["rgb_sha256"] != frame_meta["idle"]["rgb_sha256"]
        require(paired or object_proof or visual_proof, "Для действия нужны измерение объекта или кадры до, в покое и после")
    if binding["cohort"] == "system-copy":
        check_system_copy(result, checks, attempt)


def evidence_marker(review):
    return f"[campaign-review:{digest(json.dumps(review, ensure_ascii=False, sort_keys=True).encode())}]"


def source_name(file):
    name = file.removeprefix("assets/games/")
    rel = PurePosixPath(name)
    require(name != file and name and "\\" not in name and not rel.is_absolute()
            and ".." not in rel.parts and rel.as_posix() == name, "Неверное имя файла исходника")
    return name


def csv_source(catalog, binding):
    name = source_name(binding["file"])
    require(digest(artifact(catalog.parent, name)) == binding["source_sha256"], "SHA-256 исходника изменился")
    raw = catalog.read_bytes()
    lines = io.StringIO(raw.decode("utf-8-sig"), newline="").readlines()
    reader = csv.reader(lines, strict=True)
    header = next(reader)
    indices = {field: header.index(field) for field in ("File", "Platform", "Evidence")}
    matches = []
    start = reader.line_num
    for row in reader:
        end = reader.line_num
        if row:
            require(len(row) == len(header), f"Неверное число полей в строке {start + 1}")
            if row[indices["File"]] == name:
                matches.append((start, end, row))
        start = end
    require(len(matches) == 1, f"В каталоге нужна ровно одна строка с именем {name}")
    return raw, lines, indices, matches[0]


def read_review(directory):
    result, attempt, binding = load_trial(directory)
    review = json.loads(artifact(attempt, "review.json"))
    confirmed(result, review, attempt, binding)
    return review, binding


def native_review(directory):
    review, binding = read_review(directory)
    require(review["platform"] is not None, "Нужна родная проба исходной нагрузки")
    return review, binding


def registered_baseline(directory, version, record, catalog_platform):
    """Вернуть готовность точной родной пробы и причину для плана резидентных запусков."""
    try:
        review, binding = native_review(directory)
        require(binding["version"] == version, "Версия родной пробы изменилась")
        for field, column in (("file", "file"), ("source_sha256", "sha256"), ("payload_sha256", "payload_sha256")):
            require(binding[field] == record[column], f"Исходник в инвентаризации изменился: {column}")
        _, _, columns, (_, _, row) = csv_source(CATALOG, binding)
        platform, evidence = row[columns["Platform"]], row[columns["Evidence"]]
        require(platform == record["catalog"]["Platform"] and platform in allowed_platforms(binding)
                and (review["platform"] == catalog_platform == platform
                     or (binding["profile"] == "MON" and catalog_platform in ("STD", "STD+MON"))),
                "Исходная платформа ещё не зарегистрирована или инвентаризация устарела")
        require(evidence == record["catalog"]["Evidence"] and evidence_marker(review) in evidence,
                "Заключение ещё не зарегистрировано или инвентаризация устарела")
    except (OSError, ValueError, TypeError, KeyError, AttributeError, StopIteration, csv.Error) as error:
        return False, str(error)
    return True, "Родной запуск подтверждён и зарегистрирован"


@contextmanager
def locked(path):
    with path.open("a+b") as lock:
        if os.name == "nt":
            import msvcrt
            lock.seek(0)
            msvcrt.locking(lock.fileno(), msvcrt.LK_LOCK, 1)
        else:
            import fcntl
            fcntl.flock(lock.fileno(), fcntl.LOCK_EX)
        yield


def write_atomic(path, data):
    with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as stream:
        temporary = Path(stream.name)
        try:
            stream.write(data)
            stream.close()
            temporary.replace(path)
        finally:
            temporary.unlink(missing_ok=True)


def register(directory, catalog):
    with locked(directory / "work.lock"):
        review, binding = native_review(directory)
        # Блокировка отдельна от CSV, который заменяется атомарно.
        lock_dir = ROOT / ".local" / "campaign-review"
        lock_dir.mkdir(parents=True, exist_ok=True)
        with locked(lock_dir / (digest(os.fsencode(os.path.normcase(catalog))) + ".lock")):
            raw, lines, indices, (start, end, row) = csv_source(catalog, binding)
            platform, evidence = indices["Platform"], indices["Evidence"]
            old_platform = row[platform]
            marker = evidence_marker(review)
            same_platform = old_platform == review["platform"] or (
                binding["profile"] == "MON" and old_platform in allowed_platforms(binding))
            mx_refined = old_platform == "MX" and binding["profile"] == "RF" and review["platform"] == "RAMFOS"
            require(old_platform in ("", "Unknown") or same_platform or mx_refined,
                    f"В каталоге уже указана другая платформа: {old_platform}")
            old_evidence = row[evidence]
            if not same_platform:
                row[platform] = review["platform"]
            location = directory / binding["evidence"] / "review.json"
            link = location.relative_to(ROOT).as_posix() if location.is_relative_to(ROOT) else directory.name
            confirmed_text = f"Проверен RUN -{binding['profile']}. {link} {marker}"
            if same_platform and confirmed_text in old_evidence:
                return
            prefix = old_evidence.replace(marker, "").replace("Адрес загрузки и среда запуска пока не установлены.", "").strip()
            row[evidence] = (prefix + " " + confirmed_text).strip()
            newline = "\r\n" if lines[end - 1].endswith("\r\n") else "\n"
            target = io.StringIO(newline="")
            csv.writer(target, lineterminator=newline).writerow(row)
            line = target.getvalue()
            if not lines[end - 1].endswith(("\r", "\n")):
                line = line.removesuffix(newline)
            encoding = "utf-8-sig" if raw.startswith(b"\xef\xbb\xbf") else "utf-8"
            require(catalog.read_bytes() == raw, "Каталог изменился во время регистрации")
            write_atomic(catalog, ("".join(lines[:start]) + line + "".join(lines[end:])).encode(encoding))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    help_text = {
        "template": "Вывести шаблон для текущей попытки",
        "attach": "Прикрепить заключение и сверить артефакты",
        "check": "Проверить итог заключения для текущей попытки",
        "register": "Зарегистрировать подтверждённую исходную платформу",
    }
    for name, description in help_text.items():
        command = commands.add_parser(name, help=description)
        command.add_argument("trial", type=Path)
        if name == "attach":
            command.add_argument("review", type=Path)
        if name == "register":
            command.add_argument("--catalog", type=Path, default=CATALOG)
    args = parser.parse_args()
    try:
        if args.command == "register":
            register(args.trial.resolve(), args.catalog.resolve())
        elif args.command == "check":
            read_review(args.trial.resolve())
        elif args.command == "template":
            _, _, binding = load_trial(args.trial.resolve())
            print(json.dumps(template(binding), ensure_ascii=False, indent=2))
        else:
            with locked(args.trial / "work.lock"):
                _, attempt, binding = load_trial(args.trial.resolve())
                review = json.loads(args.review.read_text("utf-8-sig"))
                validate_review(review, attempt, binding)
                write_atomic(attempt / "review.json", (json.dumps(review, ensure_ascii=False, indent=2) + "\n").encode())
    except (OSError, ValueError, TypeError, KeyError, AttributeError, StopIteration, csv.Error) as error:
        print(f"Заключение: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
