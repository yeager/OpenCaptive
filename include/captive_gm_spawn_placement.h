#ifndef CAPTIVE_GM_SPAWN_PLACEMENT_H
#define CAPTIVE_GM_SPAWN_PLACEMENT_H

#include "captive_cappo_spawn_data.h"
#include "captive_gm_generator.h"
#include "captive_spawn_dispatch.h"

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

/* Run the proximity gate before resolving a group. Position, flags, candidate
 * and lookup byte are read from the validated group and local CAPPO module.
 * The caller supplies live player coordinates and dispatch state and must
 * apply CAPPO's separate 972D selector updates before calling. Other
 * boundaries require their own continuations and leave the ring untouched. */
bool captive_gm_spawn_dispatch_group(
    const uint8_t *module, size_t module_size, const CaptiveGmWork *work,
    const CaptiveGmSpawnGroup *group, uint8_t player_x, uint8_t player_y,
    uint8_t source_high, uint16_t *random_word, uint8_t *dispatch_state,
    CaptiveCappoPlacementSlots *slots, CaptiveCappoSpawnInstanceResult *instances,
    size_t capacity, CaptiveCappoPlacementWrites *writes,
    CaptiveSpawnDispatchResult *dispatch);

#endif
