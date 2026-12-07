"""Регрессия выбора исследовательского маршрута без внешних артефактов."""
import hashlib
from pathlib import Path
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "games"))
import campaign_platform as platform


def main():
    def record(mode="AUTO", machine="", **extra):
        return dict(dict(file="unknown/test.cpu", catalog=dict(RunMode=mode, Platform=machine)), **extra)

    def select(row, index=None):
        return platform.choose_platform(row, index or {})

    assert select(record())["source"] is None
    assert select(record("MON", "STD+MON"))["source"] == "MON"
    assert select(record("RF", "RAMFOS"))["catalog_platform"] == "RAMFOS"
    assert select(record("MX", "MX"))["confidence"] == "вероятно"
    assert select(record(evidence={"hardware": [{"kind": "mx_pit"}]}))["source"] is None
    assert select(record(evidence={"abi": [{"kind": "ramfos_variable"}]}))["source"] == "RF"
    assert select(record(evidence={"hardware": [{"kind": "std_ppi"}]}))["source"] == "MON"
    assert select(record("NATIVE", "MXOS", file="families/almaz-2/builds/Almaz2-mx.exe"))["source"] == "NATIVE"
    digest = "a" * 64
    copy = dict(start=0xC000, end=0xCFFF, destination=0xC000, write_verified=True, execute_verified=True)
    attribution = {digest: [dict(sha256=digest, system_copy=copy, hardware="STD", confidence="уверенно")]}
    result = select(record(payload_sha256=digest), attribution)
    assert result["source"] == "RF" and result["self_installs"]
    result = select(record("MON", "STD+MON", payload_sha256=digest), attribution)
    assert result["source"] == "RF" and result["confidence"] == "конфликт"
    copy["execute_verified"] = False
    assert not select(record(payload_sha256=digest), attribution)["self_installs"]

    with tempfile.TemporaryDirectory() as directory:
        body = bytearray(101 + 4096)
        body[:3] = bytes.fromhex("c3 00 00")
        body[17:21] = bytes.fromhex("21 64 00 23")
        body[21:27] = bytes.fromhex("01 ff 0f 11 00 c0")
        body[27:30] = bytes.fromhex("cd 36 00")
        body[54:65] = bytes.fromhex("7e 12 23 13 78 b1 0b c2 36 00 c9")
        body[109:112] = bytes.fromhex("32 e3 ff")
        path = Path(directory) / "body.bin"
        path.write_bytes(body)
        row = record(body_file=str(path), body_offset=0, payload_bytes=len(body), load=0, entry=0,
                     payload_sha256=hashlib.sha256(body).hexdigest())
        assert platform.installs_monitor(row)
        body[27] = 0
        path.write_bytes(body)
        row["payload_sha256"] = hashlib.sha256(body).hexdigest()
        assert not platform.installs_monitor(row)
    print("Маршруты исследовательских запусков: OK")


if __name__ == "__main__":
    main()

