#include "captive_cappo_descriptors.h"

#include <string.h>

/* Load-module offset of runtime descriptor 0, after the MZ header is removed. */
#define CAPPO_DESCRIPTOR_MODULE_OFFSET 0x212B0u
#define CAPPO_DESCRIPTOR_RECORD_SIZE 8u
#define CAPPO_DGROUP_MODULE_OFFSET 0xE3F0u

CaptiveDosDescriptor captive_cappo_descriptors[CAPTIVE_CAPPO_DESCRIPTOR_COUNT];
static bool descriptors_ready;
static CaptiveDosDispatchRecord dispatch_records[CAPTIVE_DOS_DISPATCH_RECORD_COUNT];
static bool dispatch_ready;

bool captive_cappo_dispatch_record(size_t ordinal, CaptiveDosDispatchRecord *out) {
    if (!dispatch_ready || !out || ordinal >= CAPTIVE_DOS_DISPATCH_RECORD_COUNT)
        return false;
    *out = dispatch_records[ordinal];
    return true;
}

bool captive_cappo_descriptors_ready(void) {
    return descriptors_ready;
}

bool captive_cappo_descriptors_load(const uint8_t *module, size_t size) {
    descriptors_ready = false;
    dispatch_ready = false;
    memset(dispatch_records, 0, sizeof(dispatch_records));
    memset(captive_cappo_descriptors, 0, sizeof(captive_cappo_descriptors));
    const size_t bytes = CAPTIVE_CAPPO_DESCRIPTOR_COUNT * CAPPO_DESCRIPTOR_RECORD_SIZE;
    if (!module || CAPPO_DESCRIPTOR_MODULE_OFFSET > size ||
        bytes > size - CAPPO_DESCRIPTOR_MODULE_OFFSET)
        return false;
    const uint8_t *record = module + CAPPO_DESCRIPTOR_MODULE_OFFSET;
    for (size_t i = 0; i < CAPTIVE_CAPPO_DESCRIPTOR_COUNT; ++i) {
        CaptiveDosDescriptor *d = &captive_cappo_descriptors[i];
        d->source_offset = (uint16_t)(record[0] | ((uint16_t)record[1] << 8));
        d->destination_offset = (uint16_t)(record[2] | ((uint16_t)record[3] << 8));
        d->width_bytes = record[4];
        d->height = record[5];
        d->flags = record[6];
        d->source_bank = record[7];
        record += CAPPO_DESCRIPTOR_RECORD_SIZE;
    }
    descriptors_ready = true;
    const size_t order_at = CAPPO_DGROUP_MODULE_OFFSET + CAPTIVE_DOS_DISPATCH_RECORD_OFFSET;
    const size_t order_size = CAPTIVE_DOS_DISPATCH_RECORD_COUNT * CAPTIVE_DOS_DISPATCH_RECORD_SIZE;
    if (order_at <= size && order_size <= size - order_at) {
        dispatch_ready = true;
        for (size_t i = 0; i < CAPTIVE_DOS_DISPATCH_RECORD_COUNT; ++i) {
            const uint8_t *r = module + order_at + i * CAPTIVE_DOS_DISPATCH_RECORD_SIZE;
            CaptiveDosDispatchRecord *d = &dispatch_records[i];
            d->word_at_0 = (uint16_t)(r[0] | ((uint16_t)r[1] << 8));
            d->word_at_2 = (uint16_t)(r[2] | ((uint16_t)r[3] << 8));
            d->byte_at_4 = r[4];
            d->byte_at_5 = r[5];
            d->byte_at_6 = r[6];
            d->window_index = r[7];
            if (r[7] >= 40u || r[7] % 8u >= 5u) dispatch_ready = false;
        }
    }
    return true;
}
