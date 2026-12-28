#!/usr/bin/env python3
"""Verify group-chain compaction against CAPPO 7368/736B locally."""
import argparse
from pathlib import Path
import random
import struct
import subprocess

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
from unicorn.x86_const import (UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_SS,
    UC_X86_REG_SP, UC_X86_REG_SI, UC_X86_REG_BX, UC_X86_REG_CX)
from verify_captive_gm_map import read_dos_executable, unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo", type=Path)
    parser.add_argument("fingerprint", type=Path)
    args = parser.parse_args()
    exe = read_dos_executable(args.cappo, "CAPPO.EXE")
    image = unpack_lzexe(exe) if exe[28:32] == b"LZ91" else exe[struct.unpack_from("<H", exe, 8)[0] * 16:]
    rng = random.Random(0x736b)
    cases = []
    for _ in range(512):
        chain = bytearray()
        headers = []
        for _ in range(rng.randrange(1, 10)):
            headers.append(len(chain))
            count = rng.randrange(1, 9)
            chain += bytes((rng.randrange(64), rng.randrange(32))) + struct.pack("<H", 8 + 8*count)
            chain += rng.randbytes(4)
            for _ in range(count):
                chain += rng.randbytes(6) + b"\0\0"
        chain += struct.pack("<HH", 0x8882, 0x8881)
        header = rng.choice(headers)
        length = struct.unpack_from("<H", chain, header + 2)[0]
        instance = rng.randrange(length // 8 - 1)
        cases.append((bytes(chain), header, instance))
    payload = "".join(f"{h} {i} {c.hex()}\n" for c, h, i in cases)
    lines = subprocess.run([str(args.fingerprint), "--group-remove"], input=payload,
                           text=True, capture_output=True, check=True).stdout.splitlines()
    assert len(lines) == len(cases)
    uc = Uc(UC_ARCH_X86, UC_MODE_16)
    uc.mem_map(0, 0x100000)
    uc.mem_write(0, image)
    base = 0xe3f * 16
    for (chain, header, instance), line in zip(cases, lines):
        uc.mem_write(base + 0xb000, struct.pack("<HH", 0x1000, 0x1000 - 4 - len(chain)) + chain)
        length = struct.unpack_from("<H", chain, header + 2)[0]
        whole = length == 16
        start = header if whole else header + 8 + 8*instance
        amount = 16 if whole else 8
        if not whole:
            uc.mem_write(base + 0xb004 + header + 2, struct.pack("<H", length - 8))
        bx = 0xb004 + start
        for reg, value in ((UC_X86_REG_CS, 0), (UC_X86_REG_DS, 0xe3f),
                           (UC_X86_REG_SS, 0x7000), (UC_X86_REG_SP, 0xfffc),
                           (UC_X86_REG_SI, 0xb000), (UC_X86_REG_BX, bx),
                           (UC_X86_REG_CX, 8)):
            uc.reg_write(reg, value)
        uc.mem_write(0x7fffc, b"\x00\x01")
        uc.emu_start(0x7368 if whole else 0x736b, 0x100, count=5000)
        actual = bytes(uc.mem_read(base + 0xb004, len(chain) - amount))
        fields = line.split()
        if (tuple(map(int, fields[:3])) != (start, amount, int(whole)) or
                bytes.fromhex(fields[3]) != actual):
            raise SystemExit(f"Group compaction mismatch at {header}, instance {instance}")
    print(f"CAPPO group compaction verified: {len(cases)}")


if __name__ == "__main__":
    main()
