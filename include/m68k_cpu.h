#ifndef M68K_CPU_H
#define M68K_CPU_H

#include <stdbool.h>
#include <stdint.h>

/* A plain 68000 user-mode interpreter. It exists to run the self-contained
 * generator modules that ship with the player's own copy of Liberation; it
 * has no Amiga hardware, no supervisor mode and no timing. */
typedef struct M68kCpu M68kCpu;

/* Called when execution reaches an address in [hook_lo, hook_hi), which
 * stands in for a system library. The call then returns like an RTS. Return
 * false to stop with a fault. */
typedef bool (*M68kHook)(M68kCpu *cpu, uint32_t address, void *user);

struct M68kCpu {
    uint32_t d[8], a[8], pc;
    bool x, n, z, v, c;
    uint8_t *mem;
    uint32_t size;
    uint32_t hook_lo, hook_hi;
    M68kHook hook;
    void *user;
    bool fault;          /* bad address, unknown instruction or hook refusal */
    uint32_t fault_pc;
    uint64_t executed;
};

void m68k_init(M68kCpu *cpu, uint8_t *mem, uint32_t size);

/* Call the subroutine at pc with the stack at a[7]. True when it returned
 * within max_instructions without a fault. Execution also ends, successfully,
 * on reaching stop_at when that is not zero. */
bool m68k_call(M68kCpu *cpu, uint32_t pc, uint32_t stop_at,
               uint64_t max_instructions);

uint32_t m68k_read(M68kCpu *cpu, uint32_t address, unsigned bytes);
void m68k_write(M68kCpu *cpu, uint32_t address, unsigned bytes, uint32_t value);

#endif
