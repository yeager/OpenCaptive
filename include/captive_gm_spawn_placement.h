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
 * The caller supplies live player coordinates and dispatch state. The mutable
 * work buffer retains 972D selector updates, using its own random word.
 * The random continuation is advanced through 95F7 or 9610, and a direction
 * mismatch is resolved to placement or a completed turn. Other boundaries
 * require their own continuations and leave the ring untouched.
 * On failure the work buffer, random words, state and ring are unchanged. */
bool captive_gm_spawn_dispatch_group(
    const uint8_t *module, size_t module_size, CaptiveGmWork *work,
    CaptiveGmSpawnGroup *group, uint8_t player_x, uint8_t player_y,
    uint8_t source_high, uint16_t *random_word, uint16_t *selector_random,
    uint8_t *dispatch_state,
    CaptiveCappoPlacementSlots *slots, CaptiveCappoSpawnInstanceResult *instances,
    size_t capacity, CaptiveCappoPlacementWrites *writes,
    CaptiveSpawnDispatchResult *dispatch, uint16_t dungeon_mode);
bool captive_gm_spawn_dispatch_group_live(
    const uint8_t *module, size_t module_size, CaptiveGmWork *work,
    CaptiveGmSpawnGroup *group, uint8_t player_x, uint8_t player_y,
    uint8_t source_high, uint16_t *random_word, uint16_t *selector_random,
    uint8_t *dispatch_state, CaptiveCappoPlacementSlots *slots,
    CaptiveCappoSpawnInstanceResult *instances, size_t capacity,
    CaptiveCappoPlacementWrites *writes, CaptiveSpawnDispatchResult *dispatch,
    uint16_t dungeon_mode, const uint8_t *retired);

/* Finish a 95F7 check against the current 64x32 map. The map and record
 * lists must describe the same runtime state. Out-of-map targets are
 * reported as unavailable. Updated flags are retained in the group. */
bool captive_gm_spawn_complete_position(
    const uint8_t *module, size_t module_size, CaptiveGmWork *work,
    CaptiveGmSpawnGroup *group, const uint8_t *map, size_t map_size,
    uint8_t player_x, uint8_t player_y, const CaptiveStepRecords *records,
    const CaptiveSpawnDispatchResult *dispatch, CaptiveSpawnPositionResult *result, uint16_t dungeon_mode);

/* Finish 9610 for an in-bounds group. The caller owns the live map and
 * handles EVENT separately. On MOVED the two map marker bits are updated. */
bool captive_gm_spawn_update_group(
    const uint8_t *module, size_t module_size, CaptiveGmWork *work,
    CaptiveGmSpawnGroup *group, uint8_t *map, size_t map_size,
    uint8_t player_x, uint8_t player_y, const CaptiveStepRecords *records,
    const CaptiveSpawnDispatchResult *dispatch, uint16_t random_word,
    CaptiveSpawnUpdate *update, uint16_t dungeon_mode);

/* Complete the 95F7/9610 fallthrough as a single motion step. A failed
 * check leaves the work and map unchanged. Event actions remain explicit. */
bool captive_gm_spawn_continue_motion(
    const uint8_t *module, size_t module_size, CaptiveGmWork *work,
    CaptiveGmSpawnGroup *group, uint8_t *map, size_t map_size,
    uint8_t player_x, uint8_t player_y, const CaptiveStepRecords *records,
    const CaptiveSpawnDispatchResult *dispatch, uint16_t random_word,
    CaptiveSpawnPositionResult *position, CaptiveSpawnUpdate *update, uint16_t dungeon_mode);
#endif
