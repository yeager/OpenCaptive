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
    mode.add_argument("--return-chain", action="store_true",
                      help="execute dirty return dispatch through reentry and GM setup")
    mode.add_argument("--landing", action="store_true", help="execute the phase-one 54FD setup")
    mode.add_argument("--landing-chain", action="store_true",
                      help="compare landing followed by the actual setup handoff")
    parser.add_argument("--runtime-helper", type=Path,
                        help="also compare native runtime clock and position across level entry")
    parser.add_argument("--initial-clock", nargs=2, type=int, metavar=("PHASE", "COUNT"),
                        help="seed the original return clock before setup (phase 0–3)")
    parser.add_argument("--initial-position", type=lambda value: int(value, 0),
                        help="verify the saved interaction position survives setup")
    parser.add_argument("--initial-placement-gate", type=int, choices=(0, 1),
                        help="compare the placement gate across level initialization")
    parser.add_argument("--check-party-roundtrip", action="store_true",
                        help="compare isolated steps onto plain floors after setup")
    parser.add_argument("--check-entry-steps", action="store_true",
                        help="compare four live steps after the landing/setup handoff")
    parser.add_argument("--report-entry-position", action="store_true",
                        help="report the original position after the landing/setup handoff")
    parser.add_argument("params", nargs="+", type=int, help="AX BX DX, repeated per case")
    args = parser.parse_args()
    if len(args.params) % 3 or any(not 0 <= v <= 65535 for v in args.params):
        parser.error("provide groups of three 16-bit words")
    if args.initial_clock and not (0 <= args.initial_clock[0] <= 3 and
                                   0 <= args.initial_clock[1] <= 65535):
        parser.error("initial clock requires phase 0–3 and a 16-bit count")
    if args.initial_position is not None and not 0 <= args.initial_position <= 65535:
        parser.error("initial position must be a 16-bit word")
    if args.runtime_helper and (args.reentry or args.return_chain):
        parser.error("runtime helper checks level entry, not the separate reentry continuation")
    if args.check_party_roundtrip and (args.reentry or args.return_chain or args.landing or args.landing_chain):
        parser.error("party round trips require the default setup phase")
    if args.check_entry_steps and not args.landing_chain:
        parser.error("entry steps require --landing-chain")
    if args.report_entry_position and not args.landing_chain:
        parser.error("entry position requires --landing-chain")
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE, UC_HOOK_INTR
    from unicorn.x86_const import (UC_X86_REG_AX, UC_X86_REG_AH, UC_X86_REG_BX,
        UC_X86_REG_CX, UC_X86_REG_DX, UC_X86_REG_BP, UC_X86_REG_CS,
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
    party_cases = party_moves = party_returns = entry_steps = 0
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
        checking_step = False

        def dos(uc, number, _):
            ah = uc.reg_read(UC_X86_REG_AH)
            if checking_step:
                raise ValueError(f"Unexpected interrupt during player step: {number:02x}/{ah:02x} "
                                 f"at {uc.reg_read(UC_X86_REG_CS):04x}:"
                                 f"{uc.reg_read(UC_X86_REG_IP):04x}")
            if number != 0x21:
                raise ValueError("unexpected interrupt")
            if ah == 0x4b:
                params = struct.unpack("<4H", uc.mem_read(0x4f4, 8))
                executions.append(params)
                expected_cx = 2 if args.reentry or args.landing or (
                    (args.landing_chain or args.return_chain) and len(executions) != 2) else 0
                if params != (ax, bx, expected_cx, dx):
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
        cpu.emu_start(0x54fd if args.landing or args.landing_chain or args.return_chain else
                      0x6500 if args.reentry else 0x4520, 0xff00, count=3_000_000)
        if cpu.reg_read(UC_X86_REG_IP) != 0xff00 or len(executions) != 1:
            raise ValueError("CAPPO setup did not finish")
        if args.landing_chain or args.return_chain:
            if int.from_bytes(cpu.mem_read(base + 0x8cfd, 2), "little") != 1:
                raise ValueError("CAPPO did not enter the landing setup phase")
            target = struct.unpack("<HH", cpu.mem_read(base + 0x8cf5, 4))
            landing_digest = hashlib.sha256(cpu.mem_read(base + 0x7cb3, 2048)).hexdigest()
            landing_clock = [int.from_bytes(cpu.mem_read(base + off, 2), "little")
                             for off in (0x931e, 0x931c)]
            landing_links = [hashlib.sha256(cpu.mem_read(base + off, size)).hexdigest()
                             for off, size in ((0x7b8f, 128), (0x7c2f, 96))]
            expected_landing = [*map(str, target), "2", landing_digest,
                                *map(str, landing_clock), *landing_links]
            if args.landing_chain:
                native_landing = subprocess.check_output(
                    [str(args.helper.resolve()), "--landing-result", str(ax), str(bx), str(dx)],
                    text=True).split()
                if native_landing != expected_landing:
                    differences += 1
                    differing_fields["landing"] = differing_fields.get("landing", 0) + 1
            # Supply the waypoint reached by the player. CAPPO 4520 checks it
            # and performs the second GM execution through 54FD.
            cpu.mem_write(base + 0x5e80, struct.pack("<HH", *target))
            cpu.mem_write(0x9fffc, b"\x00\xff")
            cpu.reg_write(UC_X86_REG_SP, 0xfffc)
            cpu.emu_start(0x4520, 0xff00, count=3_000_000)
            if (cpu.reg_read(UC_X86_REG_IP) != 0xff00 or len(executions) != 2 or
                    int.from_bytes(cpu.mem_read(base + 0x8cfd, 2), "little") != 3):
                raise ValueError("CAPPO did not complete the landing setup chain")
        if args.return_chain:
            # Supply a dirty return after the real landing and setup executions.
            # The clock and marker are controlled inputs, not evidence of a walk.
            for offset, value in ((0x931e, 3), (0x9320, 0)):
                cpu.mem_write(base + offset, struct.pack("<H", value))
            cpu.mem_write(base + 0x9297, b"\xff")
            cpu.mem_write(base + 0x9652, b"\x00\x01")
            cpu.mem_write(0x9fffc, b"\x00\xff")
            cpu.reg_write(UC_X86_REG_SP, 0xfffc)
            cpu.emu_start(0x6440, 0xff00, count=3_000_000)
            if (cpu.reg_read(UC_X86_REG_IP) != 0xff00 or len(executions) != 3 or
                int.from_bytes(cpu.mem_read(base + 0x8cfd, 2), "little") != 1 or
                cpu.mem_read(base + 0x9297, 1)[0] != 0 or
                not (cpu.mem_read(base + 0x9652, 1)[0] & 2)):
                raise ValueError("CAPPO did not complete the dirty return dispatch")
        if args.initial_position is not None and int.from_bytes(
                cpu.mem_read(base + 0x5e95, 2), "little") != args.initial_position:
            raise ValueError("CAPPO changed the interaction position during setup")
        pos = [int.from_bytes(cpu.mem_read(base + off, 2), "little")
               for off in (0x5e80, 0x5e82, 0x5e84)]
        if args.report_entry_position:
            print(f"Original entry position={pos[0]},{pos[1]}")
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
            expected = [*map(str, pos), "2" if args.reentry or args.return_chain else "0", digest,
                        *map(str, return_clock), *links]
        native = subprocess.check_output(
            [str(args.helper.resolve()), "--return-chain-result" if args.return_chain else
             "--landing-result" if args.landing else
                        "--reentry-result" if args.reentry or args.return_chain else "--setup-result",
             str(ax), str(bx), str(dx)],
            text=True).split()
        if args.return_chain and native != expected:
            fields = ("x", "y", "direction", "selector", "map digest", "clock phase",
                      "clock count", "door digest", "link digest")
            for name, actual, wanted in zip(fields, native, expected):
                if actual != wanted:
                    print(f"Return-chain mismatch in {name}")
        differences += native != expected or not runtime_matches
        if args.check_party_roundtrip:
            checking_step = True
            native_steps = [tuple(map(int, row.split())) for row in subprocess.check_output(
                [str(args.helper.resolve()), "--setup-origin-roundtrip", str(ax), str(bx), str(dx)],
                text=True).splitlines()]
            if len(native_steps) != 4 or any(len(row) != 4 for row in native_steps):
                raise ValueError("Invalid native round-trip result")
            context = cpu.context_save()
            data = bytes(cpu.mem_read(base, 0x10000))
            cpu.mem_write(0x11, b"\x05")  # Skip unrelated sound during player steps.

            def step(x, y, direction):
                cpu.mem_write(0x9fffa, b"\x00\x00\x00\x70")
                for reg, value in ((UC_X86_REG_SP, 0xfffa), (UC_X86_REG_CX, x),
                    (UC_X86_REG_BX, y), (UC_X86_REG_DX, direction),
                    (UC_X86_REG_AX, 0), (UC_X86_REG_BP, 0), (UC_X86_REG_EFLAGS, 2)):
                    cpu.reg_write(reg, value)
                cpu.emu_start(0x7db5, 0x7000, count=30000)
                if cpu.reg_read(UC_X86_REG_IP) != 0x7000:
                    raise ValueError("CAPPO player step did not return")
                return tuple(int.from_bytes(cpu.mem_read(base + off, 2), "little")
                             for off in (0x5e80, 0x5e82))

            for direction, (sx, sy) in enumerate(((0, -1), (-1, 0), (0, 1), (1, 0))):
                cpu.context_restore(context)
                cpu.mem_write(base, data)
                cpu.mem_write(base + 0x8cfd, b"\x03\x00")
                x, y = pos[:2]
                nx, ny = x + sx, y + sy
                origin = base + 0x7cb3 + y * 64 + x
                eligible = (0 <= nx < 64 and 0 <= ny < 32 and
                    cpu.mem_read(origin, 1)[0] & 0x7f == 0x20 and
                    cpu.mem_read(base + 0x7cb3 + ny * 64 + nx, 1)[0] & 0x7f == 0x20)
                moved = returned = marker = 0
                if eligible:
                    party_cases += 1
                    moved = int(step(x, y, direction) == (nx, ny))
                    if moved:
                        party_moves += 1
                        marker = cpu.mem_read(origin, 1)[0] >> 7
                        returned = int(step(nx, ny, (direction + 2) % 4) == (x, y))
                        party_returns += returned
                if native_steps[direction] != (int(eligible), moved, returned, marker):
                    raise ValueError(f"Party round-trip mismatch in direction {direction}")
        if args.check_entry_steps:
            checking_step = True
            native_entry = [tuple(map(int, row.split())) for row in subprocess.check_output(
                [str(args.helper.resolve()), "--entry-steps", str(ax), str(bx), str(dx)],
                text=True).splitlines()]
            if len(native_entry) != 5 or len(native_entry[0]) != 2 or any(len(row) != 4 for row in native_entry[1:]):
                raise ValueError("Invalid native entry-step result")
            x, y = pos[:2]
            if not (0 <= x < 64 and 0 <= y < 32):
                raise ValueError("CAPPO entry is outside the map")
            if native_entry[0] != (x, y):
                raise ValueError("Entry position mismatch")
            context = cpu.context_save()
            data = bytes(cpu.mem_read(base, 0x10000))
            cpu.mem_write(0x11, b"\x05")  # Skip unrelated sound during player steps.
            for direction in range(4):
                cpu.context_restore(context)
                cpu.mem_write(base, data)
                cpu.mem_write(0x9fffa, b"\x00\x00\x00\x70")
                for reg, value in ((UC_X86_REG_SP, 0xfffa), (UC_X86_REG_CX, x),
                    (UC_X86_REG_BX, y), (UC_X86_REG_DX, direction),
                    (UC_X86_REG_AX, 0), (UC_X86_REG_BP, 0), (UC_X86_REG_EFLAGS, 2)):
                    cpu.reg_write(reg, value)
                cpu.emu_start(0x7db5, 0x7000, count=30000)
                if cpu.reg_read(UC_X86_REG_IP) != 0x7000:
                    raise ValueError("CAPPO entry step did not return")
                ex, ey = struct.unpack("<HH", cpu.mem_read(base + 0x5e80, 4))
                moved = (ex, ey) != (x, y)
                marker = (cpu.mem_read(base + 0x7cb3 + y * 64 + x, 1)[0] >> 7) if moved else 0
                expected_step = (int(moved), ex, ey, marker)
                if native_entry[direction + 1] != expected_step:
                    differences += 1
                    differing_fields["entry_step"] = differing_fields.get("entry_step", 0) + 1
                    print(f"Entry step direction={direction}: native={native_entry[direction + 1]}, "
                          f"CAPPO={expected_step}")
                entry_steps += 1
        for field in range(max(len(native), len(expected))):
            if field >= len(native) or field >= len(expected) or native[field] != expected[field]:
                differing_fields[field] = differing_fields.get(field, 0) + 1
    executions_count = len(args.params) // 3 * (2 if args.landing_chain else 1)
    print(f"CAPPO setup executions={executions_count}, differences={differences}, "
          f"fields={differing_fields}")
    if args.check_party_roundtrip:
        print(f"Plain-floor party cases={party_cases}, moves={party_moves}, returns={party_returns}")
    if args.check_entry_steps:
        print(f"Live entry steps compared={entry_steps}")
    return int(differences != 0)


if __name__ == "__main__":
    raise SystemExit(main())
