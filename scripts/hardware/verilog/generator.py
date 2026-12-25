"""Сборка структурной модели по физическим номерам контактов DipTrace."""

from collections import defaultdict
import re

from . import sd

TYPES = {
    "КР1533ТМ8": "ls175", "КР1533ИЕ19": "ls393", "К555АП6": "ls245",
    "К555КП11": "ls257", "К555ИР8": "ls164", "КР1533ИР9": "ls165",
    "74HCT165": "ls165", "74HCT595": "hct595", "SN74AHC125N": "ahc125",
    "К155ЛП5": "ls86", "К155ЛА4": "ls10", "К155ЛА2": "ls30",
    "К155ЛИ6": "ls21", "КР1533ТЛ2": "ls04", "SN74LS06N": "ls06",
    "IN74ACT245N": "ls245", "КР580ИР82": "i8282", "КР580ВА86": "i8286",
    "КР555КП2": "ls153", "КР1533ИР34": "als873", "КР1533ИР38": "als874",
    "К155КП2": "ls153", "К555ИР22": "ls373", "К555ИР23": "ls374",
    "К1533ТМ9": "ls174", "SN74156N": "ls156", "К565РУ5": "dram64",
    "К589АП16": "ap16", "41256": "dram256",
}
for family in ("К155", "К555", "К1533", "КР1533"):
    for part, model in {
        "ЛИ1": "ls08", "ЛА3": "ls00", "ЛЛ1": "ls32", "ЛН1": "ls04",
        "ЛЕ1": "ls02", "ИД4": "ls155", "ИД7": "ls138", "ИД14": "ls139",
        "ТМ2": "ls74",
    }.items():
        TYPES[family + part] = model

# Внешние для проверяемых узлов микросхемы. Их ножки доступны стенду.
BOUNDARY = {
    "К580ВМ80", "КР580ВК28", "КР580ВИ53", "КР580ВВ55", "К580ВВ55",
    "AT29C040", "КР1818ВГ93", "К555ИР16", "КР1533ИЕ10", "К1533АП15",
    "К555ИР35", "К155ИЕ7", "К155ИЕ5", "К589ИР12", "К155ИР1", "К573РФ2",
    "К155ЛА8",
}


def netlist(design, bench, motherboard=False):
    """На каждую цепь одна линия, на каждую ножку отдельный двунаправленный порт."""
    is_sd = bench == "sd"
    lines = ["`timescale 1ns/1ps", "`default_nettype none"]
    lines.extend(sd.HEADER if is_sd else ["module board;"])
    for key, name in design.net_names.items():
        if key >= 0:
            rail = {"GND": 0, "AGND": 0, "+5V": 1, "+5V Analog": 1, "+3.3V": 1}.get(name)
            lines.append(f"  wire n{key};  // {name}")
            if not is_sd and rail is not None:
                lines.append(f"  assign n{key} = 1'b{rail};")

    pins = {}
    groups = defaultdict(list)
    rails = {"VCC": ("+5V", "+5V Analog"), "GND": ("GND", "AGND"),
             "+5V": ("+5V",), "+12V": ("+12V",), "-5V": ("-5V",)}
    for pin in design.contacts:
        ref = pin.ref
        if not is_sd and ref.startswith("DD") and pin.signal in rails and pin.net not in rails[pin.signal]:
            raise ValueError(f"{pin.label}: {pin.signal} на цепи {pin.net}")
        if ref.startswith("@") and design.names[ref] == "SL-26 edge card":
            ref = "EDGE"
        network = bench == "cpu" and design.names[ref] == "SIP9-8R"
        if not network and not re.fullmatch(r"(?:DD|XP|XS|J|R|Q|DA|ZQ)\d+|EDGE", ref):
            continue
        if bench in ("sd", "sd_holder") and ref == "XS1" and pin.number in ("G1", "G2", "G3", "G4"):
            if pin.net != "GND":
                raise ValueError(f"XS1.{pin.number}: проверь корпус разъёма")
            continue
        num = int(pin.number)
        if (ref, num) in pins:
            if design.names[ref].startswith("Solder_JMP_1"):
                num = 2  # У обоих пятаков номер 1. Не объединяем их по номеру.
            if (ref, num) in pins:
                raise ValueError(f"Дублируется {ref}.{num}")
        pins[ref, num] = pin.net_id
        groups[ref].append(num)

    def wire(ref, pin):
        key = pins[ref, pin]
        if key < 0:
            raise ValueError(f"{ref}.{pin} не подключён")
        return f"n{key}"

    boundaries = []
    for ref, nums in sorted(groups.items()):
        count = max(nums)
        if not is_sd:
            lines.append(f"  wire [{count}:1] {ref};")
            for i in sorted(nums):
                if pins[ref, i] >= 0:
                    lines.append(f"  tran({ref}[{i}], {wire(ref, i)});")
        if not ref.startswith("DD"):
            continue
        name = design.names[ref]
        if name in BOUNDARY or (bench == "specialist" and ref == "DD16"):
            boundaries.append(ref)
            lines.append(f"  // {ref} {name} — граница модели")
            continue
        model = TYPES[name]
        # У SD стенд подключается снаружи через порты board. Прямые
        # соединения ускоряют серию из сотен тысяч переключений.
        if is_sd:
            ports = ", ".join(wire(ref, i) if pins[ref, i] >= 0 else ""
                              for i in range(1, count + 1))
        else:
            ports = ", ".join(f"{ref}[{i}]" for i in range(1, count + 1))
        lines.append(f"  {model} u_{ref}({ports});  // {name}")

    if is_sd:
        sd.connect(design, motherboard, lines, pins, wire)
    else:
        lines.extend(["`ifdef TESTBENCH", '  `include "common.svh"',
                      f'  `include "{bench}.svh"', "`endif"])
    return "\n".join(lines + ["endmodule", ""]), boundaries
