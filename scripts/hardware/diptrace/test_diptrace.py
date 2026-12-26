"""Запуск из корня репозитория: python -m unittest scripts.hardware.diptrace.test_diptrace."""

from copy import deepcopy
from dataclasses import replace
from importlib.util import find_spec
from pathlib import Path
from tempfile import TemporaryDirectory
from unittest import TestCase, skipUnless
from xml.etree import ElementTree as ET

from .binary import check_dch
from .design import Design, compare
from .drill import check, read_drill
from .editing import extract, relocate, used_only, write_xml
from .libraries import PGA, check_sections, pga_errors
from .pinout import check_pinout

BOARDS = Path(__file__).resolve().parents[3] / "hardware/boards"
FLOPPY = BOARDS / "floppy/floppy.dchxml"


@skipUnless(find_spec("winreg"), "Профиль DipTrace для Windows")
class Profile(TestCase):
    def test_project_group_cleared(self):
        from .profile import _project_group_cleared

        def record(path):
            return len(path).to_bytes(2, "big") + path.encode("utf-16be")

        names = [r"\..\DipTraceLib\Connectors.eli", r"\..\DipTraceLib\Connectors.lib"]
        paths = [record(r"D:\boards\sd" + name) for name in names]
        variables = [record("%projectdir%" + name) for name in names]
        for paired in (True, False):
            with self.subTest(paired=paired):
                header = "Библиотеки проекта".encode("utf-16be") + bytes(9 if paired else 10)
                before = header + (1_000_002).to_bytes(3, "big")
                if paired:
                    before += b"".join(p + v for p, v in zip(paths, variables)) + b"other"
                else:
                    before += b"".join(paths) + b"other" + b"".join(variables)
                after = header + (1_000_000).to_bytes(3, "big") + b"other"
                self.assertTrue(_project_group_cleared(before, after, paired))
                self.assertFalse(_project_group_cleared(before, after + b"x", paired))
                self.assertFalse(_project_group_cleared(before[:-1], after, paired))
                self.assertFalse(_project_group_cleared(before, before, paired))


class TempFiles(TestCase):
    def setUp(self):
        tmp = TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.out = Path(tmp.name)


class Projects(TempFiles):
    def test_project_libraries(self):
        prefix = "%projectdir%\\..\\DipTraceLib\\"
        libraries = {prefix + f"{name}.{ext}" for name in ("Soviet", "Import", "Connectors")
                     for ext in ("eli", "lib")}
        for xml in BOARDS.glob("*/*.dchxml"):
            with self.subTest(file=xml):
                root = ET.parse(xml).getroot()
                for tag in ("Path", "Var"):
                    paths = root.findall(f".//ProjectLibs/Libs/Lib/{tag}")
                    self.assertCountEqual([path.text for path in paths], libraries)
                    for path in root.findall(f".//LibPath/{tag}"):
                        if path.text and "DipTraceLib\\" in path.text:
                            self.assertIn(path.text, libraries)
                    for part in root.findall(".//Schematic/Components/*[Name='74HCT595']"):
                        self.assertEqual(part.findtext(f"LibPath/{tag}"), prefix + "Import.eli")

    def test_corrected_symbols(self):
        for xml in BOARDS.glob("*/*.dchxml"):
            with self.subTest(file=xml):
                doc = Design(xml)
                for ref, name in doc.names.items():
                    if name in ("2716", "2764", "27256"):
                        self.assertFalse(any(p.ref == ref and p.signal == "~RAS" for p in doc.contacts))
                    if name not in ("К580ВМ80", "К589АП16", "К555АП6", "К1533ИД7", "КР1533ИД7", "К555ИД7"):
                        continue
                    pins = {int(p.number): p for p in doc.contacts if p.ref == ref}
                    if name == "К580ВМ80":
                        self.assertEqual([pins[i].signal for i in (17, 23, 24)], ["DBIN", "READY", "WAIT"])
                    elif name == "К589АП16":
                        self.assertEqual([pins[i].signal for i in (2, 5, 11, 14)], ["DO0", "DO1", "DO2", "DO3"])
                    elif name == "К555АП6":
                        for i in (*range(2, 10), *range(11, 19)):
                            self.assertEqual(pins[i].electrical, "Bidirectional")
                    else:
                        self.assertEqual(pins[3].signal, "A2")
                if xml.stem == "ram-module":
                    for i in range(1, 9):
                        self.assertEqual(doc.names[f"DD{i}"], "41256")

    def test_timer_data_order(self):
        doc = Design(BOARDS / "crossboard/crossboard.dchxml")
        self.assertEqual(check_pinout(doc)["checked"]["DD2"], 24)
        self.assertNotIn("DD2", check_pinout(doc)["errors"])
        swapped = {"DD2.1": "D0", "DD2.8": "D7"}
        doc.contacts = [replace(p, signal=swapped.get(p.label, p.signal)) for p in doc.contacts]
        self.assertIn("DD2", check_pinout(doc)["errors"])

    def test_pga_supply(self):
        xy, signals = {}, {}
        for y, row in enumerate(reversed(PGA.splitlines())):
            for x, name in enumerate(row.split()):
                if name != "-":
                    key = f"{'ABCDEFGHJKL'[x]}{y+1}"
                    xy[key] = (2.54 * (x-5), 2.54 * (y-5))
                    signals[key] = name
        self.assertEqual(pga_errors(xy, signals), [])
        signals.update(E1="D7L", E2="VCC")
        self.assertEqual(len(pga_errors(xy, signals)), 2)

    def test_gate_sections(self):
        labels = "A B O A B O GND O A B O A B VCC".split()
        parts = []
        for group in ((1, 2, 3), (4, 5, 6), (8, 9, 10), (11, 12, 13), (7, 14)):
            part = ET.Element("Part")
            pins = ET.SubElement(part, "Pins")
            for i in group:
                ET.SubElement(ET.SubElement(pins, "Pin"), "PadNumber").text = str(i)
            parts.append(part)
        self.assertFalse(check_sections(parts, labels))
        parts[0].find("Pins/Pin/PadNumber").text = "4"
        parts[1].find("Pins/Pin/PadNumber").text = "1"
        self.assertTrue(check_sections(parts, labels))

    def test_project_exports(self):
        for xml in BOARDS.glob("*/*.dchxml"):
            with self.subTest(file=xml):
                d = Design(xml)
                self.assertTrue(d.contacts)
                self.assertFalse([w for w in d.warnings if "Таблица цепей" in w])

    def test_mapper(self):
        doc = Design(BOARDS / "mapper/mapper.dchxml")
        values = {p.label: p.net for p in doc.contacts}
        self.assertEqual(values["DD7.10"], "~U2")
        self.assertEqual(values["XP1.51"], "~U2")
        if doc.ambiguous:
            with self.assertRaises(ValueError):
                compare(doc, doc)

    def test_net_ids_are_local(self):
        doc = Design(FLOPPY)
        other = deepcopy(doc)
        other.contacts = [replace(p, net_id=p.net_id + 200) if p.net_id >= 0 else p for p in doc.contacts]
        self.assertTrue(compare(doc, other)["equal"])
        dch = FLOPPY.with_suffix(".dch")
        self.assertTrue(check_dch(dch, other)["problems"])
        self.assertFalse(check_dch(dch, other, topology=True)["problems"])
        other.contacts = [
            replace(p, net_id=-1, net=None) if p.label == "DD6.5" else p for p in other.contacts
        ]
        report = compare(doc, other)
        self.assertFalse(report["equal"])
        self.assertIn("DD6.5", [row["pin"] for row in report["rewired"]])
        self.assertIn("nets", check_dch(dch, other, topology=True)["problems"])

    def test_native_and_pinout(self):
        doc = Design(FLOPPY)
        result = check_dch(FLOPPY.with_suffix(".dch"), doc, topology=True)
        self.assertEqual(result["problems"], {})
        self.assertEqual(result["matched"], len(doc.contacts))
        pinout = check_pinout(doc)
        self.assertEqual(pinout["errors"], {})
        self.assertEqual(pinout["unknown_ic"], {})
        doc.contacts = [replace(p, signal="D8") if p.label == "DD6.5" else p for p in doc.contacts]
        self.assertIn("DD6", check_pinout(doc)["errors"])
        self.assertIn("nets", check_dch(FLOPPY.with_suffix(".dch"), doc, topology=True)["problems"])

    def test_sd_status_buffer(self):
        xml = BOARDS / "sd/sd.dchxml"
        doc = Design(xml)
        self.assertEqual(check_dch(xml.with_suffix(".dch"), doc)["problems"], {})
        pinout = check_pinout(doc)
        self.assertEqual(pinout["unknown_ic"], {})
        self.assertEqual(pinout["errors"], {})
        nets = {p.label: p.net for p in doc.contacts}
        self.assertEqual(doc.names["DD4"], "К555АП6")
        self.assertEqual(nets["DD4.1"], "+5V")
        self.assertEqual(nets["DD4.19"], "~RFFF5")
        status = ["SEL", "FAST", "LED0", "LED1", "GND", "GND", "READY", "~CD"]
        for bit, name in enumerate(status):
            self.assertEqual(nets[f"DD4.{2 + bit}"], name)
            self.assertEqual(nets[f"DD4.{18 - bit}"], f"D{bit}")
        self.assertEqual(nets["DD13.6"], "~PEND")
        self.assertEqual(nets["DD3.2"], "~PEND")

    def test_sd_hirose(self):
        holder = Design(BOARDS / "sd/sd_holder.dchxml")
        self.assertEqual(holder.names["XS1"], "SD DM1AA-SF-PEJ(82)")
        signals = "/CS MOSI GND +3.3V CLK GND MISO DAT1 DAT2 ~CD".split()
        expected = {str(i): net for i, net in enumerate(signals, 1)}
        expected.update({"11": None, "12": "GND"})
        expected.update({f"G{i}": "GND" for i in range(1, 5)})
        self.assertEqual({p.number: p.net for p in holder.contacts if p.ref == "XS1"}, expected)
        cable = "+3.3V ~CS GND MOSI GND CLK GND MISO GND ~CD".split()
        pins = {p.label: p.net for p in holder.contacts}
        self.assertEqual([pins[f"XP1.{i}"].replace("/", "~") for i in range(1, 11)], cable)
        for variant in ("sd", "sd_pvv", "sd_v2", "sd_v3", "sd_v4", "sd_v5", "sd_v6", "sd_v7"):
            with self.subTest(variant=variant):
                doc = Design(BOARDS / f"sd/{variant}.dchxml")
                nets = {p.label: p.net for p in doc.contacts}
                self.assertEqual([nets[f"XP2.{i}"] for i in range(1, 11)], cable)
                if variant == "sd_v7":
                    self.assertEqual(doc.names["XS1"], holder.names["XS1"])
                    self.assertEqual({p.number: p.net for p in doc.contacts if p.ref == "XS1"},
                                     {**expected, "1": "~CS"})
                    for ref, net in (("R14", "DAT1"), ("R15", "DAT2"), ("C21", "GND"), ("C22", "GND")):
                        self.assertEqual((nets[f"{ref}.1"], nets[f"{ref}.2"]), ("+3.3V", net))
                else:
                    self.assertNotIn("XS1", doc.names)
                self.assertEqual(doc.names["DD9"], "SN74AHC125N")
                self.assertEqual([nets[f"DD9.{i}"] for i in range(1, 15)], [
                    "+3.3V", "+3.3V", None, "CLR", "SCK", "CK_3V", "GND",
                    "MO_3V", "TX", "~SEL", "CS_3V", "~SEL", "CLR", "+3.3V",
                ])

    def test_sd_decoder(self):
        for variant in ("sd", "sd_v2", "sd_v3", "sd_v4", "sd_v5", "sd_v6", "sd_v7", "sd_pvv"):
            with self.subTest(variant=variant):
                xml = BOARDS / f"sd/{variant}.dchxml"
                doc = Design(xml)
                self.assertEqual(check_dch(xml.with_suffix(".dch"), doc, topology=True)["problems"], {})
                pinout = check_pinout(doc)
                self.assertEqual(pinout["errors"], {})
                self.assertEqual(pinout["unknown_ic"], {})
                self.assertEqual(doc.names["DD1"], "К155ИД4")
                self.assertNotIn("DD15", doc.names)
                nets = {p.label: p.net for p in doc.contacts}
                self.assertIsNone(nets["XP1.38"])
                self.assertEqual(nets["XP1.55"], "~RD")
                if variant == "sd_pvv":
                    pins = ["~Reset", "~RD", "~U2", None, None, "~RFFF5", "~RFFF4", "GND",
                            "~WRITE", "~WFFF5", None, None, "A0", "~WR", "GND", "+5V"]
                elif variant in ("sd_v6", "sd_v7"):
                    pins = ["WR", "~U2", "A1", "~WFFF7", None, "~WFFF5", "~WRITE", "GND",
                            "~RFFF4", "~RFFF5", "~RFFF6", None, "A0", "~U2", "~RD", "+5V"]
                else:
                    pins = ["WR", "~U2", "A1", "~WFFF7", None, "~WFFF5", "~WRITE", "GND",
                            "~RFFF4", "~RFFF5", "~RFFF6", None, "A0", "~RD", "~U2", "+5V"]
                self.assertEqual([nets[f"DD1.{i}"] for i in range(1, 17)], pins)

    def test_sd_v5_clock_and_control(self):
        doc = Design(BOARDS / "sd/sd_v5.dchxml")
        nets = {p.label: p.net for p in doc.contacts}
        self.assertEqual(doc.names["DD11"], "КР555КП2")
        self.assertEqual(doc.names["DD2"], "КР1533ИР34")
        self.assertNotIn("DD4", doc.names)
        for ref, pins in {
            "DD11": "GND GND GND GND CLK_FAST CLK250 F GND SCK CLK250 CLK_FAST GND GND FAST ~RUN +5V",
            "VD1":  "K1 LED0",
            "VD2":  "K2 LED1",
            "R1":   "GND K1",
            "R2":   "GND K2",
        }.items():
            for i, name in enumerate(pins.split(), 1):
                self.assertEqual(nets[f"{ref}.{i}"], name, f"{ref}.{i}")

    def test_sd_ir34(self):
        pins = "~CLR GND D3 D2 D1 D0 FAST READY SEL ~CD ~RFFF5 GND +5V +5V D7 D0 D6 D1 SEL FAST LED0 LED1 WCMD +5V"
        for variant in ("sd_v5", "sd_v6", "sd_v7"):
            with self.subTest(variant=variant):
                doc = Design(BOARDS / f"sd/{variant}.dchxml")
                self.assertEqual(doc.names["DD2"], "КР1533ИР34")
                nets = {p.label: p.net for p in doc.contacts}
                self.assertEqual([nets[f"DD2.{i}"] for i in range(1, 25)], pins.split())

    def test_sd_clock_and_request(self):
        for variant in ("sd_v6", "sd_v7"):
            with self.subTest(variant=variant):
                self.check_sd_clock_and_request(BOARDS / f"sd/{variant}.dchxml")

    def check_sd_clock_and_request(self, xml):
        doc = Design(xml)
        self.assertEqual(check_dch(xml.with_suffix(".dch"), doc, topology=True)["problems"], {})
        self.assertEqual(doc.names["DD8"], "КР1533ИР38")
        self.assertFalse({"DD14", "C14", "ZQ1", "J1"} & doc.names.keys())
        if xml.stem == "sd_v6":
            self.assertFalse({"R14", "C21"} & doc.names.keys())
        nets = {p.label: p.net for p in doc.contacts}
        self.assertIsNone(nets["XP1.35"])
        self.assertIsNone(nets["XP1.36"])
        self.assertEqual(nets["XP1.39"], "C3_2MHz")
        self.assertEqual((nets["R13.1"], nets["R13.2"]), ("+3.3V", "~CD"))
        self.assertEqual((nets["C20.1"], nets["C20.2"]), ("+5V", "GND"))
        for ref, pins in {
            "DD8":  "~CLR GND REQ S1 GO GND ~REQ GND GND GND GND GND ~CLR ~START - - - REQ - RUN S2 S1 ~F +5V",
            "DD10": "C3_2MHz CLR - - C3_DIV8 - GND ACK - - - CLR ~SCK +5V",
            "DD11": "GND GND GND GND C3_2MHz C3_DIV8 F GND SCK C3_DIV8 C3_2MHz GND GND FAST ~RUN +5V",
            "DD12": "~CLR CLR ~WFFF5 WCMD SEL ~SEL GND ~SCK SCK WR ~WR ~F F +5V",
        }.items():
            for i, name in enumerate(pins.split(), 1):
                self.assertEqual(nets[f"{ref}.{i}"], None if name == "-" else name, f"{ref}.{i}")

    def test_sd_multiplexers(self):
        for variant in ("sd_v2", "sd_pvv"):
            with self.subTest(variant=variant):
                xml = BOARDS / f"sd/{variant}.dchxml"
                doc = Design(xml)
                self.assertEqual(check_dch(xml.with_suffix(".dch"), doc)["problems"], {})
                nets = {p.label: p.net for p in doc.contacts}
                for ref, first in (("DD4", 0), ("DD5", 4)):
                    self.assertEqual(doc.names[ref], "К555КП11")
                    for bit, (rx, bus) in enumerate(zip((2, 5, 11, 14), (4, 7, 9, 12)), first):
                        output = (3, 4, 5, 6, 10, 11, 12, 13)[bit]
                        prefix = "DM" if variant == "sd_v2" else "RX"
                        self.assertEqual(nets[f"{ref}.{rx}"], f"{prefix}{bit}")
                        self.assertEqual(nets[f"{ref}.{rx}"], nets[f"DD7.{output}"])
                        self.assertEqual(nets[f"{ref}.{bus}"], f"D{bit}")
                self.assertEqual(nets["DD5.10"], "READY")
                self.assertEqual(nets["DD5.13"], "~CD")

    def test_sd_v4_buffers(self):
        xml = BOARDS / "sd/sd_v4.dchxml"
        doc = Design(xml)
        self.assertEqual(check_dch(xml.with_suffix(".dch"), doc, topology=True)["problems"], {})
        self.assertEqual(check_pinout(doc)["errors"], {})
        nets = {p.label: p.net for p in doc.contacts}
        for ref, direction, enable in (("DD4", "+5V", "~READ"), ("DD5", "GND", "~RFFF5")):
            self.assertEqual(doc.names[ref], "К555АП6")
            self.assertEqual(nets[f"{ref}.1"], direction)
            self.assertEqual(nets[f"{ref}.19"], enable)
            self.assertEqual(nets[f"{ref}.10"], "GND")
            self.assertEqual(nets[f"{ref}.20"], "+5V")
        status = ("SEL", "FAST", "LED0", "LED1", "GND", "GND", "READY", "~CD")
        for channel, bit in enumerate((7, 6, 5, 4, 0, 1, 2, 3)):
            output = (3, 4, 5, 6, 10, 11, 12, 13)[bit]
            self.assertEqual(nets[f"DD7.{output}"], f"DM{bit}")
            self.assertEqual(nets[f"DD4.{2 + channel}"], f"DM{bit}")
            self.assertEqual(nets[f"DD4.{18 - channel}"], f"D{bit}")
            self.assertEqual(nets[f"DD5.{2 + channel}"], f"D{bit}")
            self.assertEqual(nets[f"DD5.{18 - channel}"], status[bit])

    def test_substituted_and_missing_symbols(self):
        doc = Design(FLOPPY)
        part = doc.body.find("Components/Part[RefDes='DD2']")
        key = part.get("ComponentStyle")
        symbol = doc.library.find(f"Components/Component[@ComponentStyle='{key}']/Part/Name")
        symbol.text = "подмена"
        xml = self.out / "bad.dchxml"
        write_xml(doc.root, xml)
        bad = Design(xml)
        self.assertTrue(any("DD2" in line for line in bad.warnings))
        self.assertFalse(compare(bad, Design(FLOPPY))["equal"])
        with self.assertRaises(ValueError):
            extract(bad, "DD2", self.out / "bad.elixml")
        part.find("Pins").remove(part.find("Pins/Pin"))
        write_xml(doc.root, self.out / "truncated.dchxml")
        with self.assertRaises(ValueError):
            Design(self.out / "truncated.dchxml")

    def test_library_and_copy(self):
        doc = Design(FLOPPY)
        lib = self.out / "ie.elixml"
        extract(doc, "DD6", lib)
        self.assertEqual(Design(lib).info()["names"], ["КР1533ИЕ10"])
        self.assertEqual(len(ET.parse(lib).findall("Components/Component/Part/Pins/Pin")), 16)
        with self.assertRaises(FileExistsError):
            extract(doc, "DD6", lib)
        out = self.out / "compact.dchxml"
        used_only(doc, out)
        compact = Design(out)
        self.assertTrue(compare(doc, compact)["equal"])
        self.assertEqual(
            {c.get("ComponentStyle") for c in compact.components.values()},
            {c.get("ComponentStyle") for c in compact.library.find("Components")},
        )

    def test_relocation(self):
        library = self.out / "DipTraceLib"
        library.mkdir()
        (library / "Soviet.eli").touch()
        target = self.out / "board"
        target.mkdir()
        src = self.out / "example.dchxml"
        src.write_text(
            r'<Source Type="DipTrace-Schematic"><Library><Components/></Library><Schematic><Components/><Nets/><Settings><ProjectDir>X:\old</ProjectDir></Settings><ProjectLibs><Folders><Folder><Path>X:\old\DipTraceLib</Path><Var>%projectdir%\..\DipTraceLib</Var></Folder></Folders><Libs><Lib><Path>X:\old\Soviet.eli</Path><Var>X:\old\Soviet.eli</Var></Lib><Lib><Path>Z:\other.eli</Path></Lib><Lib><Var>%standardlibs%\Soviet.eli</Var></Lib></Libs></ProjectLibs></Schematic></Source>',
            encoding="utf-8",
        )
        dest = self.out / "new.dchxml"
        relocate(Design(src), library, dest, target)
        text = dest.read_text(encoding="utf-8")
        self.assertEqual(text.count(r"%projectdir%\..\DipTraceLib\Soviet.eli"), 2)
        self.assertIn(r"%standardlibs%\Soviet.eli", text)
        self.assertIn(r"Z:\other.eli", text)
        self.assertIn(r"<Folder><Path>%projectdir%\..\DipTraceLib</Path>", text)
        self.assertNotIn(r"X:\old", text)

    def test_bad_drill(self):
        drl = self.out / "bad.drl"
        drl.write_text("M48\nINCH,LZ\nG85\n", encoding="ascii")
        with self.assertRaises(ValueError):
            read_drill(drl)


# Различие Pad.Id и Number, перевёрнутый корпус, обратная сторона и два совпавших перехода.
PCB = """<Source Type="DipTrace-PCB" Units="mm"><Library><Library Type="DipTrace-PatternLibrary">
<PadStyles><PadStyle Name="Round" Hole="1" Type="Through"><MainStack Shape="Obround" Width="1.6" Height="1.6"/></PadStyle></PadStyles>
<Patterns><Pattern PatternStyle="A"><Name>Test</Name><Pads>
<Pad Id="2" Style="Round" X="0" Y="0"><Number>1</Number></Pad>
<Pad Id="1" Style="Round" X="2.54" Y="0"><Number>2</Number></Pad>
</Pads></Pattern></Patterns></Library></Library>
<Board><CopperLayers><Lay Id="0"/><Lay Id="1"/></CopperLayers>
<ViaStyles><ViaStyle Id="0" Size="1.0" HoleSize="0.5"/></ViaStyles>
<Components><Component Id="4" PatternStyle="A" X="5" Y="7" Angle="1.5708" Side="Bottom">
<RefDes>XP1</RefDes><Name>Test</Name><Pads><Pad Id="1" NetId="2"/><Pad Id="2" NetId="3"/></Pads>
</Component>
<Component Id="5" Type="Via" ViaStyle="0" X="9" Y="6"><RefDes>V1</RefDes><Pads><Pad Id="1" NetId="2"/></Pads></Component>
<Component Id="6" Type="Via" ViaStyle="0" X="9" Y="6"><RefDes>V2</RefDes><Pads><Pad Id="1" NetId="2"/></Pads></Component>
</Components>
<Nets><Net Id="2"><Name>GND</Name><Pads><Item Comp="4" Pad="1"/><Item Comp="5" Pad="1"/><Item Comp="6" Pad="1"/></Pads></Net>
<Net Id="3"><Name>D0</Name><Pads><Item Comp="4" Pad="2"/></Pads><Traces>
<Trace Id="0"><Points><Point X="5" Y="7" Lay="0"/><Point X="10" Y="7" Width=".4" Lay="0" ViaStyle="0"/><Point X="12" Y="7" Width=".4" Lay="1"/></Points></Trace>
</Traces></Net></Nets></Board></Source>"""


@skipUnless(find_spec("shapely"), "Установите requirements.txt для геометрии")
class Geometry(TempFiles):
    def setUp(self):
        from .geometry import Layout

        super().setUp()
        xml = self.out / "test.dipxml"
        xml.write_text(PCB, encoding="utf-8")
        self.pcb = Design(xml)
        self.layout = Layout(self.pcb)

    def test_board(self):
        self.assertEqual(self.pcb.warnings, [])
        self.assertEqual(self.pcb.pads["4", "1"][0].label, "XP1.2")
        self.assertEqual(self.layout.coords["4", "1"], (5, 4.46))
        self.assertEqual(self.layout.lengths[3], 7)
        self.assertEqual(len(self.layout.report(0.4)["coincident"]), 1)
        self.assertEqual(self.layout.gaps(0.301)[0][0], 0.3)
        self.assertEqual(self.layout.probe("GND", 0, 0.4, [(7, 7)])[0][0], -0.4)
        self.assertGreater(self.layout.probe("GND", 1, 0.4, [(7, 7)])[0][0], 0)
        path = self.out / "sample.libxml"
        extract(self.pcb, "XP1", path)
        self.assertEqual(Design(path).info()["names"], ["Test"])

    def test_drill(self):
        drl = self.out / "data.drl"
        data = "M48\nMETRIC\nT01C1.0\nT02C0.5\n%\nT01\nX+006000Y+008000\nX+006000Y+005460\nT02\nX+010000Y+007000\nX+011000Y+008000\nM30\n"
        drl.write_text(data, encoding="ascii")
        result = check(self.layout, drl)
        self.assertEqual(result["missing"] + result["extra"] + result["wrong"], [])
        self.assertEqual(result["offset_mm"], (1, 1))
        drl.write_text(
            data.replace("T02C0.5", "T02C0.6").replace("M30", "X+011000Y+008000\nM30"), encoding="ascii"
        )
        result = check(self.layout, drl)
        self.assertEqual(len(result["extra"]), 1)
        self.assertEqual(len(result["wrong"]), 2)
