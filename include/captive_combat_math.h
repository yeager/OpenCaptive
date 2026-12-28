#ifndef CAPTIVE_COMBAT_MATH_H
#define CAPTIVE_COMBAT_MATH_H

#include <stdint.h>

/* CAPPO 93F4/93FC multiplies the two encoded bytes and shifts the
 * resulting word three times. The sign is checked before each shift.
 * The final shift can therefore return a word with its sign bit set. */
static inline uint16_t captive_combat_scaled_damage(uint16_t encoded) {
    uint32_t damage = (encoded & 0xffu) * (encoded >> 8u);
    for (unsigned i = 0u; i < 3u; ++i) {
        if (damage > 0x7fffu) return 0xfffdu;
        damage = (damage << 1u) & 0xffffu;
    }
    return (uint16_t)damage;
}

#endif
