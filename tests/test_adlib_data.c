#include "adlib_fixture.h"
#include <stdio.h>

int main(void) {
    uint8_t driver[5426];
    make_test_adlib_driver(driver);
    assert(!captive_adlib_data_load(NULL, 0));
    assert(!captive_adlib_data_load(driver, sizeof driver - 1));
    driver[2666] = 0;
    driver[4993] = 0;
    assert(!captive_adlib_data_load(driver, sizeof driver));
    make_test_adlib_driver(driver);
    assert(captive_adlib_data_load(driver, sizeof driver));
    for (int i = 0; i < CAPTIVE_SFX_COUNT; ++i) {
        const CaptiveSfxEntry *entry = &captive_sfx_table[i];
        assert(entry->data && entry->size);
        assert(entry->data[entry->size - 1] == 0xff);
    }
    assert(captive_opl2_patches[0][2] == 0x21);
    assert(captive_opl2_ftable[127] == 0x37f);
    puts("AdLib driver layout tests passed.");
    return 0;
}
