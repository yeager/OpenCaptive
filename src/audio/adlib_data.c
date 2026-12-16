#include "adlib_data.h"
#include <stdbool.h>
#include <string.h>

/* Offsets in the authenticated CAP_A.BIN driver. The caller verifies its
 * digest before loading. Sequence pointers remain valid for the process. */
enum {
    DRIVER_SIZE = 5426,
    FREQUENCY_OFFSET = 1328,
    SEQUENCE_OFFSET = 2666,
    SEQUENCE_END = 4994,
    PATCH_OFFSET = 5008
};

uint8_t captive_opl2_patches[CAPTIVE_OPL2_PATCH_COUNT][16];
uint16_t captive_opl2_ftable[128];
CaptiveSfxEntry captive_sfx_table[CAPTIVE_SFX_COUNT];
static uint8_t sequence_storage[SEQUENCE_END - SEQUENCE_OFFSET];
static bool loaded;

bool captive_adlib_data_load(const uint8_t *driver, size_t size) {
    if (loaded) return true;
    if (!driver || size != DRIVER_SIZE) return false;

    const size_t length = SEQUENCE_END - SEQUENCE_OFFSET;
    size_t starts[CAPTIVE_SFX_COUNT], lengths[CAPTIVE_SFX_COUNT];
    size_t start = 0, count = 0;
    for (size_t i = 0; i + 4 <= length; ++i) {
        const uint8_t *p = driver + SEQUENCE_OFFSET + i;
        if (memcmp(p, "pend", 4) != 0) continue;
        if (count >= CAPTIVE_SFX_COUNT || i <= start || p[-1] != 0xff)
            return false;
        starts[count] = start;
        lengths[count++] = i - start;
        start = i + 4;
        i += 3;
    }
    if (count != CAPTIVE_SFX_COUNT || start != length) return false;

    memcpy(sequence_storage, driver + SEQUENCE_OFFSET, length);
    memcpy(captive_opl2_patches, driver + PATCH_OFFSET, sizeof captive_opl2_patches);
    for (size_t i = 0; i < 128; ++i) {
        const uint8_t *p = driver + FREQUENCY_OFFSET + 2 * i;
        captive_opl2_ftable[i] = (uint16_t)(p[0] | (p[1] << 8));
    }
    for (size_t i = 0; i < count; ++i) {
        captive_sfx_table[i].data = sequence_storage + starts[i];
        captive_sfx_table[i].size = lengths[i];
    }
    loaded = true;
    return true;
}
