#!/usr/bin/env python3
"""Compare surviving placement-group hits and feedback with local CAPPO."""
import argparse
from pathlib import Path
import random
import struct
import subprocess

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
from unicorn.x86_const import (UC_X86_REG_AX, UC_X86_REG_CS, UC_X86_REG_CX,
    UC_X86_REG_DI, UC_X86_REG_DS, UC_X86_REG_SP, UC_X86_REG_SS)
from verify_captive_gm_map import read_dos_executable, unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo", type=Path)
    parser.add_argument("fingerprint", type=Path)
    parser.add_argument("--selector", type=int, choices=range(16), default=4,
                        help="selector for a non-party group lookup")
    parser.add_argument("--forced-damage", action="store_true",
                        help="exercise the 92AD environmental damage flag")
    args = parser.parse_args()
    exe = read_dos_executable(args.cappo, "CAPPO.EXE")
    image = bytearray(unpack_lzexe(exe) if exe[28:32] == b"LZ91" else
                      exe[struct.unpack_from("<H", exe, 8)[0]*16:])
    base = 0xe3f * 16
    image[base + 0x9c79] = args.selector
    image[base + 0x92ad] = int(args.forced_damage)
    data = image[base:]
    ptr = struct.unpack_from("<H", data, 0x9c90 + 2 * args.selector)[0]
    count = data[ptr] if data[ptr] <= 128 else 0
    candidates = sorted(set(data[ptr+1:ptr+2+count]) & set(range(16)))
    assert candidates
    rng = random.Random(0x8a57)
    cases = []
    for _ in range(512):
        n = rng.randrange(1, 4)
        instances = [(rng.choice((6, 8, 0, 3)), rng.choice(candidates),
                      (65535 if args.forced_damage and rng.randrange(4) else
                       rng.choice((1, 500, 30000, 60000))), rng.randrange(256)) for _ in range(n)]
        cases.append((rng.randrange(16), rng.randrange(256), rng.randrange(65536),
                      rng.randrange(65536), instances))
    lines = [" ".join(map(str, (d, h, s, e, len(items), *(v for item in items for v in item))))
             for d, h, s, e, items in cases]
    payload = struct.pack("<I", len(image)) + bytes(image) + ("\n".join(lines) + "\n").encode()
    run = subprocess.run([str(args.fingerprint), "--group-pass"], input=payload,
                         capture_output=True, check=True)
    results = run.stdout.decode().splitlines()
    assert len(results) == len(cases)
    uc = Uc(UC_ARCH_X86, UC_MODE_16)
    uc.mem_map(0, 0x100000)
    uc.mem_write(0, bytes(image))
    death = [False]
    def trace(machine, address, _size, _context):
        if address == 0x8e21:
            death[0] = True
            machine.emu_stop()
    uc.hook_add(UC_HOOK_CODE, trace)
    def put(offset, value):
        uc.mem_write(base + offset, value)
    def word(offset):
        return struct.unpack("<H", uc.mem_read(base + offset, 2))[0]
    hits = survivors = deaths = 0
    for case, line in zip(cases, results):
        depth, high, sr, er, items = case
        n = len(items)
        group = bytes([20, 12, 8+8*n, 0, 0, 2, 0, 0]) + b"".join(
            struct.pack("<BBHBBBB", state, sel, hp, res, 0, 0, 0)
            for state, sel, hp, res in items)
        put(0x6a4f, group + bytes.fromhex("82888188"))
        put(0x5e80, b"\x01"); put(0x5e82, b"\x01")
        for offset in (0x8d7b, 0x9306, 0x92ad, 0x8daf, 0x8dad):
            put(offset, b"\0\0")
        put(0x92ad, bytes([args.forced_damage]))
        put(0x5d13, b"\0")
        put(0x8d8b, struct.pack("<H", sr)); put(0x5e91, struct.pack("<H", er))
        put(0xb000, struct.pack("<HBBBBBB", 0x0c14, 0, 0, 0, args.selector,
                                 depth*16+14, 0x81 | high))
        for reg, value in ((UC_X86_REG_CS, 0), (UC_X86_REG_DS, 0xe3f),
                           (UC_X86_REG_DI, 0xb000), (UC_X86_REG_SS, 0x7000),
                           (UC_X86_REG_SP, 0xfffc), (UC_X86_REG_AX, 0), (UC_X86_REG_CX, 0)):
            uc.reg_write(reg, value)
        uc.mem_write(0x7fffc, b"\x00\x01")
        death[0] = False
        uc.emu_start(0x8933, 0x100, count=10000)
        values = line.split()
        ok, dispatch, selector, effect, head, queued = map(int, values[:6])
        if death[0]:
            assert not ok, f"Unresolved death accepted: {case}"
            deaths += 1
            continue
        assert ok, f"Surviving group rejected: {case}"
        expected_queue = [(int(values[6+2*i]), int(values[7+2*i])) for i in range(queued)]
        actual_queue = [(word(0x8d8d+4*i), word(0x8d8f+4*i)) for i in range(word(0x8daf))]
        actual_group = bytes(uc.mem_read(base+0x6a4f, len(group)))
        actual = (uc.mem_read(base+0x5d13, 1)[0], word(0x8d8b), word(0x5e91),
                  word(0x8dad), actual_queue, actual_group)
        expected = (dispatch, selector, effect, head, expected_queue, bytes.fromhex(values[-1]))
        if actual != expected:
            raise SystemExit(f"Group pass mismatch: {case}\nCAPPO {actual}\nnative {expected}")
        hits += bool(queued)
        survivors += 1
    assert survivors and (hits > 0 or (args.forced_damage and deaths > 0))
    print(f"CAPPO group pass verified: {len(cases)} cases, {survivors} surviving, "
          f"{deaths} deferred deaths, {hits} with queued damage")


if __name__ == "__main__":
    main()
