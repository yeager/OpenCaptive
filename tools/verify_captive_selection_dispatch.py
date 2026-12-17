#!/usr/bin/env python3
"""Compare CAPPO's selection dispatch with the native model using local data."""
import argparse
import ctypes as c
from pathlib import Path
import random

from verify_captive_gm_map import unpack_lzexe


class State(c.Structure):
    _fields_ = [(name, c.c_uint16) for name in
                ("phase", "return_phase", "pending_action", "context_word")] + [
                    ("redraw", c.c_uint8)]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cappo_exe", type=Path)
    parser.add_argument("native_library", type=Path)
    args = parser.parse_args()
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_CODE
    from unicorn.x86_const import (UC_X86_REG_CS, UC_X86_REG_DS,
        UC_X86_REG_EFLAGS, UC_X86_REG_AX, UC_X86_REG_BX, UC_X86_REG_CX,
        UC_X86_REG_DX, UC_X86_REG_IP, UC_X86_REG_SS, UC_X86_REG_SP)

    image = unpack_lzexe(args.cappo_exe.read_bytes())
    if image[0x6524:0x6529] != bytes.fromhex("a1ea920bc0"):
        raise ValueError("unexpected CAPPO selection entry")
    dispatch = c.CDLL(str(args.native_library.resolve())).captive_navigation_dispatch_selection
    dispatch.argtypes = [c.POINTER(State), c.c_uint16]
    dispatch.restype = c.c_bool
    gm_mode = c.CDLL(str(args.native_library.resolve())).captive_navigation_gm_mode
    gm_mode.argtypes = [c.c_uint16, c.c_uint16, c.POINTER(c.c_uint16),
                        c.POINTER(c.c_uint16)]
    gm_mode.restype = c.c_bool
    machine = Uc(UC_ARCH_X86, UC_MODE_16)
    machine.mem_map(0, 0x200000)
    machine.mem_write(0x10000, image)
    machine.reg_write(UC_X86_REG_CS, 0x1000)
    machine.reg_write(UC_X86_REG_DS, 0x3000)
    reached = []

    def stop(uc, address, size, _):
        if address in (0x154FD, 0x1657C):
            reached.append(address == 0x154FD)
            uc.emu_stop()

    machine.hook_add(UC_HOOK_CODE, stop)
    rng = random.Random(6524)
    for i in range(1000):
        action = i if i < 5 else rng.choice((0, 1, 2, 3, 4, rng.randrange(65536)))
        state = State(rng.randrange(65536), rng.randrange(65536), action,
                      rng.randrange(65536), rng.randrange(256))
        world = rng.randrange(65536)
        for offset, value in ((0x8CFD, state.phase), (0x931E, state.return_phase),
                              (0x92EA, action), (0x8D79, state.context_word),
                              (0x5E86, world)):
            machine.mem_write(0x30000 + offset, value.to_bytes(2, "little"))
        machine.mem_write(0x392C4, bytes([state.redraw]))
        expected_call = dispatch(c.byref(state), world)
        reached.clear()
        machine.reg_write(UC_X86_REG_EFLAGS, 2)
        machine.emu_start(0x16524, 0x1657D, count=40)
        if reached != [expected_call]:
            raise AssertionError(("boundary", action, reached))
        for name, offset, size in (("phase", 0x8CFD, 2), ("return_phase", 0x931E, 2),
                                   ("pending_action", 0x92EA, 2),
                                   ("context_word", 0x8D79, 2), ("redraw", 0x92C4, 1)):
            actual = int.from_bytes(machine.mem_read(0x30000 + offset, size), "little")
            if actual != getattr(state, name):
                raise AssertionError((action, name, actual, getattr(state, name)))
    for i in range(1000):
        phase = i if i < 5 else rng.choice((0, 1, 2, 3, 4, rng.randrange(65536)))
        point = 0 if i % 2 else rng.randrange(1, 151)
        machine.mem_write(0x38CFD, phase.to_bytes(2, "little"))
        machine.mem_write(0x392E4, point.to_bytes(2, "little"))
        machine.emu_start(0x1C9F2, 0x1CA2B, count=40)
        if machine.reg_read(UC_X86_REG_IP) != 0xCA2B:
            raise AssertionError("GM mode did not reach the handoff")
        actual_phase = int.from_bytes(machine.mem_read(0x38CFD, 2), "little")
        actual_selector = int.from_bytes(machine.mem_read(0x39320, 2), "little")
        native_phase, native_selector = c.c_uint16(), c.c_uint16()
        if not gm_mode(phase, point, c.byref(native_phase), c.byref(native_selector)) or \
           (actual_phase, actual_selector) != (native_phase.value, native_selector.value) or \
           machine.reg_read(UC_X86_REG_BX) != native_selector.value:
            raise AssertionError(("GM mode", phase, point))
    reserved = c.CDLL(str(args.native_library.resolve())).captive_navigation_reserved_world
    reserved.argtypes = [c.c_uint16, c.c_uint16, c.POINTER(c.c_uint16)]
    reserved.restype = c.c_bool
    machine.reg_write(UC_X86_REG_SS, 0x9000)
    def reject_reserved(uc, address, size, _):
        if address == 0x1CD90:
            uc.emu_stop()
    machine.hook_add(UC_HOOK_CODE, reject_reserved)
    for i in range(1000):
        seed = rng.randrange(65536)
        marked = i if i < 12 else rng.randrange(65536)
        for offset, value in ((0x98DE, 0), (0x92F0, marked), (0x92E0, seed),
                              (0x92EA, 0), (0x5E86, 0x1234)):
            machine.mem_write(0x30000 + offset, value.to_bytes(2, "little"))
        machine.mem_write(0x9FFFC, b"\x00\x70")
        machine.reg_write(UC_X86_REG_SP, 0xFFFC)
        machine.emu_start(0x1E240, 0x17000, count=50)
        ip = machine.reg_read(UC_X86_REG_IP)
        world = c.c_uint16(0x1234)
        accepted = reserved(seed, marked, c.byref(world))
        if accepted != (ip == 0x7000) or (not accepted and ip != 0xCD90):
            raise AssertionError(("reserved gate", seed, marked, ip))
        if accepted:
            mode = int.from_bytes(machine.mem_read(0x392EA, 2), "little")
            original = int.from_bytes(machine.mem_read(0x35E86, 2), "little")
            if mode != 4 or original != world.value:
                raise AssertionError(("reserved world", seed, marked, mode, original, world.value))
    class Handoff(c.Structure):
        _fields_ = [(name, c.c_uint16) for name in ("ax", "bx", "cx", "dx")]
    handoff = c.CDLL(str(args.native_library.resolve())).captive_navigation_reserved_handoff
    handoff.argtypes = [c.c_uint16, c.c_uint16, c.c_uint16, c.POINTER(Handoff)]
    handoff.restype = c.c_bool
    machine.reg_write(UC_X86_REG_DS, 0x0E3F)
    data = 0x0E3F0
    reached_handoff = []
    def observe_handoff(uc, address, size, _):
        if address in (0x1C9E9, 0x1C9EC, 0x1C9EF):
            # Graphics and DOS allocation calls precede the child invocation.
            uc.reg_write(UC_X86_REG_IP, (address - 0x10000 + 3) & 0xFFFF)
        elif address == 0x1CA36:
            reached_handoff.append(tuple(uc.reg_read(reg) for reg in
                (UC_X86_REG_AX, UC_X86_REG_CX, UC_X86_REG_BX, UC_X86_REG_DX)))
            uc.emu_stop()
    machine.hook_add(UC_HOOK_CODE, observe_handoff)
    for _ in range(1000):
        seed, previous = rng.randrange(65536), rng.randrange(65536)
        native = Handoff()
        if not handoff(seed, 10, previous, c.byref(native)):
            raise AssertionError("reserved handoff rejected")
        for offset, value in ((0x8CFD, 3), (0x92E4, 0), (0x5E86, native.ax),
                              (0x92EC, previous), (0x92E0, seed)):
            machine.mem_write(data + offset, value.to_bytes(2, "little"))
        reached_handoff.clear()
        machine.reg_write(UC_X86_REG_SP, 0xFFFC)
        machine.emu_start(0x1C9D9, 0x1CA40, count=100)
        if reached_handoff != [(native.ax, native.bx, native.cx, native.dx)]:
            raise AssertionError(("reserved handoff", reached_handoff))
    print("Selection, GM mode, reserved world and handoff: 1000 cases each, differences=0")


if __name__ == "__main__":
    main()
