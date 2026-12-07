"""Установка штатного MEM.SYS в память автономных CPU-тестов."""
from pathlib import Path
import struct

def read_fixed_bios_vectors(bin_dir):
    """Вернуть таблицу, которую BOOT устанавливает в MAIN независимо от профиля."""
    data = (bin_dir / 'BIOS.vectors.bin').read_bytes()
    assert len(data) == 0x60 + 2 * (0x5d + 15 * 4)
    yield 0xf800, data[:0x60]


def read_main_copy_profile(bin_dir, symbols):
    """Верхние экранные входы MAIN и обработчик RAMFOS по C800h."""
    image = (bin_dir/'BIOS.main-profile.bin').read_bytes()
    client_end = symbols['MAIN_CLIENT_PATCH_BYTES']
    move_end = client_end + symbols['MAIN_MOVE_PATCH_BYTES']
    entry_size = symbols.get('MAIN_RAMFOS_ENTRY_BYTES', 0)
    assert len(image) == move_end + entry_size
    yield symbols['bankLocalForward'], image[:client_end]
    yield symbols['bankMoveFullEntry'], image[client_end:move_end]
    if entry_size:
        yield symbols['ramfosCompatEntry'], image[move_end:]


def install(memory, symbols, bin_dir=None, *, main=False):
    if bin_dir is None:
        bin_dir = Path(__file__).resolve().parents[2] / 'bin'
    bios=(bin_dir/'BIOS.sys').read_bytes()
    memory[0xC000:0xC000+len(bios)]=bios
    io=(bin_dir/'IO.main.bin').read_bytes()
    memory[0xF000:0xF000+len(io)]=io
    data=(bin_dir/'MEM.sys').read_bytes()
    assert data[:6]==b'MXMM\x01\x04'
    for i in range(data[5]):
        address,size,offset=struct.unpack_from('<HHH',data,6+6*i)
        if main and address == symbols['MEM_BANK_CLIENT_START']:
            skipped = symbols['mx_callPacket'] - address
            address += skipped
            size -= skipped
            offset += skipped
        if main and address == symbols['MEM_IMAGE_LOCAL_START']:
            size = symbols['BANK_MAIN_LOCAL_BYTES']
        memory[address:address+size]=data[offset:offset+size]
    if main and 'MAIN_CLIENT_PATCH_BYTES' in symbols:
        for address, body in read_main_copy_profile(bin_dir, symbols):
            memory[address:address+len(body)] = body
    elif not main and 'BANK_MOVE_BACKWARD' in symbols:
        body = (bin_dir/'banked/KEYBANK.bin').read_bytes()
        address = symbols['BANK_MOVE_BACKWARD']
        memory[address:address+len(body)] = body
    if main and (bin_dir / 'BIOS.vectors.bin').exists():
        for address, body in read_fixed_bios_vectors(bin_dir):
            memory[address:address+len(body)] = body
    for name,target in [('MEM_NATIVE_CALL','sysCall'),('MEM_LOCAL_SYSTEM','blockIO'),('MEM_LOCAL_CHECKED','localBlockChecked'),('MEM_NEAR_COPY','mon2_memcpy_bc_hl')]:
        address=symbols[name]
        memory[address:address+2]=symbols[target].to_bytes(2,'little')
    if 'bankMxRegsRouteCall' in symbols:
        address = symbols['bankMxRegsRouteCall'] + 1
        memory[address:address+2] = symbols['sysRegsEntry'].to_bytes(2, 'little')
