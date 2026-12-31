#!/usr/bin/env python3
"""Compare isolated CAPPO 201C descriptor operands with the native resolver.

The 2768 drawing side effects and the 2738 continuation are skipped. The
original descriptor-copy entry is intercepted to collect its operands.
No original bytes are written to disk.
"""
import argparse
from pathlib import Path
import random
import subprocess

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
from unicorn.x86_const import (UC_X86_REG_AX, UC_X86_REG_BP, UC_X86_REG_CS,
    UC_X86_REG_DS, UC_X86_REG_SS, UC_X86_REG_SP, UC_X86_REG_IP)
from verify_captive_gm_map import read_dos_executable, unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo", type=Path)
    parser.add_argument("native_check", type=Path)
    args = parser.parse_args()
    module = unpack_lzexe(read_dos_executable(args.cappo, "CAPPO.EXE"))
    rng = random.Random(137)
    cases = [(raw, bp, facing, rng.randrange(4), match)
             for raw in range(0x30, 0x35)
             for bp in (*range(13), 127, 255)
             for facing in range(4) for match in range(2)]
    payload = "".join(" ".join(map(str, case)) + "\n" for case in cases)
    native = subprocess.run([str(args.native_check.resolve())], input=payload,
                            text=True, capture_output=True, check=True).stdout.splitlines()
    if len(native) != len(cases):
        raise SystemExit("Native result count mismatch")

    for case, line in zip(cases, native):
        raw, bp, facing, direction, match = case
        cpu = Uc(UC_ARCH_X86, UC_MODE_16)
        cpu.mem_map(0, 0x100000)
        # Runtime CS offsets are 0x200 above expanded module offsets.
        cpu.mem_write(0x30200, module)
        base = 0xE3F0
        cpu.mem_write(base + 0x5E84, bytes([facing]))
        cpu.mem_write(base + 0x5E95, bytes([0x34, 0x12]))
        if match:
            cpu.mem_write(base + 0x93AE, bytes([0x34, 0x12, direction, 0]))
        for reg, value in ((UC_X86_REG_CS, 0x3000), (UC_X86_REG_DS, 0x0E3F),
                (UC_X86_REG_SS, 0x7000), (UC_X86_REG_SP, 0xFFFC),
                (UC_X86_REG_AX, raw), (UC_X86_REG_BP, bp)):
            cpu.reg_write(reg, value)
        operands = []
        completed = False

        def return_near():
            sp = cpu.reg_read(UC_X86_REG_SP)
            ip = int.from_bytes(cpu.mem_read(0x70000 + sp, 2), "little")
            cpu.reg_write(UC_X86_REG_SP, (sp + 2) & 0xFFFF)
            cpu.reg_write(UC_X86_REG_IP, ip)

        def hook(uc, address, size, _):
            nonlocal completed
            ip = address - 0x30000
            if ip == 0x2768:
                return_near()
            elif ip == 0x2DD7:
                operands.append(uc.reg_read(UC_X86_REG_AX))
                return_near()
            elif ip == 0x2738:
                completed = True
                uc.emu_stop()

        cpu.hook_add(UC_HOOK_CODE, hook)
        cpu.emu_start(0x3201C, 0xEFFFF, count=10000)
        expected = list(map(int, line.split()))
        if not completed or operands != expected:
            raise SystemExit(f"Case {case}: CAPPO {operands}, native {expected}, "
                             f"completed={completed}")
    print(f"{len(cases)} isolated CAPPO descriptor paths matched")


if __name__ == "__main__":
    main()
