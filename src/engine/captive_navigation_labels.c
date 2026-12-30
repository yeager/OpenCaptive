#include "captive_navigation.h"

#include <stddef.h>
#include <string.h>

static int32_t cursor_axis_world(uint16_t cursor, uint16_t center, uint16_t scale) {
    uint16_t raw = (uint16_t)((uint32_t)(uint16_t)(cursor - center) << scale);
    int32_t value = raw < 0x8000u ? (int32_t)raw : (int32_t)raw - 0x10000;
    if (value < -0x2800) value = -0x2800;
    if (value > 0x2800) value = 0x2800;
    return value;
}

uint16_t captive_navigation_cursor_normalize(uint16_t cursor, uint16_t center,
                                             uint16_t scale) {
    if (scale > 8u) return cursor;
    int32_t value = cursor_axis_world(cursor, center, scale);
    /* D516 uses SAR, which rounds negative values toward minus infinity. */
    int32_t divisor = (int32_t)1 << scale;
    int32_t relative = value >= 0 ? value / divisor : -((-value + divisor - 1) / divisor);
    return (uint16_t)(center + relative);
}

bool captive_navigation_view_valid(uint16_t scale, uint16_t x, uint16_t y) {
    return scale <= 8u &&
        captive_navigation_cursor_normalize(x, CAPPO_NAVIGATION_CURSOR_X, scale) == x &&
        captive_navigation_cursor_normalize(y, CAPPO_NAVIGATION_CURSOR_Y, scale) == y;
}

static void cursor_axis_label(uint16_t cursor, uint16_t center, uint16_t scale,
                              char positive, char negative, char output[4]) {
    /* D1DD displays the magnitude in units of 64. */
    int32_t value = cursor_axis_world(cursor, center, scale);
    output[3] = value < 0 ? negative : positive;
    unsigned units = (unsigned)(value < 0 ? -value : value) >> 6u;
    output[0] = (char)('0' + units / 100u);
    output[1] = (char)('0' + units / 10u % 10u);
    output[2] = (char)('0' + units % 10u);
}

bool captive_navigation_cursor_label(uint16_t x, uint16_t y, uint16_t scale,
                                      char output[10]) {
    if (!output || scale > 8u) return false;
    cursor_axis_label(x, 0x48u, scale, 'W', 'E', output);
    output[4] = '-';
    cursor_axis_label(y, 0x38u, scale, 'N', 'S', output + 5);
    output[9] = '\0';
    return true;
}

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

