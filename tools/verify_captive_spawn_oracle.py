#!/usr/bin/env python3
"""Compare native placement writes with local CAPPO execution in Unicorn.

Requires a C compiler, Python unicorn and the project's captive_cappo_unpack
tool. All unpacked media and the temporary shared library stay outside git.
Object-event calls and the placement writer are intercepted. The comparison
covers the writer arguments, RNG state and special-path branch.
"""
import argparse
import ctypes as c
import os
from pathlib import Path
import random
import subprocess
import tempfile

from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
from unicorn.x86_const import (
    UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_SS, UC_X86_REG_SP,
    UC_X86_REG_SI, UC_X86_REG_BP, UC_X86_REG_DX, UC_X86_REG_CX,
    UC_X86_REG_BX, UC_X86_REG_IP,
)


class Placement(c.Structure):
    _fields_ = [("source", c.c_uint8), ("ordinal", c.c_uint8),
                ("packed", c.c_uint8), ("value", c.c_uint16)]


def compare(module, library):
    fn = library.captive_cappo_spawn_resolve
    fn.argtypes = [c.c_void_p, c.c_size_t, c.c_uint8, c.c_uint8, c.c_uint8,
                   c.c_uint8, c.POINTER(c.c_uint16), c.POINTER(Placement),
                   c.POINTER(c.c_size_t), c.POINTER(c.c_bool)]
    fn.restype = c.c_bool
    buffer = c.create_string_buffer(module)
    cs, ds = 0x1000, 0x1E3F
    base = ds * 16
    random_source = random.Random(72)
    cases = 0
    for candidate in range(64):
        for direction in range(4):
            for selector in range(32):
                for chance in (0, 255):
                    seed = random_source.randrange(65536)
                    out = (Placement * 9)()
                    count, special, rng = c.c_size_t(), c.c_bool(), c.c_uint16(seed)
                    if not fn(buffer, len(module), candidate, selector, chance,
                              direction, c.byref(rng), out, c.byref(count),
                              c.byref(special)):
                        raise ValueError(f"Native decoder rejected candidate {candidate}")
                    expected = [(p.source, p.ordinal, p.packed, p.value)
                                for p in out[:count.value]]
                    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
                    cpu.mem_map(0, 0x100000)
                    cpu.mem_write(cs * 16, module)
                    cpu.mem_write(base + 0xB000, bytes([
                        0, 0, 0, 0, 0, 0x10, 0, 0, candidate, selector,
                        0, 0, 0, chance, 0, 0]))
                    cpu.mem_write(base + 0x8D8B, seed.to_bytes(2, "little"))
                    cpu.mem_write(0x80000 + 0xFF00, b"\x00\x01")
                    for reg, value in ((UC_X86_REG_CS, cs), (UC_X86_REG_DS, ds),
                                       (UC_X86_REG_SS, 0x8000), (UC_X86_REG_SP, 0xFF00),
                                       (UC_X86_REG_SI, 0xB000), (UC_X86_REG_BP, 16),
                                       (UC_X86_REG_DX, direction), (UC_X86_REG_CX, 0x1234)):
                        cpu.reg_write(reg, value)
                    actual = []

                    def hook(machine, address, _size, _user):
                        ip = address - cs * 16
                        if ip == 0x100:
                            machine.emu_stop()
                            return
                        if ip not in (0x4FD1, 0xA029):
                            return
                        if ip == 0x4FD1:
                            si = machine.reg_read(UC_X86_REG_SI)
                            bp = machine.reg_read(UC_X86_REG_BP)
                            dx = machine.reg_read(UC_X86_REG_DX)
                            bx = machine.reg_read(UC_X86_REG_BX)
                            source = machine.mem_read(base + si + 1, 1)[0]
                            ordinal = machine.mem_read(base + si + 3, 1)[0]
                            actual.append((source, ordinal, ((dx & 3) << 6) | (bx & 255), bp))
                        sp = machine.reg_read(UC_X86_REG_SP)
                        ss = machine.reg_read(UC_X86_REG_SS)
                        ret = int.from_bytes(machine.mem_read(ss * 16 + sp, 2), "little")
                        machine.reg_write(UC_X86_REG_SP, (sp + 2) & 65535)
                        machine.reg_write(UC_X86_REG_IP, ret)

                    cpu.hook_add(UC_HOOK_CODE, hook)
                    cpu.emu_start(cs * 16 + 0x99C5, 0, count=10000)
                    actual_rng = int.from_bytes(cpu.mem_read(base + 0x8D8B, 2), "little")
                    actual_special = int.from_bytes(cpu.mem_read(base + 0x92F4, 2), "little") == 1
                    if (actual, actual_rng, actual_special) != (expected, rng.value, special.value):
                        raise AssertionError(f"Mismatch at candidate={candidate} direction={direction} "
                                             f"selector={selector} chance={chance} seed={seed}")
                    cases += 1
    return cases


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo", type=Path)
    parser.add_argument("unpacker", type=Path)
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[1]
    with tempfile.TemporaryDirectory(prefix="opencaptive-spawn-") as directory:
        temp = Path(directory)
        module_path = temp / "module.bin"
        subprocess.run([str(args.unpacker.resolve()), str(args.cappo.resolve()), str(module_path)],
                       check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        library_path = temp / "spawn.so"
        subprocess.run([os.environ.get("CC", "cc"), "-shared", "-fPIC",
                        "-I", str(root / "include"),
                        str(root / "src/data/captive_cappo_spawn_data.c"),
                        "-o", str(library_path)], check=True)
        cases = compare(module_path.read_bytes(), c.CDLL(str(library_path)))
    print(f"CAPPO placement writer arguments matched in {cases} cases")


if __name__ == "__main__":
    main()
