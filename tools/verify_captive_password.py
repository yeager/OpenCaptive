#!/usr/bin/env python3
"""Compare password generation with local CAPPO B6D2/B6D6 in Unicorn."""
import argparse
from pathlib import Path
import random
import struct
import subprocess
from verify_captive_gm_map import read_dos_executable, unpack_lzexe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('cappo_exe', type=Path)
    parser.add_argument('native_helper', type=Path)
    args = parser.parse_args()
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
    from unicorn.x86_const import (UC_X86_REG_AX, UC_X86_REG_BX, UC_X86_REG_CX, UC_X86_REG_CS,
        UC_X86_REG_DS, UC_X86_REG_ES, UC_X86_REG_SS, UC_X86_REG_SP,
        UC_X86_REG_IP, UC_X86_REG_EFLAGS)

    image = unpack_lzexe(read_dos_executable(args.cappo_exe, "CAPPO.EXE"))
    if image[0xb6d2:0xb6dc] != bytes.fromhex('33dbeb05d1e1bbffff91'):
        raise ValueError('unexpected helper')
    base = 0xe3f * 16
    offsets = (0xbf0f, 0xbf4f, 0xbf2f, 0xbf8f)
    tables = b''.join(image[base + offset:base + offset + 64] for offset in offsets)
    if len(tables) != 256 or image[0xb6dc:0xb6df] != bytes.fromhex('bde505'):
        raise ValueError('unexpected helper or truncated tables')
    rng = random.Random(0xb6d2)
    cases = [(seed, index, mode) for seed in (0, 1, 65535)
             for index in (0, 1, 32768, 65535) for mode in (0, 1)]
    cases += [(rng.randrange(65536), rng.randrange(65536), rng.randrange(2)) for _ in range(1000)]
    data = tables + ''.join(f'{a} {b} {c}\n' for a, b, c in cases).encode()
    lines = subprocess.check_output([str(args.native_helper.resolve())], input=data).splitlines()
    if len(lines) != len(cases):
        raise ValueError('unexpected native result count')
    cpu = Uc(UC_ARCH_X86, UC_MODE_16)
    cpu.mem_map(0, 0x200000)
    cpu.mem_write(0x10000, image)
    cpu.mem_write(0x30000, image[base:base + 0x10000])
    for reg, value in ((UC_X86_REG_CS, 0x1000), (UC_X86_REG_DS, 0x3000),
                       (UC_X86_REG_ES, 0x3000), (UC_X86_REG_SS, 0x9000)):
        cpu.reg_write(reg, value)
    differences = 0
    for (seed, index, mode), line in zip(cases, lines):
        cpu.reg_write(UC_X86_REG_AX, seed)
        cpu.reg_write(UC_X86_REG_CX, index)
        cpu.reg_write(UC_X86_REG_SP, 0xfffc)
        cpu.reg_write(UC_X86_REG_EFLAGS, 2)
        cpu.mem_write(0x9fffc, struct.pack('<H', 0x7000))
        cpu.emu_start(0x10000 + (0xb6d6 if mode else 0xb6d2), 0x17000, count=500)
        if cpu.reg_read(UC_X86_REG_IP) != 0x7000:
            raise ValueError('original helper did not return')
        expected = bytes(cpu.mem_read(0x30000 + 0xbef9, 20)).split(b'\0', 1)[0]
        actual = bytes.fromhex(line.decode()).split(b'\0', 1)[0]
        differences += actual != expected
    print(f'Password cases={len(cases)}, differences={differences}')

    # B5C3 compares the entered text with the generated password. Exercise
    # both branches with exact, altered, truncated and extended input.
    comparisons = []
    for (seed, index, mode), line in zip(cases[:250], lines[:250]):
        password = bytes.fromhex(line.decode()).split(b'\0', 1)[0]
        for entered in (password, password + b'X', password[:-1], b'', b'WRONG'):
            comparisons.append((seed, index, mode, entered))
    requests = b''.join(f'{seed} {index} {mode} {entered.hex() or "-"}\n'.encode()
                        for seed, index, mode, entered in comparisons)
    results = subprocess.check_output([str(args.native_helper.resolve()), '--compare'],
                                      input=tables + requests).splitlines()
    if len(results) != len(comparisons):
        raise ValueError('unexpected comparison result count')
    comparison_differences = 0
    for (seed, index, mode, entered), result in zip(comparisons, results):
        for offset, value in ((0xae52, mode), (0xae54, seed), (0x5e86, index)):
            cpu.mem_write(0x30000 + offset, struct.pack('<H', value))
        cpu.mem_write(0x30000 + 0xbe75, entered + b'\0')
        cpu.reg_write(UC_X86_REG_SP, 0xfffc)
        cpu.reg_write(UC_X86_REG_EFLAGS, 2)
        cpu.mem_write(0x9fffc, struct.pack('<H', 0x7000))
        cpu.emu_start(0x10000 + 0xb5c3, 0x17000, count=500)
        if cpu.reg_read(UC_X86_REG_IP) != 0x7000:
            raise ValueError('original comparison did not return')
        accepted = cpu.reg_read(UC_X86_REG_BX) == 0
        expected = (1, 65535, 0x5b) if accepted else (0, 42, 0)
        comparison_differences += tuple(map(int, result.split())) != expected
    print(f'Password comparisons={len(comparisons)}, differences={comparison_differences}')
    # At 7831 CAPPO passes mode 1 and the matched record index to B444.
    # Verify the full 7811 gate, substituting only the dialog result.
    landing_cases = [(record, rng.randrange(65536)) for record in (0, 1) for _ in range(100)]
    generated = subprocess.check_output([str(args.native_helper.resolve())], input=tables +
        ''.join(f'{record} {mission} 1\n' for record, mission in landing_cases).encode()).splitlines()
    landing_requests = []
    for (record, mission), line in zip(landing_cases, generated):
        password = bytes.fromhex(line.decode()).split(b'\0', 1)[0]
        for entered in (password, password + b'X'):
            landing_requests.append((record, mission, entered))
    request_bytes = b''.join(f'{record} {mission} 1 {entered.hex() or "-"}\n'.encode()
                             for record, mission, entered in landing_requests)
    native_events = subprocess.check_output([str(args.native_helper.resolve()), '--landing'],
                                            input=tables + request_bytes).splitlines()
    if len(native_events) != len(landing_requests):
        raise ValueError('unexpected landing result count')
    dialog = {}
    def gate_hook(uc, address, size, _):
        if address == 0x1b444:
            if uc.reg_read(UC_X86_REG_AX) != 1 or uc.reg_read(UC_X86_REG_CX) != dialog['record']:
                raise ValueError('unexpected landing dialog arguments')
            sp = uc.reg_read(UC_X86_REG_SP)
            ret = struct.unpack('<H', uc.mem_read(0x90000 + sp, 2))[0]
            flags = uc.reg_read(UC_X86_REG_EFLAGS)
            uc.reg_write(UC_X86_REG_EFLAGS, flags | 0x40 if dialog['accepted'] else flags & ~0x40)
            uc.reg_write(UC_X86_REG_SP, (sp + 2) & 0xffff)
            uc.reg_write(UC_X86_REG_IP, ret)
        elif address == 0x171a1:
            dialog['committed'] = True
            uc.emu_stop()
    hook = cpu.hook_add(UC_HOOK_CODE, gate_hook)
    landing_differences = 0
    for (record, mission, entered), result in zip(landing_requests, native_events):
        # Evaluate the original text comparison with the same arguments.
        for offset, value in ((0xae52, 1), (0xae54, record), (0x5e86, mission)):
            cpu.mem_write(0x30000 + offset, struct.pack('<H', value))
        cpu.mem_write(0x30000 + 0xbe75, entered + b'\0')
        cpu.reg_write(UC_X86_REG_SP, 0xfffc)
        cpu.reg_write(UC_X86_REG_EFLAGS, 2)
        cpu.mem_write(0x9fffc, struct.pack('<H', 0x7000))
        cpu.emu_start(0x1b5c3, 0x17000, count=500)
        accepted = cpu.reg_read(UC_X86_REG_BX) == 0
        for offset, value in ((0x931e, 0), (0x5e95, 42 if record == 0 else 99),
                              (0x601d, 42), (0x601f, 99), (0x92d6, 0), (0x92d8, 0)):
            cpu.mem_write(0x30000 + offset, struct.pack('<H', value))
        cpu.reg_write(UC_X86_REG_SP, 0xfffc)
        cpu.reg_write(UC_X86_REG_EFLAGS, 2)
        cpu.mem_write(0x9fffc, struct.pack('<H', 0x7000))
        dialog.update(record=record, accepted=accepted, committed=False)
        cpu.emu_start(0x17811, 0x17000, count=200)
        word = lambda offset: struct.unpack('<H', cpu.mem_read(0x30000 + offset, 2))[0]
        expected = (int(dialog['committed']), word(0x601d + record * 2), word(0x92d6))
        landing_differences += tuple(map(int, result.split())) != expected
    cpu.hook_del(hook)
    print(f'Landing confirmations={len(landing_requests)}, differences={landing_differences}')
    edit_cases = []
    for length in range(22):
        for width in (0, 0x70, 0x71, 0x72, 0xffff):
            for key in (0, 1, 2, ord('A'), ord(' ')):
                edit_cases.append((bytes(rng.choice(b'ABCXYZ ') for _ in range(length)), width, key))
    edit_requests = b''.join(f'{width} {key} {initial.hex() or "-"}\n'.encode()
                            for initial, width, key in edit_cases)
    edited = subprocess.check_output([str(args.native_helper.resolve()), '--edit'],
                                     input=tables + edit_requests).splitlines()
    if len(edited) != len(edit_cases):
        raise ValueError('unexpected editor result count')
    boundary = {}
    def edit_hook(uc, address, size, _):
        if address in (0x1b4e0, 0x1b5b9):
            boundary['submitted'] = address == 0x1b5b9
            uc.emu_stop()
    hook = cpu.hook_add(UC_HOOK_CODE, edit_hook)
    edit_differences = 0
    for (initial, width, key), result in zip(edit_cases, edited):
        cpu.mem_write(0x30000 + 0xbe75, initial + b'\0' * 24)
        for offset, value in ((0xae56, width), (0xae5a, len(initial))):
            cpu.mem_write(0x30000 + offset, struct.pack('<H', value))
        cpu.reg_write(UC_X86_REG_AX, key)
        cpu.reg_write(UC_X86_REG_EFLAGS, 2)
        boundary.clear()
        cpu.emu_start(0x1b56c, 0x17000, count=100)
        if 'submitted' not in boundary:
            raise ValueError('original editor did not reach a boundary')
        text = bytes(cpu.mem_read(0x30000 + 0xbe75, 24)).split(b'\0', 1)[0]
        status, _, hex_text = result.partition(b' ')
        edit_differences += (int(status), bytes.fromhex(hex_text.decode())) != (
            int(boundary['submitted']), text)
    cpu.hook_del(hook)
    print(f'Editor steps={len(edit_cases)}, differences={edit_differences}')
    return int(any((differences, comparison_differences, landing_differences, edit_differences)))


if __name__ == '__main__':
    raise SystemExit(main())
