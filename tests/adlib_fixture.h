#ifndef TEST_ADLIB_FIXTURE_H
#define TEST_ADLIB_FIXTURE_H
#include "adlib_data.h"
#include <assert.h>
#include <string.h>

/* Synthetic driver layout. Contains no game data. */
static void make_test_adlib_driver(uint8_t driver[5426]) {
    memset(driver, 0, 5426);
    for (int i = 0; i < 128; ++i) {
        unsigned f = 0x300u + (unsigned)i;
        driver[1328 + 2*i] = (uint8_t)f;
        driver[1329 + 2*i] = (uint8_t)(f >> 8);
    }
    for (int i = 0; i < CAPTIVE_OPL2_PATCH_COUNT; ++i) {
        uint8_t *p = driver + 5008 + 16*i;
        p[2] = p[3] = 0x21;
        p[4] = 0x20;
        p[6] = p[7] = 0xf0;
        p[8] = p[9] = 0x77;
    }
    size_t pos = 2666;
    for (int i = 0; i < CAPTIVE_SFX_COUNT; ++i) {
        const uint8_t note[] = {0x84, 0, 0x80, 40, 8};
        memcpy(driver + pos, note, sizeof note);
        pos += sizeof note;
        if (i == 0) {
            for (int j = 0; j < 919; ++j) {
                driver[pos++] = 0x81;
                driver[pos++] = 0;
            }
        }
        driver[pos++] = 0xff;
        memcpy(driver + pos, "pend", 4);
        pos += 4;
    }
    assert(pos == 4994);
}

static void load_test_adlib_driver(void) {
    uint8_t driver[5426];
    make_test_adlib_driver(driver);
    assert(captive_adlib_data_load(driver, sizeof driver));
}
#endif
