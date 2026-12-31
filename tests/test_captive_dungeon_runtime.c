#include "captive_dungeon_runtime.h"
#include "captive_dungeon_bridge.h"
#include "captive_dos_map_load.h"
#include "captive_cappo_spawn_data.h"
#include "captive_iris.h"
#include "captive_actor.h"

#include <assert.h>
#include <stdlib.h>
#include <string.h>

static void test_reset_continuation(void) {
    captive_dungeon_runtime_reset_continuation(NULL);
    for (unsigned gate = 0u; gate < 2u; ++gate) {
        for (unsigned context = 0u; context < 2u; ++context) {
            CaptiveDungeonRuntime runtime = {0};
            runtime.placement_gate = gate != 0u;
            runtime.navigation_dirty = 0xffu;
            runtime.special_counter = 41u;
            runtime.route_aux = (uint16_t)context;
            runtime.return_result = 23u;
            captive_dungeon_runtime_reset_continuation(&runtime);
            assert(runtime.navigation_dirty == (gate ? 0u : 0xffu));
            assert(runtime.special_counter == (gate ? 0u : 41u));
            assert(runtime.route_aux == (gate && !context ? UINT16_MAX : context));
            assert(runtime.return_result == 23u);
        }
    }
}

static void test_legacy_instance_resolution(void) {
    CaptiveDungeonSchedule schedule = {0};
    schedule.valid = true;
    schedule.size = 44u;
    schedule.records[0] = 5u;
    schedule.records[1] = 6u;
    schedule.records[2] = 24u;
    schedule.records[24] = 5u;
    schedule.records[25] = 6u;
    schedule.records[26] = 16u;
    schedule.records[40] = 0x82u;
    schedule.records[41] = 0x88u;
    schedule.records[42] = 0x81u;
    schedule.records[43] = 0x88u;
    schedule.initial_selectors[0] = 1u;
    schedule.initial_selectors[1] = 2u;
    schedule.initial_selectors[3] = 3u;
    uint16_t offset = 0u, instance = 0u;
    assert(captive_dungeon_schedule_find_unique_instance(&schedule, 5u, 6u, 2u,
        &offset, &instance));
    assert(offset == CAPTIVE_DUNGEON_RECORD_START && instance == 1u);
    schedule.initial_selectors[3] = 2u;
    assert(!captive_dungeon_schedule_find_unique_instance(&schedule, 5u, 6u, 2u,
        &offset, &instance));
    schedule.initial_selectors[3] = 3u;
    schedule.initial_selectors[0] = 2u;
    assert(!captive_dungeon_schedule_find_unique_instance(&schedule, 5u, 6u, 2u,
        &offset, &instance));
    assert(!captive_dungeon_schedule_find_unique_instance(&schedule, 4u, 6u, 2u,
        &offset, &instance));
    schedule.records[2] = 8u;
    assert(!captive_dungeon_schedule_find_unique_instance(&schedule, 5u, 6u, 2u,
        &offset, &instance));
}

static void test_party_selection(void) {
    size_t size = 0x19000u, data = 0x0E3Fu * 16u;
    uint8_t *module = calloc(size, 1u);
    assert(module);
    const uint8_t row[] = {8u, 2u, 6u, 0u};
    memcpy(module + data + 0x5E28u + 4u, row, sizeof(row));
    module[data + 0x9C90u + 6u] = 0x00u;
    module[data + 0x9C90u + 7u] = 0x60u;
    module[data + 0x6000u] = 1u;
    module[data + 0x6001u] = 8u;
    module[data + 0x6002u] = 0u;
    const uint8_t order[] = {2u, 0u, 3u, 1u};
    uint8_t slots[4], mask;
    assert(captive_cappo_party_selection(module, size, 1u, order, 3u, 8u, slots, &mask));
    const uint8_t expected[] = {2u, 0u, 8u, 6u};
    assert(memcmp(slots, expected, sizeof(slots)) == 0 && mask == 6u);
    const uint8_t swapped[] = {0u, 2u, 3u, 1u};
    assert(captive_cappo_party_selection(module, size, 1u, order, 3u, 2u, slots, &mask));
    assert(mask == 4u);
    assert(captive_cappo_party_selection(module, size, 1u, swapped, 3u, 2u, slots, &mask));
    assert(mask == 1u);
    assert(captive_cappo_party_selection(module, size, 1u, order, 3u, 6u, slots, &mask));
    assert(mask == 0u);
    assert(captive_cappo_party_selection(module, size, 1u, swapped, 3u, 6u, slots, &mask));
    assert(mask == 1u);
    assert(captive_cappo_party_selection(module, size, 1u, order, 3u, 8u, slots, &mask));
    const uint8_t duplicate[] = {0u, 1u, 1u, 3u};
    assert(!captive_cappo_party_selection(module, size, 1u, duplicate, 3u, 0u, slots, &mask));
    assert(memcmp(slots, expected, sizeof(slots)) == 0 && mask == 6u);
    assert(!captive_cappo_party_selection(module, 10u, 1u, order, 3u, 0u, slots, &mask));
    module[data + 0x9c5fu] = 3u;
    CaptivePlacementParty party = {0x0312u, 1u, {2u, 0u, 3u, 1u}, 6u};
    assert(captive_cappo_special_party_unmatched(module, size, &party, 0x0312u));
    party.inactive_mask = 0u;
    assert(!captive_cappo_special_party_unmatched(module, size, &party, 0x0312u));
    party.inactive_mask = 15u;
    assert(!captive_cappo_special_party_unmatched(module, size, &party, 0x0313u));
    free(module);
}

static void test_actor_motion_sync(void) {
    CreatureList actors = {0};
    actors.num_creatures = 3;
    actors.creatures[0] = (Creature){.type = CREATURE_ALIEN1, .x = 4, .y = 3,
                                     .level = 0, .active = true, .captive_group_offset = 100u};
    actors.creatures[1] = (Creature){.type = CREATURE_ALIEN2, .x = 5, .y = 3,
                                     .level = 0, .active = true};
    actors.creatures[2] = (Creature){.type = CREATURE_ALIEN1, .x = 4, .y = 3,
                                     .level = 1, .active = true};
    const uint16_t from = 0x0304u, occupied = 0x0305u, to = 0x0404u;
    assert(!captive_dungeon_sync_actor_motion(&actors, from, occupied, 100u, CREATURE_ALIEN1));
    assert(actors.creatures[0].x == 4 && actors.creatures[0].y == 3);
    assert(captive_dungeon_sync_actor_motion(&actors, from, to, 100u, CREATURE_ALIEN1));
    assert(actors.creatures[0].x == 4 && actors.creatures[0].y == 4);
    assert(actors.creatures[2].x == 4 && actors.creatures[2].y == 3);
    assert(!captive_dungeon_sync_actor_motion(&actors, from, to, 100u, CREATURE_ALIEN1));
    assert(captive_dungeon_sync_actor_motion(&actors, from, to, 200u, CREATURE_ALIEN1));
    assert(!captive_dungeon_sync_actor_motion(&actors, 0xffffu, to, 100u, CREATURE_ALIEN1));
    actors.creatures[0].y = 3;
    actors.creatures[2].level = 0;
    actors.creatures[2].captive_group_offset = 100u;
    assert(!captive_dungeon_sync_actor_motion(&actors, from, to, 100u, CREATURE_ALIEN1));
}

static void test_placement_group_death(void) {
    const size_t data = 0xe3fu * 16u;
    uint8_t *module = calloc(0x20000u, 1u);
    assert(module);
    module[data + 0x9c79u] = 4u;
    module[data + 0x9c98u] = 0u;
    module[data + 0x9c99u] = 0xa0u;
    module[data + 0xa001u] = 1u;
    module[data + 0xa163u] = 0x71u;
    CaptiveDungeonSchedule schedule = {.valid = true, .size = 36u};
    memcpy(schedule.records, (uint8_t[]){20,12,32,0,0,2,0,0,
        6,1,1,0,0,5,0,0, 6,2,0xf4,1,0,5,0,0, 6,2,0xf4,1,0,5,0,0,
        0x82,0x88,0x81,0x88}, 36u);
    for (unsigned i = 0u; i < 4u; ++i) schedule.origin_blocks[i] = (uint16_t)i;
    for (unsigned i = 0u; i < 3u; ++i) {
        schedule.initial_selectors[i] = 0x81u;
        schedule.initial_health[i] = i ? 500u : 1u;
    }
    CaptiveCappoPlacementSlots slots;
    assert(captive_cappo_placement_reset(&slots, 0u));
    memcpy(slots.slots, (uint8_t[]){20,12,0x30,0,0,0,1,0}, 8u);
    uint8_t map[2048] = {0}, dispatch = 0u;
    map[12u*64u+20u] = 0x22u;
    CaptivePassageRecord bank[4];
    captive_landing_passages_reset(bank);
    CaptiveGroupFeedback feedback = {0};
    CaptiveDeathRewards rewards = {.party = {{10,0,2}, {20,2,4}, {30,0,1}, {40,2,1}}};
    uint16_t selector = 0u, effect = 50508u;
    CaptivePlacementParty party = {0x0101u, 0u, {0,1,2,3}, 15u};
    CaptivePlacementPassages passages = {bank, 0u, 255u, schedule.records, schedule.size,
        &dispatch, &selector, &effect, &feedback, &schedule, &rewards, NULL,
        captive_dungeon_schedule_remove_instance};
    {
        CaptiveDungeonSchedule ss = schedule;
        CaptiveCappoPlacementSlots ring = slots;
        CaptiveDeathRewards rr = rewards;
        CaptiveGroupFeedback ff = feedback;
        uint8_t mm[2048] = {0}, dd = 0u;
        uint16_t sr = selector, er = effect;
        bool special = false;
        CaptivePlacementPassages pp = {bank, 0u, 255u, ss.records, ss.size,
            &dd, &sr, &er, &ff, &ss, &rr, &ring, captive_dungeon_schedule_remove_instance};
        pp.redraw_map = mm;
        pp.special_selector_mode = &special;
        module[data + 0x9c5fu] = 4u;
        assert(captive_cappo_special_group(module, 0x20000u, &pp, 0x0c14u) == 1);
        assert(special && dd == 0x80u);
        module[data + 0x9c5fu] = 0u;
    }
    assert(captive_cappo_placement_expire_pass_with_passages(&slots, 0u, NULL, module,
        0x20000u, map, sizeof(map), 3u, NULL, NULL, NULL, &party, &passages));
    assert(schedule.size == 28u && schedule.compacted && schedule.death_count == 1u);
    assert(schedule.records[2] == 24u && schedule.origin_blocks[1] == 2u);
    assert(rewards.kills == 1u && rewards.party[0].xp == 202u &&
           rewards.party[1].xp == 20u && rewards.party[2].xp == 126u);
    assert(feedback.count == 1u && dispatch == 0x80u);
    /* A final-member death opens the passage before removing the header. */
    schedule = (CaptiveDungeonSchedule){.valid = true, .size = 20u};
    memcpy(schedule.records, (uint8_t[]){20,12,16,0,0,2,0,0,
        6,1,1,0,0,5,0,0, 0x82,0x88,0x81,0x88}, 20u);
    schedule.origin_blocks[1] = 1u;
    schedule.initial_selectors[0] = 0x81u;
    schedule.initial_health[0] = 1u;
    assert(captive_cappo_placement_reset(&slots, 0u));
    memcpy(slots.slots, (uint8_t[]){20,12,0x30,0,0,0,1,0}, 8u);
    map[12u*64u+20u] = 0x22u;
    passages.groups_size = schedule.size;
    selector = 0u; effect = 50508u; dispatch = 0u;
    feedback = (CaptiveGroupFeedback){0};
    rewards = (CaptiveDeathRewards){0};
    CaptiveCappoPlacementSlots original_slots = slots;
    CaptiveDungeonSchedule original_schedule = schedule;
    module[data + 0x9306u] = 1u;
    assert(!captive_cappo_placement_expire_pass_with_passages(&slots, 0u, NULL, module,
        0x20000u, map, sizeof(map), 3u, NULL, NULL, NULL, &party, &passages));
    assert(!memcmp(&slots, &original_slots, sizeof(slots)) &&
           !memcmp(&schedule, &original_schedule, sizeof(schedule)) &&
           map[12u*64u+20u] == 0x22u && !rewards.kills);
    module[data + 0x9306u] = 0u;
    assert(captive_cappo_placement_expire_pass_with_passages(&slots, 0u, NULL, module,
        0x20000u, map, sizeof(map), 3u, NULL, NULL, NULL, &party, &passages));
    assert(schedule.size == 4u && schedule.death_count == 1u && rewards.kills == 1u &&
           map[12u*64u+20u] == 0x20u);
    /* A neighbouring 1Bh cell uses the step-record bank during redraw. */
    schedule = original_schedule;
    schedule.records[0] = 19u;
    slots = original_slots;
    map[12u*64u+20u] = 0x22u;
    map[12u*64u+19u] = 0x9bu;
    module[data + 0x9c7cu] = 0xffu;
    module[data + 0x9c84u] = 5u;
    module[data + 0x9c9bu] = 0xa0u;
    passages.groups_size = schedule.size;
    party.position = 0x0113u; party.inactive_mask = 15u;
    selector = 0u; effect = 50508u; dispatch = 0u;
    feedback = (CaptiveGroupFeedback){0}; rewards = (CaptiveDeathRewards){0};
    assert(!captive_cappo_placement_expire_pass_with_passages(&slots, 0u, NULL, module,
        0x20000u, map, sizeof(map), 3u, NULL, NULL, NULL, &party, &passages));
    assert(!memcmp(&slots, &original_slots, sizeof(slots)) && map[12u*64u+19u] == 0x9bu);
    CaptiveStepRecords steps;
    captive_step_records_init(&steps);
    steps.code_1b[2] = (CaptiveStepRecord){0x0c13u, 1u, 0x10u};
    CaptiveStepRecords original_steps = steps;
    assert(captive_cappo_placement_expire_pass_with_passages(&slots, 0u, NULL, module,
        0x20000u, map, sizeof(map), 3u, &steps, NULL, NULL, &party, &passages));
    assert(schedule.size == 4u && rewards.kills == 1u && map[12u*64u+19u] == 0x1bu &&
           !memcmp(&steps, &original_steps, sizeof(steps)));
    free(module);
}

static void test_compacted_actor_bindings(void) {
    CaptiveGmWork *work = malloc(sizeof(*work));
    assert(work);
    captive_gm_generate(work, 1u, 0u, 0u, 0u);
    CaptiveDungeonSchedule schedule, restored;
    assert(captive_dungeon_schedule_init(&schedule, work, (CaptiveSpawnClock){0}));
    CaptiveGmSpawnGroup groups[256];
    size_t count = 0u, chosen = 0u;
    assert(captive_gm_spawn_groups_decode(work, groups, 256u, &count));
    while (chosen + 1u < count && groups[chosen].instance_count < 2u) ++chosen;
    assert(chosen + 1u < count);
    uint16_t offset = groups[chosen].record_offset;
    uint16_t next = groups[chosen + 1u].record_offset;
    uint16_t pos = groups[chosen].packed_position;
    uint8_t species, next_species;
    assert(captive_dungeon_schedule_instance_species(&schedule, offset, 0u, &species));
    assert(captive_dungeon_schedule_instance_species(&schedule, next, 0u, &next_species));
    {
        CaptiveDungeonSchedule zero = schedule, decoded;
        uint16_t hp;
        uint8_t zero_species;
        size_t z = 0u;
        while (z < count &&
            (!captive_dungeon_schedule_instance_stats(&zero, groups[z].record_offset, 0u,
                &zero_species, &hp) || !zero_species || zero_species > CREATURE_TYPE_COUNT ||
                !hp || hp > INT16_MAX)) ++z;
        assert(z < count);
        uint16_t zo = groups[z].record_offset, zp = groups[z].packed_position;
        assert(captive_dungeon_schedule_update_health(&zero, zo, 0u, zp, 0u));
        uint8_t retired[511];
        assert(captive_dungeon_schedule_retired_instances(&zero, zo, retired, sizeof(retired)));
        assert(!retired[0]);
        uint8_t snapshot[CAPTIVE_DUNGEON_RUNTIME_MAX_BYTES];
        size_t length = captive_dungeon_schedule_encode(&zero, snapshot, sizeof(snapshot));
        assert(length && snapshot[0] == 4u);
        assert(captive_dungeon_schedule_decode(&decoded, snapshot, length, work));
        assert(captive_dungeon_schedule_retired_instances(&decoded, zo, retired, sizeof(retired)));
        assert(!retired[0]);
        CreatureList materialized = {0};
        assert(combat_materialize_captive_group(&materialized, &decoded, zo));
        assert(materialized.num_creatures && materialized.creatures[0].active &&
               materialized.creatures[0].hp == 0 && materialized.creatures[0].hp_max > 0);
        CaptiveGroupRemoval removal;
        assert(captive_dungeon_schedule_remove_instance(&decoded, zo, 0u, zp, &removal));
        assert(captive_dungeon_schedule_retire_instance(&zero, zo, 0u, zp));
        assert(captive_dungeon_schedule_retired_instances(&zero, zo, retired, sizeof(retired)));
        assert(retired[0]);
    }
    CreatureList actors = {0};
    actors.num_creatures = 3;
    actors.creatures[0] = (Creature){.active = true, .type = (CreatureType)species,
        .captive_group_offset = offset};
    actors.creatures[1] = (Creature){.active = true, .captive_group_offset = offset,
        .captive_group_instance = 1u};
    assert(captive_dungeon_schedule_instance_species(&schedule, offset, 1u, &species));
    actors.creatures[1].type = (CreatureType)species;
    actors.creatures[2] = (Creature){.active = true, .type = (CreatureType)next_species,
        .captive_group_offset = next};
    CaptiveDungeonSchedule before = schedule;
    CreatureList rebound = actors;
    assert(!combat_remove_captive_instance(&actors, &schedule, offset, 0u, pos ^ 1u));
    assert(combat_remove_captive_instance(&actors, &schedule, offset, 0u, pos));
    assert(!actors.creatures[0].active && !actors.creatures[0].captive_group_offset);
    assert(actors.creatures[1].captive_group_offset == offset &&
           actors.creatures[1].captive_group_instance == 0u);
    assert(actors.creatures[2].captive_group_offset == next - 8u);
    assert(combat_rebind_captive_actors(&rebound, &before, &schedule));
    assert(!rebound.creatures[0].active && !rebound.creatures[0].captive_group_offset);
    assert(rebound.creatures[1].captive_group_offset == offset &&
           rebound.creatures[1].captive_group_instance == 0u &&
           rebound.creatures[2].captive_group_offset == next - 8u);
    schedule.death_count = 0x12345678u;
    uint8_t encoded[CAPTIVE_DUNGEON_RUNTIME_MAX_BYTES];
    size_t bytes = captive_dungeon_schedule_encode(&schedule, encoded, sizeof(encoded));
    assert(bytes && encoded[0] == 2u);
    assert(captive_dungeon_schedule_decode(&restored, encoded, bytes, work));
    assert(restored.death_count == 0x12345678u);
    assert(restored.size == schedule.size &&
           !memcmp(restored.records, schedule.records, schedule.size));
    assert(!memcmp(restored.initial_selectors, schedule.initial_selectors,
                   (schedule.size - 4u) / 8u - 1u));
    assert(!memcmp(restored.initial_health, schedule.initial_health,
                   ((schedule.size - 4u) / 8u - 1u) * sizeof(uint16_t)));
    encoded[bytes - 5u] = 0xffu;
    assert(!captive_dungeon_schedule_decode(&restored, encoded, bytes, work));
    for (unsigned i = 1u; i < groups[chosen].instance_count; ++i)
        assert(combat_remove_captive_instance(&actors, &schedule, offset, 0u, pos));
    assert(!actors.creatures[1].active &&
           actors.creatures[2].captive_group_offset ==
               next - groups[chosen].encoded_size);
    bytes = captive_dungeon_schedule_encode(&schedule, encoded, sizeof(encoded));
    assert(bytes && captive_dungeon_schedule_decode(&restored, encoded, bytes, work));
    free(work);
}

static void test_materialize_missing_group(void) {
    CaptiveGmWork *work = malloc(sizeof(*work));
    assert(work);
    captive_gm_generate(work, 1u, 0u, 0u, 0u);
    CaptiveDungeonSchedule schedule;
    assert(captive_dungeon_schedule_init(&schedule, work, (CaptiveSpawnClock){0}));
    CaptiveGmSpawnGroup groups[256];
    size_t count = 0u;
    assert(captive_gm_spawn_groups_decode(work, groups, 256u, &count));
    bool tested = false;
    for (size_t g = 0u; g < count && !tested; ++g) {
        uint8_t species;
        uint16_t hp;
        uint16_t offset = groups[g].record_offset;
        if (groups[g].instance_count != 1u ||
            !captive_dungeon_schedule_instance_stats(&schedule, offset, 0u, &species, &hp) ||
            hp < 2u || hp > INT16_MAX || species < 1u || species >= CREATURE_COUNT) continue;
        CreatureList actors = {0};
        actors.num_creatures = MAX_CREATURES;
        for (int i = 0; i < MAX_CREATURES; ++i) actors.creatures[i].active = true;
        assert(!combat_materialize_captive_group(&actors, &schedule, offset));
        assert(actors.num_creatures == MAX_CREATURES);
        /* A retired native entry can be reused without disturbing a live
         * actor or an inactive actor waiting for a legacy respawn. */
        actors.creatures[5] = (Creature){0};
        actors.creatures[6] = (Creature){.respawn_timer = 12};
        assert(combat_materialize_captive_group(&actors, &schedule, offset));
        assert(actors.num_creatures == MAX_CREATURES);
        assert(actors.creatures[5].active && actors.creatures[5].captive_group_offset == offset);
        assert(!actors.creatures[6].active && actors.creatures[6].respawn_timer == 12);
        actors = (CreatureList){0};
        actors.num_creatures = 1;
        actors.creatures[0] = (Creature){ .active = true,
            .x = groups[g].packed_position & 255u, .y = groups[g].packed_position >> 8u };
        assert(!combat_materialize_captive_group(&actors, &schedule, offset));
        assert(actors.num_creatures == 1);
        actors = (CreatureList){0};
        assert(combat_materialize_captive_group(&actors, &schedule, offset));
        assert(actors.num_creatures == 1 && actors.creatures[0].hp == hp);
        actors.creatures[0].hp = 1;
        assert(combat_materialize_captive_group(&actors, &schedule, offset));
        assert(actors.num_creatures == 1 && actors.creatures[0].hp == 1);
        assert(!captive_dungeon_schedule_update_health(&schedule, offset, 0u,
            groups[g].packed_position ^ 1u, 1u));
        CaptiveDungeonSchedule zero = schedule;
        assert(captive_dungeon_schedule_update_health(&zero, offset, 0u,
            groups[g].packed_position, 0u));
        assert(captive_dungeon_schedule_update_health(&schedule, offset, 0u,
            groups[g].packed_position, 1u));
        assert(!captive_dungeon_schedule_update_health(&schedule, offset, 0u,
            groups[g].packed_position, 2u));
        actors.num_creatures = 0;
        assert(combat_materialize_captive_group(&actors, &schedule, offset));
        assert(actors.num_creatures == 1 && actors.creatures[0].hp == 1 &&
               actors.creatures[0].hp_max == hp);
        {
            CaptiveDungeonSchedule high = schedule;
            size_t at = offset - CAPTIVE_DUNGEON_RECORD_START;
            high.records[at + 10u] = (uint8_t)60000u;
            high.records[at + 11u] = (uint8_t)(60000u >> 8u);
            high.initial_health[at / 8u] = 60000u;
            CreatureList large = {0};
            assert(combat_materialize_captive_group(&large, &high, offset));
            assert(large.num_creatures >= 1 && large.creatures[0].hp == 60000u &&
                   large.creatures[0].hp_max == 60000u);
        }
        assert(captive_dungeon_schedule_retire_instance(&schedule, offset, 0u,
                                                        groups[g].packed_position));
        actors.num_creatures = 0;
        assert(combat_materialize_captive_group(&actors, &schedule, offset));
        assert(actors.num_creatures == 0);
        assert(!combat_materialize_captive_group(&actors, &schedule, (uint16_t)(offset + 1u)));
        assert(actors.num_creatures == 0);
        tested = true;
    }
    assert(tested);
    free(work);
}

static void test_group_motion_sync(void) {
    CaptiveGmWork *work = malloc(sizeof(*work));
    assert(work);
    captive_gm_generate(work, 1u, 0u, 0u, 0u);
    CaptiveDungeonSchedule schedule;
    assert(captive_dungeon_schedule_init(&schedule, work, (CaptiveSpawnClock){0}));
    CaptiveGmSpawnGroup groups[256];
    size_t count = 0u;
    assert(captive_gm_spawn_groups_decode(work, groups, 256u, &count));
    bool tested = false;
    for (size_t g = 0; g < count && !tested; ++g) {
        uint8_t first, second;
        if (groups[g].instance_count < 2u ||
            !captive_dungeon_schedule_instance_species(&schedule, groups[g].record_offset, 0u, &first) ||
            !captive_dungeon_schedule_instance_species(&schedule, groups[g].record_offset, 1u, &second))
            continue;
        CreatureList actors = {0};
        actors.num_creatures = 3;
        uint16_t offset = groups[g].record_offset;
        actors.creatures[0] = (Creature){.type = first, .x = 4, .y = 3, .active = true,
                                         .captive_group_offset = offset};
        actors.creatures[1] = (Creature){.type = second, .x = 4, .y = 3, .active = true,
                                         .captive_group_offset = offset, .captive_group_instance = 1u};
        actors.creatures[2] = (Creature){.x = 5, .y = 3, .active = true};
        assert(!captive_dungeon_sync_group_motion(&actors, NULL, 0x0304u, 0x0305u, offset));
        assert(!captive_dungeon_sync_group_motion(&actors, &schedule, 0x0304u, 0x0305u, 0u));
        assert(!captive_dungeon_sync_group_motion(&actors, &schedule, 0x0304u, 0x0305u,
                                                 (uint16_t)(offset + 1u)));
        assert(!captive_dungeon_sync_group_motion(&actors, &schedule, 0x0304u, 0x0305u, offset));
        assert(actors.creatures[0].x == 4 && actors.creatures[1].x == 4);
        /* A binding on another level must not count as a duplicate here. */
        actors.creatures[2] = (Creature){.x = 4, .y = 3, .level = 1, .active = true,
            .captive_group_offset = offset, .captive_group_instance = 0u};
        assert(captive_dungeon_sync_group_motion(&actors, &schedule, 0x0304u, 0x0404u, offset));
        assert(actors.creatures[0].y == 4 && actors.creatures[1].y == 4);
        assert(actors.creatures[2].y == 3);
        CaptiveDungeonSchedule retired = schedule;
        assert(captive_dungeon_schedule_retire_instance(&retired, offset, 0u,
                                                        groups[g].packed_position));
        actors.creatures[0].y = actors.creatures[1].y = 3;
        assert(!captive_dungeon_sync_group_motion(&actors, &retired,
                                                 0x0304u, 0x0404u, offset));
        assert(actors.creatures[0].y == 3 && actors.creatures[1].y == 3);
        actors.creatures[0].active = false;
        assert(captive_dungeon_sync_group_motion(&actors, &retired,
                                                0x0304u, 0x0404u, offset));
        assert(actors.creatures[0].y == 3 && actors.creatures[1].y == 4);
        tested = true;
    }
    assert(tested);
    /* A cleared map marker permits a move into another scheduled group. */
    assert(count >= 2u);
    {
        uint16_t moving = groups[0].record_offset, resident = groups[1].record_offset;
        uint8_t first, second;
        assert(captive_dungeon_schedule_instance_species(&schedule, moving, 0u, &first));
        assert(captive_dungeon_schedule_instance_species(&schedule, resident, 0u, &second));
        size_t at = resident - CAPTIVE_DUNGEON_RECORD_START;
        schedule.records[at] = 5u;
        schedule.records[at + 1u] = 3u;
        CreatureList actors = {0};
        actors.num_creatures = 2;
        actors.creatures[0] = (Creature){.type = first, .x = 4, .y = 3, .active = true,
            .captive_group_offset = moving};
        actors.creatures[1] = (Creature){.type = second, .x = 5, .y = 3, .active = true,
            .captive_group_offset = resident};
        assert(captive_dungeon_sync_group_motion(&actors, &schedule, 0x0304u, 0x0305u, moving));
        assert(actors.creatures[0].x == 5 && actors.creatures[1].x == 5);
        actors.creatures[0].x = 4;
        actors.creatures[1].captive_group_instance = UINT16_MAX;
        assert(!captive_dungeon_sync_group_motion(&actors, &schedule, 0x0304u, 0x0305u, moving));
        assert(actors.creatures[0].x == 4);
    }
    free(work);
}

static void test_game_state_bridge(void) {
    GameState *gs = calloc(1u, sizeof(*gs));
    CaptiveDungeonBridge *bridge = calloc(1u, sizeof(*bridge));
    CaptiveGmWork *work = malloc(sizeof(*work));
    uint8_t *module = calloc(0x19000u, 1u);
    assert(gs && bridge && work && module);
    captive_dungeon_bridge_reset(NULL);
    memset(bridge, 0x5a, sizeof(*bridge));
    captive_dungeon_bridge_reset(bridge);
    assert(!bridge->initialized);
    const unsigned char *cleared = (const unsigned char *)bridge;
    for (size_t i = 0u; i < sizeof(*bridge); ++i) assert(cleared[i] == 0u);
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
        size_t pos = groups[i].packed_position;
        work->b[CAPTIVE_GM_OUTPUT_MAP + (pos >> 8u) * 64u + (pos & 255u)] = 0x22u;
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
    for (size_t i = 0u; i < count; ++i) {
        unsigned pos = groups[i].packed_position;
        gs->levels[0].cells[pos >> 8u][pos & 255u].type = CELL_WALL;
    }
    CaptiveDungeonRuntime original = gs->captive_runtime;
    CaptiveDungeonRuntimeStep step;
    assert(game_state_captive_runtime_scan(gs, bridge, module, 1u, 0u, &step) ==
           CAPTIVE_BRIDGE_INVALID);
    assert(memcmp(&original, &gs->captive_runtime, sizeof(original)) == 0);
    CreatureList actors = {0};
    actors.num_creatures = 1;
    actors.creatures[0] = (Creature){.x = 2, .y = 3, .active = true};
    CreatureList original_actors = actors;
    DungeonLevel original_level = gs->levels[0];
    uint32_t safe_tick = gs->tick;
    assert(game_state_captive_runtime_advance_tick(gs, bridge, module, 1u,
        0u, &step, &actors) == CAPTIVE_BRIDGE_INVALID);
    assert(gs->tick == safe_tick);
    assert(!memcmp(&original, &gs->captive_runtime, sizeof(original)));
    assert(!memcmp(&original_level, &gs->levels[0], sizeof(original_level)));
    assert(!memcmp(&original_actors, &actors, sizeof(actors)));
    assert(game_state_captive_runtime_scan_recoverable(gs, bridge, module, 0x19000u,
        0u, &step, &actors) == CAPTIVE_BRIDGE_EVENT);
    assert(step.has_special && !gs->captive_runtime.event_pending);
    assert(memcmp(&original, &gs->captive_runtime, sizeof(original)) == 0);
    assert(memcmp(&original_level, &gs->levels[0], sizeof(original_level)) == 0);
    assert(memcmp(&original_actors, &actors, sizeof(actors)) == 0);
    uint32_t original_tick = gs->tick;
    memset(gs->captive_runtime.slots.slots, 0x80, 8u);
    gs->captive_runtime.slots.slots[0] = 3u;
    gs->captive_runtime.slots.slots[6] = 2u;
    CaptiveDungeonRuntime deferred_runtime = gs->captive_runtime;
    assert(game_state_captive_runtime_advance_tick(gs, bridge, module, 0x19000u,
        0u, &step, &actors) == CAPTIVE_BRIDGE_EVENT);
    assert(step.placement_deferred && step.deferred_placement_offset == 0u);
    assert(step.placement_snapshot.valid && step.placement_snapshot.record[0] == 3u &&
           step.placement_snapshot.record[6] == 2u);
    assert(gs->tick == original_tick &&
           !memcmp(&gs->captive_runtime, &deferred_runtime, sizeof(deferred_runtime)));
    assert(!memcmp(&original_actors, &actors, sizeof(actors)));
    /* A restored session may use the same generator parameters. The old
     * workspace must still be discarded and regenerated. */
    bridge->work.b[0] ^= 0xffu;
    captive_dungeon_bridge_reset(bridge);
    assert(game_state_captive_runtime_scan_recoverable(gs, bridge, module, 0x19000u,
        0u, &step, &actors) == CAPTIVE_BRIDGE_EVENT);
    assert(bridge->initialized && bridge->work.b[0] == work->b[0]);
    assert(memcmp(&deferred_runtime, &gs->captive_runtime, sizeof(deferred_runtime)) == 0);
    assert(memcmp(&original_level, &gs->levels[0], sizeof(original_level)) == 0);
    gs->captive_runtime.placement_gate = true;
    assert(game_state_captive_runtime_scan_recoverable(gs, bridge, module, 0x19000u,
        0u, &step, &actors) == CAPTIVE_BRIDGE_EVENT);
    assert(!step.placement_deferred && step.has_special);
    /* The live tick handles passage effects internally, unlike the
     * recoverable scan above, and commits them with the clock. */
    module[0x0e3fu * 16u + 0x9c71u] = 0x71u;
    module[0x0e3fu * 16u + 0x9c72u] = 0x18u;
    assert(game_state_captive_runtime_advance_tick(gs, bridge, module, 0x19000u,
        0u, &step, &actors) == CAPTIVE_BRIDGE_DONE);
    assert(gs->tick == original_tick + 1u && !gs->captive_runtime.event_pending);
    unsigned passage_writes = 0u;
    for (unsigned i = 0u; i < 32u; ++i) {
        const uint8_t *slot = gs->captive_runtime.slots.slots + 8u * i;
        if (slot[5] == 4u && slot[6] == 0x14u && slot[7] == 1u) {
            assert(slot[2] == 0x71u && slot[3] == 0x18u);
            /* The fixture's selected GM AX is 1, so 8D79 is 1.
             * Using the load-image zero would yield 62..77 instead. */
            assert(slot[4] >= 78u && slot[4] <= 93u);
            ++passage_writes;
        }
    }
    assert(passage_writes > 0u);
    for (size_t i = 0u; i < count; ++i) {
        unsigned pos = groups[i].packed_position;
        assert(gs->levels[0].cells[pos >> 8u][pos & 255u].captive_code == 0x20u);
    }
    gs->tick = original_tick;
    gs->levels[0] = original_level;
    actors = original_actors;
    gs->captive_runtime = original;
    /* Isolate expiration from the passage writer, which may reuse the
     * just-expired ring slot during this scan. */
    for (size_t i = 0u; i < count; ++i) {
        unsigned pos = groups[i].packed_position;
        gs->levels[0].cells[pos >> 8u][pos & 255u].captive_code = 0x20u;
        gs->levels[0].cells[pos >> 8u][pos & 255u].type = CELL_FLOOR;
    }
    uint8_t *expiring = gs->captive_runtime.slots.slots + 248u;
    expiring[0] = 3u;
    expiring[2] = 0x67u;
    expiring[3] = 0x81u;
    expiring[6] = 1u;
    assert(game_state_captive_runtime_advance_tick(gs, bridge, module, 0x19000u,
        0u, &step, &actors) == CAPTIVE_BRIDGE_DONE);
    assert(gs->tick == original_tick + 1u);
    assert(!gs->captive_runtime.map_carved);
    assert(expiring[0] == 0xc0u && expiring[1] == 0xc0u &&
           expiring[3] == 1u && expiring[6] == 0u);
    for (size_t i = 0u; i < count; ++i) {
        unsigned pos = groups[i].packed_position;
        assert(gs->levels[0].cells[pos >> 8u][pos & 255u].captive_code == 0x20u);
        assert(gs->levels[0].cells[pos >> 8u][pos & 255u].type == CELL_FLOOR);
    }
    /* Restore the fixture to exercise the lower-level event interface. */
    gs->tick = original_tick;
    gs->captive_runtime = original;
    gs->levels[0] = original_level;
    actors = original_actors;
    uint8_t snapshot[CAPTIVE_DUNGEON_RUNTIME_MAX_BYTES];
    assert(captive_dungeon_runtime_encode(&gs->captive_runtime, snapshot, sizeof(snapshot)));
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
    /* Finish an already scanned schedule to exercise a committed tick. */
    gs->captive_runtime.schedule.scanning = true;
    gs->captive_runtime.schedule.cursor = gs->captive_runtime.schedule.size - 4u;
    uint16_t mode_word = gs->captive_runtime.schedule.clock.mode_word;
    assert(game_state_captive_runtime_advance_tick(gs, bridge, module, 0x19000u,
        0u, &step, &actors) == CAPTIVE_BRIDGE_DONE);
    assert(gs->tick == original_tick + 1u);
    assert(gs->captive_runtime.schedule.clock.mode_word == (uint16_t)(mode_word + 1u));
    /* A scan at 3 must latch its random word before the clock advances to 4.
     * The following scan at 4 retains that latch. */
    gs->captive_runtime = original;
    gs->captive_runtime.placement_gate = true;
    CaptiveDungeonSchedule *schedule = &gs->captive_runtime.schedule;
    schedule->clock.mode_word = 3u;
    schedule->clock.latched_word = 0x1234u;
    for (size_t at = 0u; at + 8u <= schedule->size;) {
        unsigned size = schedule->records[at + 2u] |
                        ((unsigned)schedule->records[at + 3u] << 8u);
        if (size & 0x8000u) break;
        assert(size >= 16u && size <= schedule->size - at);
        schedule->records[at + 6u] = 0u;
        schedule->records[at + 7u] = 0xffu;
        at += size;
    }
    CaptiveSpawnClock expected = schedule->clock;
    captive_spawn_schedule_begin(&expected);
    assert(expected.latched_word != 0x1234u);
    assert(game_state_captive_runtime_advance_tick(gs, bridge, module, 0x19000u,
        0u, &step, &actors) == CAPTIVE_BRIDGE_DONE);
    assert(schedule->clock.mode_word == 4u &&
           schedule->clock.latched_word == expected.latched_word);
    assert(game_state_captive_runtime_advance_tick(gs, bridge, module, 0x19000u,
        0u, &step, &actors) == CAPTIVE_BRIDGE_DONE);
    assert(schedule->clock.mode_word == 5u &&
           schedule->clock.latched_word == expected.latched_word);
    captive_step_records_init(&gs->captive_step_records);
    gs->captive_step_records.code_50[0] = (CaptiveStepRecord){0x1020u, 3u, 0u};
    gs->captive_step_records.code_1b[0] = (CaptiveStepRecord){0x1021u, 3u, 0x30u};
    assert(game_state_captive_runtime_advance_tick(gs, bridge, module, 0x19000u,
        0u, &step, &actors) == CAPTIVE_BRIDGE_DONE);
    assert(gs->captive_step_records.code_50[0].state == 2u);
    assert(gs->captive_step_records.code_1b[0].state == 2u &&
           gs->captive_step_records.code_1b[0].flags == 0x10u &&
           gs->captive_runtime.return_position == 0x1021u);
    {
        /* A marked 50h countdown invokes 5354 even without a group. */
        captive_step_records_init(&gs->captive_step_records);
        gs->captive_step_records.code_50[0] = (CaptiveStepRecord){0x1f3fu, 1u, 0u};
        gs->levels[0].cells[31][63].flags |= 0x80u;
        gs->captive_runtime.special_selector_mode = false;
        gs->captive_runtime.forced_component_disable = true;
        CaptiveDungeonRuntimeStep step;
        assert(game_state_captive_runtime_advance_tick(gs, bridge, module, 0x19000u,
            0u, &step, NULL) == CAPTIVE_BRIDGE_DONE);
        assert(gs->captive_step_records.code_50[0].state == 0u);
        assert(gs->captive_runtime.special_selector_mode);
        uint8_t snapshot[CAPTIVE_DUNGEON_RUNTIME_MAX_BYTES];
        size_t bytes = captive_dungeon_runtime_encode(&gs->captive_runtime, snapshot, sizeof(snapshot));
        CaptiveDungeonRuntime restored;
        assert(bytes && snapshot[0] == 20u &&
            captive_dungeon_runtime_decode(&restored, snapshot, bytes, work));
        assert(restored.special_selector_mode);
        assert(restored.forced_component_disable);
        snapshot[0] = 19u;
        snapshot[529] &= 1u;
        assert(captive_dungeon_runtime_decode(&restored, snapshot, bytes, work));
        assert(restored.special_selector_mode && !restored.forced_component_disable);
        snapshot[0] = 20u;
        snapshot[529] = 4u;
        assert(!captive_dungeon_runtime_decode(&restored, snapshot, bytes, work));
    }
    free(module); free(work); free(bridge); free(gs);
}

static void test_placement_map_mark_commit(void) {
    GameState *gs = calloc(1u, sizeof(*gs));
    CaptiveDungeonBridge *bridge = calloc(1u, sizeof(*bridge));
    CaptiveGmWork *work = malloc(sizeof(*work));
    uint8_t *module = calloc(0x19000u, 1u);
    assert(gs && bridge && work && module);
    captive_gm_generate(work, 1u, 0u, 0u, 0u);
    gs->game_type = GAME_CAPTIVE;
    gs->num_levels = 1;
    gs->captive_gm_ax = 1u;
    gs->captive_runtime_active = 1u;
    gs->party_x = 20; gs->party_y = 10;
    captive_step_records_init(&gs->captive_step_records);
    CaptiveCappoPlacementSlots slots;
    memset(&slots, 0xff, sizeof(slots));
    slots.cursor = 0u;
    assert(captive_dungeon_runtime_init(&gs->captive_runtime, work,
        (CaptiveSpawnClock){0}, &slots, 0u, 0u));
    /* A valid empty scan isolates the placement pass from group updates. */
    CaptiveDungeonSchedule *schedule = &gs->captive_runtime.schedule;
    schedule->size = 4u;
    memcpy(schedule->records, (uint8_t[]){0x82u, 0x88u, 0x81u, 0x88u}, 4u);
    module[0x0e3fu * 16u + 0x9c0cu] = 0x80u;
    const uint8_t codes[] = {0x40u, 0x48u, 0x47u, 0x4fu};
    for (unsigned i = 0u; i < sizeof(codes); ++i) {
        memset(&gs->captive_runtime.slots.slots, 0xff, sizeof(slots.slots));
        uint8_t *slot = gs->captive_runtime.slots.slots;
        memset(slot, 0, 8u);
        slot[0] = 10u; slot[1] = 10u; slot[2] = 0x70u; slot[3] = 0x80u; slot[6] = 4u;
        MapCell *origin = &gs->levels[0].cells[10][10];
        MapCell *target = &gs->levels[0].cells[9][10];
        origin->captive_code = 0x20u;
        target->captive_code = codes[i];
        gs->captive_runtime.map_carved = false;
        captive_step_records_init(&gs->captive_step_records);
        CaptiveDungeonRuntimeStep step;
        assert(game_state_captive_runtime_advance_tick(gs, bridge, module, 0x19000u,
            0u, &step, NULL) == CAPTIVE_BRIDGE_DONE);
        assert(target->captive_code == (codes[i] | 0x10u));
        assert(gs->captive_runtime.map_carved);
        assert(gs->captive_step_records.code_50[0].position == 0x090au);
    }
    /* A party hit needs the complete component table. A truncated module
     * must roll back the scan and tick as well as the failed hit. */
    memset(gs->captive_runtime.slots.slots, 0xff, sizeof(slots.slots));
    captive_step_records_init(&gs->captive_step_records);
    gs->captive_step_records.code_50[0] = (CaptiveStepRecord){0x0a14u, 1u, 0u};
    gs->levels[0].cells[10][20].flags |= 0x80u;
    GameState *before = malloc(sizeof(*before));
    assert(before);
    *before = *gs;
    CaptiveDungeonRuntimeStep failed_step;
    assert(game_state_captive_runtime_advance_tick(gs, bridge, module,
        0x0e3fu * 16u + 0xa4c5u, 0u, &failed_step, NULL) == CAPTIVE_BRIDGE_INVALID);
    assert(!memcmp(before, gs, sizeof(*gs)));
    free(before);
    free(module); free(work); free(bridge); free(gs);
}

static void test_iris_expiration_reopens_panel(void) {
    GameState *gs = calloc(1u, sizeof(*gs));
    CaptiveDungeonBridge *bridge = calloc(1u, sizeof(*bridge));
    CaptiveGmWork *work = malloc(sizeof(*work));
    uint8_t *module = calloc(0x19000u, 1u);
    assert(gs && bridge && work && module);
    captive_gm_generate(work, 1u, 0u, 0u, 0u);
    gs->game_type = GAME_CAPTIVE;
    gs->num_levels = 1;
    gs->captive_gm_ax = 1u;
    gs->captive_runtime_active = 1u;
    gs->party_x = 20; gs->party_y = 10;
    CaptiveCappoPlacementSlots slots;
    memset(&slots, 0xff, sizeof(slots));
    slots.cursor = 0u;
    assert(captive_dungeon_runtime_init(&gs->captive_runtime, work,
        (CaptiveSpawnClock){0}, &slots, 0u, 0u));
    gs->captive_runtime.schedule.size = 4u;
    memcpy(gs->captive_runtime.schedule.records, (uint8_t[]){0x82u, 0x88u, 0x81u, 0x88u}, 4u);
    module[0x0e3fu * 16u + 0x9c0cu] = 0x80u;
    for (unsigned variant = 0u; variant < 4u; ++variant) {
        captive_step_records_init(&gs->captive_step_records);
        MapCell *iris = &gs->levels[0].cells[9][10];
        iris->captive_code = (variant & 1u) ? 0x5cu : 0x54u;
        /* A manually closed panel may already have new input in progress. */
        iris->type = (variant & 2u) ? CELL_IRIS_LOCKED_1 : CELL_IRIS_OPEN;
        iris->captive_iris_index = 9u;
        gs->captive_step_records.code_50[0] = (CaptiveStepRecord){0x090au, 0u, 4u};
        CaptiveDungeonRuntimeStep step;
        assert(game_state_captive_runtime_advance_tick(gs, bridge, module, 0x19000u,
            0u, &step, NULL) == CAPTIVE_BRIDGE_DONE);
        assert(iris->captive_code == ((variant & 1u) ? 0x4cu : 0x44u));
        assert(iris->type == ((variant & 2u) ? CELL_IRIS_LOCKED_1 : CELL_IRIS_LOCKED_0) &&
               iris->captive_iris_index == 9u);
        uint8_t corners[5];
        unsigned count;
        assert(captive_iris_input_sequence(iris, corners, &count) &&
               count == ((variant & 2u) ? 3u : 4u));
        for (unsigned i = 0u; i < count; ++i)
            assert(captive_iris_press_at(gs, 10, 9, corners[i]));
        assert(iris->type == CELL_IRIS_OPEN);
    }
    /* Redraw processing changes bit zero in the live map, including the
     * independent occupancy marker. The bridge must commit the mutation. */
    const uint8_t redraw_codes[] = {0x21u, 0x25u, 0x29u, 0x35u, 0x37u, 0x61u};
    for (unsigned i = 0u; i < sizeof(redraw_codes); ++i) {
        memset(gs->captive_runtime.slots.slots, 0xff, sizeof(slots.slots));
        uint8_t *slot = gs->captive_runtime.slots.slots;
        memset(slot, 0, 8u);
        slot[0] = 10u; slot[1] = 9u; slot[2] = 0x22u; slot[6] = 1u;
        MapCell *cell = &gs->levels[0].cells[9][10];
        cell->captive_code = redraw_codes[i];
        cell->flags = 0x80u;
        gs->captive_runtime.map_carved = false;
        CaptiveDungeonRuntimeStep step;
        assert(game_state_captive_runtime_advance_tick(gs, bridge, module, 0x19000u,
            0u, &step, NULL) == CAPTIVE_BRIDGE_DONE);
        assert(cell->captive_code == (redraw_codes[i] & 0xfeu));
        assert((cell->flags & 0x80u) && gs->captive_runtime.map_carved);
        assert(slot[0] == 0xc0u && slot[6] == 0u);
    }
    free(module); free(work); free(bridge); free(gs);
}

static void test_level_initialization(void) {
    CaptiveGmWork *work = malloc(sizeof(*work));
    size_t base = 0x0e3fu * 16u, size = base + 0x9400u;
    uint8_t *module = calloc(size, 1u);
    assert(work && module);
    captive_gm_generate(work, 1u, 0u, 0u, 0u);
    module[base + 0x9308u] = 42u;
    module[base + 0x8d8bu] = 17u;
    module[base + 0x5ff5u] = 24u;
    module[base + 0x5d13u] = 0x80u;
    CaptiveDungeonRuntime runtime;
    assert(!captive_dungeon_runtime_cold_start(&runtime, work, module, base + 0x9300u));
    assert(captive_dungeon_runtime_cold_start(&runtime, work, module, size));
    assert(runtime.schedule.clock.random_word == 42u && runtime.selector_random == 17u &&
           runtime.slots.cursor == 24u && runtime.dispatch_state == 0x80u);
    uint8_t snapshot[CAPTIVE_DUNGEON_RUNTIME_MAX_BYTES];
    runtime.party_marker_underlay = true;
    runtime.links[0] = 0xffu;
    runtime.links[1] = 0x37u;
    runtime.return_clock = (CaptiveNavigationReturnClock){2u, 9u};
    runtime.return_position = 0x0a0bu;
    runtime.return_context = 0x1234u;
    runtime.return_result = 0xfffeu;
    runtime.route_aux = 0x9876u;
    runtime.placement_gate = true;
    runtime.return_position = 0x0a0bu;
    runtime.landing_record_used = 3u;
    runtime.selected_panel = 9u;
    runtime.passages[2] = (CaptivePassageRecord){0x1234u, 2u, 7u, 1u};
    runtime.combat_random = 0x7261u;
    runtime.effect_random = 0x9137u;
    runtime.group_feedback = (CaptiveGroupFeedback){.head = 65535u, .count = 2u,
        .entries = {{0x1234u, 42u}, {0x0102u, 65535u}}};
    size_t snapshot_size = captive_dungeon_runtime_encode(&runtime, snapshot, sizeof(snapshot));
    CaptiveDungeonRuntime restored;
    assert(snapshot_size && captive_dungeon_runtime_decode(&restored, snapshot, snapshot_size, work));
    assert(restored.combat_random == 0x7261u);
    assert(restored.effect_random == 0x9137u);
    assert(!memcmp(&restored.group_feedback, &runtime.group_feedback, sizeof(runtime.group_feedback)));
    CaptiveGroupFeedback queue = restored.group_feedback;
    CaptiveGroupFeedbackEntry entry;
    assert(captive_cappo_group_feedback_pop(&queue, &entry) && entry.position == 0u);
    assert(queue.head == 0u && queue.count == 1u);
    snapshot[528] = 9u;
    assert(!captive_dungeon_runtime_decode(&restored, snapshot, snapshot_size, work));
    snapshot[528] = 2u;
    assert(restored.party_marker_underlay && restored.slots.cursor == 24u);
    assert(!memcmp(restored.links, runtime.links, sizeof(runtime.links)));
    assert(restored.return_clock.phase == 2u && restored.return_clock.countdown == 9u &&
           restored.return_position == 0x0a0bu);
    assert(restored.return_context == 0x1234u && restored.return_result == 0xfffeu &&
           restored.route_aux == 0x9876u);
    assert(restored.placement_gate && restored.landing_record_used == 3u);
    assert(restored.selected_panel == 9u);
    assert(restored.passages[2].position == 0x1234u &&
           restored.passages[2].direction == 2u && restored.passages[2].flags == 7u &&
           restored.passages[2].active == 1u);
    snapshot[501] = 10u;
    assert(!captive_dungeon_runtime_decode(&restored, snapshot, snapshot_size, work));
    snapshot[501] = 9u;
    runtime.return_clock = (CaptiveNavigationReturnClock){4u, 201u};
    runtime.camera_preview = true;
    runtime.camera_preview_direction = 3u;
    runtime.tick_fraction = 987u;
    snapshot_size = captive_dungeon_runtime_encode(&runtime, snapshot, sizeof(snapshot));
    assert(snapshot_size && captive_dungeon_runtime_decode(&restored, snapshot, snapshot_size, work));
    assert(restored.return_clock.phase == 4u && restored.return_clock.countdown == 201u);
    assert(restored.camera_preview && restored.camera_preview_direction == 3u);
    assert(restored.tick_fraction == 987u);
    snapshot[265] = 0xffu;
    snapshot[266] = 0xffu;
    assert(!captive_dungeon_runtime_decode(&restored, snapshot, snapshot_size, work));
    snapshot[265] = 4u;
    snapshot[266] = 0u;
    memmove(snapshot + 526u, snapshot + 578u, snapshot_size - 578u);
    snapshot_size -= 52u;
    snapshot[0] = 17u;
    assert(captive_dungeon_runtime_decode(&restored, snapshot, snapshot_size, work));
    assert(restored.group_feedback.count == 0u);
    memmove(snapshot + 524u, snapshot + 526u, snapshot_size - 526u);
    snapshot_size -= 2u;
    snapshot[0] = 16u;
    assert(captive_dungeon_runtime_decode(&restored, snapshot, snapshot_size, work));
    assert(restored.combat_random == 0x7261u && restored.effect_random == 0u);
    memmove(snapshot + 522u, snapshot + 524u, snapshot_size - 524u);
    snapshot_size -= 2u;
    snapshot[0] = 14u;
    assert(captive_dungeon_runtime_decode(&restored, snapshot, snapshot_size, work));
    assert(restored.combat_random == restored.schedule.clock.random_word);
    memmove(snapshot + 502u, snapshot + 522u, snapshot_size - 522u);
    snapshot_size -= 20u;
    memmove(snapshot + 501u, snapshot + 502u, snapshot_size - 502u);
    --snapshot_size;
    /* Version 11 has the same header and no consumed-record bits. */
    snapshot[0] = 11u;
    snapshot[5] &= (uint8_t)~0x60u;
    assert(captive_dungeon_runtime_decode(&restored, snapshot, snapshot_size, work));
    assert(!restored.landing_record_used);
    assert(restored.passages[2].position == UINT16_MAX && !restored.passages[2].active);
    snapshot[5] |= 0x20u;
    assert(!captive_dungeon_runtime_decode(&restored, snapshot, snapshot_size, work));
    snapshot[0] = 12u;
    snapshot[5] = 8u;
    assert(captive_dungeon_runtime_decode(&restored, snapshot, snapshot_size, work));
    assert(restored.map_carved && !restored.camera_preview);
    /* Rebuild the old header before testing legacy versions. */
    memmove(snapshot + 373u, snapshot + 501u, snapshot_size - 501u);
    snapshot_size -= 128u;
    memmove(snapshot + 367u, snapshot + 373u, snapshot_size - 373u);
    snapshot_size -= 6u;
    snapshot[0] = 8u;
    assert(captive_dungeon_runtime_decode(&restored, snapshot, snapshot_size, work));
    assert(!restored.return_context && !restored.return_result && !restored.route_aux);
    memmove(snapshot + 271u, snapshot + 367u, snapshot_size - 367u);
    snapshot_size -= 96u;
    snapshot[0] = 6u;
    assert(!captive_dungeon_runtime_decode(&restored, snapshot, snapshot_size, work));
    snapshot[5] = 0x80u;
    snapshot[0] = 4u;
    assert(captive_dungeon_runtime_decode(&restored, snapshot, snapshot_size, work));
    assert(!restored.camera_preview && restored.return_clock.phase == 4u);
    runtime.return_clock.phase = 3u;
    assert(!captive_dungeon_runtime_encode(&runtime, snapshot, sizeof(snapshot)));
    runtime.return_clock.phase = 4u;
    /* Older runtime blocks have no navigation state between the slots and schedule. */
    snapshot[0] = 3u;
    snapshot[5] = 0x80u;
    memmove(snapshot + 265u, snapshot + 271u, snapshot_size - 271u);
    snapshot_size -= 6u;
    assert(captive_dungeon_runtime_decode(&restored, snapshot, snapshot_size, work));
    assert(!restored.return_clock.phase);
    snapshot[0] = 2u;
    memmove(snapshot + 262u, snapshot + 265u, snapshot_size - 265u);
    snapshot_size -= 3u;
    assert(captive_dungeon_runtime_decode(&restored, snapshot, snapshot_size, work));
    assert(restored.party_marker_underlay && !restored.special_counter && !restored.navigation_dirty);
    snapshot[0] = 1u;
    snapshot[5] = 0u;
    assert(captive_dungeon_runtime_decode(&restored, snapshot, snapshot_size, work));
    assert(!restored.party_marker_underlay && restored.slots.cursor == 24u);
    assert(captive_dungeon_runtime_begin(&runtime));
    assert(runtime.dispatch_state == 1u);
    assert(!captive_dungeon_runtime_enter_level(&runtime, work));
    runtime.schedule.scanning = false;
    runtime.slots.slots[0] = 0u;
    runtime.slots.cursor = 40u;
    runtime.placement_gate = true;
    runtime.return_clock = (CaptiveNavigationReturnClock){2u, 9u};
    uint16_t random_word = runtime.schedule.clock.random_word;
    runtime.combat_random = 0x7261u;
    captive_gm_generate(work, 2u, 0u, 2u, 0u);
    assert(captive_dungeon_runtime_enter_level(&runtime, work));
    assert(runtime.schedule.clock.random_word == random_word &&
           runtime.combat_random == 0x7261u &&
           runtime.selector_random == 17u && runtime.slots.cursor == 40u &&
           runtime.return_position == 0x0a0bu &&
           runtime.return_clock.phase == 0u && runtime.return_clock.countdown == 0u &&
           !runtime.placement_gate &&
           runtime.slots.slots[0] == 0x88u && runtime.slots.slots[1] == 0x88u);
    free(module); free(work);
}

static void test_special_template_continues_scan(void) {
    CaptiveGmWork *work = malloc(sizeof(*work));
    size_t base = 0x0e3fu * 16u, size = base + 0xa400u;
    uint8_t *module = calloc(size, 1u);
    assert(work && module);
    captive_gm_generate(work, 1u, 0u, 0u, 0u);
    CaptiveGmSpawnGroup groups[256];
    size_t count = 0u;
    assert(captive_gm_spawn_groups_decode(work, groups, 256u, &count) && count);
    for (size_t i = 0u; i < count; ++i) {
        work->b[groups[i].record_offset + 6u] = 0u;
        work->b[groups[i].record_offset + 7u] = 255u;
    }
    size_t at = groups[0].record_offset;
    captive_gm_wset(work, (uint16_t)at, 0x0a15u);
    work->b[at + 5u] = 0x19u;
    work->b[at + 6u] = 1u;
    work->b[at + 7u] = 0u;
    work->b[at + 8u] = work->b[at + 9u] = 0u;
    module[base + 0xa32fu] = 0xafu;
    module[base + 0xa330u] = 0xa3u;
    module[base + 0xa3afu] = 0x80u;
    CaptiveCappoPlacementSlots slots;
    memset(&slots, 0xff, sizeof(slots));
    slots.cursor = 0u;
    CaptiveDungeonRuntime runtime;
    assert(captive_dungeon_runtime_init(&runtime, work, (CaptiveSpawnClock){0}, &slots, 0u, 0u));
    assert(captive_dungeon_runtime_begin(&runtime));
    CaptiveStepRecords records;
    captive_step_records_init(&records);
    CaptiveCappoSpawnInstanceResult instances[512];
    CaptiveDungeonRuntimeStep step;
    assert(captive_dungeon_runtime_next(&runtime, module, size, work,
        work->b + CAPTIVE_GM_OUTPUT_MAP, 2048u, 20u, 10u, 0u, &records,
        instances, 512u, &step, 3u) == CAPTIVE_RUNTIME_GROUP);
    assert(step.dispatch.boundary == CAPTIVE_SPAWN_PLACE && instances[0].special_path);
    assert(runtime.special_counter == 1u && runtime.navigation_dirty == 0xffu);
    uint8_t snapshot[CAPTIVE_DUNGEON_RUNTIME_MAX_BYTES];
    size_t bytes = captive_dungeon_runtime_encode(&runtime, snapshot, sizeof(snapshot));
    CaptiveDungeonRuntime restored;
    assert(bytes && captive_dungeon_runtime_decode(&restored, snapshot, bytes, work));
    assert(restored.special_counter == 1u && restored.navigation_dirty == 0xffu);
    runtime.schedule.scanning = false;
    assert(captive_dungeon_runtime_enter_level(&runtime, work));
    assert(runtime.special_counter == 1u && runtime.navigation_dirty == 0xffu);
    /* A ring write is synchronous. Its later effects belong to the next
     * placement pass, so the group must not request an external event. */
    captive_gm_generate(work, 1u, 0u, 0u, 0u);
    assert(captive_gm_spawn_groups_decode(work, groups, 256u, &count) && count);
    for (size_t i = 0u; i < count; ++i) {
        work->b[groups[i].record_offset + 6u] = 0u;
        work->b[groups[i].record_offset + 7u] = 255u;
    }
    at = groups[0].record_offset;
    captive_gm_wset(work, (uint16_t)at, 0x0a15u);
    work->b[at + 5u] = 0x19u;
    work->b[at + 6u] = 1u;
    work->b[at + 7u] = 0u;
    work->b[at + 8u] = work->b[at + 9u] = 0u;
    work->b[at + 13u] = 255u;
    module[base + 0xa3afu] = 1u;
    assert(captive_dungeon_runtime_init(&runtime, work, (CaptiveSpawnClock){0}, &slots, 0u, 0u));
    assert(captive_dungeon_runtime_begin(&runtime));
    assert(captive_dungeon_runtime_next(&runtime, module, size, work,
        work->b + CAPTIVE_GM_OUTPUT_MAP, 2048u, 20u, 10u, 0u, &records,
        instances, 512u, &step, 3u) == CAPTIVE_RUNTIME_GROUP);
    assert(step.writes.written > 0u && !runtime.event_pending && runtime.slots.cursor != 0u);
    free(module); free(work);
}

static void test_return_map_bridge(void) {
    GameState *gs = calloc(1u, sizeof(*gs));
    assert(gs);
    gs->game_type = GAME_CAPTIVE;
    gs->num_levels = 1;
    gs->captive_runtime_active = 1u;
    MapCell *cell = &gs->levels[0].cells[10][10];
    cell->captive_code = 0x28u;
    cell->flags = 0x81u;
    cell->gm_source_type = 123u;
    assert(game_state_captive_return_entry_map(gs, 0x0a0au));
    assert(gs->captive_runtime.map_carved);
    assert(cell->captive_code == 0x26u && cell->flags == 0x81u &&
           cell->gm_source_type == 123u && cell->type == CELL_WALL);
    uint8_t tail[32] = {0}, quadrant[16];
    uint16_t directions[12] = {1u}, special[8] = {0};
    memset(quadrant, 2, sizeof(quadrant));
    uint16_t position = 0x0a0au;
    assert(game_state_captive_return_map_step(gs, tail, directions, quadrant,
        special, &position) == CAPTIVE_RETURN_STEP_MOVED);
    assert(position == 0x0a0bu && gs->party_x == 0 && gs->party_y == 0);
    assert(gs->levels[0].cells[10][11].captive_code == 0x26u);
    assert(cell->flags == 0x81u);
    /* The original +32 auxiliary lookup crosses into the adjacent bytes
     * on the last row. The supplied tail must participate in the step. */
    tail[0] = 1u;
    directions[1] = UINT16_MAX;
    position = (31u << 8u) | 32u;
    assert(game_state_captive_return_map_step(gs, NULL, directions, quadrant,
        special, &position) == CAPTIVE_RETURN_STEP_INVALID);
    assert(game_state_captive_return_map_step(gs, tail, directions, quadrant,
        special, &position) == CAPTIVE_RETURN_STEP_MOVED);
    assert(position == ((31u << 8u) | 31u));
    cell->captive_code = 0xa3u;
    cell->type = CELL_WALL;
    bool opened = false;
    assert(game_state_captive_return_view_open(gs, 0x0a0au, &opened) && opened);
    assert(cell->captive_code == 0xa1u && cell->type == CELL_FLOOR &&
           cell->flags == 0x81u && cell->gm_source_type == 123u);
    assert(game_state_captive_return_view_open(gs, 0x0a0au, &opened) && !opened);
    /* A camera-driven passage uses the same placement writer as a scan.
     * Repeated frames must not enqueue it again. */
    uint8_t *module = calloc(0x19000u, 1u);
    assert(module);
    module[0x0e3fu * 16u + 0x9c71u] = 0x71u;
    module[0x0e3fu * 16u + 0x9c72u] = 0x18u;
    gs->captive_gm_ax = 1u;
    assert(captive_cappo_placement_reset(&gs->captive_runtime.slots, 0u));
    cell->captive_code = 0xa2u;
    cell->type = CELL_WALL;
    CaptiveCappoPlacementSlots before = gs->captive_runtime.slots;
    assert(!game_state_captive_return_view_open_with_placement(gs, 0x0a0au,
        module, 1u, &opened));
    assert(cell->captive_code == 0xa2u &&
        !memcmp(&before, &gs->captive_runtime.slots, sizeof(before)));
    assert(game_state_captive_return_view_open_with_placement(gs, 0x0a0au,
        module, 0x19000u, &opened) && opened);
    const uint8_t *slot = gs->captive_runtime.slots.slots + gs->captive_runtime.slots.cursor;
    assert(slot[0] == 10u && slot[1] == 10u && slot[2] == 0x71u && slot[3] == 0x18u &&
        slot[4] >= 78u && slot[4] <= 93u && slot[5] == 4u && slot[6] == 0x14u && slot[7] == 1u);
    before = gs->captive_runtime.slots;
    assert(game_state_captive_return_view_open_with_placement(gs, 0x0a0au,
        module, 0x19000u, &opened) && !opened);
    assert(!memcmp(&before, &gs->captive_runtime.slots, sizeof(before)));
    /* A viewport opening resolves the live group context atomically. */
    CaptiveDungeonBridge *view_bridge = calloc(1u, sizeof(*view_bridge));
    assert(view_bridge);
    view_bridge->initialized = true;
    int saved_x = gs->party_x, saved_y = gs->party_y;
    CaptiveDungeonRuntime saved_runtime = gs->captive_runtime;
    gs->party_x = 40;
    gs->party_y = 20;
    cell->captive_code = 0xa2u;
    cell->type = CELL_WALL;
    gs->captive_runtime.schedule.size = 4u;
    memset(gs->captive_runtime.schedule.records, 0, 4u);
    before = gs->captive_runtime.slots;
    assert(!game_state_captive_return_view_open_with_effects(gs, view_bridge, 0x0a0au,
        module, 0x19000u, NULL, &opened));
    assert(cell->captive_code == 0xa2u &&
        !memcmp(&before, &gs->captive_runtime.slots, sizeof(before)));
    memcpy(gs->captive_runtime.schedule.records, "\x82\x88\x81\x88", 4u);
    assert(game_state_captive_return_view_open_with_effects(gs, view_bridge, 0x0a0au,
        module, 0x19000u, NULL, &opened) && opened);
    assert(cell->captive_code == 0xa0u);
    before = gs->captive_runtime.slots;
    assert(game_state_captive_return_view_open_with_effects(gs, view_bridge, 0x0a0au,
        module, 0x19000u, NULL, &opened) && !opened);
    assert(!memcmp(&before, &gs->captive_runtime.slots, sizeof(before)));
    gs->captive_runtime = saved_runtime;
    gs->party_x = saved_x;
    gs->party_y = saved_y;
    free(view_bridge);
    /* A direct 71A1 redraw invokes 98E8 without setting the 929B gate. */
    gs->party_x = gs->party_y = 10;
    cell->captive_code = 0xa2u;
    cell->type = CELL_WALL;
    assert(!game_state_captive_redraw_party_cell(gs, module, 1u));
    assert(cell->captive_code == 0xa2u);
    assert(game_state_captive_redraw_party_cell(gs, module, 0x19000u));
    slot = gs->captive_runtime.slots.slots + gs->captive_runtime.slots.cursor;
    assert(cell->captive_code == 0xa0u && cell->type == CELL_FLOOR &&
           slot[4] == captive_landing_passage_ordinal(gs->captive_gm_ax,
               (uint8_t)(gs->captive_runtime.schedule.clock.random_word >> 8u), 0u));
    cell->captive_code = 0x1fu;
    assert(game_state_captive_redraw_party_cell(gs, module, 0x19000u));
    assert(cell->captive_code == 0x1eu);
    /* A redraw must update the type used by collision and save validation,
     * even if the previous cell was classified differently. */
    const uint8_t redraw_codes[] = {0x1fu, 0xa1u, 0x25u, 0xa7u, 0x29u,
                                    0x35u, 0x37u, 0xe1u};
    for (size_t i = 0u; i < sizeof(redraw_codes); ++i) {
        uint8_t raw = redraw_codes[i];
        cell->captive_code = raw;
        cell->type = CELL_DOOR;
        cell->gm_source_type = 123u;
        cell->flags = 0x81u;
        assert(game_state_captive_redraw_party_cell(gs, module, 0x19000u));
        assert(cell->captive_code == (raw & 0xfeu));
        assert(cell->type == (captive_gm_output_cell_is_blocked(raw & 0x7eu)
                              ? CELL_WALL : CELL_FLOOR));
        assert(cell->gm_source_type == 123u && cell->flags == 0x81u);
    }
    /* Matching passage records generate additional placements in table order. */
    assert(captive_cappo_placement_reset(&gs->captive_runtime.slots, 0u));
    gs->captive_runtime.passages[0] = (CaptivePassageRecord){0x0a0au, 1u, 2u, 1u};
    gs->captive_runtime.passages[1] = (CaptivePassageRecord){0x0a0au, 3u, 4u, 1u};
    gs->captive_runtime.passages[2] = (CaptivePassageRecord){0x0909u, 0u, 0u, 1u};
    cell->captive_code = 0x22u;
    assert(game_state_captive_redraw_party_cell(gs, module, 0x19000u));
    assert(gs->captive_runtime.slots.cursor == 24u);
    assert(gs->captive_runtime.slots.slots[20] == 25u &&
           gs->captive_runtime.slots.slots[28] == 25u);
    assert(!gs->captive_runtime.passages[0].active &&
           !gs->captive_runtime.passages[1].active &&
           gs->captive_runtime.passages[2].active);
    free(module);
    gs->captive_runtime_active = 0u;
    assert(!game_state_captive_return_entry_map(gs, 0x0a0au));
    assert(game_state_captive_return_map_step(gs, tail, directions, quadrant,
        special, &position) == CAPTIVE_RETURN_STEP_INVALID);
    free(gs);
}

static void test_live_passage_command(void) {
    GameState *gs = calloc(1u, sizeof(*gs));
    assert(gs);
    gs->game_type = GAME_CAPTIVE;
    gs->num_levels = 1;
    gs->captive_runtime_active = 1u;
    gs->party_x = gs->party_y = 10;
    gs->party_dir = DIR_EAST;
    captive_step_records_init(&gs->captive_step_records);
    captive_landing_passages_reset(gs->captive_runtime.passages);
    gs->levels[0].cells[10][10].captive_code = 0x28u;
    gs->levels[0].cells[10][11].captive_code = 0x20u;
    CaptivePassageInputBranch branch;
    uint8_t direction = 0xfeu;
    assert(game_state_captive_passage_command(gs, 0x67u, 0x1eu, true, &branch, &direction));
    assert(branch == CAPTIVE_PASSAGE_INPUT_LATCHED && direction == 0xfeu);
    assert(!gs->captive_runtime.passages[0].active);
    assert(game_state_captive_passage_command(gs, 0x67u, 0x1eu, false, &branch, &direction));
    assert(branch == CAPTIVE_PASSAGE_INPUT_ALLOCATE && direction == 2u);
    assert(gs->captive_runtime.passages[0].active &&
           gs->captive_runtime.passages[0].position == 0x0a0au &&
           gs->captive_runtime.passages[0].direction == 3u);
    assert(gs->levels[0].cells[10][11].captive_code == 0x24u &&
           gs->captive_runtime.map_carved);
    assert(game_state_captive_passage_command(gs, 0x68u, 0x1eu, false, &branch, &direction));
    assert(branch == CAPTIVE_PASSAGE_INPUT_REDRAW);
    captive_landing_passages_reset(gs->captive_runtime.passages);
    gs->levels[0].cells[10][11].captive_code = 0x24u;
    gs->mode = STATE_GAME;
    gs->captive_runtime.passages[0].position = 0x0a0bu;
    gs->captive_runtime.passages[0].active = 1u;
    assert(!game_state_captive_passage_click(gs, 0x51, 0x5d));
    assert(game_state_captive_passage_click(gs, 0x52, 0x5d));
    assert(gs->captive_runtime.passage_command == 0x1eu);
    assert(gs->captive_runtime.passages[0].position == UINT16_MAX &&
           !gs->captive_runtime.passages[0].active);
    assert(gs->levels[0].cells[10][11].captive_code == 0x20u);
    uint8_t snapshot[CAPTIVE_DUNGEON_RUNTIME_MAX_BYTES];
    /* A pending selection must survive the same snapshot used for saves. */
    CaptiveDungeonRuntime restored;
    CaptiveGmWork *work = calloc(1u, sizeof(*work));
    assert(work);
    captive_gm_generate(work, 6u, 67u, 0u, 0u);
    CaptiveDungeonRuntime *runtime = calloc(1u, sizeof(*runtime));
    assert(runtime);
    CaptiveCappoPlacementSlots slots;
    assert(captive_cappo_placement_reset(&slots, 0u));
    assert(captive_dungeon_runtime_init(runtime, work, (CaptiveSpawnClock){0}, &slots, 0u, 0u));
    runtime->passage_command = 0x1eu;
    size_t size = captive_dungeon_runtime_encode(runtime, snapshot, sizeof(snapshot));
    assert(size && captive_dungeon_runtime_decode(&restored, snapshot, size, work));
    assert(restored.passage_command == 0x1eu);
    snapshot[501] = 0x20u;
    assert(!captive_dungeon_runtime_decode(&restored, snapshot, size, work));
    free(runtime);
    free(work);
    assert(game_state_captive_passage_click(gs, 0x67, 0x8a));
    assert(!gs->captive_runtime.passage_command);
    assert(gs->captive_runtime.passages[0].active);
    assert(gs->levels[0].cells[10][11].captive_code == 0x24u);
    captive_landing_passages_reset(gs->captive_runtime.passages);
    gs->levels[0].cells[10][11].captive_code = 0xa1u;
    gs->levels[0].cells[10][11].flags = 0x80u;
    direction = 0xfeu;
    assert(game_state_captive_passage_command(gs, 0x68u, 0x5eu, false, &branch, &direction));
    assert(branch == CAPTIVE_PASSAGE_INPUT_MARK);
    assert(gs->levels[0].cells[10][11].captive_code == 0xa3u);
    assert(gs->levels[0].cells[10][11].type == CELL_FLOOR);
    assert(gs->levels[0].cells[10][11].flags & 0x80u);
    assert(gs->captive_runtime.map_carved && !gs->captive_runtime.passages[0].active);
    free(gs);
}

static void test_group_hit_arithmetic(void) {
    assert(captive_cappo_group_hit(NULL, 0u, 0u) == CAPTIVE_GROUP_INVALID);
    CaptiveGroupHitState hit = {0u, 25310u, 50508u, 2772964837u};
    assert(captive_cappo_group_hit(&hit, 239u, 8175u) == CAPTIVE_GROUP_HIT);
    assert(hit.state == 0u && hit.health == 24781u && hit.random == 63781u &&
           hit.accumulated == 2772965366u);
    hit = (CaptiveGroupHitState){6u, 0u, 50508u, 0u};
    assert(captive_cappo_group_hit(&hit, 0u, 8175u) == CAPTIVE_GROUP_DEATH);
    assert(hit.state == 7u && hit.health == 0u && hit.accumulated == 7956u);
    hit = (CaptiveGroupHitState){8u, 65535u, 50508u, 0u};
    assert(captive_cappo_group_hit(&hit, 255u, 8175u) == CAPTIVE_GROUP_HIT);
    assert(hit.state == 9u && hit.health == 65503u && hit.accumulated == 32u);
    hit = (CaptiveGroupHitState){6u, 100u, 0u, 123u};
    assert(captive_cappo_group_hit(&hit, 0u, 0u) == CAPTIVE_GROUP_MISS);
    assert(hit.state == 6u && hit.health == 100u && hit.accumulated == 123u && hit.random == 41u);
}

int main(void) {
    test_group_hit_arithmetic();
    test_live_passage_command();
    test_reset_continuation();
    test_legacy_instance_resolution();
    test_party_selection();
    test_return_map_bridge();
    test_actor_motion_sync();
    test_compacted_actor_bindings();
    test_placement_group_death();
    test_materialize_missing_group();
    test_group_motion_sync();
    test_game_state_bridge();
    test_placement_map_mark_commit();
    test_iris_expiration_reopens_panel();
    test_level_initialization();
    test_special_template_continues_scan();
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
        size_t pos = groups[i].packed_position;
        work->b[CAPTIVE_GM_OUTPUT_MAP + (pos >> 8u) * 64u + (pos & 255u)] = 0x22u;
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
            20u, 10u, 0u, &records, instances, 512u, &step, 3u);
        if (result == CAPTIVE_RUNTIME_DONE) break;
        assert(result == CAPTIVE_RUNTIME_EVENT);
        uint8_t snapshot[CAPTIVE_DUNGEON_RECORD_CAPACITY + 300u];
        assert(!captive_dungeon_runtime_encode(&runtime, snapshot, sizeof(snapshot)));
        assert(step.dispatch.boundary == CAPTIVE_SPAWN_SPECIAL && step.has_special &&
               step.special.action == CAPTIVE_SPECIAL_EFFECT_THEN_FINALIZE &&
               step.special.cell == 0x20u);
        assert(step.group.record_offset == groups[events].record_offset);
        assert(captive_dungeon_runtime_next(&runtime, module, 0x19000u, work,
            work->b + CAPTIVE_GM_OUTPUT_MAP, 2048u, 20u, 10u, 0u,
            &records, instances, 512u, &step, 3u) == CAPTIVE_RUNTIME_INVALID);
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
        &records, instances, 512u, &step, 3u) == CAPTIVE_RUNTIME_DONE);
    free(module);
    free(work);
    return 0;
}
