"""Индекс зарегистрированных переходов по опубликованным пробам кампании."""

from collections import Counter
from dataclasses import dataclass
import json
from pathlib import Path
from urllib.parse import quote
import uuid

from game_abi import STANDARD

PAIR_ARMS = ("idle-1", "idle-2", "input-1", "input-2")
STATUS = {
    "complete": "полная",
    "partial": "неполная",
    "entry_not_reached": "игровой вход не достигнут",
    "unavailable": "сборка Emu80 без трассировки",
    "missing": "нет записи трассы",
    "missing_result": "проба ещё не опубликована",
    "missing_file": "файл трассы отсутствует",
    "invalid": "расхождение с протоколом",
}
ASSESSMENT = {
    "private_entry": "внутренний вход",
    "loader_return": "штатный RET загрузчика",
    "review_source": "проверить источник",
    "review_target": "проверить цель",
    "review_return": "проверить возврат",
    "written_application": "код, записанный игрой",
    "mapping_changed": "изменилась карта",
}
REGION = {
    "game": "игра",
    "system": "среда",
    "external": "внешнее отображение",
    "application_unknown": "неизвестный код приложения",
    "written_application": "код, записанный приложением",
}
CONDITION = ("NZ", "Z", "NC", "C", "PO", "PE", "P", "M")


def _read(path):
    return json.loads(path.read_text(encoding="utf-8"))


def _table(headers, rows):
    cells = [[str(value).replace("|", "\\|").replace("\n", " ") for value in row]
             for row in (headers, *rows)]
    widths = [max(3, *map(len, column)) for column in zip(*cells)]
    cells.insert(1, ["-" * width for width in widths])
    return ["| " + " | ".join(value.ljust(width) for value, width in zip(row, widths)) + " |" for row in cells]


def _link(label, path, root):
    return f"[{label}]({quote(path.relative_to(root).as_posix(), safe='/')})"


def abi_report_anchor(trial_id, arm=None):
    suffix = "-" + arm if arm else ""
    return "abi-" + trial_id + suffix


@dataclass(frozen=True)
class Run:
    key: str
    title: str
    profile: str
    protocol: Path
    directory: Path
    result: dict | None
    arm: str | None = None
    version_matches: bool = True

    @property
    def scope(self):
        return "Парная" if self.arm else "Основная"

    @property
    def label(self):
        return f"{self.title} · {self.arm}" if self.arm else self.title


def _title(record, key):
    return record.get("installed") or Path(record.get("file") or key).name


def _runs(out):
    plan_path = out / "plan.json"
    plan = {job["id"]: job for job in _read(plan_path)["jobs"]} if plan_path.is_file() else {}
    primary = {path.parent.name: (path, _read(path)) for path in (out / "trials").glob("*/result.json")}
    for key in sorted(primary.keys() | plan.keys()):
        planned = plan.get(key, {})
        protocol, result = primary.get(key, (out / "trials" / key / "result.json", None))
        record = result or planned
        directory = protocol.parent / record.get("evidence", "")
        matches = not planned.get("version") or result is None or planned["version"] == result.get("version")
        yield Run(key, _title(record, key), record.get("profile", "unknown"), protocol, directory, result,
                  version_matches=matches)

    paired = out / "paired"
    index = paired / "index.json"
    expected = {item["id"]: item for item in _read(index).get("cases", []) if item.get("selection") == "applicable"} if index.is_file() else {}
    published = {p.parent.name: (p, _read(p)) for p in paired.glob("*/result.json")}
    for key in sorted(published.keys() | expected.keys()):
        protocol, result = published.get(key, (paired / key / "result.json", None))
        initial = primary.get(key, (None, {}))[1]
        record = result or expected[key]
        title = _title(initial or record, key)
        arm_reports = {arm["arm"]: arm for arm in record.get("arms", [])}
        arms = tuple(dict.fromkeys((*record.get("arm_order", PAIR_ARMS), *arm_reports)))
        matches = (not result or not initial or result.get("primary_version") == initial.get("version")
                   or "primary_version" not in result)
        for arm in arms:
            directory = protocol.parent / record.get("evidence", "") / arm
            observation = directory / "observation.json"
            href = observation if observation.is_file() else protocol
            yield Run(key, title, record.get("profile", "unknown"), href, directory, arm_reports.get(arm), arm, matches)


def _trace(run):
    if run.result is None:
        detail = "нет отдельного запуска" if run.arm and run.protocol.is_file() else ""
        return "missing_result", detail, None, {}
    if not run.version_matches:
        return "invalid", "версия исходной пробы изменилась", None, {}
    claim = run.result.get("abi_trace") or {}
    status = claim.get("status", "missing")
    filename = claim.get("file")
    if not filename:
        if status in ("started", "partial", "complete"):
            return "partial" if status == "started" else "missing_file", "нет сохранённого файла", None, {}
        return status, claim.get("reason", ""), None, {}
    path = run.directory / filename
    if not path.is_file():
        return "missing_file", filename, None, {}
    try:
        trace = _read(path)
        edges = trace["events"]
        counts = Counter()
        for edge in edges:
            count = edge["count"]
            if type(count) is not int or count < 1:
                raise ValueError("счётчик дуги должен быть положительным целым")
            counts[edge["assessment"]] += count
        command = run.result.get("command")
        if (trace["version"] not in (1, 2) or trace["profile"] != run.profile or trace["status"] != status
                or trace["payload_sha256"] != run.result.get("payload_sha256")
                or (command and trace.get("command") != command)
                or sum(counts.values()) + trace["dropped"] != trace["transitions"]
                or trace["unique_edges"] != len(edges) or counts != trace["counts"]
                or any(claim.get(key) != trace.get(key)
                       for key in ("instructions", "transitions", "counts", "dropped", "unique_edges"))):
            raise ValueError("различаются версия формата, профиль, тело или счётчики")
    except (OSError, KeyError, TypeError, ValueError) as error:
        return "invalid", str(error), path, {}
    details = []
    if trace["version"] == 1:
        details.append("версия 1 без атрибуции записанного кода")
    for field, label in (("dropped", "потеряно переходов"), ("writes_dropped", "потеряно записей RAM"),
                         ("interrupt_count", "прерываний"), ("hook_count", "подмен инструкций")):
        if value := trace.get(field):
            details.append(f"{label} {value}")
    if trace.get("incomplete_mapping"):
        details.append("физическая карта определена частично")
    if trace.get("stopped_by") not in (None, "stop"):
        details.append(f"остановка {trace['stopped_by']}")
    return status, " · ".join(details), path, trace


def _hex(value):
    return f"{value:04X}h" if value is not None else "—"


def _operation(edge):
    code = edge["opcode"]
    flow, taken = edge["flow_kind"], edge.get("taken")
    pattern = code & 0xC7
    if taken is not None and pattern in (0xC0, 0xC2, 0xC4):
        name = {0xC0: "R", 0xC2: "J", 0xC4: "C"}[pattern] + CONDITION[(code >> 3) & 7]
        return name + (" (взят)" if taken else " (не взят, следующий PC)")
    if flow == "restart":
        return f"RST {(code >> 3) & 7}"
    return {"call": "CALL", "jump": "JMP", "return": "RET", "indirect_jump": "PCHL",
            "fallthrough": "следующая команда"}.get(flow, flow) + f" ({code:02X}h)"


def _physical(memory):
    address = f"{memory['device']}+{_hex(memory.get('offset'))}" if memory.get("device") else "устройство не определено"
    chain = " → ".join(f"{layer['device']} p{layer['page']}" for layer in memory.get("map", []))
    return (address + (f" · {chain}" if chain else "") + (" · карта неполна" if memory.get("truncated") else ""))


def _edge_details(edge):
    source, target = edge["source_region"], edge["target_region"]
    source_pages = {layer["device"]: layer["page"] for layer in edge["source_memory"].get("map", [])}
    target_pages = {layer["device"]: layer["page"] for layer in edge["target_memory"].get("map", [])}
    remapped = [f"{name} p{source_pages[name]}→p{target_pages[name]}" for name in sorted(source_pages.keys() & target_pages.keys())
                if source_pages[name] != target_pages[name]]
    entry = edge.get("entry", {})
    parts = [ASSESSMENT.get(edge["assessment"], edge["assessment"]),
             f"{REGION.get(source, source)} → {REGION.get(target, target)}"]
    if entry.get("name"):
        parts.append(entry["name"])
    if entry.get("classification") == "mapping_changed":
        parts.append("цель в другой физической карте")
    if remapped:
        parts.append(", ".join(remapped))
    if edge.get("source_sp") is not None:
        parts.append(f"SP={_hex(edge['source_sp'])}")
    return " · ".join(parts)


def write_abi_report(out):
    """Записать abi-trace.md из текущих результатов и вернуть путь к нему."""
    out = Path(out).resolve()
    observations = list(_runs(out))
    if not observations:
        return None
    coverage, exceptions, loader_returns = [], [], []
    totals, public, private = Counter(), Counter(), Counter()
    private_runs = {}
    for run in sorted(observations, key=lambda row: (bool(row.arm), row.title.casefold(), row.profile, row.key, row.arm or "")):
        status, detail, path, trace = _trace(run)
        labels = []
        if run.protocol.is_file():
            labels.append(_link("проба", run.protocol, out))
        if path:
            labels.append(_link("трасса JSON", path, out))
        links = " · ".join(labels) or "—"
        anchor = abi_report_anchor(run.key, run.arm)
        monitor = trace.get("monitor")
        profile = f"{run.profile} · {monitor}" if monitor else run.profile
        totals[run.scope, profile, status] += 1
        caption = f'<a id="{anchor}"></a>{run.label}'
        counts = trace.get("counts", {})
        coverage.append((caption, run.scope, profile, STATUS.get(status, status), trace.get("instructions", "—"),
                         trace.get("transitions", "—"), counts.get("standard_abi", 0) if trace else "—",
                         counts.get("private_entry", 0) if trace else "—",
                         sum(n for k,n in counts.items() if k.startswith("review_")) if trace else "—",
                         counts.get("loader_return", 0) if trace else "—",
                         detail or "—", links))
        for edge in trace.get("events", []):
            if edge["assessment"] == "standard_abi":
                name = edge.get("entry", {}).get("name") or "—"
                public[run.scope, profile, edge["target_pc"], name] += edge["count"]
                continue
            if edge["assessment"] == "private_entry":
                group = (run.scope, profile, edge["target_pc"], edge["entry"]["name"] or "—")
                private[group] += edge["count"]
                private_runs.setdefault(group, set()).add((run.title, anchor))
            row = (f"[{run.label}](#{anchor}) · {links}", profile, _hex(edge["source_pc"]),
                   _operation(edge), _hex(edge["target_pc"]), edge["count"], _physical(edge["source_memory"]),
                   _physical(edge["target_memory"]), _edge_details(edge))
            (loader_returns if edge["assessment"] == "loader_return" else exceptions).append(row)
    headers = ("Проба и свидетельства", "Профиль", "PC", "Операция", "Цель", "Раз",
               "Физический источник", "Физическая цель", "Наблюдение")
    private_rows = []
    for group, count in sorted(private.items()):
        scope, profile, address, name = group
        links = ", ".join(f"[{title}](#{anchor})" for title, anchor in sorted(private_runs[group]))
        other_names = {}
        for mode, entries in STANDARD.items():
            if address in entries:
                other_names.setdefault(entries[address][0], []).append(mode)
        other = " · ".join(f"{'/'.join(modes)} {symbol}" for symbol, modes in other_names.items())
        private_rows.append((scope, profile, _hex(address), name, other or "—", count, links))
    lines = ["# Исполненные переходы игр", "",
             "Учитываются сохранённые интервалы выполнения после подтверждённого входа. Счётчик показывает число исполнений дуги. Основные запуски и отдельные плечи парных проверок подсчитаны раздельно. Физические устройства, их смещения и цепочки выбора страниц взяты из трассы Emu80.", "",
             "Неполная трасса охватывает только сохранённые дуги. Внутренний вход, исполнение записанного игрой кода или переход в другое отображение требуют интерпретации в карте соответствующей пробы.", "",
             "## Охват", "",
             *_table(("Тип", "Профиль", "Состояние", "Запусков"),
                     [(scope, profile, STATUS.get(status, status), count)
                      for (scope, profile, status), count in sorted(totals.items())]), "",
             "## Прямые обращения к внутренним адресам", "",
             *(_table(("Тип", "Профиль", "Цель", "Имя", "Публичный вход в других ABI", "Исполнений", "Пробы"), private_rows) if private_rows else
               ["В опубликованных интервалах прямых обращений к внутренним адресам не обнаружено."]), "",
             "## Пробы", "",
             *_table(("Игра и запуск", "Тип", "Профиль", "Трасса", "Команд CPU", "Переходов",
                      "Публичный ABI", "Внутренние", "На разбор", "RET загрузчика", "Причина или ограничение", "Протоколы"), coverage), "",
             "## Нестандартные дуги и дуги для проверки", "",
             *(_table(headers, exceptions) if exceptions else ["Таких дуг в опубликованных трассах нет."]), "",
             "## Штатный RET загрузчика", "",
             *(_table(headers, loader_returns) if loader_returns else ["Штатный RET в сохранённых интервалах не зарегистрирован."]), "",
             "## Публичные входы ABI", "",
             *(_table(("Тип", "Профиль", "Адрес", "Имя", "Исполнений"),
                      [(scope, profile, _hex(address), name, count)
                       for (scope, profile, address, name), count in sorted(public.items())]) if public
               else ["Исполнения публичных входов не зарегистрированы."])]
    path = out / "abi-trace.md"
    temporary = path.with_suffix("." + uuid.uuid4().hex + ".tmp")
    try:
        temporary.write_text("\n".join(lines) + "\n", encoding="utf-8")
        temporary.replace(path)
    finally:
        temporary.unlink(missing_ok=True)
    return path
