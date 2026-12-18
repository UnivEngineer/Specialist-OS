"""Сверить сохранённые номера компонентов со строками в загрузчиках и системных образах."""
from pathlib import Path
import re
import runpy
import sys
from tempfile import TemporaryDirectory
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[2]
read_tree = runpy.run_path(str(Path(__file__).with_name('check-nested-image.py')))['read_tree']

sys.path.insert(0, str(ROOT / 'scripts/build'))
import component_versions


def check_increment():
    first = '1' * 64
    second = '2' * 64
    with TemporaryDirectory() as folder, patch.object(component_versions, 'STATES', Path(folder)):
        state = Path(folder) / 'nc.inc'
        original = f'    DEFINE NC_VERSION "3.0"\n    DEFINE COMPONENT_COUNTER 255 ; 3.0 {first}\n'
        state.write_text(original, encoding='ascii')
        seen = []

        def build(status):
            def run(signature, env):
                seen.append(int(env[component_versions.COUNTER_ENV]))
                return status
            return component_versions.numbered_build('NC', run)

        with patch.object(component_versions, 'source_digest', return_value=first):
            assert build(0) == 0 and state.read_text(encoding='ascii') == original
        with patch.object(component_versions, 'source_digest', return_value=second):
            assert build(1) == 1 and state.read_text(encoding='ascii') == original
            assert build(0) == 0 and build(0) == 0
            assert f'COMPONENT_COUNTER 256 ; 3.0 {second}' in state.read_text(encoding='ascii')
        assert seen == [255, 256, 256, 256]


def version(component):
    record = (ROOT / f'source/common/versions/{component.lower()}.inc').read_text(encoding='ascii')
    base = re.search(rf'DEFINE {component}_VERSION[ \t]+"(\d+\.\d+)"', record)[1]
    count = int(re.search(r'DEFINE COMPONENT_COUNTER (\d+)', record)[1])
    return f'{base}.{count >> 8}.{count & 255}'


def check_banner(data, prefix, number, name):
    banners = set(re.findall(re.escape(prefix.encode()) + rb' (\d+\.\d+\.\d+\.\d+)', data))
    assert banners == {number.encode()}, (name, number, banners)


def main():
    check_increment()
    system = version('MXOS')
    kernel = (ROOT / 'bin/DOS.sys').read_bytes()
    check_banner(kernel, 'DOS', system, 'DOS.sys')
    programs = [('NC', 'Commander', ('NC.COM', 'NC_MN.COM', 'NC_CORE.DLL')),
                ('EDIT', 'EDIT', ('EDIT.COM', 'EDIT_MN.COM')), ('FORMAT', 'FORMAT', ('FORMAT.COM',))]
    for name, stage, fat12 in (('C-Flash-512k-MMX-System-Emu80.bin', 'bootstrap/BOOT.bin', False),
                               ('A-Floppy-720k-MX-System.img', 'mx/stage.bin', True),
                               ('A-Floppy-720k-MX-ROM-Bundle.img', 'mx/stage.bin', True)):
        image = (ROOT / 'images' / name).read_bytes()
        bootstrap = (ROOT / 'bin' / stage).read_bytes()
        check_banner(bootstrap, 'BIOS', system, stage)
        assert bootstrap in image and kernel in image, name
        if fat12:
            # Обе дискеты поставляют переменные DOS и эталоны MAIN даже с BIOS в ПЗУ.
            for template in ('DOS.defaults.bin', 'BIOS.main-profile.bin'):
                assert (ROOT / 'bin' / template).read_bytes() in image, (name, template)
        files = read_tree(image, fat12=fat12)[0]
        for component, prefix, names in programs:
            for filename in names:
                check_banner(files['DOS/' + filename], prefix, version(component), f'{name}/{filename}')
    print('Component versions match in both bootstraps and system images.')


if __name__ == '__main__':
    main()
