#include "captive_navigation.h"

#include <stddef.h>
#include <string.h>

bool captive_navigation_label_generate(const CaptiveNavigationLabelTables *tables,
                                       uint16_t seed, uint16_t label_code,
                                       char output[16]) {
    if (!tables || !output) return false;
    char result[16] = {0};
    if ((uint8_t)label_code == 0x96u) {
        size_t length = 0u;
        while (length < sizeof(tables->fixed) && tables->fixed[length]) {
            result[length] = tables->fixed[length];
            ++length;
        }
        if (length == sizeof(tables->fixed)) return false;
    } else {
        /* D6A8..D6CA retains the low word after each multiplication.
         * D6F6 rotates the resulting word by one nibble per table. */
        uint16_t value = (uint16_t)((uint32_t)seed * 0x96u + 0x95u);
        value = (uint16_t)(value - label_code);
        value = (uint16_t)((uint32_t)value * 0x5E5u + 0x29u);
        value = (uint16_t)((value << 8u) | (value >> 8u));
        value = (uint16_t)((uint32_t)value * 0x5E5u + 0x29u);
        value = (uint16_t)((uint32_t)value * 0x5E5u + 0x29u);
        size_t length = 0u;
        for (size_t i = 0; i < 4u; ++i) {
            size_t index = (size_t)(value & 0xFu) * 2u;
            result[length++] = (char)tables->syllables[i][index];
            if (tables->syllables[i][index + 1u])
                result[length++] = (char)tables->syllables[i][index + 1u];
            value = (uint16_t)((value >> 4u) | (value << 12u));
        }
    }
    memcpy(output, result, sizeof(result));
    return true;
}

