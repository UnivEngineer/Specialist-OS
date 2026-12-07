"""Адресная классификация фактически исполненных входов игры в код среды."""

from pathlib import Path
import re


ROOT = Path(__file__).resolve().parents[2]
SDK_BIOS = "sdk/asm/abi/bios.inc"
SDK_MEMORY = "sdk/asm/abi/memory.inc"
MONITOR2 = "source/monitor2/monitor.inc"
MONWIN = "source/monitor_win/MONWIN.asm"
RAMFOS_LOW = "source/ramfos/c800.inc"
RAMFOS_HIGH = "source/ramfos/f800.inc"
RESIDENT_HIGH = "source/bios/ramfos-high-vectors.inc"
SP580 = "source/monitor_sp580/shell.inc"


def _sdk_entries(path, names):
    source = (ROOT / path).read_text(encoding="utf-8")
    values = {name: int(value, 16) for name, value in
              re.findall(r"^([a-zA-Z_]\w*)\s*=\s*([0-9A-Fa-f]+)h\b", source, re.MULTILINE)}
    return {values[name]: (name, path) for name in names.split()}


def _vectors(start, path, names):
    # Точка в списке занимает место в таблице, но не задаёт публичный вход.
    return {start + 3 * index: (name, path)
            for index, name in enumerate(names.split()) if name != "."}


MONITOR2_LOW = _sdk_entries(SDK_BIOS, """
mon2_init mon2_clearScreenOld mon2_printCharOld mon2_beep_Old mon2_delay_l
mon2_delay_b mon2_setKeybMode82 mon2_setKeybMode91 mon2_getchOld mon2_tapeReadOld
mon2_tapeWriteOld mon2_cmp_hl_de mon2_memcpy_bc_hl mon2_readKeyRowsOld mon2_printStringOld
""")
MONITOR2_VECTORS = _sdk_entries(SDK_BIOS, """
mon2_reboot mon2_getch mon2_tapeRead mon2_printChar mon2_tapeWrite mon2_input
mon2_keyCheck mon2_printHexByte mon2_printStringZ mon2_keyScan mon2_getCursorPos
mon2_tapeLoad mon2_tapeSave mon2_calcCS mon2_setMemTop mon2_getMemTop
""")
NATIVE_BIOS = _sdk_entries(SDK_BIOS, """
bios_init bios_getch bios_tapeRead bios_printChar bios_tapeWrite bios_printCharA
bios_keyCheck bios_printHexByte bios_printStringZ bios_keyScan bios_getCursorPos
bios_getGlyph bios_tapeLoad bios_tapeSave bios_calcCS bios_bottomLine bios_getMemTop
bios_setMemTop bios_input bios_strToHex bios_setCursorPos bios_printerEcho bios_printer
bios_fileDialog bios_beepTimer bios_setColor bios_clearScreen bios_oldBeep
bios_cmp_hl_de bios_printerInit bios_cycleTapeMode bios_reboot
""")
NATIVE_MEMORY = _sdk_entries(SDK_MEMORY, """
mx_callPacket mx_callCPM mx_callRegs mx_queueBind mx_queueFlush mx_memcpyFar
mx_memInfo mx_memory mx_routeCall mx_printChar mx_getCursorPos mx_setCursorPos
mx_printCharRaw mx_printHexByte mx_printHexWord mx_getMemTop mx_setMemTop
""")
RAMFOS_VECTORS = _vectors(0xC800, RAMFOS_LOW, """
j_biosInit j_keyWait j_tapeRead j_printChar j_tapeWrite j_printCharA j_keyCheck
j_printHex j_printString j_keyScan j_getCursorPos j_getCharFromScr j_tapeReadPilot
j_tapeWritePilot j_calcCrc j_setBottomLine j_getMemTop j_setMemTop j_input j_strToHex
j_setCursorPos printer printerHex j_inputFileName beep setColor fullClearScreen oldBeep
j_cmp_hl_de printerEchoMode tapeMode
""")
RAMFOS_UPPER_VECTORS = _vectors(0xF800, RAMFOS_HIGH, """
init j_keyWait j_tapeRead j_printChar j_tapeWrite j_printCharA j_keyCheck
j_printHex j_printString j_keyScan j_getCursorPos j_getCharFromScr
ramfosLoadDialog ramfosSaveDialog j_calcCrc fileSetType j_getMemTop j_setMemTop
j_pageReadAny j_pageWriteAny j_setCursorPos ramfosSave ramfosSetAddr ramfosGetName
ramfosSetName ramfosFind ramfosLoad ramfosDelete . ramfosExec
""")
# Нижние номера исторические. Их реализация в резидентном ядре может вернуть
# отмену или отказ. Внутренние стартовые входы адаптера F85Ah/F85Dh сюда не входят.
RESIDENT_RAMFOS_UPPER = {addr: (name, "source/bios/ramfos-vectors.inc" if addr < 0xF824 else RESIDENT_HIGH)
                         for addr, (name, _) in RAMFOS_UPPER_VECTORS.items()}
RESIDENT_RAMFOS_UPPER[0xF800] = ("bios_reboot", SDK_BIOS)
RESIDENT_RAMFOS_UPPER[0xF854] = ("biosCompatExit", "source/run/README.md")

MONWIN_VECTORS = _vectors(0xC800, MONWIN, """
monitor_entry getch tapeRead printChar tapeWrite input keyCheck printHexByte
printStringZ keyScan getCursorPos vector_C821 tapeLoad tapeSave calcCS vector_C82D
setMemTop getMemTop vector_C836 vector_C839 vector_C83C vector_C83F
""")
SP580_HIGH_NAMES = """
sp580Init sp580ReadKey sp580TapeRead sp580PrintChar tapeWrite vector_F80F vector_F812
sp580PrintHex sp580PrintString sp580KeyScan vector_F81E vector_F821 vector_F824
vector_F827 sp580ComputeChecksum vector_F82D vector_F830 vector_F833
"""
SP580_UPPER = _vectors(0xF800, SP580, SP580_HIGH_NAMES)
SP580_ORIGINAL_UPPER = _vectors(0xF800, "Emu80 dist/sp580/sp580a.bin; monitors/README.md", SP580_HIGH_NAMES)
SP580_DEBUGGER = _vectors(0xC800, "source/monitor_sp580/debugger.inc", """
sp580Debugger debugger_C803 debugger_C806 debugger_C809
""")

RESIDENT = frozenset(("MXOS", "MXRF", "STD"))
STANDARD = {
    "MXOS": MONITOR2_LOW | NATIVE_BIOS | RESIDENT_RAMFOS_UPPER | NATIVE_MEMORY,
    "MXRF": MONITOR2_LOW | NATIVE_BIOS | RESIDENT_RAMFOS_UPPER | NATIVE_MEMORY,
    "STD": MONITOR2_LOW | MONITOR2_VECTORS,
    "MONITOR2": MONITOR2_LOW | {addr: (name, MONITOR2) for addr, (name, _) in MONITOR2_VECTORS.items()},
    "RAMFOS": RAMFOS_VECTORS | RAMFOS_UPPER_VECTORS
    | {0xC000: ("ramfosGameExit", "source/ramfos/README.md"),
       0xF854: ("ramfosGameExit", "source/ramfos/README.md")},
    "SP580": SP580_UPPER | SP580_DEBUGGER | {0xC000: ("sp580ColdEntry", "source/monitor_sp580/core.inc")},
    "SP580-ORIGINAL": SP580_ORIGINAL_UPPER
    | {0xC000: ("sp580ColdEntry", "Emu80 dist/sp580/sp580.bin; monitors/README.md")},
    "MONWIN": MONWIN_VECTORS | {0xC000: ("monitorColdEntry", "source/monitor_win/README.md")},
}
MONITOR2_INTERNAL = {
    0xC84B: ("monitor2_command", MONITOR2),
    0xCC6C: ("printHexWord", MONITOR2),
    0xCE1D: ("printStringZ", MONITOR2),
    0xCE9D: ("printHexByte", MONITOR2),
}
RESIDENT_INTERNAL = {0xCE1D: ("printStringZ", "source/bios/layout.json; source/bios/README.md")}
INTERNAL_COMPATIBLE = {**{mode: RESIDENT_INTERNAL for mode in RESIDENT}, "MONITOR2": MONITOR2_INTERNAL}
PRIVATE = {
    "RAMFOS": {0xF85A: ("ramfosStart", RAMFOS_HIGH), 0xF85D: ("ramfosMonitor", RAMFOS_HIGH)},
    "SP580": {0xC010: ("sp580ClearScreen", "source/monitor_sp580/core.inc"),
              0xC337: ("sp580ReadKey", "source/monitor_sp580/core.inc"),
              0xC438: ("sp580PrintString", "source/monitor_sp580/core.inc"),
              0xF83B: ("sp580Init", SP580), 0xF874: ("sp580CommandLoop", SP580)},
    "MONWIN": {0xC842: ("monitorInit", MONWIN)},
}

PROFILE_ALIASES = {
    "MX": "MXOS", "NATIVE": "MXOS", "MXOS2": "MXOS", "MXOS-NATIVE": "MXOS",
    "MXRAMFOS": "MXRF", "MONITOR2-STD": "STD", "MON2-STD": "STD",
    "MON2": "MONITOR2", "MONITOR-2": "MONITOR2", "MONITOR2X": "MONITOR2",
    "RF": "RAMFOS", "RAMFOSX": "RAMFOS", "SP-580": "SP580", "SP580-MX": "SP580",
    "SP-580-ORIGINAL": "SP580-ORIGINAL", "WINDOW-MONITOR": "MONWIN",
}


def _profile(profile, monitor):
    mode = str(profile or "").strip().upper().lstrip("-").replace("_", "-")
    if mode.startswith("MON:"):
        monitor = monitor or mode[4:]
        mode = "MON"
    if mode == "MON":
        if not monitor:
            return "MONITOR2"
        named = monitor.strip().upper().replace("\\", "/")
        for prefix in ("C:/DOS/", "^:/DOS/", "DOS/"):
            if named.startswith(prefix):
                named = named[len(prefix):]
                break
        name = named.removesuffix(".MON")
        selected = PROFILE_ALIASES.get(name, name)
        return selected if selected in ("MONITOR2", "RAMFOS", "SP580", "MONWIN") else "unknown"
    selected = PROFILE_ALIASES.get(mode, mode)
    return selected if selected in STANDARD else "unknown"


def classify(profile, address, *, memory_kind=None, monitor=None):
    """Вернуть класс, канонический профиль, адрес, имя входа и источник.

    memory_kind='game' устанавливают по фактическому владению исполненным
    кодом, 'monitor' — при доказанной принадлежности текущему ядру среды.
    Пустое значение не утверждает владение. monitor уточняет режим MON.
    """
    if type(address) is not int or not 0 <= address <= 0xFFFF:
        raise ValueError("Адрес исполненного входа должен лежать в 0000h–FFFFh")
    if memory_kind not in (None, "game", "monitor"):
        raise ValueError("Владелец кода должен быть game, monitor или None")
    canonical = _profile(profile, monitor)
    classification, entry = "unclassified", (None, None)
    if canonical == "unknown":
        classification = "unknown_profile"
    elif memory_kind == "game":
        classification = "game_code"
    elif address in STANDARD[canonical]:
        classification, entry = "standard_abi", STANDARD[canonical][address]
    elif address in INTERNAL_COMPATIBLE.get(canonical, {}):
        classification, entry = "internal_compatible", INTERNAL_COMPATIBLE[canonical][address]
    elif address in PRIVATE.get(canonical, {}):
        classification, entry = "internal_monitor", PRIVATE[canonical][address]
    elif memory_kind == "monitor":
        classification = "internal_monitor"
    name, provenance = entry
    return dict(classification=classification, name=name, profile=canonical, address=address, provenance=provenance)
