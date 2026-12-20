#!/usr/bin/env python3
"""Compare matched-party placement writes with local CAPPO execution."""
import argparse
import ctypes as c
from pathlib import Path

from verify_captive_gm_map import read_dos_executable, unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('cappo', type=Path, help='Local DOS archive or executable')
    parser.add_argument('library', type=Path, help='Native placement and spawn-dispatch shared library')
    args = parser.parse_args()
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
    from unicorn.x86_const import (UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_SS,
                                   UC_X86_REG_SP, UC_X86_REG_IP)

    module = unpack_lzexe(read_dos_executable(args.cappo, 'CAPPO.EXE'))
    data, base = 0x0e3f * 16, 0x1e3f0
    byte = c.c_uint8

    class Slots(c.Structure):
        _fields_ = [('slots', byte * 256), ('cursor', c.c_uint16)]

    class Party(c.Structure):
        _fields_ = [('position', c.c_uint16), ('facing', c.c_uint),
                    ('order', byte * 4), ('inactive_mask', byte)]

    lib = c.CDLL(str(args.library.resolve()))
    run = lib.captive_cappo_placement_expire_pass_with_party
    run.argtypes = [c.POINTER(Slots), byte, c.POINTER(c.c_size_t), c.POINTER(byte), c.c_size_t,
                    c.POINTER(byte), c.c_size_t, c.c_uint16, c.c_void_p, c.c_void_p,
                    c.c_void_p, c.POINTER(Party)]
    run.restype = c.c_bool
    image = (byte * len(module)).from_buffer_copy(module)
    checked = 0
    for facing in range(4):
        indices = module[data + 0x5e28 + 4*facing:data + 0x5e2c + 4*facing]
        for direction in range(4):
            for selector in range(16):
                selection = module[data + 0x9c0c + 9*direction + selector]
                if selection & 0x80:
                    continue
                pointer = int.from_bytes(module[data + 0x9c90 + 2*selection:
                                                data + 0x9c92 + 2*selection], 'little')
                count = module[data + pointer]
                candidates = module[data + pointer + 1:data + pointer + 2 +
                                    (count if count <= 128 else 0)]
                if not any(index in candidates for index in indices):
                    continue
                for cursor, source in ((cursor, source) for cursor in (0, 248)
                                       for source in (*range(0x67, 0x6f), 0x70)):
                    slots = Slots()
                    for i in range(0, 256, 8):
                        slots.slots[i] = slots.slots[i+1] = 0xc0
                    slots.slots[:8] = bytes((20, 12, source, 0, 0, direction << 6 | selector, 4, 0))
                    slots.cursor = cursor
                    original = bytes(slots.slots)
                    grid = (byte * 2048)()
                    grid[12*64 + 20] = 0xa0
                    party = Party(0x0c14, facing, (byte * 4)(0, 1, 2, 3), 0)
                    offset = c.c_size_t()
                    reason = c.c_int()
                    if not run(c.byref(slots), 0, c.byref(offset), image, len(module), grid, 2048,
                               3, None, c.byref(reason), None, c.byref(party)):
                        raise ValueError(f'Native pass deferred: {facing}/{direction}/{selector}/{cursor}/{source}'
                                         f' at {offset.value} reason {reason.value}')
                    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
                    cpu.mem_map(0, 0x200000)
                    cpu.mem_write(0x10000, module)
                    cpu.mem_write(0x1000e, b'\0')
                    cpu.mem_write(base + 0x5ef5, original)
                    cpu.mem_write(base + 0x5e80, bytes((20, 0, 12, 0)))
                    cpu.mem_write(base + 0x5e38, indices)
                    cpu.mem_write(base + 0x8d7b, b'\0\0')
                    cpu.mem_write(base + 0x92af, b'\xff')
                    cpu.mem_write(base + 0x5ff5, cursor.to_bytes(2, 'little'))
                    cpu.mem_write(base + 0x7cb3, bytes(grid))
                    for i in range(4):
                        cpu.mem_write(base + 0x8dc7 + i*0x10e + 0x32, b'\0\0')
                    for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x1e3f),
                                       (UC_X86_REG_SS, 0x9000), (UC_X86_REG_SP, 0xfffc)):
                        cpu.reg_write(reg, value)
                    def skip_draw(uc, address, size, context):
                        sp = uc.reg_read(UC_X86_REG_SP)
                        target = int.from_bytes(uc.mem_read(0x90000 + sp, 2), 'little')
                        uc.reg_write(UC_X86_REG_SP, (sp + 2) & 0xffff)
                        uc.reg_write(UC_X86_REG_IP, target)
                    cpu.hook_add(UC_HOOK_CODE, skip_draw, begin=0x1a029, end=0x1a029)
                    cpu.emu_start(0x15042, 0x15063, count=50000)
                    if (cpu.reg_read(UC_X86_REG_IP) != 0x5063 or
                        bytes(cpu.mem_read(base + 0x5ef5, 256)) != bytes(slots.slots) or
                        int.from_bytes(cpu.mem_read(base + 0x5ff5, 2), 'little') != slots.cursor or
                        bytes(cpu.mem_read(base + 0x7cb3, 2048)) != bytes(grid)):
                        raise ValueError(f'Placement mismatch: {facing}/{direction}/{selector}/{cursor}/{source}')
                    checked += 1
    if not checked:
        raise ValueError('No matched placements tested')
    print(f'Matched-party placement passes verified: {checked}')


if __name__ == '__main__':
    main()
