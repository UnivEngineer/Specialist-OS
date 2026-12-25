"""Проверка переходника ВМ80 по физическим номерам контактов DipTrace."""

from itertools import product
from pathlib import Path

from .diptrace import Design

BOARDS = Path(__file__).resolve().parents[2] / "hardware" / "boards"


def read(board):
    return Design(BOARDS / board / (board + ".dchxml"))


def check(variant):
    board_name = "cpu-buffer-" + variant
    board = Design(BOARDS / "cpu-BM80" / (board_name + ".dchxml"))
    if board.warnings or board.ambiguous:
        raise ValueError((board.warnings, board.ambiguous))
    pins = {(p.ref, int(p.number)): p.net for p in board.contacts}
    expected = {}

    def chip(ref, *names):
        for number, name in enumerate(names, 1):
            expected[ref, number] = name

    # Порядок обхода корпуса сверху от ключа. 17 — DBIN, 24 — WAIT.
    # Обе гребёнки начинаются у ключа, справа номера DD18 убывают.
    def header(number):
        return ("XP1", number) if number <= 20 else ("XP2", 41 - number)

    for ref, part in (("DD1", "К580ВМ80"), ("XP1", "PLS-20"), ("XP2", "PLS-20")):
        if board.names[ref] != part:
            raise ValueError((ref, board.names[ref], part))
    socket = (
        "A10", "GND", "D4", "D5", "D6", "D7", "D3", "D2", "D1", "D0",
        "-5V", "RESET", "HOLD", "INT", "F2", "INTE", "DBIN", "~WR", "SYNC", "+5V",
        "HLDA", "F1", "READY", "WAIT", "A0", "A1", "A2", "+12V", "A3", "A4",
        "A5", "A6", "A7", "A8", "A9", "A15", "A12", "A13", "A14", "A11",
    )
    for number, name in enumerate(socket, 1):
        expected[header(number)] = name
        if number == 18 and variant != "BA86":
            name = "~CWR"
        elif name.startswith(("A", "D")) and name != "DBIN":
            name = "C" + name
        expected["DD1", number] = name

    def octet(prefix, start=0):
        return [prefix + str(n) for n in range(start, start + 8)]

    if variant != "BA86":
        chip("R1", "~CWR", "+5V")
    if variant == "74245":
        devices = ["IN74ACT245N"] * 3
        # У адресных АП6 B → A задано аппаратно. У АП6 данных сторона A обращена к ЦП.
        for dd, offset in (("DD2", 0), ("DD3", 8)):
            chip(dd, "GND", *octet("A", offset), "GND", *octet("CA", offset)[::-1], "GND", "+5V")
        chip("DD4", "TX", *octet("CD"), "GND", *octet("D")[::-1], "~DEN", "+5V")
    else:
        devices = ["КР580ИР82", "КР580ИР82", "КР580ВА86" if variant == "BA86" else "КР580ВК28"]
        for dd, offset in (("DD2", 0), ("DD3", 8)):
            strobe = f"STB_A{offset}" if variant == "BA86" else "STB_A"
            chip(dd, *octet("CA", offset), "GND", "GND", strobe, *octet("A", offset)[::-1], "+5V")
        if variant == "BA86":
            chip("R1", "STB_A0", "+5V")
            chip("R2", "STB_A8", "+5V")
            chip("DD4", *octet("D"), "GND", "GND", "DBIN", *octet("CD")[::-1], "+5V")
        else:
            chip("R2", "STB_A", "+5V")
            # Две стороны ВК28 сверяем по разрядам, а не по порядку выводов.
            for prefix, pads in (("CD", (15, 17, 12, 10, 6, 19, 21, 8)),
                                 ("D",  (13, 16, 11,  9, 5, 18, 20, 7))):
                for i, pad in enumerate(pads):
                    expected["DD4", pad] = prefix + str(i)
            commands = ("~INTA", "~MEMR", "~IOR", "~MEMW", "~IOW")
            for pad, signal in zip((1, 2, 3, 4, 14, 22, 23, 24, 25, 26, 27, 28),
                                   ("~STSTB", "HLDA", "~CWR", "DBIN", "GND", "RESET", *commands, "+5V")):
                expected["DD4", pad] = signal
            chip("XP3", *commands, "~STSTB", "F1T", "GND")
            chip("R3", "F1", "F1S")
            chip("R4", "F1S", "GND")

    if variant == "BK28":
        devices.extend(("КР1533ТЛ2", "КР1533ЛЕ1"))
        chip("DD5", "~CWR", "WR0", "WR0", "~WR", "SYNC", "~SYNC", "GND",
             "~F1T", "F1S", "F1T", "~F1T", None, "GND", "+5V")
        chip("DD6", "STWIN", "~SYNC", "~F1T", "~STSTB", "STWIN", "RESET", "GND",
             "GND", "GND", None, "GND", "GND", None, "+5V")
    elif variant == "74245":
        devices.extend(("КР1533ЛЕ1", "КР1533ЛЛ1"))
        chip("DD5", "TX", "RDIN", "RXH", "RXH", "SYNC", "TX", "GND",
             "RDIN", "TX", "IDLE", "GND", "GND", None, "+5V")
        chip("DD6", "DBIN", "GND", "RDIN", "RESET", "HLDA", "BLOCK", "GND",
             "~DEN", "BLOCK", "IDLE", "~WR", "~CWR", "GND", "+5V")
    for i, part in enumerate(devices, 2):
        ref = f"DD{i}"
        if board.names[ref] != part:
            raise ValueError((ref, board.names[ref], part))
    chip("RN1", "+5V", *octet("CA"))
    chip("RN2", "+5V", *octet("CA", 8))
    chip("RN3", "+5V", *octet("CD"))
    for i, rail in enumerate(["+5V"] * (len(devices) + 2) + ["+12V", "-5V"], 1):
        chip(f"C{i}", rail, "GND")
    if len(pins) != len(board.contacts) or pins != expected:
        raise ValueError(pins.items() ^ expected.items())

    for pin in read("specialist-m").contacts:
        if pin.ref == "DD18" and pin.net and pin.net.startswith(("A", "D")):
            if pins[header(int(pin.number))] != pin.net:
                raise ValueError(pin)
    print(f"{board_name} — проверено {len(pins)} контактов, цепей {len(board.nets)}.")

    # Проверяем установившиеся уровни логики по соединениям из схемы.
    cases = 0
    for values in product((False, True), repeat=6 if variant == "74245" else 5):
        reset, sync, dbin, wr, aux = values[:5]
        nets = {"DBIN": dbin, "~CWR": wr, "SYNC": sync, "RESET": reset, "GND": False}

        def gate(ref, out, *ins):
            level = any(nets[pins[ref, i]] for i in ins)
            nets[pins[ref, out]] = level if board.names[ref] == "КР1533ЛЛ1" else not level

        if variant == "BK28":
            nets["F1S"] = aux
            for out, x in ((2, 1), (4, 3), (6, 5), (8, 9), (10, 11)):
                gate("DD5", out, x)
            gate("DD6", 1, 2, 3)
            gate("DD6", 4, 5, 6)
            actual = nets[pins["DD4", 1]], nets[pins["DD4", 22]], nets["F1T"]
            wanted = not (reset or (sync and aux)), reset, aux
        elif variant == "BA86":
            nets.update(HLDA=aux)
            nets[pins["DD1", 18]] = wr
            actual = nets[pins["DD4", 11]], nets[pins["DD4", 9]]
            wanted = dbin, False
        else:
            old = values[5]
            nets.update(TX=old, HLDA=aux)
            gate("DD6", 3, 1, 2)
            # Два прохода для установления обратной связи ЛЕ1.
            for _ in range(2):
                gate("DD5", 4, 5, 6)
                gate("DD5", 1, 2, 3)
            gate("DD5", 10, 8, 9)
            gate("DD6", 6, 4, 5)
            gate("DD6", 8, 9, 10)
            gate("DD6", 11, 12, 13)
            actual = nets[pins["DD4", 1]], not nets[pins["DD4", 19]]
            wanted = not dbin and (sync or old), not (reset or aux) and (sync or old or dbin)
        if actual != wanted or (nets["DBIN"], nets["~WR"], nets["SYNC"]) != (dbin, wr, sync):
            raise ValueError((values, actual, wanted, nets))
        cases += 1
    print(f"Проверено сочетаний входов и состояний без задержек — {cases}.")


def loads():
    # Только вклад входов ТТЛ. Выходы в Z, утечки МОП и ёмкости сюда не входят.
    main, mapper, floppy, sd = (read(name) for name in ("specialist-m", "mapper", "floppy", "sd"))
    for name in [*(f"A{i}" for i in range(16)), *(f"D{i}" for i in range(8)), "~WR"]:
        values = []
        for board in (main, mapper, floppy, sd):
            # На разъём выходят A11'–A13' после DD21.
            if board is mapper and name in ("A11", "A12", "A13"):
                continue
            for pin in board.contacts:
                if pin.net != name:
                    continue
                part = board.names[pin.ref]
                # У АП6 на SD сторона B работает только как выход (DIR = 1).
                if board is sd and pin.ref == "DD4" and part == "К555АП6" and 11 <= int(pin.number) <= 18:
                    continue
                for prefix, milliamps in (("К155", 1.6), ("К555", 0.4), ("К1533", 0.2),
                                         ("КР1533", 0.2), ("К589АП16", 0.25)):
                    if part.startswith(prefix):
                        values.append((board in (floppy, sd), milliamps, f"{board.names[pin.ref]} {pin.label}"))
                        break
        base = sum(i for extra, i, _ in values if not extra)
        full = sum(i for _, i, _ in values)
        print(f"{name:4} {base:5.2f} {full:5.2f} мА  " + " ".join(p for _, _, p in values))


if __name__ == "__main__":
    for variant in ("74245", "BA86", "BK28"):
        check(variant)
    loads()
