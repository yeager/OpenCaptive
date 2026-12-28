#!/usr/bin/env python3
"""Compare static CAPPO drop acceptance and redraw flags with local code."""
import argparse
import ctypes
from pathlib import Path
import subprocess
import tempfile
import random
import struct

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
from unicorn.x86_const import (UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_SS,
                               UC_X86_REG_SP, UC_X86_REG_DI, UC_X86_REG_CX,
                               UC_X86_REG_IP, UC_X86_REG_EFLAGS)
from verify_captive_gm_map import read_dos_executable, unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo", type=Path)
    args = parser.parse_args()
    image = unpack_lzexe(read_dos_executable(args.cappo, "CAPPO.EXE"))
    root = Path(__file__).resolve().parents[1]
    with tempfile.TemporaryDirectory() as directory:
        source, library = Path(directory) / "drop.c", Path(directory) / "drop.so"
        source.write_text('#include "captive_combat_math.h"\n'
                          'int tile(uint8_t c){return captive_combat_drop_tile(c);}\n'
                          'int phase_tile(uint8_t c,uint16_t p){return captive_combat_drop_tile_in_phase(c,p);}\n'
                          'int record_tile(uint16_t p,int slot){CaptiveStepRecords r;'
                          'captive_step_records_init(&r);if(slot>=0)r.code_1b[slot].position=p;'
                          'return captive_combat_drop_tile_at(0x1b,3,p,&r);}\n'
                          'int destination(uint16_t p,const uint8_t*q,const uint16_t*d,uint16_t*out)'
                          '{return captive_combat_drop_destination(p,q,d,out);}'
                          'int redraw(uint16_t p,const uint8_t*t,uint16_t*out)'
                          '{return captive_combat_redraw_destination(p,t,out);}'
                          'int mark(uint8_t c){return captive_combat_drop_marks_tile(c);}\n')
        subprocess.run(["cc", "-shared", "-fPIC", "-I", str(root / "include"),
                        str(source), "-o", str(library)], check=True)
        native = ctypes.CDLL(str(library))
        cpu = Uc(UC_ARCH_X86, UC_MODE_16)
        cpu.mem_map(0, 0x100000)
        cpu.mem_write(0x10000, image)
        cpu.mem_write(0x30000, image[0xe3f0:0xe3f0 + 0x9bd0])
        for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x3000),
                           (UC_X86_REG_SS, 0x8000)):
            cpu.reg_write(reg, value)
        reached_mark = []
        def watch_mark(uc, address, size, data):
            reached_mark.append(address)
        cpu.hook_add(UC_HOOK_CODE, watch_mark, begin=0x172c0, end=0x172c0)

        def call(address, code):
            cpu.reg_write(UC_X86_REG_DS, 0x3000)
            cpu.mem_write(0x38000, bytes([code]))
            cpu.mem_write(0x8ff00, b"\x00\x01")
            cpu.reg_write(UC_X86_REG_SP, 0xff00)
            cpu.reg_write(UC_X86_REG_DI, 0x8000)
            cpu.emu_start(0x10000 + address, 0x10100, count=100)
            return cpu.mem_read(0x38000, 1)[0]

        dynamic = {0x1b, 0x22, 0x23, 0x2c, 0x2e, 0x30, 0x31, 0x32}
        native.phase_tile.argtypes = [ctypes.c_uint8, ctypes.c_uint16]
        for code in (0x2c, 0x2e, 0xac, 0xae):
            for phase in (0, 1, 2, 3, 4, 65535):
                cpu.mem_write(0x38cfd, phase.to_bytes(2, "little"))
                call(0x71b1, code)
                allowed = (cpu.reg_read(UC_X86_REG_CX) & 0xff) == 0
                assert native.phase_tile(code, phase) == int(allowed), (code, phase)
        native.record_tile.argtypes = [ctypes.c_uint16, ctypes.c_int]
        for position in (0x0000, 0x0a0a, 0x1f3f):
            for slot in range(-1, 4):
                cpu.mem_write(0xe3f0 + 0x5e95, position.to_bytes(2, "little"))
                for i in range(4):
                    value = position if i == slot else 0xffff
                    cpu.mem_write(0xe3f0 + 0x5ea3 - 4 * i, value.to_bytes(2, "little"))
                call(0x71b1, 0x1b)
                allowed = (cpu.reg_read(UC_X86_REG_CX) & 0xff) == 0
                assert native.record_tile(position, slot) == int(allowed), (position, slot)
        native.destination.argtypes = [ctypes.c_uint16, ctypes.POINTER(ctypes.c_uint8),
            ctypes.POINTER(ctypes.c_uint16), ctypes.POINTER(ctypes.c_uint16)]
        rng = random.Random(0x71b1)
        for _ in range(2000):
            position = (rng.randrange(32) << 8) | rng.randrange(64)
            quadrant = (ctypes.c_uint8 * 16)(*(rng.randrange(2, 6) for _ in range(16)))
            directions = (ctypes.c_uint16 * 8)(*(rng.randrange(-2, 3) & 65535 for _ in range(8)))
            out = ctypes.c_uint16(position)
            accepted = native.destination(position, quadrant, directions, ctypes.byref(out))
            cpu.mem_write(0x37c8f, bytes(quadrant))
            cpu.mem_write(0x37c9f, bytes(directions))
            cpu.mem_write(0x35e95, struct.pack("<H", position))
            call(0x71b1, 0x30 + rng.randrange(3))
            allowed = (cpu.reg_read(UC_X86_REG_CX) & 0xff) == 0
            actual = int.from_bytes(cpu.mem_read(0x35e95, 2), "little")
            assert bool(accepted) == allowed and out.value == actual, (position, accepted, allowed)
        native.redraw.argtypes = [ctypes.c_uint16, ctypes.POINTER(ctypes.c_uint8),
                                   ctypes.POINTER(ctypes.c_uint16)]
        for _ in range(4000):
            position = (rng.randrange(32) << 8) | rng.randrange(64)
            table = (ctypes.c_uint8 * 36)()
            table[:16] = [rng.randrange(8) for _ in range(16)]
            for offset in range(16, 36, 2):
                value = rng.randrange(-2, 3) & 65535
                table[offset], table[offset + 1] = value & 255, value >> 8
            out = ctypes.c_uint16(position)
            accepted = native.redraw(position, table, ctypes.byref(out))
            cpu.mem_write(0x37c8f, bytes(table))
            cpu.mem_write(0x35e95, struct.pack("<H", position))
            call(0x71b1, 0x30 + rng.randrange(3))
            allowed = (cpu.reg_read(UC_X86_REG_CX) & 0xff) == 0
            actual = int.from_bytes(cpu.mem_read(0x35e95, 2), "little")
            assert bool(accepted) == allowed and out.value == actual, (position, accepted, allowed, out.value, actual)
        for code in range(256):
            if code & 0x7f in dynamic:
                assert native.tile(code) == 2, code
                continue
            call(0x71b1, code)
            allowed = (cpu.reg_read(UC_X86_REG_CX) & 0xff) == 0
            assert native.tile(code) == int(allowed), code
            if allowed:
                reached_mark.clear()
                call(0x72a7, code)
                assert bool(native.mark(code)) == bool(reached_mark), code
        # 71A6's passage branch invokes 98E8 and returns success to its
        # caller without entering the insertion routine at 7237.
        calls = []
        def watch_passage(uc, address, size, data):
            calls.append(address - 0x10000)
            if address == 0x198e8:
                sp = uc.reg_read(UC_X86_REG_SP)
                ret = int.from_bytes(uc.mem_read(0x80000 + sp, 2), "little")
                uc.reg_write(UC_X86_REG_SP, (sp + 2) & 0xffff)
                uc.reg_write(UC_X86_REG_IP, ret)
        cpu.hook_add(UC_HOOK_CODE, watch_passage, begin=0x198e8, end=0x198e8)
        cpu.hook_add(UC_HOOK_CODE, watch_passage, begin=0x17237, end=0x17237)
        for code in (0x22, 0x23, 0xa2, 0xa3):
            calls.clear()
            call(0x71a6, code)
            assert calls == [0x98e8], (code, calls)
            assert cpu.reg_read(UC_X86_REG_EFLAGS) & 0x40
        print("256 CAPPO drop classifications and static redraw flags matched")


if __name__ == "__main__":
    main()
