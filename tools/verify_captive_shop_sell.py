#!/usr/bin/env python3
"""Compare inventory sale offers with CAPPO using only a local executable."""
import argparse
from pathlib import Path
import itertools
import struct
import subprocess
from verify_captive_gm_map import read_dos_executable, unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('cappo', type=Path)
    parser.add_argument('helper', type=Path)
    parser.add_argument('--repair', action='store_true', help='Verify repair prices and restored records')
    args = parser.parse_args()
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
    from unicorn.x86_const import (UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_SS,
        UC_X86_REG_SP, UC_X86_REG_DI, UC_X86_REG_SI, UC_X86_REG_AX, UC_X86_REG_CX,
        UC_X86_REG_DX, UC_X86_REG_IP)
    image = unpack_lzexe(read_dos_executable(args.cappo, 'CAPPO.EXE'))
    lines = subprocess.check_output([str(args.helper.resolve()), '--repair' if args.repair else '--sell'],
                                    input=image).decode('ascii').splitlines()
    if len(lines) != 95 * 4 * 4 * 4 * 3 * 3:
        raise ValueError('Unexpected offer count')
    cases = itertools.product(range(95), (0, 1, 7, 9), (0, 1, 4, 7), (0, 63, 127, 255),
                              (0, 9, 100), (1, 5, 9))
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x200000)
    cpu.mem_write(0x10000, image)
    cpu.mem_write(0x30000, image[0xe3f0:0xe3f0 + 0x10000])
    cpu.mem_write(0x1867e, b'\x00\x30')  # relocate DGROUP
    cpu.mem_write(0x1af86, b'\xc3')  # skip display-only annotation
    for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x3000), (UC_X86_REG_SS, 0x9000)):
        cpu.reg_write(reg, value)
    def stop_offer(cpu, address, size, data):
        cpu.emu_stop()
    cpu.hook_add(UC_HOOK_CODE, stop_offer, begin=0x1ae76, end=0x1ae76)
    cpu.hook_add(UC_HOOK_CODE, stop_offer, begin=0x1ae81, end=0x1ae81)
    decoded = {}
    count = 0
    for case, line in zip(cases, lines):
        _, _, _, _, mission, shop = case
        parts = line.split()
        rawhex, native = parts[:2]
        raw = bytes.fromhex(rawhex)
        if raw not in decoded:
            cpu.mem_write(0x38d0d, raw)
            cpu.mem_write(0x9fffc, b'\x00\x70')
            cpu.reg_write(UC_X86_REG_SP, 0xfffc)
            cpu.reg_write(UC_X86_REG_DI, 0x8d0d)
            cpu.emu_start(0x16239, 0x17000, count=100)
            if cpu.reg_read(UC_X86_REG_IP) != 0x7000:
                raise ValueError('Decode did not return')
            decoded[raw] = (cpu.reg_read(UC_X86_REG_AX) & 255, cpu.reg_read(UC_X86_REG_CX))
        kind, pair = decoded[raw]
        if args.repair and 1 <= kind <= 95:
            cpu.mem_write(0x38d0d, raw)
            cpu.mem_write(0x3ae6c, struct.pack('<H', 0x9e60))
            cpu.mem_write(0x9fffc, b'\x00\x70')
            cpu.reg_write(UC_X86_REG_SP, 0xfffc)
            cpu.reg_write(UC_X86_REG_AX, kind)
            cpu.reg_write(UC_X86_REG_DI, 0x8d0d)
            cpu.emu_start(0x1acde, 0x17000, count=100)
            if cpu.reg_read(UC_X86_REG_IP) != 0x7000 or bytes(cpu.mem_read(0x38d0d, 4)).hex() != parts[2]:
                raise ValueError(f'Repair state mismatch at {case}')
        if not 1 <= kind <= 95 or pair >> 8 >= 8:
            if int(native):
                raise ValueError('Invalid record received an offer')
        else:
            cpu.mem_write(0x38d0d, raw)
            for offset, value in ((0x8d11, kind - 1), (0x8d13, pair & 255), (0x8d15, pair >> 8),
                                  (0x5e86, mission), (0x8d03, shop), (0xae6c, 0x9e60),
                                  (0xae48, int(args.repair))):
                cpu.mem_write(0x30000 + offset, struct.pack('<H', value))
            cpu.reg_write(UC_X86_REG_SP, 0xfffc)
            cpu.emu_start(0x1ae0a, 0x17000, count=300)
            ip = cpu.reg_read(UC_X86_REG_IP)
            expected = cpu.reg_read(UC_X86_REG_DX) if ip == 0xae76 else 0
            if ip not in (0xae76, 0xae81) or int(native) != expected:
                raise ValueError(f'Sale mismatch at {case}: native={native} original={expected} ip={ip:x}')
        count += 1
    print(f'Shop {"repair costs" if args.repair else "sale offers"}={count}, differences=0')


if __name__ == '__main__':
    main()
