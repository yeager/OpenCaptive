#ifndef ADLIB_DATA_H
#define ADLIB_DATA_H

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

/* Tables are decoded from the locally authenticated AdLib driver. */
#define CAPTIVE_OPL2_PATCH_COUNT 26
#define CAPTIVE_SFX_COUNT 49

extern uint8_t captive_opl2_patches[CAPTIVE_OPL2_PATCH_COUNT][16];

typedef struct {
    const uint8_t *data;
    size_t size;
} CaptiveSfxEntry;

extern CaptiveSfxEntry captive_sfx_table[CAPTIVE_SFX_COUNT];

extern uint16_t captive_opl2_ftable[128];

bool captive_adlib_data_load(const uint8_t *driver, size_t size);

#endif
