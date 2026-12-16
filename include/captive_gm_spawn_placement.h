#ifndef CAPTIVE_GM_SPAWN_PLACEMENT_H
#define CAPTIVE_GM_SPAWN_PLACEMENT_H

#include "captive_cappo_spawn_data.h"
#include "captive_gm_generator.h"

/* Apply one validated GM group to CAPPO's placement ring. The caller supplies
 * the live direction, random word and source high byte. Per-instance results
 * retain selector flags and special paths for the separate event handlers.
 * No ring or random state is changed if validation or resolution fails. */
bool captive_gm_spawn_place_group(
    const uint8_t *module, size_t module_size, const CaptiveGmWork *work,
    const CaptiveGmSpawnGroup *group, uint8_t direction, uint16_t *random_word,
    uint8_t source_high, CaptiveCappoPlacementSlots *slots,
    CaptiveCappoSpawnInstanceResult *instances, size_t capacity,
    CaptiveCappoPlacementWrites *writes);

#endif
