#!/usr/bin/env python3
"""Compare supported placement deaths with local CAPPO execution."""
import argparse
from pathlib import Path
import random
import struct
import subprocess

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
from unicorn.x86_const import (UC_X86_REG_AX, UC_X86_REG_CS, UC_X86_REG_CX,
    UC_X86_REG_DI, UC_X86_REG_DS, UC_X86_REG_IP, UC_X86_REG_SP, UC_X86_REG_SS,
    UC_X86_REG_SI)
from verify_captive_gm_map import read_dos_executable, unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo", type=Path)
    parser.add_argument("fingerprint", type=Path)
    parser.add_argument("--neighbour", action="store_true", help="Test redraws on an ordinary neighbouring floor")
    parser.add_argument("--last", action="store_true", help="Test final-member removal")
    parser.add_argument("--full", action="store_true", help="Execute the complete source passage")
    parser.add_argument("--cell", type=lambda s: int(s, 0), default=0, help="Neighbour map cell code")
    parser.add_argument("--cases", type=int, default=512)
    parser.add_argument("--all-states", action="store_true", help="Sample all six-bit instance states")
    parser.add_argument("--step-match", action="store_true", help="Match the neighbouring 1Bh step record")
    parser.add_argument("--nested-members", action="store_true",
                        help="Exercise a second member killed by the passage source lookup")
    parser.add_argument("--audit-deferred", action="store_true",
                        help="Execute rejected cases in CAPPO and classify their nested deaths")
    parser.add_argument("--special-5354", action="store_true", help="Exercise the 5354 strength and selector mode")
    parser.add_argument("--special-no-match", action="store_true", help="Exercise a 5354 group without a matching selector")
    args = parser.parse_args()
    if args.cell and not args.neighbour:
        parser.error("--cell requires --neighbour")
    if args.step_match and not (args.neighbour and args.cell == 0x1b):
        parser.error("--step-match requires --neighbour --cell 0x1b")
    if args.full and args.neighbour:
        parser.error("--full requires the source group")
    if args.nested_members and not (args.neighbour and args.cell in (0x22, 0x23) and not args.last):
        parser.error("--nested-members requires a multi-member passage neighbour")
    if args.special_5354 and (args.full or args.neighbour):
        parser.error("--special-5354 requires the direct source group")
    if args.special_no_match and not args.special_5354:
        parser.error("--special-no-match requires --special-5354")
    if not 0 <= args.cell <= 127 or args.cases < 1:
        parser.error("Invalid cell or case count")
    exe = read_dos_executable(args.cappo, "CAPPO.EXE")
    image = unpack_lzexe(exe) if exe[28:32] == b"LZ91" else exe[struct.unpack_from("<H", exe, 8)[0]*16:]
    base = 0xe3f * 16
    data = image[base:]
    ptr = struct.unpack_from("<H", data, 0x9c9a if args.neighbour else 0x9c98)[0]
    count = data[ptr] if data[ptr] <= 128 else 0
    candidates = set(data[ptr+1:ptr+2+count]) & set(range(16))
    absent = sorted(set(range(16)) - candidates)
    if args.nested_members:
        source_selector = data[0x9c79] & 15
        source_ptr = struct.unpack_from("<H", data, 0x9c90 + 2*source_selector)[0]
        source_count = data[source_ptr] if data[source_ptr] <= 128 else 0
        source = set(data[source_ptr+1:source_ptr+2+source_count]) & set(range(16))
        outer_only, inner_only = sorted(candidates & source), sorted(source-candidates)
        if not outer_only or not inner_only:
            parser.error("The local selector tables do not contain distinct members")
    rng = random.Random(0x8e21)
    cases = []
    states = tuple(range(64)) if args.all_states else (6, 8, 0, 3)
    for _ in range(args.cases):
        depth, high, sr, er = rng.randrange(16), rng.randrange(256), rng.randrange(65536), rng.randrange(65536)
        items = [(rng.choice(states), rng.choice(absent if args.special_no_match else sorted(candidates)),
                  1, rng.randrange(128))]
        items += [(rng.choice(states), rng.choice(absent), 30000, 0)
                  for _ in range(0 if args.last else rng.choice((1, 2)))]
        rng.shuffle(items)
        if args.nested_members:
            items = [(rng.choice(states), rng.choice(outer_only), 1, rng.randrange(128)),
                     (rng.choice(states), rng.choice(inner_only), 1, rng.randrange(128))]
        cases.append((depth, high, sr, er, items))
    lines = [" ".join(map(str, (d, h, s, e, len(items), *(v for item in items for v in item))))
             for d, h, s, e, items in cases]
    payload = struct.pack("<I", len(image)) + image + ("\n".join(lines) + "\n").encode()
    mode = "--group-neighbour-death" if args.neighbour else (
        "--group-special-death" if args.special_5354 else "--group-death")
    command = [str(args.fingerprint), mode] + ([str(args.cell)] if args.neighbour else [])
    if args.step_match:
        command.append("match")
    output = subprocess.run(command, input=payload,
                            capture_output=True, check=True).stdout.decode().splitlines()
    assert len(output) == len(cases)
    uc = Uc(UC_ARCH_X86, UC_MODE_16)
    uc.mem_map(0, 0x100000)
    uc.mem_write(0, image)
    deaths = [0]
    redraws = [0]
    redraw_depth = [0]
    nested_deaths = [0]
    redraw_instances = []
    protected_deaths = [0]
    def trace(machine, address, _size, _context):
        if address == 0x8e21:
            deaths[0] += 1
            nested_deaths[0] += redraw_depth[0] > 0
            if redraw_instances and machine.reg_read(UC_X86_REG_SI) <= redraw_instances[-1]:
                protected_deaths[0] += 1
        if address == 0x8f03:
            redraws[0] += 1
            redraw_depth[0] += 1
            redraw_instances.append(machine.reg_read(UC_X86_REG_SI))
        if address == 0x8f26:
            redraw_depth[0] -= 1
            redraw_instances.pop()
    uc.hook_add(UC_HOOK_CODE, trace)
    def put(offset, value):
        uc.mem_write(base + offset, value)
    def word(offset):
        return struct.unpack("<H", uc.mem_read(base + offset, 2))[0]
    def dword(offset):
        return struct.unpack("<I", uc.mem_read(base + offset, 4))[0]
    resolved = two_member = deferred = nested = 0
    deferred_nested = deferred_other = deferred_nonreturn = 0
    deferred_protected = 0
    for case, line in zip(cases, output):
        rejected = not int(line.split()[0])
        if rejected:
            if not (args.neighbour and args.cell in (0x22, 0x23)):
                raise SystemExit(f"Native rejected {case}")
            deferred += 1
            if not args.audit_deferred:
                continue
        depth, high, sr, er, items = case
        group_x = 19 if args.neighbour else 20
        group_flags = 0x80 if args.last and high & 1 else 0
        group = bytes([group_x, 12, 8 + 8*len(items), 0, group_flags, 2, 0, 0]) + b"".join(
            struct.pack("<BBHBBBB", state, sel, hp, res, 0, 0, 0)
            for state, sel, hp, res in items)
        put(0x6a4b, struct.pack("<HH", 0x1000, 0x1000 - 4 - len(group) - 4))
        put(0x6a4f, group + bytes.fromhex("82888188"))
        put(0x5ef5, (b"\x88\x88" + bytes(6)) * 32)
        put(0x5ff5, b"\0\0")
        cell = (args.cell | (0x80 if args.last else 0)) if args.neighbour else (0x22 if args.full else 0x20)
        put(0x7cb3 + 12*64 + group_x, bytes([cell]))
        if args.neighbour:
            put(0x7cb3 + 12*64 + 20, b"\x22")
        if args.neighbour and 0x30 <= args.cell <= 0x32:
            quadrant = bytearray(16)
            quadrant[4], quadrant[5] = 2, 3
            put(0x7c8f, bytes(quadrant))
            put(0x7c9f, struct.pack("<8H", 0, 16, 0, 0, 0, 0, 0, 0))
            put(0x7cb3 + 12*64 + 3, b"\xa1")
        put(0x5e95, struct.pack("<H", 0x0c00 | (20 if args.neighbour else group_x)))
        put(0x929b, b"\0")
        put(0x9c74, data[0x9c74:0x9c7c])
        put(0x93ae, (b"\xff\xff\xff\xff") * 4 + bytes(4))
        for i in range(4):
            put(0x5ea3 - 4*i, b"\x13\x0c\x01\x10" if args.step_match and i == 2 else b"\xff"*4)
        put(0x6207, bytes(0x100))
        put(0x6207, bytes.fromhex("0001f80082888188"))
        put(0xa163, data[0xa163:0xa164])
        put(0x5e80, b"\x13" if args.neighbour else b"\x01"); put(0x5e82, b"\x01")
        for offset in (0x8d7b, 0x9306, 0x92ad, 0x8daf, 0x8dad, 0x92f6):
            put(offset, b"\0\0")
        if args.special_5354:
            put(0x9306, b"\xff\xff")
        put(0x9316, bytes(4))
        put(0x8d79, struct.pack("<H", depth))
        put(0x9309, bytes([high]))
        put(0x5e86, struct.pack("<H", depth))
        for i, wisdom in enumerate((2, 3, 4, 5)):
            at = 0x8dc7 + i*0x10e
            put(at+0xb, bytes([wisdom]))
            put(at+0x22, bytes(4))
            put(at+0x32, struct.pack("<H", 2 if i == 2 else 0))
        put(0x5d13, b"\0")
        put(0x8d8b, struct.pack("<H", sr)); put(0x5e91, struct.pack("<H", er))
        put(0xb000, struct.pack("<HBBBBBB", 0x0c00 | group_x, 0, 0, 0,
                                5 if args.neighbour else 4,
                                25 if args.special_5354 else depth*16+14,
                                16 if args.special_5354 else 0x81 | high))
        for reg, value in ((UC_X86_REG_CS, 0), (UC_X86_REG_DS, 0xe3f),
                           (UC_X86_REG_DI, 0x7cb3+12*64+20 if args.neighbour else
                            0x7cb3+12*64+group_x if args.full else 0xb000),
                           (UC_X86_REG_SS, 0x7000),
                           (UC_X86_REG_SP, 0xfffc), (UC_X86_REG_AX, 0), (UC_X86_REG_CX, 0)):
            uc.reg_write(reg, value)
        uc.mem_write(0x7fffc, b"\x00\x01")
        deaths[0] = 0
        redraws[0] = 0
        redraw_depth[0] = nested_deaths[0] = 0
        protected_deaths[0] = 0
        redraw_instances.clear()
        uc.emu_start(0x71a6 if args.full or args.neighbour else 0x8933, 0x100, count=50000)
        if rejected:
            if uc.reg_read(UC_X86_REG_IP) != 0x100:
                deferred_nonreturn += 1
            elif nested_deaths[0]:
                deferred_nested += 1
                deferred_protected += bool(protected_deaths[0])
            else:
                deferred_other += 1
            continue
        if args.audit_deferred and protected_deaths[0]:
            raise SystemExit(f"Native accepted a protected CAPPO address: {case}")
        if uc.reg_read(UC_X86_REG_IP) != 0x100:
            raise SystemExit(f"CAPPO did not return: IP={uc.reg_read(UC_X86_REG_IP):04x}, case={case}")
        if redraws[0]:
            # Drain the DOS drawing queue before comparing the live map.
            uc.mem_write(0x7fffc, b"\x00\x01")
            uc.reg_write(UC_X86_REG_SP, 0xfffc)
            uc.emu_start(0x73d1, 0x100, count=5000)
            if uc.reg_read(UC_X86_REG_IP) != 0x100:
                raise SystemExit(f"CAPPO redraw queue did not return: IP={uc.reg_read(UC_X86_REG_IP):04x}, {case}")
        fields = line.split()
        assert int(fields[0]), f"Native rejected {case}"
        queued = int(fields[5])
        group_index = 6 + 2*queued
        native_group = bytes.fromhex(fields[group_index])
        actual_group = bytes(uc.mem_read(base+0x6a4f, len(native_group)))
        rewards = (dword(0x9316), word(0x92f6),
                   *(dword(0x8dc7+i*0x10e+0x22) for i in range(4)))
        expected_rewards = tuple(map(int, fields[group_index+1:group_index+7]))
        actual_feedback = [(word(0x8d8d+4*i), word(0x8d8f+4*i))
                           for i in range(word(0x8daf))]
        expected_feedback = [(int(fields[6+2*i]), int(fields[7+2*i]))
                             for i in range(queued)]
        actual_state = (uc.mem_read(base+0x5d13, 1)[0], word(0x8d8b),
                        word(0x5e91), word(0x8dad), actual_feedback)
        expected_state = (*map(int, fields[1:5]), expected_feedback)
        if actual_state != expected_state:
            raise SystemExit(f"Death feedback mismatch: {case}: {actual_state} / {expected_state}")
        if actual_group != native_group or rewards != expected_rewards:
            raise SystemExit(f"Death mismatch {case}: group {actual_group.hex()} / {native_group.hex()}, "
                             f"rewards {rewards} / {expected_rewards}")
        actual_map = uc.mem_read(base+0x7cb3+12*64+group_x, 1)[0]
        if actual_map != int(fields[group_index+8]):
            raise SystemExit(f"Group map mismatch: {actual_map} / {fields[group_index+8]}, {case}")
        if args.neighbour and 0x30 <= args.cell <= 0x32:
            destination = uc.mem_read(base+0x7cb3+12*64+3, 1)[0]
            if destination != int(fields[group_index+9]):
                raise SystemExit(f"Redraw destination mismatch: {destination} / {fields[group_index+9]}, {case}")
        if deaths[0]:
            resolved += 1
            nested += nested_deaths[0]
            two_member += len(items) == 2
            slot_offset = 16 if args.full else 8
            actual_slot = bytearray(uc.mem_read(base+0x5ef5+slot_offset, 8))
            # The native harness completes the surrounding 5042 slot pass.
            actual_slot[6] -= 1
            if actual_slot != bytes.fromhex(fields[group_index+7]):
                raise SystemExit(f"Death placement mismatch: {actual_slot.hex()} / {fields[group_index+7]}")
            if args.nested_members:
                extra = bytearray(uc.mem_read(base + 0x5ef5 + slot_offset + 8, 24))
                native_extra = bytearray.fromhex(fields[group_index+10])
                # The native harness runs the enclosing 5042 slot pass.
                for offset in range(0, 24, 8):
                    if extra[offset] < 0x80 and native_extra[offset+6]:
                        native_extra[offset+6] = (native_extra[offset+6]+1) & 255
                if extra != native_extra:
                    raise SystemExit(f"Nested placements mismatch {case}: "
                                     f"{extra.hex()} / {native_extra.hex()}")
    assert resolved > 0 or args.special_no_match
    if args.nested_members:
        assert nested > 0, "No nested deaths were verified"
    print(f"CAPPO placement deaths verified: {resolved} ({two_member} in two-member groups); "
          f"{nested} nested, {deferred} redraw cases deferred, {len(cases)} total cases")
    if args.audit_deferred:
        print(f"Deferred CAPPO cases: {deferred_nested} nested deaths ({deferred_protected} protected addresses), "
              f"{deferred_other} without nested death, {deferred_nonreturn} without return")


if __name__ == "__main__":
    main()
