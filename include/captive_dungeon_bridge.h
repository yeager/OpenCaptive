#ifndef CAPTIVE_DUNGEON_BRIDGE_H
#define CAPTIVE_DUNGEON_BRIDGE_H

#include "game_state.h"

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
CaptiveDungeonBridgeResult game_state_captive_runtime_scan(GameState *gs,
    CaptiveDungeonBridge *bridge, const uint8_t *module, size_t module_size,
    uint8_t source_high, CaptiveDungeonRuntimeStep *step);
#endif
