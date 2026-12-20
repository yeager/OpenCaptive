#!/usr/bin/env python3
"""Compare CAPPO's position-dependent step statuses using synthetic records.

The two record lists and segment relocation are supplied by the harness. This
checks the lookup rule, not how the live game populates or updates those lists.
No original executable or memory image is written.
"""
import argparse
from pathlib import Path
import random
import subprocess
from verify_captive_gm_map import read_dos_executable, unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo_exe", type=Path)
    parser.add_argument("native_helper", type=Path)
    args = parser.parse_args()
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
    from unicorn.x86_const import (UC_X86_REG_AX, UC_X86_REG_BX,
        UC_X86_REG_CX, UC_X86_REG_DX, UC_X86_REG_DI, UC_X86_REG_SI,
        UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_ES, UC_X86_REG_SS, UC_X86_REG_SP,
        UC_X86_REG_EFLAGS, UC_X86_REG_IP)
    image = bytearray(unpack_lzexe(read_dos_executable(args.cappo_exe, "CAPPO.EXE")))
    if image[0x233f:0x2342] != bytes.fromhex("b83f0e"):
        raise ValueError("unexpected CAPPO record segment load")
    # Relocate the record segment to the same segment as the caller.
    image[0x2340:0x2342] = bytes.fromhex("0030")
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x200000)
    cpu.mem_write(0x10000, bytes(image))
    data = 0x30000
    # The fresh runtime clears 80 bytes in the fixed record segment.
    if image[0x4b8a:0x4b95] != bytes.fromhex("bf975eb92800b8fffff3ab"):
        raise ValueError("unexpected CAPPO record initialization")
    cpu.mem_write(0x0e3f0 + 0x5e97, bytes(80))
    cpu.reg_write(UC_X86_REG_CS, 0x1000)
    cpu.reg_write(UC_X86_REG_ES, 0x0e3f)
    cpu.reg_write(UC_X86_REG_EFLAGS, 2)
    cpu.emu_start(0x14b8a, 0x14b95, count=100)
    native_init = subprocess.check_output(
        [str(args.native_helper.resolve()), "--init-records"], text=True)
    records = [tuple(map(int, line.split())) for line in native_init.splitlines()]
    expected = []
    for bank in (0x5ea3, 0x5eb3):
        for i in range(4):
            raw = cpu.mem_read(0x0e3f0 + bank - 4 * i, 3)
            expected.append((int.from_bytes(raw[:2], "little"), raw[2]))
    if records != expected:
        raise ValueError("native fresh record initialization differs from CAPPO")
    rng = random.Random(6284)
    cases = []
    observed = []
    live_cases = []
    live_observed = []
    for code in [0x1b, *range(0x50, 0x60)]:
        for case in range(24):
            x, y = rng.randrange(2, 62), rng.randrange(2, 30)
            records = [(rng.randrange(65536), rng.randrange(256)) for _ in range(4)]
            cpu.mem_write(data + 0x7cb3, bytes([code]) * 2048)
            # Populate both lists with distinct values to verify bank selection.
            selected = 0x5ea3 if code == 0x1b else 0x5eb3
            other = 0x5eb3 if code == 0x1b else 0x5ea3
            for direction in range(4):
                target = ((y + (-1, 0, 1, 0)[direction]) << 8 |
                          (x + (0, -1, 0, 1)[direction]))
                selected_records = records.copy()
                if case % 3:
                    selected_records[case % 4] = (target, case % 5)
                if case % 7 == 0:
                    selected_records[0] = (target, 2)
                    selected_records[2] = (target, 0)
                for i, (key, state) in enumerate(selected_records):
                    cpu.mem_write(data + selected - 4 * i,
                                  key.to_bytes(2, "little") + bytes([state, 0]))
                    cpu.mem_write(data + other - 4 * i,
                                  target.to_bytes(2, "little") + bytes([0, 0]))
                cpu.mem_write(0x9fffc, b"\x00\x70")
                for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x3000),
                    (UC_X86_REG_SS, 0x9000), (UC_X86_REG_SP, 0xfffc),
                    (UC_X86_REG_EFLAGS, 2), (UC_X86_REG_CX, x),
                    (UC_X86_REG_BX, y), (UC_X86_REG_DX, direction),
                    (UC_X86_REG_AX, 0), (UC_X86_REG_DI, 0), (UC_X86_REG_SI, 0)):
                    cpu.reg_write(reg, value)
                cpu.emu_start(0x16284, 0x17000, count=3000)
                if cpu.reg_read(UC_X86_REG_IP) != 0x7000:
                    raise ValueError("movement helper did not return")
                observed.append(int(bool(cpu.reg_read(UC_X86_REG_CX) & 0x8000)))
                cases.append(" ".join(map(str, [code, target, *(
                    v for record in selected_records for v in record)])))
                for baseline in (0, 0x80):
                    for marker in (0, 1):
                        live_cases.append(" ".join(map(str, [code | baseline,
                            marker, target, *(v for record in selected_records
                                              for v in record)])))
                        live_observed.append(int(bool(observed[-1] or marker)))
    result = subprocess.run([str(args.native_helper.resolve()), "--record-cases"],
                            input="\n".join(cases) + "\n", text=True,
                            capture_output=True, check=True)
    native = list(map(int, result.stdout.split()))
    if len(native) != len(observed):
        raise ValueError("invalid native result length")
    differences = sum(a != b for a, b in zip(native, observed))
    print(f"Record movement cases checked={len(observed)}, differences={differences}")
    result = subprocess.run([str(args.native_helper.resolve()), "--live-record-steps"],
                            input="\n".join(live_cases) + "\n", text=True,
                            capture_output=True, check=True)
    live_native = list(map(int, result.stdout.split()))
    if len(live_native) != len(live_observed):
        raise ValueError("invalid live movement result length")
    live_differences = sum(a != b for a, b in zip(live_native, live_observed))
    print(f"Live marker movement cases={len(live_observed)}, differences={live_differences}")
    player_differences = 0
    for mode, option in (("setup", "--player-record-steps"), ("dungeon", "--player-record-steps"),
                         ("closed iris setup", "--player-iris-record-steps"),
                         ("closed iris dungeon", "--player-iris-record-steps")):
        result = subprocess.run(
            [str(args.native_helper.resolve()), option, "setup" if mode.endswith("setup") else "dungeon"],
            input="\n".join(live_cases) + "\n", text=True, capture_output=True, check=True)
        player_native = list(map(int, result.stdout.split()))
        if len(player_native) != len(live_observed):
            raise ValueError("invalid player movement result length")
        mismatches = [i for i, (a, b) in enumerate(zip(player_native, live_observed)) if a != b]
        count = len(mismatches)
        for i in mismatches[:8]:
            print(f"{mode} mismatch case={live_cases[i]} "
                  f"native={player_native[i]} original={live_observed[i]}")
        player_differences += count
        print(f"{mode} player record cases={len(player_native)}, differences={count}")
    return int(differences != 0 or live_differences != 0 or player_differences != 0)


if __name__ == "__main__":
    raise SystemExit(main())
