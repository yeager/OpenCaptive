#!/usr/bin/env python3
"""Compare static CAPPO drop acceptance and redraw flags with local code."""
import argparse
import ctypes
from pathlib import Path
import subprocess
import tempfile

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
            cpu.mem_write(0x38000, bytes([code]))
            cpu.mem_write(0x8ff00, b"\x00\x01")
            cpu.reg_write(UC_X86_REG_SP, 0xff00)
            cpu.reg_write(UC_X86_REG_DI, 0x8000)
            cpu.emu_start(0x10000 + address, 0x10100, count=100)
            return cpu.mem_read(0x38000, 1)[0]

        dynamic = {0x1b, 0x22, 0x23, 0x2c, 0x2e, 0x30, 0x31, 0x32}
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
