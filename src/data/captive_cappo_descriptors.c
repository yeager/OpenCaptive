#include "captive_cappo_descriptors.h"

#include <string.h>

/* Load-module offset of runtime descriptor 0, after the MZ header is removed. */
#define CAPPO_DESCRIPTOR_MODULE_OFFSET 0x212B0u
#define CAPPO_DESCRIPTOR_RECORD_SIZE 8u

CaptiveDosDescriptor captive_cappo_descriptors[CAPTIVE_CAPPO_DESCRIPTOR_COUNT];
static bool descriptors_ready;

bool captive_cappo_descriptors_ready(void) {
    return descriptors_ready;
}

bool captive_cappo_descriptors_load(const uint8_t *module, size_t size) {
    descriptors_ready = false;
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
    return true;
}
