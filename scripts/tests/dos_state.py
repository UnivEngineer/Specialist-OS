"""Initialize a DOS bank for CPU fixtures that enter below kernelCold."""
from pathlib import Path
import struct


def install_dos_mem(memory, bundle):
    # The banked DOS calls the resident MEM move routines directly. Install the
    # matching segments before tests enter DOS below the real bootstrap.
    image = (bundle / 'MEM.sys').read_bytes()
    assert image[:6] == b'MXMM\x01\x04'
    for index in range(image[5]):
        address, size, offset = struct.unpack_from('<HHH', image, 6 + 6 * index)
        memory[address:address + size] = image[offset:offset + size]


def initialize_dos_state(memory, symbols, bundle=Path(__file__).resolve().parents[2] / 'bin'):
    if 'bankMoveFullEntry' in symbols:
        install_dos_mem(memory, bundle)
        if 'BANK_MOVE_BACKWARD' in symbols:
            address = symbols['BANK_MOVE_BACKWARD']
            body = (bundle/'banked/KEYBANK.bin').read_bytes()
            memory[address:address+len(body)] = body
    start = symbols['dosWorkStart']
    defaults_end = symbols['dosDefaultsEnd']
    source = symbols['dosColdDefaults']
    end = symbols['dosZeroEnd']
    if source == symbols.get('kernelEnd'):
        initial = (bundle/'DOS.defaults.bin').read_bytes()
        assert len(initial) == defaults_end - start
    else:
        initial = memory[source:source + defaults_end - start]
    memory[start:defaults_end] = initial
    if "DOS_CLI_ENV_PATH" in symbols:
        address = symbols["DOS_CLI_ENV_PATH"]
        initial = symbols["dosInitialPath"]
        memory[address:address+128] = bytes(memory[initial:initial+7]).ljust(128,bytes(1))
    memory[defaults_end:end] = bytes(end - defaults_end)
    for first, limit in [('dosFileState', 'dosFileStateEnd'), ('dosStreamWork', 'dosStreamEnd')]:
        if first in symbols:
            memory[symbols[first]:symbols[limit]] = bytes(symbols[limit] - symbols[first])
    if 'dosResidentWorkEnd' in symbols:
        start = symbols['DOS_RESIDENT_WORK']
        end = symbols['dosResidentWorkEnd']
        memory[start:end] = bytes(end - start)
    if 'dosArenaWorkEnd' in symbols:
        start = symbols['DOS_ARENA_WORK']
        end = symbols['dosArenaWorkEnd']
        memory[start:end] = bytes(end - start)
