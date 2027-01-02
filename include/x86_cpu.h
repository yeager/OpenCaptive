#ifndef X86_CPU_H
#define X86_CPU_H

#include <stdbool.h>
#include <stdint.h>

/* A 16-bit x86 processor: the 8086 instruction set and the 80186 additions,
 * in real mode. It is what Captive's DOS programs were written for. */

enum { X86_AX, X86_CX, X86_DX, X86_BX, X86_SP, X86_BP, X86_SI, X86_DI };
enum { X86_ES, X86_CS, X86_SS, X86_DS };
enum { X86_MEMORY = 0x100000, X86_TRAP_SEGMENT = 0xF000 };

enum {
    X86_CF = 0x001, X86_PF = 0x004, X86_AF = 0x010, X86_ZF = 0x040,
    X86_SF = 0x080, X86_TF = 0x100, X86_IF = 0x200, X86_DF = 0x400,
    X86_OF = 0x800
};

typedef struct X86Cpu X86Cpu;
struct X86Cpu {
    uint16_t r[8];
    uint16_t s[4];
    uint16_t ip;
    uint16_t flags;
    uint8_t *memory;   /* X86_MEMORY bytes, owned by the caller */
    uint64_t steps;
    bool halted;
    bool fault;        /* an instruction this processor does not know */
    bool stop;         /* set by a callback to leave x86_run early */
    void *user;
    uint8_t (*in)(X86Cpu *cpu, uint16_t port);
    void (*out)(X86Cpu *cpu, uint16_t port, uint8_t value);
    /* Control reached X86_TRAP_SEGMENT:ip. The callback does the work of the
     * BIOS or DOS routine and returns to the caller itself. */
    void (*trap)(X86Cpu *cpu, uint16_t ip);
};

static inline uint8_t x86_lo(const X86Cpu *c, int reg) { return (uint8_t)c->r[reg]; }
static inline uint8_t x86_hi(const X86Cpu *c, int reg) { return (uint8_t)(c->r[reg] >> 8); }
uint8_t x86_read8(const X86Cpu *cpu, uint16_t segment, uint16_t offset);
uint16_t x86_read16(const X86Cpu *cpu, uint16_t segment, uint16_t offset);
void x86_write8(X86Cpu *cpu, uint16_t segment, uint16_t offset, uint8_t value);
void x86_write16(X86Cpu *cpu, uint16_t segment, uint16_t offset, uint16_t value);

/* Run up to `steps` instructions; stops early on halt, fault or stop. */
void x86_run(X86Cpu *cpu, uint32_t steps);
/* Enter the handler of an interrupt, as INT n does. */
void x86_interrupt(X86Cpu *cpu, uint8_t number);
/* What IRET does, for the trap callback. Keeps the flags in `keep` as they are
 * in the processor instead of taking them from the stack. */
void x86_iret(X86Cpu *cpu, uint16_t keep);

#endif
