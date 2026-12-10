"""Проверка публичного переключателя BIOS на машинном коде текущей сборки."""
import os
from pathlib import Path
import re
import runpy
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
BUILD = ROOT / "bin"


def main():
    symbols = {name: int(value, 16) for name, value in re.findall(
        r"^([\w.]+): EQU 0x([0-9a-fA-F]+)", (BUILD / "BIOS.sym").read_text(), re.M)}
    # Имена полей берём из отдельной сборки RAMFOS. Проверяем всю область
    # переменных, включая байты клавиатурных строк, заголовков и даты.
    rf_map = {name: int(value, 16) for name, value in re.findall(
        r"^([\w.]+): EQU 0x([0-9a-fA-F]+)", (BUILD / "RamfosX.sym").read_text(), re.M)}
    ramfos_ram = ((0xc600, 0xc66c), (0xccb7, 0xccb8),
                  (0xd1f0, 0xd27e), (0xd295, 0xd29f))
    for name, address in rf_map.items():
        if 0xc600 <= address < 0xc66c or 0xd1f0 <= address < 0xd27e:
            if name.startswith(("v_", "f_")) or name in ("keybMap", "unk_D21A"):
                assert symbols["rfWork." + name] == address, name
    assert symbols["ramfos_inverse"] == rf_map["v_inverse"] == 0xc65c
    assert symbols["ramfos_inverse2"] == rf_map["v_inverse2"] == 0xccb7
    assert symbols["ramfos_dateBuffer"] == rf_map["buffer"] == 0xd295
    for name, start in symbols.items():
        if name.startswith("dos_piece_") and name.endswith("_start"):
            end = symbols[name[:-5] + "end"]
            assert all(end <= lo or start >= hi or start == end for lo, hi in ramfos_ram), name
    ticks = (os.getenv("Z88DK_TICKS") or shutil.which("z88dk-ticks")
             or "D:/Projects/RetroPC/Specialist/MySoft/z88dk/bin/z88dk-ticks.exe")
    memory = bytearray(65536)
    install = runpy.run_path(str(Path(__file__).with_name("mem-image.py")))["install"]
    install(memory, symbols, BUILD, main=True)
    # Этот стенд проверяет аппаратные векторы одной MAIN. Файловый вызов
    # профиля отдельно исполняется с настоящей DOS в check-ramfos-profile.py.
    boot = (BUILD/'BIOS.boot.bin').read_bytes()
    memory[0xc000:0xc000+len(boot)] = boot
    address = symbols['FONT_ENGINE_BASE']
    font = (BUILD/'fonts/Rotate.i80').read_bytes()
    memory[address:address+len(font)] = font
    op = b'\xcd'+symbols['mx_callRegs'].to_bytes(2,'little')+symbols['MXOS_DOS_FONT_CONFIG'].to_bytes(2,'little')
    at = memory.index(op,symbols['biosSetProfile'],symbols['biosApplyProfile'])
    memory[at:at+len(op)] = bytes.fromhex('af 00 00 00 00')
    # ticks предоставляет одну страницу. Помещаем эталоны по тем же адресам
    # в ней и направляем исходную сторону двух FAR-дескрипторов на эту страницу.
    packet = (BUILD / "BIOS.vectors.bin").read_bytes()
    memory[:len(packet)] = packet
    memory[symbols["biosRamfosCopy"]] = 0
    c800_entry = symbols["ramfosCompatEntry"]
    c800_size = symbols["MAIN_RAMFOS_ENTRY_BYTES"]
    c800_template = symbols["MAIN_RAMFOS_ENTRY_DOS"]
    resident_code = bytes(memory[c800_entry:c800_entry+c800_size])
    memory[c800_template:c800_template+c800_size] = resident_code
    memory[symbols["biosRamfosEntryCopy"]] = 0
    for name in ("ramfosGetCursor", "ramfosSetCursor"):
        assert 0xc000 <= symbols[name] < symbols["FONT_ENGINE_BASE"], name
    state = symbols["biosProfile"]
    low = symbols["biosCompatVectors"]
    monitor = symbols["BIOS_PROFILE_MON2"]
    default = symbols["BIOS_PROFILE_DEFAULT"]
    query = symbols["BIOS_PROFILE_QUERY"]
    rf = symbols["BIOS_PROFILE_RAMFOS"]
    assert default == symbols["BIOS_PROFILE_MXOS"]
    assert symbols["bios_init"] == symbols["mon2_reboot"] == 0xc800
    assert symbols["mon2_init"] == 0xc000 and symbols["bios_reboot"] == 0xf800
    prefix = bytes.fromhex("01 34 12 11 78 56 21 BC 9A 3E")
    # Сохраняем BC, DE, HL и PSW на стеке в порядке, определённом 8080.
    suffix = bytes.fromhex("C5 D5 E5 F5 C3 80 20")
    tables = {}
    high = None
    def word(value):
        return value.to_bytes(2, "little")

    def call(address):
        return b"\xcd" + word(address)

    with tempfile.TemporaryDirectory() as tmp:
        inp, out = Path(tmp) / "in.bin", Path(tmp) / "out.bin"
        def execute(body, *, stop=b"\xc3\x80\x20"):
            body = b"\x31\x00\x80" + body + stop
            memory[0x2000:0x2000+len(body)] = body
            inp.write_bytes(memory)
            result = subprocess.run([ticks, "-m8080", "-pc", "2000", "-end", "2080", "-counter",
                                     "2000000", "-output", str(out), str(inp)],
                                    check=True, capture_output=True, timeout=15)
            snapshot = out.read_bytes()
            assert int.from_bytes(snapshot[65542:65544], "little") == 0x2080
            memory[:] = snapshot[:65536]
            return int(result.stdout)

        def switch(profile):
            if profile == monitor:
                size = symbols["PROFILE_VECTOR_BYTES"]
                memory[low:low+size] = packet[-size:]
            execute(prefix + bytes([profile]) + call(symbols["mx_callRegs"]) +
                    word(symbols["MXOS_BIOS_PROFILE"]) + suffix)

        for requested in (default, 0, monitor, query, 0xfe, rf, monitor, default, query):
            previous = memory[state]
            switch(requested)
            assert memory[0x7ffa:0x8000] == bytes.fromhex("BC 9A 78 56 34 12"), requested
            valid = requested in (default, rf, monitor, query)
            assert bool(memory[0x7ff8] & 1) != valid, requested
            assert memory[0x7ff9] == (previous if valid else symbols["DOS_ERR_ARGUMENT"]), requested
            expected = requested if requested in (default, rf, monitor) else previous
            assert memory[state] == expected, requested
            entry = "reboot3" if expected == monitor else "ramfosCompatEntry"
            assert memory[low:low+3] == b"\xc3" + word(symbols[entry]), (requested, entry)
            if expected != monitor:
                assert memory[c800_entry:c800_entry+c800_size] == resident_code
            if expected == default:
                assert memory[0xf803:0xf824] == memory[low+3:low+0x24]
                high = bytes(memory[0xf800:0xf860])
                assert all(high[i] == 0xc3 for i in range(0, len(high), 3))
            if high is not None:
                assert memory[0xf800:0xf860] == high
            table = bytes(memory[low:symbols["biosCompatVectorsEnd"]])
            assert tables.setdefault(expected, table) == table, expected

        # Настоящий STA игры POKER. После записи JZ декодера раскладки
        # сохраняет назначение независимо от установленного профиля.
        branch = symbols["keyDecode"] + 3
        # ZOO_2 вызывает 0890h: CALL 037Ah → JMP CE1Dh и продолжает с 0893h.
        # Перехват штатного посимвольного вывода считает и управляющий байт.
        zoo = (ROOT / "assets/games/families/zoo/originals/Zoo-lafan.exi").read_bytes()
        assert zoo[0x890:0x893] == bytes.fromhex("CD 7A 03")
        assert zoo[0x37a:0x37d] == bytes.fromhex("C3 1D CE")
        memory[0x890:0x894] = zoo[0x890:0x893] + b"\xc9"
        memory[0x37a:0x37d] = zoo[0x37a:0x37d]
        memory[0x950:0x954] = b"A\nB\0"
        char_entry = symbols["mon2_printCharOld"]
        # PUSH H / ... / POP H сохраняет адрес строки, как штатный printChar.
        char_probe = bytes.fromhex("E5 21 10 70 34 79 32 11 70 E1 C9")
        memory[0x7100:0x7100+len(char_probe)] = char_probe
        for requested in (monitor, rf, default):
            switch(requested)
            assert memory[0xce1d:0xce20] == b"\xc3" + word(symbols["printStringZ"])
            original = memory[char_entry:char_entry+3]
            memory[char_entry:char_entry+3] = bytes.fromhex("C3 00 71")
            memory[0x7010:0x7012] = bytes(2)
            execute(bytes.fromhex("21 50 09") + call(0x890) + bytes.fromhex("22 12 70"))
            assert memory[0x7010:0x7014] == bytes.fromhex("03 42 53 09"), requested
            memory[char_entry:char_entry+3] = original
            for value in (0x14, 0x10, 0x16, 0):
                execute(bytes((0x3e, value, 0x32, 0x5c, 0xc6)))
                assert memory[0xc65c] == value
                assert memory[branch:branch+3] == b"\xca" + word(symbols["keyToggle"])

        for profile in (monitor, rf):
            switch(profile)
            reads = [0xc377, 0xc806, 0xc824, 0xf806]
            writes = [0xc3d0, 0xc80c, 0xf80c, symbols['printer']]
            if profile == monitor:
                reads.append(0xc827)
            else:
                writes.extend((0xc827, 0xc83f, 0xc842, 0xc857, 0xc85a))
            for entry in reads+writes:
                # XRA A перед MVI A очищает CF; сравниваем результат и остальные регистры.
                execute(b'\xaf'+prefix+b'\x55'+call(entry)+suffix)
                assert memory[0x7ffa:0x8000] == bytes.fromhex('BC 9A 78 56 34 12')
                assert memory[0x7ff9] == (0x3f if entry in reads else 0x55), hex(entry)
                assert bool(memory[0x7ff8]&1) == (entry in reads), hex(entry)

        # Изменение последнего операнда здесь различает повторную установку
        # идентичных байтов и полное отсутствие записи при смене ABI.
        memory[0xf85f] ^= 1
        marker = memory[0xf85f]
        switch(monitor)
        switch(default)
        assert memory[0xf85f] == marker
        memory[0xf85f] ^= 1

        # Штатный щелчок MX загружает один и тот же отсчёт в CH2.
        click = symbols["ramfosKeySound"]
        prepare = symbols["ioKeyClockInit"]
        counter = symbols["IO_PIT_CH2"]
        memory[prepare:prepare+5] = b'\x21' + word(symbols["IO_PIT_CH0"]) + b'\xAF\xC9'
        original_screen = memory[0x9000:0xc000]
        execute(prefix + b'\x01' + call(symbols["biosBeep"]) + suffix)
        assert memory[0x7ffa:0x8000] == bytes.fromhex("BC 9A 78 56 34 12")
        # ticks хранит последнюю запись в регистре. Второй байт счёта равен нулю.
        assert memory[counter] == 0
        assert memory[0x9000:0xc000] == original_screen
        memory[click] = 0xc9
        memory[counter] = 0xa5
        execute(call(symbols["biosBeep"]))
        assert memory[counter] == 0xa5
        memory[click] = 0xe5

        # У прямого исторического C848h сохраняется передача частоты и длительности.
        timer = symbols["beepTimer"]
        probe = bytes.fromhex("EB 22 00 70 60 69 22 02 70 C9")
        saved = memory[timer:timer+len(probe)]
        memory[timer:timer+len(probe)] = probe
        execute(prefix + b'\x01' + call(symbols["bios_beepTimer"]))
        assert memory[0x7000:0x7004] == bytes.fromhex("78 56 34 12")
        memory[timer:timer+len(probe)] = saved

        font = (BUILD / "fonts" / "Rotate.i80").read_bytes()
        address = symbols["FONT_ENGINE_BASE"]
        memory[address:address+len(font)] = font
        execute(call(address))
        rendering = {
            name: bytes(memory[symbols[name]:symbols[name]+3])
            for name in ("mon2_printCharOld", "mon2_printStringOld")
        }
        for row, column in ((0, 0), (1, 3), (23, 40)):
            execute(b"\x21" + bytes([column, row]) + call(symbols["bios_setCursorPos"]) +
                    call(symbols["bios_getCursorPos"]) + bytes.fromhex("22 00 70"))
            assert memory[0xc63e:0xc640] == bytes([8 + 10*row, 3*column])
            assert memory[0x7000:0x7002] == bytes([column, row])

        top = symbols["APP_MEMORY_END"] - 1
        limit = symbols["v_memTop"]
        memory[limit:limit+2] = word(top)
        execute(bytes.fromhex("21 FF 8F") + call(symbols["bios_setMemTop"]) +
                call(symbols["bios_getMemTop"]) + bytes.fromhex("22 00 70"))
        assert memory[0x7000:0x7002] == word(top) == bytes.fromhex("FF 8F")
        # Однобанковая модель исполняет настоящий BIOS и драйвер окна.
        # Вместо DOS выдаём физическую страницу 6 и считаем запросы.
        gate = symbols["mx_callRegs"]
        mock = bytes.fromhex("E1 23 23 E5 21 10 70 34 06 06 AF C9")
        saved_gate = memory[gate:gate+len(mock)]
        memory[gate:gate+len(mock)] = mock
        memory[0x7010] = 0
        page = symbols["RAMFOS_PAGE_STATE"]
        memory[page] = 0
        write = bytes.fromhex("21 00 41 0E A5 AF") + call(0xf839)
        read = bytes.fromhex("21 00 41 0E 00 AF") + call(0xf836)
        execute(write)
        assert memory[0x4100] == 0xa5 and memory[0x7010] == 1
        assert memory[0xf837:0xf839] == word(symbols["RAMFOS_WINDOW_READ"])
        assert memory[0xf83a:0xf83c] == word(symbols["RAMFOS_WINDOW_WRITE"])
        setup = bytes.fromhex("21 00 41 0E A5 37")  # STC перед проверкой успешного CF.
        baseline = execute(setup)
        assert execute(setup + call(0xf836)) - baseline == 81
        assert execute(setup + call(0xf839)) - baseline == 81
        execute(read + bytes.fromhex("79 32 11 70"))
        assert memory[0x7011] == 0xa5 and memory[0x7010] == 1
        execute(bytes.fromhex("21 00 41 0E 5A 3E 01") + call(0xf839) + b"\xf5")
        assert not memory[0x7ffe] & 1 and memory[0x4100] == 0x5a
        assert memory[0xfffd] == 6 and memory[0x7010] == 1
        tail = symbols["MEM_DATA_LIMIT"]
        execute(b"\x21" + word(tail) + bytes.fromhex("0E 59 AF") + call(0xf839))
        assert memory[tail] == 0x59
        memory[gate:gate+len(mock)] = saved_gate

        switch(monitor)
        assert memory[0xf837:0xf839] == word(symbols["ramfosReadAny"])
        assert memory[0xf83a:0xf83c] == word(symbols["ramfosWriteAny"])
        for name, entry in rendering.items():
            assert bytes(memory[symbols[name]:symbols[name]+3]) == entry
        assert memory[0xc821] == memory[0xc82d] == 0xc9
        assert all(byte == 0xc9 for byte in memory[0xc836:0xc85d])
        # В STD аппаратное окно скрывает код IO/MEM. Запрещаем любые входы в него.
        memory[0xf000:] = b"\x76" * 0x1000
        memory[0xff01] = 0xff
        memory[symbols["mon2_vars.beepFreq"]:symbols["mon2_vars.beepFreq"]+2] = b"\x01\x01"
        execute(call(symbols["mon2_setKeybMode91"]))
        assert memory[0xff03] == 0x91 and memory[0xffe3] == 0x76
        execute(call(symbols["mon2_keyScan"]))
        assert memory[0xff03] == 0x82 and memory[0xffe3] == 0x76
        execute(call(symbols["mon2_beep_Old"]))
        assert memory[0xff03] == 0x0a and memory[0xffe3] == 0x76
        old_sp = symbols["mon2_vars.oldSP"]
        memory[old_sp:old_sp+2] = bytes(2)
        execute(call(symbols["mon2_clearScreenOld"]))
        assert memory[old_sp:old_sp+2] == word(0x8000-6)
        cursor = symbols["mon2_vars.cursorY"]
        memory[cursor:cursor+2] = b"\x08\x00"
        memory[symbols["bios_upper.escMode"]] = 0xff
        execute(b"\x0eA" + call(symbols["mon2_printChar"]))
        assert memory[cursor+1] == 3 and any(memory[0x9000:0xc000])

        # Модель не отображает банки. Подмена только после аппаратного возврата.
        memory[symbols["v_dosBanked"]] = 1
        resume = symbols["biosBankReturn"]
        memory[resume:resume+3] = bytes.fromhex("C3 80 20")
        memory[0xf7fc] = 3
        execute(b"\xc3" + word(symbols["mon2_init"]))
        assert memory[0xfffc] == 3
    assert tables[default] != tables[monitor]
    print("ABI RAMFOS/MON2, публичный выбор, STD клавиатура/звук/шрифт и выход через C000h проверены.")


if __name__ == "__main__":
    main()
