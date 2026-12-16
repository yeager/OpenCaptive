#ifndef CAPTIVE_STEP_RECORDS_H
#define CAPTIVE_STEP_RECORDS_H

#include <stdint.h>
#include <string.h>

/* CAPPO CS:6284 searches four position records for these cell codes.
 * The caller supplies the selected list in search order and the destination
 * as y:x. A matching state of 0 or 1 returns a negative status. The 0x1B
 * branch also returns a negative status when no record matches.
 * The separate high-bit gate remains the caller's responsibility. */
typedef struct {
    uint16_t position;
    uint8_t state;
} CaptiveStepRecord;

typedef struct {
    CaptiveStepRecord code_1b[4];
    CaptiveStepRecord code_50[4];
    uint8_t valid;
} CaptiveStepRecords;

/* CAPPO CS:4B8A fills the runtime record region with FFFF words.
 * An empty list admits 0x50 cells while 0x1B still requires a match. */
static inline void captive_step_records_init(CaptiveStepRecords *records) {
    if (!records) return;
    memset(records, 0xFF, sizeof(*records));
    records->valid = 1u;
}

static inline int captive_step_record_blocks(
    uint8_t code, uint16_t position, const CaptiveStepRecord records[4]) {
    uint8_t value = (uint8_t)(code & 0x7Fu);
    if (!records || (value != 0x1Bu && (value < 0x50u || value > 0x5Fu)))
        return 0;
    for (unsigned i = 0; i < 4u; ++i)
        if (records[i].position == position)
            return records[i].state <= 1u;
    return value == 0x1Bu;
}

#endif
