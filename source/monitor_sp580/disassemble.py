"""Восстановить два диапазона SP-580.COM для «Специалист-MX»."""

import hashlib
from pathlib import Path
import re
import runpy


HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
ARCHIVE = ROOT / 'assets/programs/SP-580.COM'
SHA256 = '55845ab4181d15440defceab2c4006d83b0708b617519632280ad4d41de66547'

# Адрес после диапазона исключён. В начале шрифта лежат три коротких входа.
CODE = ((0xC000, 0xC400), (0xC427, 0xC43B), (0xC800, 0xC965),
        (0xF800, 0xFF0C), (0xFF2F, 0xFF40), (0xFF41, 0xFF47))
SECTIONS = (('core.inc', 0xC000, 0xC800), ('debugger.inc', 0xC800, 0xCFF0),
            ('shell.inc', 0xF800, 0xFFE0))
NAMES = {
    0xC000: ('sp580ColdEntry', 'Холодный вход, устанавливает стек и ВВ55.'),
    0xC010: ('sp580ClearScreen', 'Стековая очистка видеопамяти, заполнитель из 8FFAh.'),
    0xC03A: ('sp580PrintHex', 'Вывод A двумя шестнадцатеричными цифрами.'),
    0xC04F: ('sp580PrintChar', 'Вывод символа C через указатель обработчика в 8FDFh.'),
    0xC254: ('sp580KeybMode82', 'Вернуть ВВ55 в режим опроса клавиатуры.'),
    0xC25A: ('sp580KeybMode91', 'Перевести ВВ55 в режим чтения.'),
    0xC337: ('sp580ReadKey', 'Вектор ввода клавиши через переменную 8FE5h.'),
    0xC377: ('sp580TapeReadSelect', 'Выбрать способ чтения магнитной ленты.'),
    0xC3D9: ('sp580ComputeChecksum', 'Контрольная сумма диапазона.'),
    0xC400: ('sp580Font', 'Растры знаков, по восемь байт на знакоместо.'),
    0xC427: ('sp580CompareHLDE', 'Сравнить адреса HL и DE.'),
    0xC800: ('sp580Debugger', 'Таблица входов отладчика SP-580.'),
    0xC965: ('sp580DebuggerPorts', 'Три адреса, редактируемые командами отладчика.'),
    0xC96B: ('sp580DebuggerMessages', 'Строки подсказок отладчика в исходных кодах.'),
    0xC9BE: ('sp580Help', 'Справка монитора.'),
    0xF800: ('sp580Vectors', 'Таблица переходов исторического монитора.'),
    0xF83B: ('sp580Init', 'Инициализация ВИ53, переменных и выбор отладчика.'),
    0xF874: ('sp580CommandLoop', 'Приглашение, ввод и диспетчеризация команды.'),
    0xF8E1: ('sp580CommandError', 'Сообщить об ошибке и продолжить с приглашения.'),
    0xF901: ('sp580ReadCommand', 'Прочитать командную строку.'),
    0xF930: ('sp580ReadCommandArgs', 'Разобрать до трёх шестнадцатеричных аргументов.'),
    0xFC2B: ('sp580KeyScan', 'Опрос матрицы клавиатуры.'),
    0xFCCF: ('sp580PrintString', 'Вывести ASCIIZ по HL.'),
    0xFDEB: ('sp580TapeRead', 'Вход чтения байта с магнитной ленты.'),
    0xFED0: ('sp580Printer', 'Вывод символа на принтер через второй ВВ55.'),
    0xFF0C: ('sp580DataFF0C', 'Байты перед шаблоном переменных.'),
    0xFF0E: ('sp580InitialState', 'Копируется в 8FDFh–8FFFh.'),
    0xFF47: ('sp580Prompt', 'Приглашение и строки команд монитора.'),
    0xFF80: ('sp580KeyTable', 'Таблица кодов к строкам матрицы клавиатуры.'),
}


def offset(address):
    if address < 0xF800:
        return address - 0xC000 + 0x30
    return address - 0xF800 + 0x1020


def main():
    data = ARCHIVE.read_bytes()
    if len(data) != 6144 or hashlib.sha256(data).hexdigest() != SHA256:
        raise ValueError(f'Неизвестный эталон {ARCHIVE.name}')
    decoder = runpy.run_path(str(ROOT / 'scripts/monitor2/disassemble.py'))
    instructions = {}
    operands = set()
    for start, end in CODE:
        address = start
        while address < end:
            size, text = decoder['decode'](data, offset(address))
            if address + size > end:
                raise ValueError(f'Команда пересекает границу данных: {address:04X}h')
            instructions[address] = size, text
            operands.update(range(address + 1, address + size))
            address += size

    labels = {address: name for address, (name, _) in NAMES.items()}
    reference = re.compile(r'0([0-9A-F]{4})h')
    for _, text in instructions.values():
        for value in reference.findall(text):
            address = int(value, 16)
            if address not in operands and any(start <= address < end for _, start, end in SECTIONS):
                labels.setdefault(address, f'L{address:04X}')

    for name, start, end in SECTIONS:
        lines = ['; Восстановлено из assets/programs/SP-580.COM. Адреса и байты сохранены.', '']
        address = start
        while address < end:
            if address in NAMES:
                lines.extend(('', f'; {NAMES[address][1]}'))
            if address in labels:
                lines.append(labels[address] + ':')
            if address in instructions:
                size, text = instructions[address]
                if not text.startswith('ld sp,'):
                    text = reference.sub(lambda m: labels.get(int(m[1], 16), m[0]), text)
            else:
                size = 1
                while (size < 8 and address + size < end and
                       address + size not in instructions and address + size not in labels):
                    size += 1
                values = data[offset(address):offset(address) + size]
                text = 'DB ' + ','.join(decoder['hexn'](value) for value in values)
            lines.append(f'    {text:<43} ; {address:04X}h')
            address += size
        (HERE / name).write_bytes(('\n'.join(lines) + '\n').encode('utf-8'))


if __name__ == '__main__':
    main()
