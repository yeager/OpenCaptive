#ifndef CAPTIVE_PROBE_SLOTS_H
#define CAPTIVE_PROBE_SLOTS_H

#include "game_state.h"
#include "captive_carried_items.h"

#define CAPTIVE_PROBE_PRIMARY_SLOTS 10u
#define CAPTIVE_PROBE_TOTAL_SLOTS (CAPTIVE_PROBE_PRIMARY_SLOTS + CAPTIVE_CARRIED_SLOT_COUNT)

static inline uint8_t captive_primary_carried_item(const Droid *droid, unsigned slot) {
    if (!droid || slot >= CAPTIVE_PROBE_PRIMARY_SLOTS) return 0u;
    if (droid->items[slot]) return droid->items[slot];
    return droid->captive_components_valid
        ? captive_carried_record_item(droid->captive_components[slot]) : 0u;
}

/* Slot numbers address the primary inventory followed by the packed bank. */
static inline bool captive_probe_at(const Droid *droid, unsigned slot) {
    if (!droid) return false;
    if (slot < CAPTIVE_PROBE_PRIMARY_SLOTS)
        return captive_primary_carried_item(droid, slot) == ITEM_ID_PLANET_PROBE;
    slot -= CAPTIVE_PROBE_PRIMARY_SLOTS;
    return droid->captive_components_valid && slot < CAPTIVE_CARRIED_SLOT_COUNT &&
           captive_carried_record_item(droid->captive_carried_extra[slot]) == ITEM_ID_PLANET_PROBE;
}

/* Clipboard indices select the corresponding password table entry. */
static inline bool captive_clipboard_at(const Droid *droid, unsigned slot, unsigned *index) {
    if (!droid || !index || slot >= CAPTIVE_PROBE_TOTAL_SLOTS) return false;
    uint8_t item = slot < CAPTIVE_PROBE_PRIMARY_SLOTS ? captive_primary_carried_item(droid, slot) :
        droid->captive_components_valid ?
        captive_carried_record_item(droid->captive_carried_extra[slot - CAPTIVE_PROBE_PRIMARY_SLOTS]) : 0u;
    if (item != ITEM_ID_PROBE_CLIPBOARD_0 && item != ITEM_ID_PROBE_CLIPBOARD_1) return false;
    *index = item == ITEM_ID_PROBE_CLIPBOARD_1 ? 1u : 0u;
    return true;
}

/* Values 2..41 retain the version-24 encoding. */
static inline uint8_t captive_probe_view_encode(unsigned droid, unsigned slot) {
    if (droid >= 4u || slot >= CAPTIVE_PROBE_TOTAL_SLOTS) return 0u;
    if (slot < CAPTIVE_PROBE_PRIMARY_SLOTS) return (uint8_t)(2u + droid * 10u + slot);
    return (uint8_t)(42u + droid * CAPTIVE_CARRIED_SLOT_COUNT + slot - CAPTIVE_PROBE_PRIMARY_SLOTS);
}

static inline bool captive_probe_view_decode(uint8_t view, unsigned *droid, unsigned *slot) {
    if (!droid || !slot || view < 2u || view >= 42u + 4u * CAPTIVE_CARRIED_SLOT_COUNT)
        return false;
    if (view < 42u) {
        *droid = (view - 2u) / 10u;
        *slot = (view - 2u) % 10u;
    } else {
        *droid = (view - 42u) / CAPTIVE_CARRIED_SLOT_COUNT;
        *slot = CAPTIVE_PROBE_PRIMARY_SLOTS + (view - 42u) % CAPTIVE_CARRIED_SLOT_COUNT;
    }
    return true;
}

static inline bool captive_probe_view_valid(const GameState *gs, uint8_t view) {
    unsigned droid, slot;
    return view <= 1u || (captive_probe_view_decode(view, &droid, &slot) &&
                          captive_probe_at(&gs->droids[droid], slot));
}

#endif
