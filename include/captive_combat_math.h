#ifndef CAPTIVE_COMBAT_MATH_H
#define CAPTIVE_COMBAT_MATH_H

#include <stdint.h>

/* CAPPO 8B93..8BC8, before the derived slot fields are recalculated.
 * The caller supplies the cached word and current byte for the selected slot.
 * Keep the upper two bits of the packed condition for types 11 through 20.
 * The signed branch after SUB is significant for large damage words. */
static inline uint8_t captive_combat_damage_slot(uint8_t packed,
                                                  uint8_t type,
                                                  uint16_t cached,
                                                  uint8_t current,
                                                  uint16_t damage) {
    if (!cached) return packed;
    uint16_t remaining = current > damage ? (uint16_t)(current - damage) : 0u;
    if (remaining & 0x8000u) remaining = 0u;
    if (type > 10u && type <= 20u)
        return (uint8_t)((packed & 0xc0u) | ((remaining >> 2u) & 0x3fu));
    return (uint8_t)remaining;
}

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
