#ifndef CAPTIVE_DUNGEON_BRIDGE_H
#define CAPTIVE_DUNGEON_BRIDGE_H

#include "game_state.h"
#include "combat.h"

/* Transient workspace. Rebuild after loading or changing levels. */
typedef struct {
    CaptiveGmWork work;
    uint8_t map[MAP_WIDTH * MAP_HEIGHT];
    CaptiveCappoSpawnInstanceResult instances[512];
    uint16_t params[4];
    bool initialized;
} CaptiveDungeonBridge;

typedef enum {
    CAPTIVE_BRIDGE_INVALID = -1,
    CAPTIVE_BRIDGE_DONE,
    CAPTIVE_BRIDGE_EVENT
} CaptiveDungeonBridgeResult;

/* Advance one scan, or resume a scan after an acknowledged event. The
 * caller handles EVENT using step and bridge->instances before resuming.
 * On INVALID the game state is unchanged. */
/* Synchronize a represented actor with a verified group move. An absent
 * actor is allowed because not every group has a legacy presentation. */
bool captive_dungeon_sync_actor_motion(CreatureList *actors, uint16_t from,
                                       uint16_t to, uint16_t group_offset, uint8_t species);
bool captive_dungeon_sync_group_motion(CreatureList *actors,
    const CaptiveDungeonSchedule *schedule, uint16_t from, uint16_t to, uint16_t offset);

/* As above, with transactional updates to represented actors. */
CaptiveDungeonBridgeResult game_state_captive_runtime_scan_with_actors(GameState *gs,
    CaptiveDungeonBridge *bridge, const uint8_t *module, size_t module_size,
    uint8_t source_high, CaptiveDungeonRuntimeStep *step, CreatureList *actors);

/* Live UI variant. An unsupported event rolls back the entire scan, leaving
 * the last safe state available for saving. The event is returned in step. */
CaptiveDungeonBridgeResult game_state_captive_runtime_scan_recoverable(GameState *gs,
    CaptiveDungeonBridge *bridge, const uint8_t *module, size_t module_size,
    uint8_t source_high, CaptiveDungeonRuntimeStep *step, CreatureList *actors);

/* Commit one native clock tick only when its scan completes. */
CaptiveDungeonBridgeResult game_state_captive_runtime_advance_tick(GameState *gs,
    CaptiveDungeonBridge *bridge, const uint8_t *module, size_t module_size,
    uint8_t source_high, CaptiveDungeonRuntimeStep *step, CreatureList *actors);

CaptiveDungeonBridgeResult game_state_captive_runtime_scan(GameState *gs,
    CaptiveDungeonBridge *bridge, const uint8_t *module, size_t module_size,
    uint8_t source_high, CaptiveDungeonRuntimeStep *step);
#endif
