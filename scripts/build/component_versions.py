"""Номер компонента по исходникам, общий для его вариантов MAIN/EXEC и MX/MMX."""
import hashlib
import os
import re
import subprocess
import sys

from build_cache import ROOT, assembly_inputs, build_lock, input_bytes

STATES = ROOT / 'source/common/versions'
COUNTER_ENV = 'SPECIALIST_VERSION_COUNTER'
GENERATED = ('sdk/asm/abi/syscall-ids.inc', 'source/bios/syscall-tables.inc', 'source/dos/native-syscalls.inc')
# Линкер MXOS выбирает части по манифестам и собирает несколько отдельных образов.
ROOTS = {
    'MXOS': ['source/' + name for name in ('bios', 'dos', 'io', 'mem', 'common', 'bootstrap')]
            + ['source/ctrl/mxos.inc', 'sdk/asm/lib/ui-copy-rect.inc'],
    'NC': ['source/nc/NC.asm', 'source/nc/NC_DOS.asm'],
    'EDIT': ['source/edit/EDIT.asm', 'source/edit/EDIT_DOS.asm'],
    'FORMAT': ['source/format/FORMAT.asm'],
}
LINK_INPUTS = {
    'MXOS': ['source/bios/layout.json', 'source/dos/layout.json', 'source/bios/syscalls.json',
             'assets/system-rom/fonts/6x8-KOI8.pf', 'scripts/build/build-bios-dos.py',
             'scripts/build/build-banked-dos.py', 'scripts/build/build-banked-transport.py',
             'scripts/build/build-bootstrap.py', 'scripts/build/build-mx.py', 'scripts/build/build-syscalls.py',
             'scripts/build/build-compact-font.py', 'scripts/build/font-format.py', 'scripts/build/pack-dos.py'],
    'NC': ['scripts/build/build-nc.py'], 'EDIT': ['scripts/build/build-editor.py'], 'FORMAT': [],
}


def source_digest(component):
    excludes = [STATES, ROOT / 'bin']
    if component == 'MXOS':
        excludes.extend(ROOT / name for name in GENERATED)
    roots = [ROOT / name for name in ROOTS[component]]
    paths = assembly_inputs(roots, excludes, [ROOT / 'bin', ROOT / 'sdk/asm'], roots[0].parent)
    paths.update(ROOT / name for name in LINK_INPUTS[component])
    if component in ('NC', 'EDIT'):
        paths.update(ROOT / name for name in ('scripts/build/build-driver.py', 'scripts/build/pack-dos.py',
                                              'scripts/images/cpu.py', 'scripts/images/executable.py'))
    paths.add(ROOT / 'source/common/version.inc')
    result = hashlib.sha256()
    for path in sorted(paths, key=lambda p: p.as_posix().lower()):
        if not path.is_file():
            continue  # Сгенерированные INCLUDE появляются в bin при линковке.
        content = input_bytes(path, path.stat())
        if path.suffix.lower() in ('.asm', '.inc', '.json', '.py'):
            content = content.replace(b'\r\n', b'\n')
        result.update(path.relative_to(ROOT).as_posix().lower().encode() + b'\0')
        result.update(hashlib.sha256(content).digest())
    return result.hexdigest()


def numbered_build(component, run):
    """Вызывающий удерживает блокировку сборки до записи подтверждённого номера."""
    path = STATES / (component.lower() + '.inc')
    source = path.read_text(encoding='ascii')
    base = re.search(rf'^[ \t]*DEFINE[ \t]+{component}_VERSION[ \t]+"(\d+\.\d+)"[ \t]*$', source, re.M)
    field = re.search(r'^[ \t]*DEFINE[ \t]+COMPONENT_COUNTER[ \t]+(\d+)[ \t]*;[ \t]*(\d+\.\d+)[ \t]+(-|[0-9a-f]{64})$', source, re.M)
    if not base or not field or int(field[1]) > 65535:
        raise ValueError(f'Invalid version record: {path}')
    version = base[1]
    previous_counter, previous_version, previous_digest = field.groups()
    digest = source_digest(component)
    counter = 0
    if version == previous_version:
        counter = int(previous_counter)
        if digest != previous_digest:
            counter += 1
    if counter > 65535:
        raise ValueError(f'{component}: 255.255 exhausted, increase MAJOR.MINOR in {path}')
    print(f'[version] {component} {version}.{counter >> 8}.{counter & 255}', flush=True)
    signature = f'{version}/{counter}/{digest}'
    status = run(signature, {**os.environ, COUNTER_ENV: str(counter)})
    if status:
        return status
    if path.read_text(encoding='ascii') != source or source_digest(component) != digest:
        raise ValueError(f'{component}: sources changed during the build, rebuild to record its version')
    if version == previous_version and digest == previous_digest:
        return 0
    line = f'    DEFINE COMPONENT_COUNTER {counter} ; {version} {digest}'
    temporary = path.with_suffix('.tmp')
    temporary.write_text(source[:field.start()] + line + source[field.end():], encoding='ascii', newline='\n')
    temporary.replace(path)
    return 0


def direct_build(component):
    """Самостоятельный запуск Python-сборщика использует тот же номер и блокировку."""
    if COUNTER_ENV not in os.environ:
        with build_lock():
            status = numbered_build(component, lambda signature, env: subprocess.call(
                [sys.executable, *sys.argv], env=env))
        raise SystemExit(status)
