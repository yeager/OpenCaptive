#include "captive_dungeon_bridge.h"

#include <string.h>

CaptiveDungeonBridgeResult game_state_captive_runtime_scan(GameState *gs,
    CaptiveDungeonBridge *bridge, const uint8_t *module, size_t module_size,
    uint8_t source_high, CaptiveDungeonRuntimeStep *step) {
    if (!gs || !bridge || !module || !step || gs->game_type != GAME_CAPTIVE ||
        gs->captive_runtime_active != 1u || gs->num_levels != 1 ||
        gs->current_level != 0 || gs->party_x < 0 || gs->party_x >= MAP_WIDTH ||
        gs->party_y < 0 || gs->party_y >= MAP_HEIGHT ||
        gs->captive_runtime.event_pending) return CAPTIVE_BRIDGE_INVALID;
    uint16_t params[] = {gs->captive_gm_ax, gs->captive_gm_bx,
                         gs->captive_gm_cx, gs->captive_gm_dx};
    if (!bridge->initialized || memcmp(params, bridge->params, sizeof(params))) {
        captive_gm_generate(&bridge->work, params[0], params[1], params[2], params[3]);
        memcpy(bridge->params, params, sizeof(params));
        bridge->initialized = true;
    }
    for (int y = 0; y < MAP_HEIGHT; ++y) {
        for (int x = 0; x < MAP_WIDTH; ++x) {
            const MapCell *cell = &gs->levels[0].cells[y][x];
            size_t at = (size_t)y * MAP_WIDTH + x;
            bridge->map[at] = (uint8_t)((cell->captive_code & 0x7Fu) | (cell->flags & 0x80u));
            bridge->work.b[CAPTIVE_GM_SECOND_MAP + at] = cell->captive_aux;
        }
    }
    CaptiveDungeonRuntime original = gs->captive_runtime;
    if (!gs->captive_runtime.schedule.scanning &&
        !captive_dungeon_runtime_begin(&gs->captive_runtime)) return CAPTIVE_BRIDGE_INVALID;
    CaptiveDungeonBridgeResult result;
    for (;;) {
        CaptiveDungeonRuntimeResult next = captive_dungeon_runtime_next(
            &gs->captive_runtime, module, module_size, &bridge->work, bridge->map,
            sizeof(bridge->map), (uint8_t)gs->party_x, (uint8_t)gs->party_y,
            source_high, &gs->captive_step_records, bridge->instances,
            sizeof(bridge->instances) / sizeof(bridge->instances[0]), step, gs->captive_gm_cx == 2u ? 1u : gs->captive_gm_cx == 6u ? 2u : 3u);
        if (next == CAPTIVE_RUNTIME_INVALID) {
            gs->captive_runtime = original;
            return CAPTIVE_BRIDGE_INVALID;
        }
        if (next == CAPTIVE_RUNTIME_DONE) { result = CAPTIVE_BRIDGE_DONE; break; }
        if (next == CAPTIVE_RUNTIME_EVENT) { result = CAPTIVE_BRIDGE_EVENT; break; }
    }
    for (int y = 0; y < MAP_HEIGHT; ++y)
        for (int x = 0; x < MAP_WIDTH; ++x) {
            MapCell *cell = &gs->levels[0].cells[y][x];
            cell->flags = (uint8_t)((cell->flags & 0x7Fu) |
                (bridge->map[(size_t)y * MAP_WIDTH + x] & 0x80u));
        }
    return result;
}
