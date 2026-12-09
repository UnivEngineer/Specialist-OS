"""Сборка файлового ядра для физической страницы ДОЗУ 0."""
from pathlib import Path
import json
import runpy

ROOT = Path(__file__).absolute().parents[2]


def main():
    runpy.run_path(str(ROOT/'scripts/build/build-banked-transport.py'))['main']()
    h = runpy.run_path(str(ROOT/'scripts/build/pack-dos.py'))
    _, groups = runpy.run_path(str(ROOT/'scripts/build/build-bios-dos.py'))['component_groups']()
    out = ROOT/'bin/banked'
    lines = []
    for unit in groups['dos']:
        for filename in unit['files']:
            if unit['name'] == 'reboot3':
                lines.append(h['include'](ROOT/'source/dos/kernel-start.inc'))
            else:
                lines.append(h['include'](ROOT/'source/dos'/filename))
    for name in ('cmp_hl_de','math','strcmp','move-external','memcpy_bc_hl','memmove_bc_hl',
                 'memset_de_20_b','argNext','calcCS','installDriver'):
        lines.append(h['include'](ROOT/f'source/common/{name}.inc'))
    (out/'kernel-layout.inc').write_text('\n'.join(lines)+'\n', encoding='utf-8')
    registry = json.loads((ROOT/'source/bios/syscalls.json').read_text(encoding='utf-8'))
    services = next(group['services'] for group in registry if group['group'] == 2)

    (out/'kernel-services.inc').write_text(''.join(
        f'    DW {next((v["target"].removeprefix("dos_") for v in services if v["id"] == i), "dosUnsupported")}\n' for i in range(max(v['id'] for v in services)+1)), encoding='utf-8')
    h['assemble'](ROOT/'source/dos/DOS.asm', out/'KERNEL.bin', [])
    sy = h['symbols'](out/'KERNEL.sym')
    raw = (out/'KERNEL.bin').read_bytes()
    kernel_size = sy['kernelEnd']-sy['DOS_CODE_START']
    assert sy['dosColdDefaults'] == sy['kernelEnd']
    assert len(raw)-kernel_size == sy['dosDefaultsEnd']-sy['dosWorkStart']
    (out.parent/'DOS.defaults.bin').write_bytes(raw[kernel_size:])
    (out/'KERNEL.bin').write_bytes(raw[:kernel_size])
    report = {key:sy[key] for key in ('dosCoreStart','dosCoreEnd','kernelEnd','dosWorkStart','dosDefaultsEnd','dosWorkEnd','DOS_BANK_DATA_ADDR','BANK_KERNEL_CACHE',
                                     'bankKernelCommand','kernelDispatch','v_drives','v_diskInfo')}
    report['bytes'] = (out/'KERNEL.bin').stat().st_size
    (out/'KERNEL.layout.json').write_text(json.dumps(report, indent=2)+'\n', encoding='utf-8')
    print(f'Bank DOS: {report["bytes"]} bytes, end {sy["kernelEnd"]:04X}h')


if __name__ == '__main__':
    main()
