#include "captive_dungeon_runtime.h"
#include "captive_dungeon_bridge.h"

#include <assert.h>
#include <stdlib.h>
#include <string.h>

static void test_game_state_bridge(void) {
    GameState *gs = calloc(1u, sizeof(*gs));
    CaptiveDungeonBridge *bridge = calloc(1u, sizeof(*bridge));
    CaptiveGmWork *work = malloc(sizeof(*work));
    uint8_t *module = calloc(0x19000u, 1u);
    assert(gs && bridge && work && module);
    captive_gm_generate(work, 1u, 0u, 0u, 0u);
    CaptiveGmSpawnGroup groups[256];
    size_t count = 0u;
    assert(captive_gm_spawn_groups_decode(work, groups, 256u, &count) && count);
    for (size_t i = 0; i < count; ++i) {
        size_t at = groups[i].record_offset;
        work->b[at + 5u] |= 0x20u;
        work->b[at + 6u] = 1u;
        work->b[at + 7u] = 0u;
        work->b[at + 8u] = 7u;
    }
    gs->game_type = GAME_CAPTIVE;
    gs->num_levels = 1;
    gs->captive_gm_ax = 1u;
    gs->captive_runtime_active = 1u;
    gs->party_x = 20;
    gs->party_y = 10;
    for (int y = 0; y < MAP_HEIGHT; ++y)
        for (int x = 0; x < MAP_WIDTH; ++x) {
            size_t at = (size_t)y * MAP_WIDTH + x;
            gs->levels[0].cells[y][x].captive_code = work->b[CAPTIVE_GM_OUTPUT_MAP + at];
            gs->levels[0].cells[y][x].flags = work->b[CAPTIVE_GM_OUTPUT_MAP + at] & 0x80u;
            gs->levels[0].cells[y][x].captive_aux = work->b[CAPTIVE_GM_SECOND_MAP + at];
        }
    CaptiveCappoPlacementSlots slots;
    memset(&slots, 0xff, sizeof(slots));
    slots.cursor = 0u;
    assert(captive_dungeon_runtime_init(&gs->captive_runtime, work,
        (CaptiveSpawnClock){.random_word = 42u}, &slots, 17u, 0u));
    CaptiveDungeonRuntime original = gs->captive_runtime;
    CaptiveDungeonRuntimeStep step;
    assert(game_state_captive_runtime_scan(gs, bridge, module, 1u, 0u, &step) ==
           CAPTIVE_BRIDGE_INVALID);
    assert(memcmp(&original, &gs->captive_runtime, sizeof(original)) == 0);
    size_t events = 0u;
    for (;;) {
        CaptiveDungeonBridgeResult result = game_state_captive_runtime_scan(
            gs, bridge, module, 0x19000u, 0u, &step);
        if (result == CAPTIVE_BRIDGE_DONE) break;
        assert(result == CAPTIVE_BRIDGE_EVENT);
        assert(step.group.record_offset == groups[events++].record_offset);
        assert(captive_dungeon_runtime_acknowledge(&gs->captive_runtime));
    }
    assert(events == count && !gs->captive_runtime.schedule.scanning);
    free(module); free(work); free(bridge); free(gs);
}

int main(void) {
    test_game_state_bridge();
    CaptiveGmWork *work = malloc(sizeof(*work));
    uint8_t *module = calloc(0x19000u, 1u);
    assert(work && module);
    captive_gm_generate(work, 1u, 0u, 0u, 0u);
    CaptiveGmSpawnGroup groups[256];
    size_t count = 0u;
    assert(captive_gm_spawn_groups_decode(work, groups, 256u, &count) && count);
    /* Force the special continuation without fabricating game data. */
    for (size_t i = 0; i < count; ++i) {
        size_t at = groups[i].record_offset;
        work->b[at + 5u] |= 0x20u;
        work->b[at + 6u] = 1u;
        work->b[at + 7u] = 0u;
        work->b[at + 8u] = 7u;
    }
    CaptiveCappoPlacementSlots slots;
    memset(&slots, 0xff, sizeof(slots));
    slots.cursor = 0u;
    CaptiveDungeonRuntime runtime;
    CaptiveSpawnClock clock = {.random_word = 42u, .mode_word = 1u};
    assert(captive_dungeon_runtime_init(&runtime, work, clock, &slots, 17u, 0u));
    CaptiveStepRecords records;
    captive_step_records_init(&records);
    CaptiveCappoSpawnInstanceResult instances[512];
    CaptiveDungeonRuntimeStep step;
    assert(captive_dungeon_runtime_begin(&runtime));
    size_t events = 0u;
    for (;;) {
        CaptiveDungeonRuntimeResult result = captive_dungeon_runtime_next(&runtime,
            module, 0x19000u, work, work->b + CAPTIVE_GM_OUTPUT_MAP, 2048u,
            20u, 10u, 0u, &records, instances, 512u, &step);
        if (result == CAPTIVE_RUNTIME_DONE) break;
        assert(result == CAPTIVE_RUNTIME_EVENT);
        uint8_t snapshot[CAPTIVE_DUNGEON_RECORD_CAPACITY + 300u];
        assert(!captive_dungeon_runtime_encode(&runtime, snapshot, sizeof(snapshot)));
        assert(step.dispatch.boundary == CAPTIVE_SPAWN_SPECIAL);
        assert(step.group.record_offset == groups[events].record_offset);
        assert(captive_dungeon_runtime_next(&runtime, module, 0x19000u, work,
            work->b + CAPTIVE_GM_OUTPUT_MAP, 2048u, 20u, 10u, 0u,
            &records, instances, 512u, &step) == CAPTIVE_RUNTIME_INVALID);
        assert(captive_dungeon_runtime_acknowledge(&runtime));
        assert(!captive_dungeon_runtime_acknowledge(&runtime));
        if (events == 0u) {
            size_t bytes = captive_dungeon_runtime_encode(&runtime, snapshot, sizeof(snapshot));
            assert(bytes);
            CaptiveDungeonRuntime restored;
            assert(captive_dungeon_runtime_decode(&restored, snapshot, bytes, work));
            assert(restored.schedule.cursor == runtime.schedule.cursor &&
                   restored.schedule.scanning && restored.selector_random == 17u);
            snapshot[4] = 1u;
            assert(!captive_dungeon_runtime_decode(&restored, snapshot, bytes, work));
            snapshot[4] = 0u;
            assert(!captive_dungeon_runtime_decode(&restored, snapshot, bytes - 1u, work));
            runtime = restored;
        }

        ++events;
    }
    assert(events == count);
    assert(captive_dungeon_runtime_begin(&runtime));
    assert(captive_dungeon_runtime_next(&runtime, module, 0x19000u, work,
        work->b + CAPTIVE_GM_OUTPUT_MAP, 2048u, 20u, 10u, 0u,
        &records, instances, 512u, &step) == CAPTIVE_RUNTIME_DONE);
    free(module);
    free(work);
    return 0;
}
