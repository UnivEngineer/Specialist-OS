"""Проверка загрузочного и сменного драйверов C: на отдельном экземпляре MMX."""
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(ROOT / "scripts" / folder) for folder in ("emu80", "games")]
from campaign_guest import Guest, symbols
from campaign_media import DISK, SYSTEM
from mcp_pool import lease


def verify():
    build = ROOT / "bin"
    bios = symbols(build, "BIOS")
    boot = symbols(build, "bootstrap/BOOT")
    reference = SYSTEM.read_bytes()
    word = lambda n: n.to_bytes(2, "little")
    with lease(system=SYSTEM, disk=DISK) as slot:
        g = Guest(slot, slot.artifacts, build, "MAIN", {}, {})
        with g.keep_alive():
            def main():
                g.write(bios["IO_PAGE_RAM"], bytes(1))

            def driver():
                entry = g.main_system_driver(bios)
                assert bios["systemDriverBase"] <= entry < bios["systemDriverLimit"], hex(entry)
                return entry

            # Прямой вызов физического ABI в MAIN со стеком выше ROM.
            def raw(entry, op, sector, buffer):
                trap = 0x7d00
                g.write(0x8f40, word(trap))
                g.points(trap)
                g.call("regs_set", pc=entry, sp=0x8f40, bc=op << 8, de=sector, hl=buffer)
                assert g.advance(4000) == trap
                return bool(g.regs()["af"] & 1)

            def reads(entry):
                for sector, buffer in ((0, 0x4101), (127, 0x4200), (128, 0x9000), (2047, 0x4000)):
                    assert not raw(entry, 2, sector, buffer)
                    assert g.read(buffer, 256) == reference[sector * 256:(sector + 1) * 256], sector

            def boot_rom():
                g.points(boot["bootAutoexec"])
                g.call("emu_reset")
                assert g.advance(20000) == boot["bootAutoexec"]
                main()
                entry = driver()
                reads(entry)
                assert raw(entry, 1, 0, 0x4101), "Встроенное ПЗУ приняло запись"

            boot_rom()
            assert g.shell(reset=True)
            # Штатный установщик читается с C: при уже активном драйвере этого тома.
            g.line("C:/DRIVERS/AT512KS.COM -LETTER C", "replace-from-c")
            g.tap("enter")
            assert g.shell()
            main()
            entry = driver()
            reads(entry)
            assert raw(entry, 2, 2048, 0x4100), "Драйвер принял сектор за концом flash"
            original = reference[-256:]
            scratch = bytes(value ^ 0xa5 for value in original)
            for block in (scratch, original):
                g.write(0x4001, block)
                assert not raw(entry, 5, 2047, 0x4001)
                assert not raw(entry, 2, 2047, 0x4200)
                assert g.read(0x4200, 256) == block
            g.write(entry, b"\x76")
            boot_rom()
            assert g.shell(reset=True)
            print("C: Bootstrap, замена с C:, чтение, проверенная запись, граница и Reset прошли")


if __name__ == "__main__":
    verify()
