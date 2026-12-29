#ifndef CAPTIVE_DUNGEON_BRIDGE_H
#define CAPTIVE_DUNGEON_BRIDGE_H

#include "game_state.h"
#include "combat.h"
#include "captive_navigation.h"
#include "captive_landing_event.h"

/* Apply verified return-map operations to the active native dungeon. The
 * animation position is separate from the party position. */
bool game_state_captive_return_entry_map(GameState *gs, uint16_t target);
bool game_state_captive_return_path_valid(const GameState *gs, uint16_t position,
    const uint8_t aux_tail[32], const uint16_t directions[12],
    const uint8_t quadrant[16], const uint16_t special[8]);
bool game_state_captive_return_view_open(GameState *gs, uint16_t target, bool *opened);
/* Apply the 985C passage effect, including its placement-ring write. */
bool game_state_captive_return_view_open_with_placement(GameState *gs, uint16_t target,
    const uint8_t *module, size_t module_size, bool *opened);
/* Apply 71A1's redraw at the party position after a landing interaction. */
bool game_state_captive_redraw_party_cell(GameState *gs, const uint8_t *module,
    size_t module_size);
/* 98E8/985C at the party position, using the authenticated placement bytes. */
bool game_state_captive_redraw_passage_at_party(GameState *gs, uint8_t source,
    uint8_t selector);
/* Execute the allocation branch of a CAPPO 6DCF command on the live map.
 * The caller supplies the selected command and latch from the input dispatcher.
 * Other branches are returned for the caller's redraw or input handling. */
bool game_state_captive_passage_command(GameState *gs, uint16_t canvas_x,
    uint8_t command, bool latched, CaptivePassageInputBranch *branch,
    uint8_t *raw_direction);
/* Handle the two mouse stages of CAPPO's passage command strip. */
bool game_state_captive_passage_click(GameState *gs, int canvas_x, int canvas_y);
CaptiveNavigationReturnStep game_state_captive_return_map_step(GameState *gs,
    const uint8_t aux_tail[32], const uint16_t directions[12],
    const uint8_t quadrant[16], const uint16_t special[8], uint16_t *position);

/* Transient workspace. Rebuild after loading or changing levels. */
typedef struct {
    CaptiveGmWork work;
    uint8_t map[MAP_WIDTH * MAP_HEIGHT];
    CaptiveCappoSpawnInstanceResult instances[512];
    uint16_t params[4];
    bool initialized;
} CaptiveDungeonBridge;

/* Resolve the viewport's passage effects together with the live actor state. */
bool game_state_captive_return_view_open_with_effects(GameState *gs,
    const CaptiveDungeonBridge *bridge, uint16_t target, const uint8_t *module,
    size_t module_size, CreatureList *actors, bool *opened);

/* Discard transient workspace after loading a save or replacing a level,
 * including when the new level has the same generator parameters. */
void captive_dungeon_bridge_reset(CaptiveDungeonBridge *bridge);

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

/* Commit one native clock tick only when its scan and step effects complete.
 * A failed compound step effect leaves the game and actors unchanged. */
CaptiveDungeonBridgeResult game_state_captive_runtime_advance_tick(GameState *gs,
    CaptiveDungeonBridge *bridge, const uint8_t *module, size_t module_size,
    uint8_t source_high, CaptiveDungeonRuntimeStep *step, CreatureList *actors);

CaptiveDungeonBridgeResult game_state_captive_runtime_scan(GameState *gs,
    CaptiveDungeonBridge *bridge, const uint8_t *module, size_t module_size,
    uint8_t source_high, CaptiveDungeonRuntimeStep *step);
#endif
