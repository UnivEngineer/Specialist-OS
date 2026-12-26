"""Питание, разъёмы и варианты тактирования SD."""

HEADER = ["module board(input mx, reset_n, u2_n, rd_n, wr_n, c3, xtal,",
          "             input [1:0] addr, inout [7:0] data,",
          "             inout cs_n, clk, mosi, miso, cd_n);"]


def connect(design, motherboard, lines, pins, wire):
    # Две идеальные шины питания. Проверяем питание корпусов отдельно от логики.
    vcc, gnd = wire("XP1", 1), wire("XP1", 33)
    v33 = wire("DA1", 5)
    if len({vcc, gnd, v33}) != 3:
        raise ValueError("Замыкание питания")
    # У ранних копий с XS1 земля на чётных контактах. В v7 сохранён шлейф выносной платы.
    onboard = "XS1" in design.names
    old_cable = onboard and pins["XP2", 2] == pins["XP1", 33]
    if onboard:
        full_sd = design.names["XS1"] == "SD DM1AA-SF-PEJ(82)"
        grounds = {"3", "6", "12"} if full_sd else {"6", "10"}
        grounds.update(("G1", "G2", "G3", "G4"))
        if {p.number for p in design.contacts if p.ref == "XS1" and p.net == "GND"} != grounds:
            raise ValueError("XS1: проверь землю, экран и датчик карты")
        if full_sd and pins["XS1", 11] >= 0:
            raise ValueError("XS1.11: WP должен оставаться свободным")
        if wire("XS1", 4) != v33 or wire("XS1", 6) != gnd:
            raise ValueError("XS1: проверь питание")
    ground_pins = (2, 4, 6, 8) if old_cable else (3, 5, 7, 9)
    for ref, pin, rail in [("DA1", 1, vcc), ("DA1", 2, gnd), ("DA1", 3, vcc),
                           ("XP2", 1, v33), *(("XP2", i, gnd) for i in ground_pins)]:
        if wire(ref, pin) != rail:
            raise ValueError(f"{ref}.{pin}: проверь питание")
    lines.extend([f"  assign {vcc} = 1;", f"  assign {gnd} = 0;", f"  assign {v33} = 1;"])
    for ref, name in sorted(design.names.items()):
        if not ref.startswith("DD"):
            continue
        count = max(i for r, i in pins if r == ref)
        if wire(ref, count // 2) != gnd or wire(ref, count) != (v33 if ref == "DD9" else vcc):
            raise ValueError(f"{ref}: проверь питание")
    for pin, signal in [(19, "addr[0]"), (20, "addr[1]"), (38, "mx"), (39, "c3"),
                        (51, "u2_n"), (54, "wr_n"), (55, "rd_n"), (56, "reset_n")]:
        if pins["XP1", pin] >= 0:
            lines.append(f"  assign {wire('XP1', pin)} = {signal};")
    for bit, pin in enumerate((21, 23, 25, 27, 28, 26, 24, 22)):
        lines.append(f"  tran(data[{bit}], {wire('XP1', pin)});")

    signals = ("cs_n", "mosi", "clk", "miso", "cd_n")
    cable = (9, 3, 5, 7, 10) if old_cable else (2, 4, 6, 8, 10)
    if onboard:
        socket = (1, 2, 5, 7, 10) if full_sd else (2, 3, 5, 7, 9)
        for pin, ext in zip(socket, cable):
            if wire("XS1", pin) != wire("XP2", ext):
                raise ValueError(f"XS1.{pin} и XP2.{ext}: разные цепи")
    for ext, signal in zip(cable, signals):
        net = wire("XP2", ext)
        lines.append(f"  tran({signal}, {net});")
    # В v6 резистор индикатора питания получил номер R3.
    first = 4 if design.names.get("DD8") == "КР1533ИР38" else 3
    for i in range(10):
        if not old_cable and i in (6, 7):
            continue  # У v7 собственные подтяжки DAT1 и DAT2 добавлены после R13.
        ref = f"R{first+i}"
        a, b = wire(ref, 1), wire(ref, 2)
        if i < 3:
            lines.append(f"  tran({a}, {b});")
        elif a in (v33, gnd) or b in (v33, gnd):
            rail, signal = (a, b) if a in (v33, gnd) else (b, a)
            lines.append(f"  {'pullup' if rail == v33 else 'pulldown'}({signal});")
        else:
            raise ValueError(f"{ref}: нет подтяжки")
    if onboard and not old_cable:
        for ref, pin in (("R14", 8), ("R15", 9)):
            signal = wire("XS1", pin)
            if {wire(ref, 1), wire(ref, 2)} != {v33, signal}:
                raise ValueError(f"{ref}: проверь подтяжку XS1.{pin}")
            lines.append(f"  pullup({signal});")
    if design.names.get("DD2") == "КР1533ИР34":
        # У v5 и v6 разный порядок секций. Проверяем сигналы после регистра.
        nets = {name: f"n{key}" for key, name in design.net_names.items()}
        outputs = ", ".join(nets[name] for name in ("LED1", "LED0", "FAST", "SEL"))
        lines.append(f"  wire [3:0] control_out = {{{outputs}}};")
    if "ZQ1" in design.names:
        lines.append(f"  assign {wire('ZQ1', 1)} = xtal;")
    if "J1" in design.names:
        lines.append(f"  tran({wire('J1', 2)}, {wire('J1', 1 if motherboard else 3)});")
