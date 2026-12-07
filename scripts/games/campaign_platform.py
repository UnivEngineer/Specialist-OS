"""Выбор исходной среды по реестру и атрибуции точной нагрузки."""
import json
import hashlib
from pathlib import Path


NATIVE_BUILDS = {
    "assets/games/families/almaz-2/builds/almaz2-mx.exe",
    "assets/games/families/almaz-2/builds/almaz2-mx-optimized.exe",
    "assets/games/families/exolon/builds/exolon-mxos2-optimized.exe",
}
CATALOG_PLATFORMS = {"MON": "STD+MON", "RF": "RAMFOS", "NATIVE": "MXOS", "SP580": "SP-580"}
ROOT = Path(__file__).resolve().parents[2]


def installs_monitor(record):
    """Проверить загрузчик Lafan, копирующий вложенный монитор на C000h."""
    try:
        path = ROOT / record["body_file"]
        start, size = record["body_offset"], record["payload_bytes"]
        body = path.read_bytes()[start:start + size]
        if hashlib.sha256(body).hexdigest() != record["payload_sha256"] or len(body) != size:
            return False
        loader = int.from_bytes(body[1:3], "little") - record["load"]
        if (record["entry"] != record["load"] or body[:1] != b"\xc3" or loader < 0
                or len(body) < loader + 101 + 4096):
            return False
        pattern = (body[loader + 17] == 0x21
                and int.from_bytes(body[loader + 18:loader + 20], "little") == loader + 100 + record["load"]
                and body[loader + 20] == 0x23
                and body[loader + 21:loader + 27] == bytes.fromhex("01 ff 0f 11 00 c0")
                and body[loader + 27] == 0xcd
                and int.from_bytes(body[loader + 28:loader + 30], "little") == loader + 54 + record["load"]
                and body[loader + 54:loader + 64] == bytes.fromhex("7e 12 23 13 78 b1 0b c2")
                + (loader + 54 + record["load"]).to_bytes(2, "little")
                and body[loader + 64] == 0xc9
                and body[loader + 109:loader + 112] == bytes.fromhex("32 e3 ff"))
        if pattern:
            offset = loader + 101
            return dict(start=0xC000, end=0xCFFF, payload_offset=offset,
                        sha256=hashlib.sha256(body[offset:offset+4096]).hexdigest())
        return None
    except (KeyError, OSError, TypeError, ValueError, OverflowError):
        return False


def load_attribution(path):
    """Прочитать необязательный platforms.json и сгруппировать записи по SHA тела."""
    if path is None:
        return {}
    rows = json.loads(Path(path).read_text(encoding="utf-8-sig"))
    if not isinstance(rows, list):
        raise ValueError("Атрибуция должна быть списком записей")
    index = {}
    for row in rows:
        digest = row.get("sha256")
        if not isinstance(digest, str) or len(digest) != 64 or any(c not in "0123456789abcdefABCDEF" for c in digest):
            raise ValueError("В атрибуции указан неверный SHA-256 нагрузки")
        index.setdefault(digest.lower(), []).append(row)
    return index


def confirmed_system_copy(row):
    """Принять только явно подтверждённые запись и исполнение общего диапазона."""
    copy = row.get("system_copy")
    if not isinstance(copy, dict):
        return False
    start, end = copy.get("start"), copy.get("end")
    destination = copy.get("destination")
    return (type(start) is int and type(end) is int and type(destination) is int
            and 0xC000 <= start <= destination <= end <= 0xFFFF
            and copy.get("write_verified") is True and copy.get("execute_verified") is True)


def choose_platform(record, attribution):
    """Вернуть среду, степень уверенности и основание; конфликт оставить на разбор."""
    catalog = record.get("catalog") or {}
    platform = str(catalog.get("Platform") or "").strip().upper()
    mode = str(catalog.get("RunMode") or "").strip().upper()
    archive = str(catalog.get("ArchiveProfile") or "").strip().lower()
    filename = str(record.get("file") or "").replace("\\", "/").lower()
    if not filename.startswith("assets/games/"):
        filename = "assets/games/" + filename.lstrip("/")

    strong, probable = {}, {}

    def offer(group, source, reason):
        group.setdefault(source, []).append(reason)

    if filename in NATIVE_BUILDS and mode == "NATIVE":
        offer(strong, "NATIVE", "сборка MXOS2 из исходников")
    if "[campaign-review:" in str(catalog.get("Evidence", "")):
        if platform in ("STD", "STD+MON", "RAMFOS"):
            offer(strong, "RF" if platform == "RAMFOS" else "MON", "родная проба зарегистрирована")
    if "sp580" in archive.replace("-", ""):
        offer(strong, "SP580", "архивный профиль SP-580")
    elif archive in ("r6_0000.mon", "spmx.rom"):
        offer(probable, "RF", "архивный профиль RAMFOS")
    if mode in ("STD", "MON") and platform in ("STD", "STD+MON"):
        offer(strong, "MON", "режим и платформа реестра")
    elif mode in ("RF", "MXRF") and platform in ("MX", "RAMFOS"):
        offer(strong, "RF", "режим RAMFOS в реестре")
    elif mode == "MX" and platform == "MX":
        offer(probable, "RF", "MX в реестре; RAMFOS предполагается")

    digest = record.get("payload_sha256")
    valid_digest = (isinstance(digest, str) and len(digest) == 64
                    and all(c in "0123456789abcdefABCDEF" for c in digest))
    hits = (attribution or {}).get(digest.lower(), []) if valid_digest else []
    attributed_copy = any(confirmed_system_copy(row) or (
        row.get("confidence") == "уверенно" and row.get("abi") == "свой модифицированный Monitor-2"
        and row.get("launch_environment") == "MX / RAMFOS") for row in hits)
    embedded = installs_monitor(record)
    self_installs = attributed_copy or bool(embedded)
    if self_installs:
        offer(strong, "RF", "игра устанавливает исполняемый код в системную RAM")
    for row in hits:
        hardware = row.get("hardware")
        abi = row.get("abi") or ""
        launch = row.get("launch_environment") or ""
        source = None
        if hardware in ("STD", "вероятно STD"):
            source = "MON"
        elif hardware == "MX" and ("RAMFOS" in abi or "RAMFOS" in launch):
            source = "RF"
        elif hardware == "SP-580":
            source = "SP580"
        confidence = row.get("confidence")
        if self_installs and source == "MON" and confirmed_system_copy(row):
            source = None
        if source and confidence in ("уверенно", "вероятно"):
            group = strong if confidence == "уверенно" and hardware != "вероятно STD" else probable
            offer(group, source, "атрибуция по SHA-256 тела: " + confidence)

    evidence = record.get("evidence") or {}
    abi = evidence.get("abi") or []
    hardware = evidence.get("hardware") or []
    kinds = {item.get("kind") for item in abi}
    hw = {item.get("kind") for item in hardware}
    targets = {item.get("target") for item in abi if item.get("kind") == "ramfos_shared_vector" and item.get("target") is not None}
    registry = record.get("ramfos_registry") or {}
    if kinds & {"ramfos_variable", "ramfos_f800_vector"} or len(targets) >= 2 or registry.get("status") == "strong-candidate":
        offer(probable, "RF", "статические признаки RAMFOS")
    legacy = any(item.get("kind") == "legacy_monitor_entry" and
                 not (self_installs and isinstance(item.get("target"), int) and 0xC000 <= item["target"] < 0xD000)
                 for item in abi)
    if "std_ppi" in hw or legacy:
        offer(probable, "MON", "статические признаки STD или Monitor-2")

    # Статический анализ может принимать данные за инструкции; он не опровергает
    # подтверждённую атрибуцию или явный режим реестра, но разрешает гипотезы.
    if self_installs:
        ranges = sorted({(row["system_copy"]["start"], row["system_copy"]["end"])
                         for row in hits if confirmed_system_copy(row)})
        if embedded:
            ranges = [(embedded["start"], embedded["end"])]
        reasons = "; ".join(f"{key}: {', '.join(value)}" for key, value in sorted(strong.items()))
        return dict(source="RF", confidence="конфликт" if len(strong) > 1 else "уверенно", reason=reasons,
                    catalog_platform="RAMFOS", self_installs=True, embedded_monitor=embedded or None,
                    system_ranges=ranges)
    if len(strong) > 1:
        reasons = "; ".join(f"{key}: {', '.join(value)}" for key, value in sorted(strong.items()))
        return dict(source=None, confidence="конфликт", reason="Конфликт источников: " + reasons, catalog_platform=None, self_installs=self_installs)
    if strong:
        source = next(iter(strong))
        return dict(source=source, confidence="уверенно", reason="; ".join(strong[source]), catalog_platform=CATALOG_PLATFORMS[source], self_installs=self_installs)
    if len(probable) == 1:
        source = next(iter(probable))
        return dict(source=source, confidence="вероятно", reason="; ".join(probable[source]), catalog_platform=CATALOG_PLATFORMS[source], self_installs=self_installs)
    if probable:
        reasons = "; ".join(f"{key}: {', '.join(value)}" for key, value in sorted(probable.items()))
        return dict(source=None, confidence="не определено", reason="Противоречивые гипотезы: " + reasons, catalog_platform=None, self_installs=self_installs)
    return dict(source=None, confidence="не определено", reason="Исходная среда не установлена", catalog_platform=None, self_installs=self_installs)
