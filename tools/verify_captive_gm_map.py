#!/usr/bin/env python3
"""Compare the native dungeon map with local GM.EXE using Unicorn.

All executable and map bytes stay in memory. Only equality results are printed.
Requires the optional Python unicorn package and the native fingerprint helper.
LZEXE decoding follows the MIT-licensed implementation documented in
docs/licenses/LZEXE-MIT.txt and src/data/captive_cappo_navigation_data.c.
"""
import argparse
import hashlib
from pathlib import Path
import struct
import subprocess
import zipfile


def unpack_lzexe(packed):
    def word(at):
        return struct.unpack_from("<H", packed, at)[0]

    if (len(packed) < 32 or packed[:2] != b"MZ" or word(24) != 0x1C
            or packed[28:32] != b"LZ91"):
        raise ValueError("expected an LZEXE 0.91 executable")
    header, entry = word(8), word(22)
    compressed = word((header + entry) * 16 + 8)
    if not compressed or compressed > entry:
        raise ValueError("invalid compressed module")
    pos = (header + entry - compressed) * 16
    bits = count = 0

    def bit():
        nonlocal bits, count, pos
        if not count:
            bits = word(pos)
            pos += 2
            count = 16
        value = bits & 1
        if count == 1:
            bits = word(pos)
            pos += 2
            count = 16
        else:
            bits >>= 1
            count -= 1
        return value

    def byte():
        nonlocal pos
        value = packed[pos]
        pos += 1
        return value

    out = bytearray()
    while len(out) < 2 * 1024 * 1024:
        if bit():
            out.append(byte())
            continue
        if not bit():
            length = (bit() << 1 | bit()) + 2
            distance = byte() - 256
        else:
            low, high = byte(), byte()
            distance = (low | ((high & 0xF8) << 5) | 0xE000) - 0x10000
            length = (high & 7) + 2
            if length == 2:
                extra = byte()
                if extra == 0:
                    return bytes(out)
                if extra == 1:
                    continue
                length = extra + 1
        for _ in range(length):
            source = len(out) + distance
            out.append(out[source] if source >= 0 else 0)
    raise ValueError("unpacked module exceeds limit")




def read_dos_executable(path, member):
    """Read an executable directly from the local DOS archive or a file."""
    if path.suffix.lower() == ".zip":
        with zipfile.ZipFile(path) as archive:
            return archive.read("captive/" + member)
    return path.read_bytes()

def load_gm_image(executable):
    """Read a packed or unpacked local GM executable as a load module."""
    if len(executable) < 32 or executable[:2] != b"MZ":
        raise ValueError("expected an MZ executable")
    if executable[28:32] == b"LZ91":
        return unpack_lzexe(executable)
    header_size = struct.unpack_from("<H", executable, 8)[0] * 16
    if header_size < 32 or header_size + 0x28 > len(executable):
        raise ValueError("invalid MZ load-module header")
    image = executable[header_size:]
    if image[0x25:0x28] != bytes.fromhex("b8cf02"):
        raise ValueError("unexpected unpacked GM startup")
    if len(image) > 2 * 1024 * 1024:
        raise ValueError("unpacked module exceeds limit")
    return image

def original_map_bytes(image, params, include_waypoint=False, include_links=False, include_boundary=False):
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
    from unicorn.x86_const import (UC_X86_REG_CS, UC_X86_REG_DS,
        UC_X86_REG_ES, UC_X86_REG_SS, UC_X86_REG_SP, UC_X86_REG_EFLAGS,
        UC_X86_REG_IP)
    base = 0x10000
    code = bytearray(image)
    # Relocate the work-segment immediate in GM's startup. The original
    # startup reads the four input words from low memory.
    if code[0x25:0x28] != bytes.fromhex("b8cf02"):
        raise ValueError("unexpected GM startup")
    code[0x26:0x28] = struct.pack("<H", 0x12CF)
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x200000)
    cpu.mem_write(base, bytes(code))
    cpu.mem_write(0x4F4, struct.pack("<4H", *params))
    for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0),
                       (UC_X86_REG_ES, 0), (UC_X86_REG_SS, 0x9000),
                       (UC_X86_REG_SP, 0xFFFE), (UC_X86_REG_EFLAGS, 2)):
        cpu.reg_write(reg, value)
    # Stop immediately after map translation, before DOS copy/exit.
    cpu.emu_start(base + 8, base + 0xBC, count=20_000_000)
    if cpu.reg_read(UC_X86_REG_IP) != 0xBC:
        raise ValueError("GM did not reach the map boundary")
    work = base + 0x2CF0
    result = (bytes(cpu.mem_read(work + 0x5A68, 2048)),
              *struct.unpack("<2H", cpu.mem_read(work + 0x306C, 4)))
    if include_waypoint:
        result += struct.unpack("<2H", cpu.mem_read(work + 0x3068, 4))
    if include_links:
        source = struct.unpack("<H", cpu.mem_read(work + 0x6DF0 + 13 * 2, 2))[0]
        result += (bytes(cpu.mem_read(work + source, 96)),)
    if include_boundary:
        result += (struct.unpack("<H", cpu.mem_read(work + 0x20, 2))[0],)
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("gm_exe", type=Path)
    parser.add_argument("native_helper", type=Path)
    parser.add_argument("--landing-sweep", action="store_true",
                        help="compare AX 0..9 and BX 0..149 with the selected CX/DX")
    parser.add_argument("--sweep-cx", type=lambda s: int(s, 0), default=2)
    parser.add_argument("--sweep-dx", type=lambda s: int(s, 0), default=0)
    parser.add_argument("params", nargs="*", type=lambda s: int(s, 0))
    args = parser.parse_args()
    if (args.landing_sweep and args.params) or (not args.landing_sweep and len(args.params) != 4):
        parser.error("provide four words or --landing-sweep")
    if not (0 <= args.sweep_cx <= 65535 and 0 <= args.sweep_dx <= 65535):
        parser.error("sweep parameters must be 16-bit words")
    if any(not 0 <= p <= 65535 for p in args.params):
        parser.error("parameters must be 16-bit words")
    image = load_gm_image(read_dos_executable(args.gm_exe, "GM.EXE"))
    if args.landing_sweep:
        mismatches = 0
        for ax in range(10):
            for bx in range(150):
                params = (ax, bx, args.sweep_cx, args.sweep_dx)
                cells, x, y = original_map_bytes(image, params)
                expected = (hashlib.sha256(cells).hexdigest(), str(x), str(y))
                native = subprocess.check_output(
                    [str(args.native_helper.resolve()), *map(str, params)],
                    text=True).split()
                if tuple(native) != expected:
                    mismatches += 1
                    print(f"Mismatch at AX={ax}, BX={bx}")
        print(f"Parameter combinations checked=1500, mismatches={mismatches}")
        return int(mismatches != 0)
    map_bytes, x, y = original_map_bytes(image, args.params)
    original = (hashlib.sha256(map_bytes).hexdigest(), x, y)
    result = subprocess.check_output(
        [str(args.native_helper.resolve()), *map(str, args.params)], text=True
    ).split()
    if len(result) != 3:
        raise ValueError("invalid native fingerprint")
    map_equal = original[0] == result[0]
    landing_equal = original[1:] == tuple(map(int, result[1:]))
    print(f"Map matches: {map_equal}; landing position matches: {landing_equal}")
    return int(not (map_equal and landing_equal))


if __name__ == "__main__":
    raise SystemExit(main())
