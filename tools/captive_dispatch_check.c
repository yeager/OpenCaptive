#include "captive_dos_map.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Synthetic input for the isolated CAPPO descriptor comparison. */
int main(void) {
    uint8_t *memory = calloc(1, 0x100000u);
    if (!memory) return 1;
    const unsigned base = 0x0E3Fu * 16u;
    unsigned raw, bp, facing, direction, match, byte6;
    while (scanf("%u %u %u %u %u %u", &raw, &bp, &facing, &direction, &match, &byte6) == 6) {
        if ((raw < 0x10 || (raw > 0x19 && raw != 0x1B &&
             (raw < 0x30 || raw > 0x34))) || bp > 255 || facing > 3 ||
            direction > 3 || match > 1 || byte6 > 255) return 2;
        memset(memory + base, 0, 0x10000u);
        memory[base + 0x5E84] = (uint8_t)facing;
        memory[base + 0x5E95] = 0x34;
        memory[base + 0x5E96] = 0x12;
        if (raw >= 0x10 && raw <= 0x17) memory[base + 0x1279] = (uint8_t)bp;
        if (match) {
            unsigned entry = raw == 0x1B ? 0x5EA3 : 0x93AE;
            memory[base + entry] = 0x34;
            memory[base + entry + 1] = 0x12;
            memory[base + entry + 2] = (uint8_t)direction;
        }
        CaptiveDosDispatchRecord record = {.byte_at_4 = (uint8_t)bp,
            .byte_at_5 = (uint8_t)(raw < 0x1B ? 0 : 8),
            .byte_at_6 = (uint8_t)(raw >= 0x10 && raw <= 0x17 ? 3 : byte6)};
        CaptiveDosDescriptorOperands out;
        if (!captive_dos_dispatch_descriptor_operands(memory, 0x100000u, 0x0E3F,
                &record, (uint8_t)raw, &out)) return 3;
        printf("%u", (unsigned)out.calls_1c90_first);
        for (unsigned i = 0; i < out.descriptor_count; ++i)
            printf(" %u", out.descriptor_id[i]);
        putchar('\n');
    }
    free(memory);
    return ferror(stdin) ? 4 : 0;
}
