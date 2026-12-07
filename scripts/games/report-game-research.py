"""Сводка этапов исследования по закреплённому плану и текущим попыткам."""
import argparse
from collections import Counter
import json
from pathlib import Path

from campaign_review import read_review


def load(path):
    return json.loads(path.read_bytes())


def table(rows):
    widths = [max(3, *(len(row[i]) for row in rows)) for i in range(len(rows[0]))]
    return ["| " + " | ".join(cell.ljust(w) for cell, w in zip(row, widths)) + " |"
            for row in [rows[0], ["-" * w for w in widths], *rows[1:]]]


def report(out, replay=None):
    plan = load(out / "plan.json")
    if plan["protocol"] != "historical-first":
        raise ValueError("Для отчёта нужен план исследования исходной среды")
    summary = Counter()
    text = ["# Проверка игр на исходной платформе", "",
            "В таблице состояния относятся к записанному игровому интервалу. «Есть» означает зафиксированное наблюдение, «нет» — отсутствие события за интервал, «?» — отсутствие измерения. Число цветов в кадре и запись в регистр оцениваются отдельно. Восстановление обозначено по результату ожидания оболочки и чтения контрольного файла.", ""]
    labels = {"observed":"есть", "not_observed":"нет", "not_measured":"?"}
    for cohort, heading in [("system-copy", "Игры с установкой системного кода"), ("ordinary", "Остальные игры")]:
        rows = [["Файл", "RUN", "Вход", "Меню", "Уровень", "Действие", "Выход", "Цветовой регистр", "Цвет кадра",
                 "ВИ53", "ДОЗУ прямо", "Векторы ДОЗУ", "Копия", "Оболочка и TYPE", "Заключение"]]
        for job in sorted(plan["jobs"], key=lambda j: (j["installed"] or j["file"], bool(j["baseline"]))):
            if job["cohort"] != cohort or job["status"] != "ready":
                continue
            directory = out / "trials" / job["id"]
            path = directory / "result.json"
            r = load(path) if path.is_file() else {}
            name = job["installed"] or job["file"]
            if r.get("version") != job["version"]:
                rows.append([name, job["profile"], "ожидает", *(["—"] * 12)])
                continue
            summary["попыток"] += 1
            entered = r["launch"] == "entry_and_payload_verified"
            summary["входов"] += entered
            reviewed = "открыто"
            replay_path = replay / "trials" / job["id"] / "result.json" if replay else None
            if replay_path and replay_path.is_file():
                repeat = load(replay_path)
                inputs = ("id", "profile", "cohort", "scenario", "command", "source_sha256", "container_sha256",
                          "payload_sha256", "emulator_sha256", "game_disk_sha256")
                if (any(r.get(key) != repeat.get(key) for key in inputs)
                    or any(v != repeat["context"].get(k) for k, v in r["context"].items() if k != "harness")):
                    raise ValueError(f"Входы повтора расходятся с исходной пробой: {name}")
                read_review(replay_path.parent)
                r, directory, path = repeat, replay_path.parent, replay_path
                reviewed = "пройдено в повторе"
            review_path = directory / r["evidence"] / "review.json"
            if review_path.exists() and reviewed == "открыто":
                try:
                    read_review(directory)
                    reviewed = "пройдено"
                except (KeyError, OSError, TypeError, ValueError):
                    reviewed = "не пройдено"
            summary["пройдено"] += reviewed.startswith("пройдено")
            measurements, hardware = r.get("measurements", {}), r.get("hardware", {})
            conclusions = load(review_path)["checks"] if reviewed.startswith("пройдено") else {}
            def label(group, key):
                if group is measurements and key in conclusions:
                    return "подтверждено" if conclusions[key]["status"] == "pass" else "неприменимо"
                return labels.get(group.get(key, {}).get("status"), "?")
            copy = r.get("system_copy", {}).get("embedded_monitor", {}).get("matches_playing")
            rows.append([f"[{name}]({path.relative_to(out).as_posix()})", job["profile"], "да" if entered else r["launch"],
                         *(label(measurements, k) for k in ("menu", "level", "action", "exit")),
                         *(label(hardware, k) for k in ("color_register", "frame_color", "vi53", "dozu_direct", "dozu_ramfos_vectors")),
                         {True:"совпала", False:"различия", None:"—"}[copy],
                         (r.get("recovery", "?") + (" + TYPE" if r.get("control_file") else "")),
                         f"[{reviewed}]({review_path.relative_to(out).as_posix()})" if review_path.is_file() else reviewed])
        text.extend(["## " + heading, "", *table(rows), ""])
    text.extend(["## Отложенные пробы", "",
                 f"До подтверждения и регистрации исходной платформы отложено резидентных запусков: {sum(j['status'] == 'awaiting_baseline' for j in plan['jobs'])}.",
                 "", *table([["Файл", "Причина"], *[[r["installed"] or r["file"], r["reason"]] for r in plan["unresolved"]]]), ""])
    text[2:2] = [f"Попыток по текущему плану — {summary['попыток']}, входов со сверкой тела — {summary['входов']}, принятых полных заключений — {summary['пройдено']}.", ""]
    (out / "research.md").write_text("\n".join(text), encoding="utf-8")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--replay", type=Path, help="Каталог проверенного повтора внутри того же отчёта")
    args = parser.parse_args()
    report(args.out.resolve(), args.replay.resolve() if args.replay else None)
