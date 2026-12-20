#!/usr/bin/env python3
"""Compare the complete setup handoff with local CAPPO and GM execution.

DOS EXEC runs GM in a separate emulated CPU. Graphics allocation and display
initialization are skipped. No original data is written to disk.
"""
import argparse
import hashlib
from pathlib import Path
import struct
import subprocess

from verify_captive_gm_map import load_gm_image, read_dos_executable, unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("gm", type=Path, help="Local GM executable or DOS ZIP archive")
    parser.add_argument("cappo", type=Path, help="Local CAPPO executable or DOS ZIP archive")
    parser.add_argument("helper", type=Path)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--reentry", action="store_true", help="execute the 6500 reentry path")
    mode.add_argument("--landing", action="store_true", help="execute the phase-one 54FD setup")
    parser.add_argument("--runtime-helper", type=Path,
                        help="also compare native runtime clock and position across level entry")
    parser.add_argument("--initial-clock", nargs=2, type=int, metavar=("PHASE", "COUNT"),
                        help="seed the original return clock before setup (phase 0–3)")
    parser.add_argument("--initial-position", type=lambda value: int(value, 0),
                        help="verify the saved interaction position survives setup")
    parser.add_argument("--initial-placement-gate", type=int, choices=(0, 1),
                        help="compare the placement gate across level initialization")
    parser.add_argument("params", nargs="+", type=int, help="AX BX DX, repeated per case")
    args = parser.parse_args()
    if len(args.params) % 3 or any(not 0 <= v <= 65535 for v in args.params):
        parser.error("provide groups of three 16-bit words")
    if args.initial_clock and not (0 <= args.initial_clock[0] <= 3 and
                                   0 <= args.initial_clock[1] <= 65535):
        parser.error("initial clock requires phase 0–3 and a 16-bit count")
    if args.initial_position is not None and not 0 <= args.initial_position <= 65535:
        parser.error("initial position must be a 16-bit word")
    if args.runtime_helper and args.reentry:
        parser.error("runtime helper checks level entry, not the separate reentry continuation")
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE, UC_HOOK_INTR
    from unicorn.x86_const import (UC_X86_REG_AX, UC_X86_REG_AH, UC_X86_REG_CS,
        UC_X86_REG_DS, UC_X86_REG_ES, UC_X86_REG_SS, UC_X86_REG_SP,
        UC_X86_REG_IP, UC_X86_REG_EFLAGS)
    gm = bytearray(load_gm_image(read_dos_executable(args.gm, "GM.EXE")))
    cap = unpack_lzexe(read_dos_executable(args.cappo, "CAPPO.EXE"))
    if gm[0x25:0x28] != bytes.fromhex("b8cf02") or \
       cap[0x4520:0x4524] != bytes.fromhex("833efd8c") or \
       cap[0x0dbc:0x0dc0] != bytes.fromhex("33ff8edf"):
        raise ValueError("unexpected original entry instructions")
    gm[0x26:0x28] = struct.pack("<H", 0x12cf)
    gm[0xc6:0xc8] = struct.pack("<H", 0x12cf)

    def generate(params):
        cpu = Uc(UC_ARCH_X86, UC_MODE_16)
        cpu.mem_map(0, 0x200000)
        cpu.mem_write(0x10000, bytes(gm))
        cpu.mem_write(0x4f4, struct.pack("<4H", *params))
        for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0),
            (UC_X86_REG_ES, 0), (UC_X86_REG_SS, 0x9000),
            (UC_X86_REG_SP, 0xfffe), (UC_X86_REG_EFLAGS, 2)):
            cpu.reg_write(reg, value)
        cpu.emu_start(0x10008, 0x100bc, count=20_000_000)
        if cpu.reg_read(UC_X86_REG_IP) != 0xbc:
            raise ValueError("GM did not reach its copy boundary")
        return bytes(cpu.mem_read(0x12cf0, 0x7000))

    differences = 0
    differing_fields = {}
    base = 0xe3f0
    for i in range(0, len(args.params), 3):
        ax, bx, dx = args.params[i:i + 3]
        cpu = Uc(UC_ARCH_X86, UC_MODE_16)
        cpu.mem_map(0, 0x200000)
        cpu.mem_write(0, cap)
        for reg, value in ((UC_X86_REG_CS, 0), (UC_X86_REG_DS, 0xe3f),
            (UC_X86_REG_ES, 0xe3f), (UC_X86_REG_SS, 0x9000),
            (UC_X86_REG_SP, 0xfffc), (UC_X86_REG_EFLAGS, 2)):
            cpu.reg_write(reg, value)
        cpu.mem_write(0x9fffc, b"\x00\xff")
        clock_phase, clock_count = args.initial_clock or (3 if args.reentry else 0, 0)
        for offset, value in ((0x8cfd, 1), (0x931e, clock_phase), (0x931c, clock_count),
            (0x5e80, 7), (0x5e82, 9), (0x5e84, 0),
            (0x8cf5, 7), (0x8cf7, 9), (0x92e4, 1), (0x5e86, ax),
            (0x92ec, bx), (0x92e0, dx)):
            cpu.mem_write(base + offset, struct.pack("<H", value))
        if args.initial_position is not None:
            cpu.mem_write(base + 0x5e95, struct.pack("<H", args.initial_position))
        if args.initial_placement_gate is not None:
            cpu.mem_write(base + 0x92c4, bytes([args.initial_placement_gate]))
        executions = []

        def dos(uc, number, _):
            ah = uc.reg_read(UC_X86_REG_AH)
            if number != 0x21:
                raise ValueError("unexpected interrupt")
            if ah == 0x4b:
                params = struct.unpack("<4H", uc.mem_read(0x4f4, 8))
                executions.append(params)
                if params != (ax, bx, 2 if args.reentry or args.landing else 0, dx):
                    raise ValueError("unexpected GM parameters")
                work = generate(params)
                for n in range(32):
                    dest, segment, size = struct.unpack(
                        "<3H", uc.mem_read(base + 0x1204 + n * 6, 6))
                    if size == 0xffff:
                        break
                    source = struct.unpack_from("<H", work, 0x6df0 + n * 2)[0]
                    if source + size > len(work):
                        raise ValueError("invalid GM copy descriptor")
                    uc.mem_write(segment * 16 + dest, work[source:source + size])
                else:
                    raise ValueError("unterminated GM copy descriptors")
            elif ah != 0x49:
                raise ValueError("unexpected DOS call")
            uc.reg_write(UC_X86_REG_EFLAGS, uc.reg_read(UC_X86_REG_EFLAGS) & ~1)

        def skip_display(uc, address, size, _):
            if address in (0x0e44, 0x0ed7):
                sp = uc.reg_read(UC_X86_REG_SP)
                ret = int.from_bytes(uc.mem_read(0x90000 + sp, 2), "little")
                uc.reg_write(UC_X86_REG_SP, (sp + 2) & 0xffff)
                uc.reg_write(UC_X86_REG_IP, ret)

        cpu.hook_add(UC_HOOK_INTR, dos)
        cpu.hook_add(UC_HOOK_CODE, skip_display)
        cpu.emu_start(0x54fd if args.landing else 0x6500 if args.reentry else 0x4520,
                      0xff00, count=3_000_000)
        if cpu.reg_read(UC_X86_REG_IP) != 0xff00 or len(executions) != 1:
            raise ValueError("CAPPO setup did not finish")
        if args.initial_position is not None and int.from_bytes(
                cpu.mem_read(base + 0x5e95, 2), "little") != args.initial_position:
            raise ValueError("CAPPO changed the interaction position during setup")
        pos = [int.from_bytes(cpu.mem_read(base + off, 2), "little")
               for off in (0x5e80, 0x5e82, 0x5e84)]
        digest = hashlib.sha256(cpu.mem_read(base + 0x7cb3, 2048)).hexdigest()
        return_clock = [int.from_bytes(cpu.mem_read(base + off, 2), "little")
                        for off in (0x931e, 0x931c)]
        runtime_matches = True
        if args.runtime_helper:
            position = int.from_bytes(cpu.mem_read(base + 0x5e95, 2), "little")
            gate_args = [] if args.initial_placement_gate is None else [str(args.initial_placement_gate)]
            native_runtime = subprocess.check_output(
                [str(args.runtime_helper.resolve()), str(clock_phase), str(clock_count),
                 str(args.initial_position or 0), *gate_args], text=True).split()
            expected_runtime = [*map(str, return_clock), str(position)]
            if gate_args:
                expected_runtime.append(str(cpu.mem_read(base + 0x92c4, 1)[0]))
            runtime_matches = native_runtime == expected_runtime
            if not runtime_matches:
                differing_fields["runtime"] = differing_fields.get("runtime", 0) + 1
        links = [hashlib.sha256(cpu.mem_read(base + off, size)).hexdigest()
                 for off, size in ((0x7b8f, 128), (0x7c2f, 96))]
        if args.landing:
            phase = int.from_bytes(cpu.mem_read(base + 0x8cfd, 2), "little")
            if phase != 1:
                raise ValueError("CAPPO did not retain the landing setup phase")
            target = [int.from_bytes(cpu.mem_read(base + off, 2), "little")
                      for off in (0x8cf5, 0x8cf7, 0x9320)]
            expected = [*map(str, target), digest, *map(str, return_clock), *links]
        else:
            expected = [*map(str, pos), "2" if args.reentry else "0", digest,
                        *map(str, return_clock), *links]
        native = subprocess.check_output(
            [str(args.helper.resolve()), "--landing-result" if args.landing else
             "--reentry-result" if args.reentry else "--setup-result",
             str(ax), str(bx), str(dx)],
            text=True).split()
        differences += native != expected or not runtime_matches
        for field in range(max(len(native), len(expected))):
            if field >= len(native) or field >= len(expected) or native[field] != expected[field]:
                differing_fields[field] = differing_fields.get(field, 0) + 1
    print(f"CAPPO setup executions={len(args.params) // 3}, differences={differences}, "
          f"fields={differing_fields}")
    return int(differences != 0)


if __name__ == "__main__":
    raise SystemExit(main())
