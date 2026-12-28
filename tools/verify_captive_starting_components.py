#!/usr/bin/env python3
"""Compare starting packed component records with local CAPPO initialization."""
import argparse
from pathlib import Path
import subprocess
import tempfile

from verify_captive_gm_map import read_dos_executable, unpack_lzexe
from unicorn import Uc, UC_ARCH_X86, UC_MODE_16
from unicorn.x86_const import (UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_ES,
                               UC_X86_REG_SS, UC_X86_REG_SP, UC_X86_REG_SI,
                               UC_X86_REG_DI, UC_X86_REG_EFLAGS)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo", type=Path)
    parser.add_argument("checker", type=Path, help="captive_navigation_exe_check")
    args = parser.parse_args()
    packed = read_dos_executable(args.cappo, "CAPPO.EXE")
    image = unpack_lzexe(packed)
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x100000)
    cpu.mem_write(0x10000, image)
    cpu.mem_write(0x30000, image[0xe3f0:0xe3f0 + 0x9bd0])
    for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x3000),
                       (UC_X86_REG_ES, 0x3000), (UC_X86_REG_SS, 0x8000)):
        cpu.reg_write(reg, value)
    expected = bytearray()
    for i, template in enumerate((0x9af6, 0x9b0c, 0x9af6, 0x9b0c)):
        record = 0x8dc7 + i * 0x10e
        cpu.mem_write(0x30000 + record, bytes(0x10e))
        cpu.mem_write(0x8ff00, b"\x00\x01")
        for reg, value in ((UC_X86_REG_SP, 0xff00), (UC_X86_REG_SI, template),
                           (UC_X86_REG_DI, record), (UC_X86_REG_EFLAGS, 2)):
            cpu.reg_write(reg, value)
        cpu.emu_start(0x14b42, 0x10100, count=100000)
        expected.extend(cpu.mem_read(0x30000 + record + 0x96, 40))
    # The checker authenticates the packed executable. Its temporary copy
    # remains local and is removed when the check exits.
    with tempfile.TemporaryDirectory() as directory:
        exe = Path(directory) / "CAPPO.EXE"
        exe.write_bytes(packed)
        actual = subprocess.check_output([str(args.checker.resolve()),
                                          "--starting-components", str(exe)])
    if actual != expected:
        raise AssertionError("starting component records differ from CAPPO")
    print("160 starting component bytes matched CAPPO")


if __name__ == "__main__":
    main()
