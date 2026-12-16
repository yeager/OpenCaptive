#!/usr/bin/env python3
"""Compare the native 7811 landing-event gate with local CAPPO code.

The B444 dialog is replaced with a chosen result. No original data is written.
"""
import argparse
from pathlib import Path
import random
import struct
import subprocess
from verify_captive_gm_map import unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('cappo_exe', type=Path)
    parser.add_argument('native_helper', type=Path)
    args = parser.parse_args()
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
    from unicorn.x86_const import (UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_SS,
        UC_X86_REG_SP, UC_X86_REG_IP, UC_X86_REG_EFLAGS)

    image = unpack_lzexe(args.cappo_exe.read_bytes())
    if image[0x7811:0x7816] != bytes.fromhex('833e1e9301'):
        raise ValueError('unexpected CAPPO landing-event entry')
    rng = random.Random(7811)
    cases = []
    for i in range(1000):
        position = rng.randrange(65536)
        a, b = rng.randrange(65536), rng.randrange(65536)
        if i % 4 == 0:
            a = position
        elif i % 4 == 1:
            b = position
        elif i % 4 == 2:
            a = b = position
        count = (0, 1, 2, 65535)[(i // 4) % 4]
        cases.append((count, position, a, b, rng.randrange(65536),
                      rng.randrange(65536), i % 2))
    native = subprocess.check_output([str(args.native_helper.resolve())], text=True,
        input=''.join(' '.join(map(str, case)) + '\n' for case in cases)).splitlines()
    if len(native) != len(cases):
        raise ValueError('invalid native result count')
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x200000)
    cpu.mem_write(0x10000, image)
    cpu.reg_write(UC_X86_REG_CS, 0x1000)
    cpu.reg_write(UC_X86_REG_DS, 0x3000)
    cpu.reg_write(UC_X86_REG_SS, 0x9000)
    observed = {}

    def hook(uc, address, size, _):
        if address == 0x1B444:
            observed['dialog'] = True
            sp = uc.reg_read(UC_X86_REG_SP)
            ret = struct.unpack('<H', uc.mem_read(0x90000 + sp, 2))[0]
            flags = uc.reg_read(UC_X86_REG_EFLAGS)
            uc.reg_write(UC_X86_REG_EFLAGS, (flags | 0x40) if observed['confirmed'] else (flags & ~0x40))
            uc.reg_write(UC_X86_REG_SP, (sp + 2) & 0xFFFF)
            uc.reg_write(UC_X86_REG_IP, ret)
        elif address == 0x171A1:
            observed['committed'] = True
            uc.emu_stop()

    cpu.hook_add(UC_HOOK_CODE, hook)
    differences = 0
    for case, line in zip(cases, native):
        count, pos, a, b, event, aux, confirmed = case
        observed.clear()
        observed['confirmed'] = confirmed
        for offset, value in ((0x931E, count), (0x5E95, pos), (0x601D, a),
                              (0x601F, b), (0x92D6, event), (0x92D8, aux)):
            cpu.mem_write(0x30000 + offset, struct.pack('<H', value))
        cpu.mem_write(0x9FFFC, b'\x00\x70')
        cpu.reg_write(UC_X86_REG_SP, 0xFFFC)
        cpu.reg_write(UC_X86_REG_EFLAGS, 2)
        cpu.emu_start(0x17811, 0x17000, count=200)
        words = [struct.unpack('<H', cpu.mem_read(0x30000 + off, 2))[0]
                 for off in (0x601D, 0x601F, 0x92D6, 0x92D8)]
        expected = [int(bool(observed.get('dialog'))), int(bool(observed.get('committed'))), *words]
        differences += list(map(int, line.split())) != expected
    print(f'Landing event cases={len(cases)}, differences={differences}')
    return int(differences != 0)


if __name__ == '__main__':
    raise SystemExit(main())
