#include "liberation_modules.h"
#include "m68k_cpu.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static uint8_t memory[0x1000];
static M68kCpu cpu;

static void load(const uint16_t *code, size_t words) {
    memset(memory, 0, sizeof(memory));
    m68k_init(&cpu, memory, sizeof(memory));
    for (size_t i = 0; i < words; i++) {
        memory[0x100 + i * 2] = (uint8_t)(code[i] >> 8);
        memory[0x101 + i * 2] = (uint8_t)code[i];
    }
    cpu.a[7] = 0x800;
}
#define RUN(...) (load((const uint16_t[]){ __VA_ARGS__ }, \
                       sizeof((const uint16_t[]){ __VA_ARGS__ }) / 2))

static void test_loop_and_memory(void) {
    /* moveq #0,d0; moveq #9,d1; loop: add.l d1,d0; dbra d1,loop;
     * move.l d0,$400; rts */
    RUN(0x7000, 0x7209, 0xD081, 0x51C9, 0xFFFC, 0x23C0, 0x0000, 0x0400, 0x4E75);
    assert(m68k_call(&cpu, 0x100, 0, 1000));
    assert(cpu.d[0] == 45 && m68k_read(&cpu, 0x400, 4) == 45);
    assert(cpu.a[7] == 0x800 && !cpu.fault);
}

static void test_random_generator(void) {
    /* mulu #$5e5,d0; addi.w #$29,d0; rts -- the step both games use */
    RUN(0xC0FC, 0x05E5, 0x0640, 0x0029, 0x4E75);
    cpu.d[0] = 0x1234;
    assert(m68k_call(&cpu, 0x100, 0, 10));
    assert((cpu.d[0] & 0xFFFF) == (uint16_t)(0x1234u * 0x5E5u + 0x29u));
}

static void test_arithmetic_flags(void) {
    RUN(0x0600, 0x0001, 0x4E75); /* addi.b #1,d0 */
    cpu.d[0] = 0xFFFFFF7F;
    assert(m68k_call(&cpu, 0x100, 0, 10));
    assert(cpu.d[0] == 0xFFFFFF80 && cpu.v && cpu.n && !cpu.c && !cpu.z);
    RUN(0x0600, 0x0001, 0x4E75);
    cpu.d[0] = 0xFF;
    assert(m68k_call(&cpu, 0x100, 0, 10));
    assert(cpu.d[0] == 0 && cpu.z && cpu.c && cpu.x && !cpu.v);
    RUN(0x80FC, 0x0007, 0x4E75); /* divu #7,d0 */
    cpu.d[0] = 100;
    assert(m68k_call(&cpu, 0x100, 0, 10));
    assert(cpu.d[0] == (2u << 16 | 14u));
}

static void test_faults_stop_cleanly(void) {
    RUN(0x60FE); /* bra.s itself */
    assert(!m68k_call(&cpu, 0x100, 0, 100));
    RUN(0x2039, 0x00FF, 0x0000, 0x4E75); /* move.l $ff0000,d0 */
    assert(!m68k_call(&cpu, 0x100, 0, 100) && cpu.fault);
    RUN(0x4AFC); /* illegal */
    assert(!m68k_call(&cpu, 0x100, 0, 100) && cpu.fault);
    RUN(0x80FC, 0x0000, 0x4E75); /* division by zero */
    assert(!m68k_call(&cpu, 0x100, 0, 100));
}

static bool hook(M68kCpu *c, uint32_t address, void *user) {
    *(uint32_t *)user = address;
    c->d[0] = 77;
    return address != 0x620;
}

static void test_library_hook(void) {
    uint32_t called = 0;
    RUN(0x4EB9, 0x0000, 0x0610, 0x4E75); /* jsr $610; rts */
    cpu.hook_lo = 0x600;
    cpu.hook_hi = 0x700;
    cpu.hook = hook;
    cpu.user = &called;
    assert(m68k_call(&cpu, 0x100, 0, 100));
    assert(called == 0x610 && cpu.d[0] == 77);
    memory[0x105] = 0x20; /* jsr $620, which the hook refuses */
    assert(!m68k_call(&cpu, 0x100, 0, 100));
}

static void test_modules_refuse_damaged_files(void) {
    static uint8_t junk[2048];
    for (size_t i = 0; i < sizeof(junk); i++) junk[i] = (uint8_t)(i * 37);
    LiberationModuleFiles files;
    memset(&files, 0, sizeof(files));
    assert(liberation_modules_open(NULL) == NULL);
    assert(liberation_modules_open(&files) == NULL);
    files.game = files.plot_gen = files.plot_text =
        (LiberationModuleFile){ junk, sizeof(junk) };
    assert(liberation_modules_open(&files) == NULL);
    /* A correct header that promises more than the file holds. */
    static const uint8_t header[] = { 0,0,3,0xF3, 0,0,0,0, 0,0,0,1, 0,0,0,0,
                                      0,0,0,0, 0x3F,0xFF,0xFF,0xFF };
    for (size_t size = 0; size <= sizeof(header); size++) {
        files.game = files.plot_gen = (LiberationModuleFile){ header, size };
        assert(liberation_modules_open(&files) == NULL);
    }
    liberation_modules_close(NULL);
}

int main(void) {
    test_loop_and_memory();
    test_random_generator();
    test_arithmetic_flags();
    test_faults_stop_cleanly();
    test_library_hook();
    test_modules_refuse_damaged_files();
    printf("All m68k_cpu tests passed\n");
    return 0;
}
