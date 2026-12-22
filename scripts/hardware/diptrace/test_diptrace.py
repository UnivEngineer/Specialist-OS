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
from .pinout import check_pinout

BOARDS = Path(__file__).resolve().parents[3] / "hardware/boards"
FLOPPY = BOARDS / "floppy/floppy.dchxml"


class TempFiles(TestCase):
    def setUp(self):
        tmp = TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.out = Path(tmp.name)


class Projects(TempFiles):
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
        other.contacts = [
            replace(p, net_id=-1, net=None) if p.label == "DD6.5" else p for p in other.contacts
        ]
        report = compare(doc, other)
        self.assertFalse(report["equal"])
        self.assertIn("DD6.5", [row["pin"] for row in report["rewired"]])

    def test_native_and_pinout(self):
        doc = Design(FLOPPY)
        result = check_dch(FLOPPY.with_suffix(".dch"), doc)
        self.assertEqual(result["problems"], {})
        self.assertEqual(result["matched"], len(doc.contacts))
        pinout = check_pinout(doc)
        self.assertEqual(pinout["errors"], {})
        self.assertEqual(pinout["unknown_ic"], {})
        doc.contacts = [replace(p, signal="D8") if p.label == "DD6.5" else p for p in doc.contacts]
        self.assertIn("DD6", check_pinout(doc)["errors"])
        self.assertIn("DD6", check_dch(FLOPPY.with_suffix(".dch"), doc)["problems"])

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
        self.assertEqual(nets["DD4.19"], "~R5")
        status = ["SEL", "FAST", "LED0", "LED1", "GND", "GND", "READY", "~CD"]
        for bit, name in enumerate(status):
            self.assertEqual(nets[f"DD4.{2 + bit}"], name)
            self.assertEqual(nets[f"DD4.{18 - bit}"], f"D{bit}")
        self.assertEqual(nets["DD13.6"], "PEND")
        self.assertEqual(nets["DD15.12"], "PEND")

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
                        self.assertEqual(nets[f"{ref}.{rx}"], f"RX{bit}")
                        self.assertEqual(nets[f"{ref}.{bus}"], f"D{bit}")
                self.assertEqual(nets["DD5.10"], "READY")
                self.assertEqual(nets["DD5.13"], "~CD")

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
            r'<Source Type="DipTrace-Schematic"><Library><Components/></Library><Schematic><Components/><Nets/><Settings><ProjectDir>X:\old</ProjectDir></Settings><ProjectLibs><Libs><Lib><Path>X:\old\Soviet.eli</Path><Var>X:\old\Soviet.eli</Var></Lib><Lib><Path>Z:\other.eli</Path></Lib><Lib><Var>%standardlibs%\Soviet.eli</Var></Lib></Libs></ProjectLibs></Schematic></Source>',
            encoding="utf-8",
        )
        dest = self.out / "new.dchxml"
        relocate(Design(src), library, dest, target)
        text = dest.read_text(encoding="utf-8")
        self.assertEqual(text.count(r"%projectdir%\..\DipTraceLib\Soviet.eli"), 2)
        self.assertIn(r"%standardlibs%\Soviet.eli", text)
        self.assertIn(r"Z:\other.eli", text)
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
