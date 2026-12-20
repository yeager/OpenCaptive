#ifndef CAPTIVE_STEP_RECORDS_H
#define CAPTIVE_STEP_RECORDS_H

#include <stdint.h>
#include <stdbool.h>
#include <string.h>

/* CAPPO CS:6284 searches four position records for these cell codes.
 * The caller supplies the selected list in search order and the destination
 * as y:x. A matching state of 0 or 1 returns a negative status. The 0x1B
 * branch also returns a negative status when no record matches.
 * The separate high-bit gate remains the caller's responsibility. */
typedef struct {
    uint16_t position;
    uint8_t state;
    uint8_t flags; /* CAPPO record byte +3, used by its per-tick updater. */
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

/* CAPPO CS:5374 advances the idle portion of the 0x1B record animation.
 * Records with bit 4 set enter an effect handler and must be left to that
 * handler. Drawing is performed separately by the native renderer. */
static inline void captive_step_record_idle_tick(CaptiveStepRecord *record) {
    if (!record || (record->position & 0x0080u) || (record->flags & 0x10u)) return;
    uint8_t next = (uint8_t)(record->state + 1u);
    if (next <= 3u) {
        record->state = next;
        return;
    }
    record->flags ^= 0x10u;
    if (!(record->flags & 0x20u)) record->state = 0x32u;
}

/* 5374 updates the shared position at 5311 and on expiration at 5393.
 * The native runtime has no DOS drawing cache to remove at 73D1.
 * A marked final cell still requires its separate continuation. */
static inline bool captive_step_record_1b_countdown(CaptiveStepRecord *record,
    uint8_t cell, uint16_t *position) {
    if (!record || !position || !(record->flags & 0x10u) ||
        (record->position & 0x0080u) || (record->state == 1u && (cell & 0x80u)))
        return false;
    record->flags &= 0xDFu;
    --record->state;
    *position = record->position;
    if (record->state & 0x80u) record->position = 0xFFFFu;
    return true;
}

/* CAPPO CS:5277. The flagged animation and expiration branches only change
 * the record. Other branches require map and event handling. */
static inline void captive_step_record_50_idle_tick(CaptiveStepRecord *record) {
    if (!record || (record->position & 0x0080u)) return;
    if (record->flags == 0xffu) {
        uint8_t next = (uint8_t)(record->state + 1u);
        if (next <= 3u) record->state = next;
        else record->position = 0xffffu;
        return;
    }
    if (!(record->flags & 0x10u)) return;
    uint8_t next = (uint8_t)(record->state + 1u);
    if (next <= 3u) {
        record->state = next;
        return;
    }
    if (!(record->flags & 0x20u)) {
        if ((record->flags & 7u) > 1u) {
            record->position = 0xffffu;
            return;
        }
        record->state = 0x1eu;
    }
    record->flags ^= 0x10u;
}

/* CS:52BC's unflagged countdown. Leave branches requiring another effect
 * untouched. The caller supplies the live raw cell and commits map changes. */
static inline bool captive_step_record_50_countdown(CaptiveStepRecord *record, uint8_t *cell) {
    if (!record || !cell || record->flags == 0xFFu || (record->flags & 0x10u) ||
        (record->state == 1u && (*cell & 0x80u))) return false;
    uint8_t next = (uint8_t)(record->state - 1u);
    if ((next & 0x80u) && (record->flags & 7u) == 1u) return false;
    record->flags &= 0xFDu;
    record->state = next;
    if (next & 0x80u) {
        record->position = 0xFFFFu;
        if (*cell > 0x17u) *cell &= 0xEFu;
    }
    return true;
}

#endif
