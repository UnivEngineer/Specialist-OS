"""Исполнить детектор из BOOT.SYS на 8080 для всех размеров и двух типов шины."""
from pathlib import Path
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
BOOT = ROOT / 'bin/bootstrap'
sy = {key: int(value, 16) for key, value in re.findall(
    r'^(\w+): EQU 0x([\dA-Fa-f]+)', (BOOT / 'BOOT.sym').read_text('utf-8'), re.M)}
# Плоская модель. Заменяем только две операции с портами, не меняя детектор.
# Счётчик limit задаёт последний физический банк. При выходе за предел
# читаем FFh либо выбираем страницу по модулю количества банков.
asm = f"""
    ORG 0100h
    ld sp,{sy['STACK_ADDR']}
    xor a
    ld (limit),a
next:
    ld hl,03000h
fill:
    ld a,l
    xor 0A5h
    ld (hl),a
    inc l
    jp nz,fill
    call {sy['checkBootRam']}
    jp c,failed
    dec a
    ld hl,limit
    cp (hl)
    jp nz,failed
    ld hl,03000h
check:
    ld a,l
    xor 0A5h
    cp (hl)
    jp nz,failed
    inc l
    jp nz,check
    ld hl,limit
    inc (hl)
    jp nz,next
    ld a,(mirror)
    or a
    jp nz,done
    inc a
    ld (mirror),a
    jp next
done:
    ld a,1
    ld (success),a
failed:
    jp 02000h
limit:  DB 0
mirror: DB 0
read:
    push af
    push hl
    call map
    ld c,0FFh
    jp c,finish
    ld c,(hl)
    jp finish
write:
    push af
    push hl
    call map
    jp c,finish
    ld (hl),c
finish:
    pop hl
    pop af
    ret
map:
    ld hl,limit
    cp (hl)
    jp c,here
    jp z,here
    ld l,a
    ld a,(mirror)
    or a
    scf
    ret z
    ld a,l
    ld hl,limit
    sub (hl)
    dec a
    jp map
here:
    ld l,a
    ld h,030h
    or a
    ret
success = 02001h
    DS {sy['BOOT_STAGE_BASE']}-$,0
    INCBIN "BOOT.bin"
    DS {sy['BOOT_BYTE_READ']}-$,0
    jp read
    DS {sy['BOOT_BYTE_WRITE']}-$,0
    jp write
    END
"""
with tempfile.TemporaryDirectory() as work:
    folder = Path(work)
    # BOOT копирует в окно две процедуры. В стенде они уже находятся там.
    stage = bytearray((BOOT / 'BOOT.bin').read_bytes())
    stage[sy['moveCore'] - sy['BOOT_STAGE_BASE']] = 0xc9
    (folder / 'BOOT.bin').write_bytes(stage)
    (folder / 'probe.asm').write_text(asm, encoding='utf-8')
    subprocess.run([ROOT / 'tasm/sjasmplus.exe', '--i8080', '--raw=probe.bin',
                    'probe.asm'], cwd=folder, check=True)
    (folder / 'input.bin').write_bytes(bytes(256) + (folder / 'probe.bin').read_bytes())
    subprocess.run(['D:/Projects/RetroPC/Specialist/MySoft/z88dk/bin/z88dk-ticks.exe',
                    '-m8080', '-pc', '100', '-end', '2000', '-counter', '800000000',
                    '-output', 'output.bin', 'input.bin'], cwd=folder, check=True, timeout=60)
    data = (folder / 'output.bin').read_bytes()
    assert data[0x2001] == 1 and data[65542:65544] == b'\x00\x20'
    print('PASS 1..256 banks, open bus, mirrors and probe byte restoration')
