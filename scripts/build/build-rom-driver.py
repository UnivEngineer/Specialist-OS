"""Сборка WORD16 DLL для C: и её копии по адресу, выбранному компоновщиком MAIN."""


def boot_driver(source, target, base, limit, pack, fmt):
    raw = target.with_suffix('.raw')
    pack['assemble'](source, raw, [])
    data = raw.read_bytes()
    end = pack['symbols'](raw.with_suffix('.sym'))['driverEnd']
    image = fmt['Image'](data[:end], reloc_kind=fmt['WORD16'],
                         relocations=fmt['relocation_table'](data[end:]))
    if base + end > limit:
        raise ValueError(f'{source.stem} exceeds the C: driver reservation')
    dll = fmt['encode'](image, 'dll')
    target.with_suffix('.dll').write_bytes(dll)
    target.with_suffix('.bin').write_bytes(fmt['relocated_body'](fmt['decode'](dll, 'dll'), base))
