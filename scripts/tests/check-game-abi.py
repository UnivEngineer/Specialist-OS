"""Проверка адресной классификации среды без запуска Emu80."""

from pathlib import Path
import sys
from types import SimpleNamespace
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "games"))
from game_abi import classify
from campaign_abi_trace import GameTrace


class AddressClassification(unittest.TestCase):
    def test_profile_changes_the_meaning_of_the_same_slot(self):
        cases = (
            ("STD", 0xC80F, "mon2_input"),
            ("MXOS", 0xC80F, "bios_printCharA"),
            ("STD", 0xC830, "mon2_setMemTop"),
            ("MXRF", 0xC830, "bios_getMemTop"),
            ("RF", 0xC80F, "j_printCharA"),
            ("MON:SP580", 0xC809, "debugger_C809"),
            ("SP580-ORIGINAL", 0xF809, "sp580PrintChar"),
            ("MON:MONWIN", 0xC836, "vector_C836"),
        )
        for profile, address, name in cases:
            with self.subTest(profile=profile, address=hex(address)):
                observed = classify(profile, address)
                self.assertEqual(observed["classification"], "standard_abi")
                self.assertEqual(observed["name"], name)
                self.assertEqual(observed["address"], address)
                self.assertTrue(observed["provenance"])

    def test_internal_monitor2_targets_are_not_public_vectors(self):
        for profile, address in (("STD", 0xCE1D), ("MXOS", 0xCE1D), ("MXRF", 0xCE1D),
                                 ("MON", 0xCE1D), ("MON", 0xCE9D), ("MON", 0xCC6C)):
            with self.subTest(profile=profile, address=hex(address)):
                self.assertEqual(classify(profile, address)["classification"], "internal_compatible")
        for profile, address in (("MONWIN", 0xCE1D), ("SP580", 0xCE9D), ("MXRF", 0xCC6C)):
            with self.subTest(profile=profile, address=hex(address)):
                self.assertEqual(classify(profile, address)["classification"], "unclassified")
        self.assertEqual(classify("RF", 0xF85A)["classification"], "internal_monitor")

    def test_public_syscall_trampoline_is_resident_and_mx_only(self):
        for profile in ("MX", "NATIVE", "MXRF"):
            self.assertEqual(classify(profile, 0xF866)["name"], "mx_callRegs")
        for profile in ("STD", "MON", "RF", "SP580", "MONWIN"):
            self.assertEqual(classify(profile, 0xF866)["classification"], "unclassified")
        self.assertEqual(classify("MXOS", 0xF867)["classification"], "unclassified")
        self.assertEqual(classify("MON", 0xC821)["classification"], "unclassified")
        self.assertEqual(classify("STD", 0xC4A0)["classification"], "unclassified")
        self.assertEqual(classify("STD", 0xF800)["classification"], "unclassified")

    def test_observed_game_code_has_precedence_at_any_address(self):
        for address in (0x1234, 0xC809, 0xCE1D, 0xF866):
            with self.subTest(address=hex(address)):
                self.assertEqual(classify("MXOS", address, memory_kind="game")["classification"], "game_code")
        self.assertEqual(classify("RF", 0xD300)["classification"], "unclassified")
        self.assertEqual(classify("MON", 0xCC20, memory_kind="monitor")["classification"], "internal_monitor")

    def test_unknown_profile_and_named_monitor_are_not_guessed(self):
        self.assertEqual(classify("MON", 0xF809, monitor=r"C:\DOS\SP580.MON")["profile"], "SP580")
        for profile, monitor in ((None, None), ("?", None), ("MON:OTHER", None),
                                 ("MON", "H:/CUSTOM/SP580.MON")):
            with self.subTest(profile=profile, monitor=monitor):
                result = classify(profile, 0xF809, monitor=monitor)
                self.assertEqual(result["profile"], "unknown")
                self.assertEqual(result["classification"], "unknown_profile")
                self.assertIsNone(result["name"])

    def test_rejects_bad_address_or_ownership(self):
        for address in (-1, 0x10000, "C809", True):
            with self.assertRaises(ValueError):
                classify("STD", address)
        with self.assertRaises(ValueError):
            classify("STD", 0xC809, memory_kind="assumed")


class ExecutedEdges(unittest.TestCase):
    def setUp(self):
        rom = bytearray(0x1000)
        rom[0xe1d:0xe20] = bytes.fromhex("C3 73 C1")
        guest = SimpleNamespace(profile="STD", monitor_name=None, bios={"printStringZ": 0xc173},
                                system={"DOS/BIOS.SYS": rom}, result={"entry_sp": 0x8000, "stack_return": 0xc111})
        self.trace = GameTrace(guest, {})
        self.edge = dict(source_region="game", target_region="system", source_pc=0x37a, opcode=0xc3,
                         target_pc=0xce1d, target_memory={"truncated": False}, source_sp=None)

    def test_historical_alias_depends_on_actual_resident_image(self):
        self.assertEqual(self.trace.classify_edge(self.edge)["assessment"], "private_entry")
        self.trace.guest.system["DOS/BIOS.SYS"][0xe1d] = 0xc9
        self.assertEqual(self.trace.classify_edge(self.edge)["entry"]["classification"], "unclassified")

    def test_address_aliases_in_banks_and_relocated_code(self):
        for region in ("external", "written_application"):
            observed = self.trace.classify_edge(dict(self.edge, target_region=region))
            self.assertEqual(observed["assessment"], "review_target")
            self.assertIsNone(observed["entry"]["name"])
        observed = self.trace.classify_edge(dict(self.edge, source_region="written_application"))
        self.assertEqual(observed["assessment"], "review_source")
        self.assertEqual(observed["entry"]["name"], "printStringZ")

    def test_ret_checks_stack_continuation_and_physical_mapping(self):
        edge = dict(self.edge, target_pc=0xc111, source_sp=0x8000, opcode=0xc9)
        self.assertEqual(self.trace.classify_edge(edge)["assessment"], "loader_return")
        self.assertEqual(self.trace.classify_edge(dict(edge, source_sp=0x7ffe))["assessment"], "review_return")
        self.assertEqual(self.trace.classify_edge(dict(edge, target_region="external"))["assessment"], "review_return")


if __name__ == "__main__":
    unittest.main()
