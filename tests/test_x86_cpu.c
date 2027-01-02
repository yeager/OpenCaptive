#include "x86_cpu.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static uint8_t memory[X86_MEMORY];
static X86Cpu cpu;
static uint16_t trapped;

static void trap(X86Cpu *c, uint16_t ip) {
    trapped = ip;
    c->r[X86_AX] = 0x1234;
    c->flags |= X86_CF;
    x86_iret(c, X86_CF);
}

/* Run the bytes at 1000:0100 until the HLT behind them. */
static void run(const uint8_t *code, size_t size) {
    memcpy(memory + 0x10100, code, size);
    memory[0x10100 + size] = 0xF4;
    cpu.ip = 0x100;
    cpu.halted = cpu.fault = false;
    x86_run(&cpu, 10000);
    assert(cpu.halted || cpu.fault);
}
#define RUN(...) run((const uint8_t[]){ __VA_ARGS__ }, sizeof((const uint8_t[]){ __VA_ARGS__ }))

static void reset(void) {
    memset(memory, 0, sizeof(memory));
    memset(&cpu, 0, sizeof(cpu));
    cpu.memory = memory;
    cpu.trap = trap;
    cpu.s[X86_CS] = 0x1000;
    cpu.s[X86_DS] = cpu.s[X86_ES] = 0x2000;
    cpu.s[X86_SS] = 0x3000;
    cpu.r[X86_SP] = 0x1000;
}

static void test_arithmetic(void) {
    reset();
    RUN(0xB8, 0xFF, 0x7F, 0x40); /* mov ax,7FFF; inc ax */
    assert(cpu.r[X86_AX] == 0x8000 && (cpu.flags & X86_OF) && (cpu.flags & X86_SF));
    RUN(0x31, 0xC0, 0x83, 0xE8, 0x01, 0x83, 0xD0, 0x00); /* 0 - 1, then adc ax,0 */
    assert(cpu.r[X86_AX] == 0 && (cpu.flags & X86_CF) && (cpu.flags & X86_ZF));
    RUN(0xB8, 0x64, 0x00, 0xB3, 0x07, 0xF6, 0xF3); /* 100 / 7 */
    assert(cpu.r[X86_AX] == 0x020E);
    RUN(0xB8, 0x9C, 0xFF, 0xB3, 0x07, 0xF6, 0xFB); /* -100 / 7 */
    assert(cpu.r[X86_AX] == 0xFEF2);
    RUN(0xB0, 0x81, 0xD0, 0xC0); /* rol al,1 */
    assert((cpu.r[X86_AX] & 0xFF) == 0x03 && (cpu.flags & X86_CF));
    RUN(0xB0, 0x39, 0x04, 0x08, 0x27); /* 39 + 8 in decimal */
    assert((cpu.r[X86_AX] & 0xFF) == 0x47);
}

static void test_strings_and_loops(void) {
    reset();
    memcpy(memory + 0x20010, "CAPTIVE", 7);
    /* cld; mov si,10; mov di,20; mov cx,7; rep movsb */
    RUN(0xFC, 0xBE, 0x10, 0, 0xBF, 0x20, 0, 0xB9, 7, 0, 0xF3, 0xA4);
    assert(!memcmp(memory + 0x20020, "CAPTIVE", 7) && cpu.r[X86_CX] == 0);
    /* mov al,'I'; mov di,20; mov cx,7; repne scasb */
    RUN(0xB0, 'I', 0xBF, 0x20, 0, 0xB9, 7, 0, 0xF2, 0xAE);
    assert(cpu.r[X86_DI] == 0x25 && (cpu.flags & X86_ZF));
    /* xor ax,ax; mov cx,9; again: add ax,cx; loop again */
    RUN(0x31, 0xC0, 0xB9, 9, 0, 0x01, 0xC8, 0xE2, 0xFC);
    assert(cpu.r[X86_AX] == 45);
}

static void test_addresses_wrap(void) {
    reset();
    cpu.s[X86_DS] = 0xFFFF;
    RUN(0xC7, 0x06, 0xFF, 0xFF, 0x22, 0x11); /* mov word [FFFF],1122 */
    assert(memory[0x0FFEF] == 0x22 && memory[0xFFFF0] == 0x11);
}

static void test_interrupts(void) {
    reset();
    x86_write16(&cpu, 0, 0x21 * 4, 0x21);
    x86_write16(&cpu, 0, 0x21 * 4 + 2, X86_TRAP_SEGMENT);
    RUN(0xFB, 0xCD, 0x21); /* sti; int 21h */
    assert(trapped == 0x21 && cpu.r[X86_AX] == 0x1234);
    assert((cpu.flags & X86_CF) && (cpu.flags & X86_IF) && cpu.r[X86_SP] == 0x1000);
    /* A division by zero goes to interrupt 0. */
    x86_write16(&cpu, 0, 2, 0x1000);
    x86_write16(&cpu, 0, 0, 0x0500);
    memory[0x10500] = 0xF4;
    RUN(0x31, 0xDB, 0xF7, 0xF3);
    assert(cpu.ip == 0x501);
}

static void test_unknown_instruction(void) {
    reset();
    RUN(0x90, 0x0F, 0xFF);
    assert(cpu.fault && cpu.ip == 0x101);
}

int main(void) {
    test_arithmetic();
    test_strings_and_loops();
    test_addresses_wrap();
    test_interrupts();
    test_unknown_instruction();
    printf("All x86_cpu tests passed\n");
    return 0;
}
