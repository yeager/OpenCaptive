#ifndef CAPTIVE_CARRIED_ITEMS_H
#define CAPTIVE_CARRIED_ITEMS_H

#include "inventory.h"

/* The UI stores these four items as IDs. Their catalogue records have
 * constant weight and need no mutable condition data in this representation. */
static inline bool captive_carried_item_record(uint8_t id, uint8_t raw[4]) {
    uint8_t kind;
    switch (id) {
        case ITEM_ID_PLANET_PROBE: kind = 91u; break;
        case ITEM_ID_PROBE_CLIPBOARD_0: kind = 92u; break;
        case ITEM_ID_PROBE_CLIPBOARD_1: kind = 93u; break;
        case ITEM_ID_DROID_CHIP: kind = 99u; break;
        default: return false;
    }
    if (!raw) return false;
    raw[0] = 0u; raw[1] = kind; raw[2] = 0u; raw[3] = 0u;
    return true;
}

/* Return zero for records whose additional bytes would be lost in a UI ID. */
static inline uint8_t captive_carried_record_item(const uint8_t raw[4]) {
    if (!raw || raw[0] || raw[2] || raw[3]) return 0u;
    switch (raw[1]) {
        case 91u: return ITEM_ID_PLANET_PROBE;
        case 92u: return ITEM_ID_PROBE_CLIPBOARD_0;
        case 93u: return ITEM_ID_PROBE_CLIPBOARD_1;
        case 99u: return ITEM_ID_DROID_CHIP;
        default: return 0u;
    }
}

/* Catalogue weapon indices 12..34 correspond to the existing weapon IDs
 * 13..35. Keep the packed record intact when using its base weapon. */
static inline uint8_t captive_carried_weapon_id(const uint8_t raw[4]) {
    if (!raw || raw[1] < 31u || raw[1] > 53u) return 0u;
    return (uint8_t)(raw[1] - 18u);
}

static inline bool captive_floor_record_supported(const uint8_t raw[4]) {
    return raw && raw[1] && raw[1] <= 113u;
}

#endif
