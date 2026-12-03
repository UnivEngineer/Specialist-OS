"""Проверить F3 и чтение обоих каталогов в банковом и MAIN-профилях NC."""

import runpy
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
CHECK = runpy.run_path(str(ROOT / 'scripts/emu80/check-run-checksums.py'))
SYSTEM = ROOT / 'images/C-Flash-512k-MMX-System-Emu80.bin'
GAMES = ROOT / 'images/H-Flash-2M-Games.bin'


def check_panels(machine, symbols, poll, slot, expected_page=None):
    machine.stop_at(poll)
    machine.until(poll, 60, page=expected_page)
    machine.call('bp_clear')
    machine.call('emu_run_for', ms=700)
    machine.tap('tab')
    machine.tap('enter')
    machine.call('emu_run_for', ms=2000)
    machine.tap('tab')
    machine.call('emu_run_for', ms=600)

    def byte(name):
        return machine.read(symbols[name], 1)[0]

    for panel, drive in ((0, 2), (1, 7)):
        assert byte('state.activePanel') == panel
        machine.tap('f3')
        machine.call('emu_run_for', ms=4000)
        machine.stop_at(poll)
        machine.until(poll, 30, page=expected_page)
        assert byte('ncInfoDrive') == drive
        assert byte('pipHasVolume') == 1
        assert byte('pipDiskState') == symbols['DISK_VALID']
        assert byte('state.panelA_info' if panel else 'state.panelB_info') == 1
        machine.screenshot(slot.artifacts / f'drive-{drive}.png')
        machine.call('bp_clear')
        machine.tap('f3')
        machine.call('emu_run_for', ms=800)
        assert byte('state.panelA_info') == byte('state.panelB_info') == 0
        assert byte('state.panelA_filesCnt') > 0 and byte('state.panelB_filesCnt') > 0
        machine.tap('tab')
        machine.call('emu_run_for', ms=800)
    machine.tap('tab')
    machine.call('emu_run_for', ms=300)
    machine.screenshot(slot.artifacts / 'parent-dir.png')


def main():
    for profile in ('BANK', 'MAIN'):
        artifacts = ROOT / '.local/nc-f3-check' / profile
        with CHECK['lease'](system=SYSTEM, disk=GAMES, artifact_root=artifacts) as slot:
            machine = CHECK['Bench'](slot.url)
            bank = CHECK['symbols']('NC_CORE')
            with machine.keep_alive():
                machine.call('emu_speed', factor=32)
                machine.call('emu_run_for', ms=18000)
                if profile == 'BANK':
                    check_panels(machine, bank, bank['ncBankInputPoll'], slot)
                else:
                    machine.stop_at(bank['ncBankInputPoll'])
                    machine.until(bank['ncBankInputPoll'], 60)
                    CHECK['type_command'](machine, 'C:/DOS/NC', bank['CMD_LINE'])
                    machine.call('kbd_send', keys=['shift', '0'], action='tap', duration_ms=120)
                    machine.call('emu_run_for', ms=150)
                    for key in ('m', 'n', 'period', 'c', 'o', 'm'):
                        machine.tap(key)
                    command = b'C:/DOS/NC_MN.COM'
                    assert machine.read(bank['CMD_LINE'], len(command)).upper() == command
                    machine.screenshot(slot.artifacts / 'command.png')
                    nc = CHECK['symbols']('NC')
                    machine.stop_at(nc['ncReadKey'])
                    machine.tap('enter')
                    machine.until(nc['ncReadKey'], 60, page=0)
                    check_panels(machine, nc, nc['ncShiftPoll'], slot, expected_page=0)
            print(f'{profile}: F3 C:/H:, закрытие инфопанелей и каталоги PASS ({slot.artifacts})')


if __name__ == '__main__':
    main()
