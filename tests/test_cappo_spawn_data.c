#include "captive_cappo_spawn_data.h"
#include "captive_dungeon_schedule.h"
#include "captive_gm_spawn_placement.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    unsigned calls;
    uint8_t selector, source_type, source_variant;
    uint16_t damage;
    bool accept;
} HitCheck;
static bool check_party_hit(void *context, uint8_t selector, uint16_t damage,
    uint8_t source_type, uint8_t source_variant, CaptiveDeathRewards *rewards) {
    if (rewards) ++rewards->party[0].xp;
    HitCheck *check = context;
    ++check->calls;
    check->selector = selector;
    check->damage = damage;
    check->source_type = source_type;
    check->source_variant = source_variant;
    return check->accept;
}

int main(void) {
    /* A passage can hit the party at its source or its selected neighbour. */
    {
        const size_t data = 0x0e3fu * 16u, size = data + 0xa162u;
        uint8_t *module = calloc(size, 1u);
        assert(module);
        const uint8_t order[4] = {0, 1, 2, 3};
        memcpy(module + data + 0x5e28u, order, 4);
        module[data + 0x5e28u] = 2u;
        module[data + 1u] = 2u;
        module[data + 0x9c92u] = 0u;
        module[data + 0x9c93u] = 0x10u;
        module[data + 0x1001u] = 2u;
        module[data + 0x9c7eu] = 1u;
        module[data + 0x9c86u] = 1u;
        module[data + 0x9c74u + 2u] = 0x67u;
        module[data + 0x9c74u + 3u] = 4u;
        module[data + 0x9c88u + 2u] = 0x68u;
        module[data + 0x9c88u + 3u] = 7u;
        uint8_t groups[] = {0x82u, 0x88u, 0x81u, 0x88u};
        CaptivePassageRecord bank[4] = {{0xffffu}, {0xffffu}, {0xffffu}, {0xffffu}};
        CaptiveDeathRewards rewards = {0};
        CaptivePlacementPassages effects = {.records = bank, .depth = 3u, .random_high = 45u,
            .groups = groups, .groups_size = sizeof(groups), .party_hit = check_party_hit,
            .death_rewards = &rewards};
        for (unsigned neighbour = 0u; neighbour < 2u; ++neighbour) {
            uint8_t map[2048] = {0};
            map[12 * 64 + 20] = 0x22u;
            CaptiveCappoPlacementSlots slots;
            assert(captive_cappo_placement_reset(&slots, 0u));
            const uint8_t record[8] = {20, 12, 0x30, 0, 0, 0, 1, 0};
            memcpy(slots.slots + 248u, record, sizeof(record));
            CaptivePlacementParty party = {(uint16_t)(0x0c14u + neighbour), 0u, {0, 1, 2, 3}, 0u};
            HitCheck hit = {.accept = false};
            effects.party_hit_context = &hit;
            size_t offset;
            assert(!captive_cappo_placement_expire_pass_with_passages(&slots, 0u, &offset,
                module, size, map, sizeof(map), 3u, NULL, NULL, NULL, &party, &effects));
            assert(hit.calls == 1u && hit.selector == neighbour && hit.damage == 0xad3eu);
            assert(hit.source_type == (neighbour ? 0x68u : 0x67u));
            assert(hit.source_variant == (neighbour ? 7u : 4u));
            assert(rewards.party[0].xp == neighbour);
            assert(map[12 * 64 + 20] == 0x22u && !memcmp(slots.slots + 248u, record, 8u));
            hit.accept = true;
            assert(captive_cappo_placement_expire_pass_with_passages(&slots, 0u, &offset,
                module, size, map, sizeof(map), 3u, NULL, NULL, NULL, &party, &effects));
            assert(hit.calls == 2u && map[12 * 64 + 20] == 0x20u);
            assert(rewards.party[0].xp == neighbour + 1u);
        }
        free(module);
    }
    uint8_t chain[] = {1,2,24,0,0,0,0,0, 6,1,2,3,4,5,0,0,
        7,1,2,3,4,5,0,0, 3,4,16,0,0,0,0,0, 8,1,2,3,4,5,0,0, 0x82,0x88,0x81,0x88};
    size_t chain_size = sizeof(chain);
    CaptiveGroupRemoval removed;
    assert(!captive_cappo_group_remove(chain, &chain_size, 1u, 0u, &removed));
    assert(chain_size == sizeof(chain));
    assert(captive_cappo_group_remove(chain, &chain_size, 0u, 0u, &removed));
    assert(removed.removed_at == 8u && removed.removed_bytes == 8u && !removed.removed_header);
    assert(chain[2] == 16u && chain[8] == 7u);
    assert(captive_cappo_group_remove(chain, &chain_size, 0u, 0u, &removed));
    assert(removed.removed_header && removed.removed_bytes == 16u && chain[0] == 3u);
    assert(chain_size == sizeof(chain) - 24u);
    assert(chain[chain_size - 4u] == 0x82u);
    uint8_t redraw_table[64] = {0};
    CaptiveDeathContinuation continuation;
    assert(!captive_cappo_death_continuation(NULL, 16u, 0u, 0u, 0u, 0u, 0u, &continuation));
    assert(captive_cappo_death_continuation(redraw_table, 32u, 0u, 1u, 1u, 1u, 0x10b8u, &continuation));
    assert(!continuation.remove_group && continuation.clear_group_flag && !continuation.redraw_count);
    CaptiveDeathRewards rewards = {.party = {{UINT32_MAX, 0u, 2u},
        {123u, 2u, 255u}, {0u, 0u, 0u}, {1u, 0u, 1u}},
        .kills = UINT32_MAX, .return_result = 7u};
    assert(!captive_cappo_death_rewards(NULL, 0u, 0u, 0u, 0u));
    assert(captive_cappo_death_rewards(&rewards, 0x1fu, 0x10u, 5u, 101u));
    assert(rewards.kills == 0u && rewards.return_result == 4u);
    assert(rewards.party[0].xp == 2591u && rewards.party[1].xp == 123u);
    assert(rewards.party[2].xp == 0u && rewards.party[3].xp == 1297u);
    assert(!captive_cappo_death_placement(NULL, 0u, 0u, 0u, 0u, NULL, NULL));
    for (unsigned raw = 0u; raw < 256u; ++raw) {
        uint8_t cell = (uint8_t)raw;
        unsigned family = raw & 0x7eu;
        bool clears = family == 0x1eu || family == 0x20u || family == 0x24u ||
            family == 0x26u || family == 0x28u || family == 0x34u ||
            family == 0x36u || family == 0x60u;
        assert(captive_cappo_redraw_clear_cell(&cell) == clears);
        assert(cell == (clears ? (raw & 0xfeu) : raw));
    }
    assert(!captive_cappo_redraw_clear_cell(NULL));
    {
        const size_t descriptor = 0x0e3fu * 16u + 0xa227u + 2u * 63u;
        uint8_t *module = calloc(descriptor + 2u, 1u);
        assert(module);
        module[descriptor + 1u] = 0x40u;
        uint8_t cell = 0xa0u;
        assert(!captive_cappo_death_removed_cell(module, descriptor + 1u, 63u, 2u, &cell));
        assert(cell == 0xa0u);
        assert(captive_cappo_death_removed_cell(module, descriptor + 2u, 63u, 2u, &cell));
        assert(cell == 0x21u);
        cell = 0xa0u;
        assert(captive_cappo_death_removed_cell(module, descriptor + 2u, 63u, 1u, &cell));
        assert(cell == 0x20u);
        cell = 0xa4u;
        assert(captive_cappo_death_removed_cell(module, descriptor + 2u, 63u, 2u, &cell));
        assert(cell == 0x24u);
        free(module);
    }
    {
        const size_t data = 0x0e3fu * 16u, size = data + 0xa162u;
        uint8_t *module = calloc(size, 1u);
        assert(module);
        module[data + 0x9c71u] = 0x71u;
        module[data + 0x9c72u] = 0x18u;
        uint8_t map[2048] = {0};
        map[12 * 64 + 20] = 0xa3u;
        CaptiveCappoPlacementSlots slots;
        assert(captive_cappo_placement_reset(&slots, 0u));
        const uint8_t expiring[8] = {20, 12, 0x30, 0, 0, 0, 1, 0};
        memcpy(slots.slots + 248u, expiring, 8u);
        CaptivePassageRecord bank[4] = {
            {0x0c14u, 2u, 3u, 1u}, {0x0c14u, 1u, 4u, 1u},
            {UINT16_MAX, 255u, 255u, 0u}, {UINT16_MAX, 255u, 255u, 0u}
        };
        CaptivePlacementParty party = {0x0a12u, 0u, {0, 1, 2, 3}, 0u};
        uint8_t groups[] = {0x82u, 0x88u, 0x81u, 0x88u};
        CaptivePlacementPassages passages = {bank, 1u, 0u, groups, sizeof(groups)};
        size_t offset;
        assert(captive_cappo_placement_expire_pass_with_passages(&slots, 0u, &offset,
            module, size, map, sizeof(map), 3u, NULL, NULL, NULL, &party, &passages));
        assert(map[12 * 64 + 20] == 0xa1u && !bank[0].active && !bank[1].active);
        assert(slots.slots[248] == 0xc0u && slots.slots[254] == 0u);
        assert(slots.slots[8 + 4] == 78u && slots.slots[16 + 4] == 25u &&
               slots.slots[24 + 4] == 25u);
        /* A death redraw opens the same passage without retiring a ring slot. */
        {
            uint8_t redraw_map[2048];
            memcpy(redraw_map, map, sizeof(redraw_map));
            redraw_map[12 * 64 + 20] = 0xa3u;
            CaptivePassageRecord redraw_bank[4] = {
                {0x0c14u, 2u, 3u, 1u}, {0x0c14u, 1u, 4u, 1u},
                {UINT16_MAX, 255u, 255u, 0u}, {UINT16_MAX, 255u, 255u, 0u}};
            CaptiveCappoPlacementSlots redraw_slots;
            assert(captive_cappo_placement_reset(&redraw_slots, 0u));
            CaptivePlacementPassages redraw = passages;
            redraw.records = redraw_bank;
            assert(captive_cappo_redraw_passage(&redraw_slots, 0x0c14u, module, size,
                                               redraw_map, &party, &redraw));
            assert(redraw_map[12 * 64 + 20] == 0xa1u && !redraw_bank[0].active);
            assert(redraw_slots.slots[8u + 4u] == 78u &&
                   redraw_slots.slots[redraw_slots.cursor + 4u] == 25u);
            assert(redraw_slots.slots[8u + 6u] == 0x14u);
        }
        /* Pending redraw appends its own record before the passage writes. */
        assert(captive_cappo_placement_reset(&slots, 0u));
        memcpy(slots.slots + 248u, expiring, 8u);
        slots.slots[253] = 0x10u;
        slots.slots[254] = 4u;
        map[12 * 64 + 20] = 0xa3u;
        bank[0] = (CaptivePassageRecord){0x0c14u, 2u, 3u, 1u};
        bank[1] = (CaptivePassageRecord){0x0c14u, 1u, 4u, 1u};
        assert(captive_cappo_placement_expire_pass_with_passages(&slots, 0u, &offset,
            module, size, map, sizeof(map), 3u, NULL, NULL, NULL, &party, &passages));
        assert(map[12 * 64 + 20] == 0xa1u && !bank[0].active && !bank[1].active);
        assert(slots.slots[248] == 0xc0u && slots.slots[254] == 3u);
        assert(slots.slots[16 + 4] == 78u && slots.slots[24 + 4] == 25u &&
               slots.slots[32 + 4] == 25u);
        /* A later unresolved slot rolls back the map, ring and bank. */
        assert(captive_cappo_placement_reset(&slots, 0u));
        memcpy(slots.slots, expiring, 8u);
        const uint8_t unresolved[8] = {25, 12, 0x30, 0, 0, 0, 1, 0};
        memcpy(slots.slots + 8u, unresolved, 8u);
        map[12 * 64 + 20] = 0x22u;
        map[12 * 64 + 25] = 0x31u;
        bank[0] = (CaptivePassageRecord){0x0c14u, 2u, 3u, 1u};
        CaptiveCappoPlacementSlots saved_slots = slots;
        CaptivePassageRecord saved_bank[4];
        memcpy(saved_bank, bank, sizeof(bank));
        assert(!captive_cappo_placement_expire_pass_with_passages(&slots, 0u, &offset,
            module, size, map, sizeof(map), 3u, NULL, NULL, NULL, &party, &passages));
        assert(!memcmp(&slots, &saved_slots, sizeof(slots)) &&
               !memcmp(bank, saved_bank, sizeof(bank)) && map[12 * 64 + 20] == 0x22u);
        /* An occupied or unknown group lookup must leave the opening pending. */
        assert(captive_cappo_placement_reset(&slots, 0u));
        memcpy(slots.slots, expiring, 8u);
        saved_slots = slots;
        uint8_t occupied[20] = {20, 12, 16, 0};
        memcpy(occupied + 16, groups, 4);
        passages.groups = occupied;
        passages.groups_size = sizeof(occupied);
        assert(!captive_cappo_placement_expire_pass_with_passages(&slots, 0u, &offset,
            module, size, map, sizeof(map), 3u, NULL, NULL, NULL, &party, &passages));
        assert(!memcmp(&slots, &saved_slots, sizeof(slots)) && map[12 * 64 + 20] == 0x22u);
        /* 98E8 chooses the horizontal neighbour first on a diagonal.
         * A group at that intermediate position still needs 8933. */
        module[data + 0x9c7cu] = 0xffu;
        party.position = 0x0b13u;
        occupied[0] = 19u;
        passages.groups = occupied;
        assert(!captive_cappo_placement_expire_pass_with_passages(&slots, 0u, &offset,
            module, size, map, sizeof(map), 3u, NULL, NULL, NULL, &party, &passages));
        assert(!memcmp(&slots, &saved_slots, sizeof(slots)));
        passages.groups = groups;
        passages.groups_size = sizeof(groups);
        assert(captive_cappo_placement_expire_pass_with_passages(&slots, 0u, &offset,
            module, size, map, sizeof(map), 3u, NULL, NULL, NULL, &party, &passages));
        assert(map[12 * 64 + 20] == 0x20u);
        /* 29F3 marks the group even when 93D9 finds no matching instance.
         * No effect RNG is consumed on the 8A09 return. */
        assert(captive_cappo_placement_reset(&slots, 0u));
        memcpy(slots.slots, expiring, 8u);
        map[12 * 64 + 20] = 0x22u;
        party.position = 0x0a12u;
        occupied[0] = 20u;
        occupied[1] = 12u;
        occupied[5] = 0x02u;
        occupied[9] = 7u;
        module[data + 0x9c79u] = 4u;
        module[data + 0x9c98u] = 0x00u;
        module[data + 0x9c99u] = 0x03u;
        module[data + 0x300u] = 0u;
        module[data + 0x301u] = 3u;
        uint8_t dispatch = 0x21u;
        passages.groups = occupied;
        passages.groups_size = sizeof(occupied);
        passages.dispatch_state = &dispatch;
        /* A later failure must also roll back the header and dispatch. */
        memcpy(slots.slots + 8u, unresolved, 8u);
        map[12 * 64 + 25] = 0x31u;
        assert(!captive_cappo_placement_expire_pass_with_passages(&slots, 0u, &offset,
            module, size, map, sizeof(map), 3u, NULL, NULL, NULL, &party, &passages));
        assert(occupied[5] == 0x02u && dispatch == 0x21u && map[12 * 64 + 20] == 0x22u);
        assert(captive_cappo_placement_reset(&slots, 0u));
        memcpy(slots.slots, expiring, 8u);
        module[data + 0x301u] = 7u;
        assert(!captive_cappo_placement_expire_pass_with_passages(&slots, 0u, &offset,
            module, size, map, sizeof(map), 3u, NULL, NULL, NULL, &party, &passages));
        assert(occupied[5] == 0x02u && dispatch == 0x21u);
        module[data + 0x301u] = 3u;
        assert(captive_cappo_placement_expire_pass_with_passages(&slots, 0u, &offset,
            module, size, map, sizeof(map), 3u, NULL, NULL, NULL, &party, &passages));
        assert(occupied[5] == 0x16u && dispatch == 0xa1u && map[12 * 64 + 20] == 0x20u);
        /* Matching instances can also take 8D1A without applying damage.
         * A hit still requires the external continuation and rolls back. */
        assert(captive_cappo_placement_reset(&slots, 0u));
        memcpy(slots.slots, expiring, 8u);
        map[12 * 64 + 20] = 0x22u;
        occupied[5] = 2u;
        dispatch = 0u;
        uint16_t selector_rng = 0u, effect_rng = 0x8000u;
        CaptiveGroupFeedback feedback = {0};
        passages.feedback = &feedback;
        passages.selector_random = &selector_rng;
        passages.effect_random = &effect_rng;
        module[data + 0x301u] = 7u;
        assert(!captive_cappo_placement_expire_pass_with_passages(&slots, 0u, &offset,
            module, size, map, sizeof(map), 3u, NULL, NULL, NULL, &party, &passages));
        assert(selector_rng == 0u && effect_rng == 0x8000u && occupied[5] == 2u);
        effect_rng = 0u;
        assert(captive_cappo_placement_expire_pass_with_passages(&slots, 0u, &offset,
            module, size, map, sizeof(map), 3u, NULL, NULL, NULL, &party, &passages));
        assert(selector_rng == 0x29u && effect_rng == 0x29u);
        assert(occupied[5] == 0x1eu && dispatch == 0x80u);
        /* A surviving hit changes health and queues the aggregate damage. */
        assert(captive_cappo_placement_reset(&slots, 0u));
        memcpy(slots.slots, expiring, 8u);
        map[12 * 64 + 20] = 0x22u;
        occupied[5] = 2u;
        occupied[8] = 6u;
        occupied[10] = 0x60u; occupied[11] = 0xeau;
        dispatch = 0u; selector_rng = 0u; effect_rng = 0x8000u;
        assert(captive_cappo_placement_expire_pass_with_passages(&slots, 0u, &offset,
            module, size, map, sizeof(map), 3u, NULL, NULL, NULL, &party, &passages));
        assert(occupied[8] == 7u && (occupied[10] != 0x60u || occupied[11] != 0xeau));
        assert(feedback.count == 1u && feedback.entries[0].position == 0x0c14u &&
               feedback.entries[0].damage > 0u);
        CaptiveGroupFeedbackEntry damage_entry;
        assert(captive_cappo_group_feedback_pop(&feedback, &damage_entry));
        assert(feedback.count == 0u && feedback.head == 1u);
        /* Selector 1 forces a hit even when the ordinary accuracy roll
         * would miss. The non-party group must still receive damage. */
        assert(captive_cappo_placement_reset(&slots, 0u));
        memcpy(slots.slots, expiring, 8u);
        map[12 * 64 + 20] = 0x22u;
        module[data + 0x9c79u] = 1u;
        module[data + 0x9c92u] = 0x00u;
        module[data + 0x9c93u] = 0x03u;
        occupied[5] = 2u; occupied[8] = 6u;
        occupied[10] = 0x60u; occupied[11] = 0xeau;
        selector_rng = effect_rng = 0u;
        assert(captive_cappo_placement_expire_pass_with_passages(&slots, 0u, &offset,
            module, size, map, sizeof(map), 3u, NULL, NULL, NULL, &party, &passages));
        assert(occupied[8] == 7u && occupied[10] == 0x5eu && occupied[11] == 0xeau);
        assert(feedback.count == 1u && effect_rng == 0x29u);
        assert(captive_cappo_group_feedback_pop(&feedback, &damage_entry));
        module[data + 0x9c79u] = 4u;
        /* A lethal continuation still rolls back all staged effects. */
        assert(captive_cappo_placement_reset(&slots, 0u));
        memcpy(slots.slots, expiring, 8u);
        map[12 * 64 + 20] = 0x22u;
        occupied[5] = 2u; occupied[8] = 6u; occupied[10] = occupied[11] = 0u;
        selector_rng = 0u; effect_rng = 0x8000u;
        assert(!captive_cappo_placement_expire_pass_with_passages(&slots, 0u, &offset,
            module, size, map, sizeof(map), 3u, NULL, NULL, NULL, &party, &passages));
        assert(occupied[8] == 6u && feedback.count == 0u && selector_rng == 0u && effect_rng == 0x8000u);
        /* 8A72's MUL leaves a signed DL for 93D9. In this case
         * 8AB0 skips 8D92, leaving the effect stream untouched. */
        assert(captive_cappo_placement_reset(&slots, 0u));
        memcpy(slots.slots, expiring, 8u);
        map[12 * 64 + 20] = 0x22u;
        occupied[5] = 2u;
        dispatch = 0u;
        selector_rng = effect_rng = 0x8000u;
        assert(captive_cappo_placement_expire_pass_with_passages(&slots, 0u, &offset,
            module, size, map, sizeof(map), 3u, NULL, NULL, NULL, &party, &passages));
        assert(selector_rng == 0x8029u && effect_rng == 0x8000u);
        assert(occupied[5] == 0x16u && dispatch == 0x80u);
        /* Two matches share the group RNG step. The first 8D92
         * return leaves a signed DL, so the second match is skipped. */
        uint8_t pair[28] = {20u, 12u, 24u, 0u, 0u, 2u};
        pair[9] = pair[17] = 7u;
        memcpy(pair + 24u, groups, 4u);
        passages.groups = pair;
        passages.groups_size = sizeof(pair);
        assert(captive_cappo_placement_reset(&slots, 0u));
        memcpy(slots.slots, expiring, 8u);
        map[12 * 64 + 20] = 0x22u;
        selector_rng = effect_rng = 0u;
        assert(captive_cappo_placement_expire_pass_with_passages(&slots, 0u, &offset,
            module, size, map, sizeof(map), 3u, NULL, NULL, NULL, &party, &passages));
        assert(selector_rng == 0x29u && effect_rng == 0x29u && pair[5] == 0x1eu);
        free(module);
    }
    {
        const size_t data = 0x0e3fu * 16u;
        const size_t size = data + 0xa162u;
        uint8_t *module = calloc(size, 1u);
        assert(module);
        const uint8_t order[4] = {0, 1, 2, 3};
        memcpy(module + data + 0x5e28u, order, 4);
        module[data + 0x9c0cu + 27u] = 0x86u;
        module[data + 0x9c91u] = 0x10u;
        module[data + 0x9c9du] = 0x11u;
        module[data + 0x1001u] = 0u;
        module[data + 0x1101u] = 0xffu;
        CaptivePlacementParty party = {0x0305u, 0u, {0, 1, 2, 3}, 0u};
        const uint8_t record[8] = {4, 3, 0x6c, 0, 0, 0xc0, 4, 0};
        uint8_t map[2048] = {0};
        map[3 * 64 + 4] = 0x20u;
        map[3 * 64 + 5] = 0xa0u;
        CaptiveCappoPlacementSlots slots;
        assert(captive_cappo_placement_reset(&slots, 0u));
        memcpy(slots.slots, record, 8);
        size_t offset;
        CaptivePlacementDeferredReason reason;
        assert(captive_cappo_placement_expire_pass_with_party(&slots, 0u, &offset,
            module, size, map, sizeof(map), 3u, NULL, &reason, NULL, &party));
        assert(slots.slots[0] == 5u && (slots.slots[5] & 15u) == 6u);
        assert(captive_cappo_placement_reset(&slots, 0u));
        memcpy(slots.slots, record, 8);
        module[data + 0x1001u] = 0xffu;
        module[data + 0x1101u] = 0u;
        assert(!captive_cappo_placement_expire_pass_with_party(&slots, 0u, &offset,
            module, size, map, sizeof(map), 3u, NULL, &reason, NULL, &party));
        assert(reason == CAPTIVE_PLACEMENT_REASON_DESTINATION_MARKER);
        assert(!memcmp(slots.slots, record, 8));
        free(module);
    }
    {
        const size_t data = 0x0e3fu * 16u;
        const size_t size = data + 0xa162u;
        uint8_t *module = calloc(size, 1u);
        assert(module);
        module[data + 0xa15fu] = 0x6fu;
        for (unsigned direction = 0u; direction < 4u; ++direction) {
            uint8_t map[2048] = {0};
            CaptiveCappoPlacementSlots slots;
            assert(captive_cappo_placement_reset(&slots, 0u));
            const uint8_t record[8] = {
                direction == 1u ? 0u : direction == 3u ? 63u : 20u,
                direction == 0u ? 0u : direction == 2u ? 31u : 12u,
                0x70u, 0u, 0u, (uint8_t)(direction << 6u), 4u, 0u
            };
            module[data + 0x9c0cu + 9u * direction] = 0x80u;
            memcpy(slots.slots, record, sizeof(record));
            size_t offset;
            CaptivePlacementDeferredReason reason;
            assert(captive_cappo_placement_expire_pass_at_party(&slots, 0u, &offset,
                module, size, map, sizeof(map), 3u, NULL, &reason, NULL, UINT16_MAX, 0u));
            assert(slots.slots[0] == 0xc0u && slots.slots[1] == 0xc0u);
            assert(slots.cursor == 8u && slots.slots[8] == record[0] &&
                   slots.slots[9] == record[1] && slots.slots[14] == 1u);
            assert(captive_cappo_placement_reset(&slots, 0u));
            memcpy(slots.slots, record, sizeof(record));
            module[data + 0x1321u] = 1u;
            assert(!captive_cappo_placement_expire_pass_at_party(&slots, 0u, &offset,
                module, size, map, sizeof(map), 3u, NULL, &reason, NULL, UINT16_MAX, 0u));
            assert(!memcmp(slots.slots, record, sizeof(record)));
            module[data + 0x1321u] = 0u;
        }
        free(module);
    }
    {
        const size_t data = 0x0e3fu * 16u;
        const size_t size = data + 0xa162u;
        uint8_t *module = calloc(size, 1u);
        uint8_t map[2048] = {0};
        assert(module);
        module[data + 0xa15fu] = 0x6fu;
        module[data + 0x9c0cu + 11u] = 10u;
        CaptiveCappoPlacementSlots slots;
        assert(captive_cappo_placement_reset(&slots, 0u));
        const uint8_t record[8] = {62, 3, 0x70, 0, 0, 0x42, 4, 0};
        memcpy(slots.slots, record, sizeof(record));
        map[254] = 0xa0u;
        size_t offset;
        CaptivePlacementDeferredReason reason;
        assert(captive_cappo_placement_expire_pass_at_party(&slots, 0u, &offset,
            module, size, map, sizeof(map), 3u, NULL, &reason, NULL, 0x033eu, 0u));
        assert(reason == CAPTIVE_PLACEMENT_REASON_NONE && slots.cursor == 8u);
        assert(slots.slots[5] == 0x4au && slots.slots[6] == 1u && map[254] == 0xa0u);
        assert(slots.slots[8] == 62u && slots.slots[9] == 3u &&
               slots.slots[10] == 0x6fu && slots.slots[14] == 1u);
        for (unsigned source = 0x67u; source <= 0x6eu; ++source) {
            assert(captive_cappo_placement_reset(&slots, 0u));
            memcpy(slots.slots, record, sizeof(record));
            slots.slots[2] = (uint8_t)source;
            assert(captive_cappo_placement_expire_pass_at_party(&slots, 0u, &offset,
                module, size, map, sizeof(map), 3u, NULL, &reason, NULL, 0x033eu, 0u));
            if (source == 0x6du || source == 0x6eu)
                assert(slots.slots[6] == 3u && slots.cursor == 0u);
            else
                assert(slots.slots[6] == 1u && slots.slots[10] == 0x6fu && slots.cursor == 8u);
        }
        assert(captive_cappo_placement_reset(&slots, 0u));
        memcpy(slots.slots, record, sizeof(record));
        assert(captive_cappo_placement_expire_pass_at_party(&slots, 0u, &offset,
            module, size, map, sizeof(map), 3u, NULL, &reason, NULL, 0x043eu, 0u));
        assert(slots.slots[5] == 0x4au && slots.slots[6] == 3u && map[254] == 0xa0u);
        free(module);
    }
    {
        const size_t data = 0x0e3fu * 16u;
        const size_t table = data + 0x9c0cu;
        const size_t size = data + 0xa162u;
        uint8_t *module = calloc(size, 1u);
        uint8_t map[2048] = {0};
        assert(module);
        for (unsigned d = 0; d < 4; ++d) {
            const uint8_t row[4] = {0, 2, 6, 8};
            memcpy(module + data + 0x5e28u + 4u * d, row, 4);
        }
        size_t pointer = data + 0x9c90u + 20u;
        module[pointer] = 0x00u;
        module[pointer + 1u] = 0x10u;
        module[data + 0x9c90u] = 0x00u;
        module[data + 0x9c91u] = 0x10u;
        module[data + 0x1001u] = 0xffu;
        module[table] = 10u;
        module[table + 27u] = 0x8au;
        for (unsigned moving = 0; moving < 2; ++moving) {
            CaptiveCappoPlacementSlots slots;
            assert(captive_cappo_placement_reset(&slots, 0u));
            const uint8_t record[8] = {4, 3, 0x22, 0, 0, moving ? 0xc0 : 0, 4, 0};
            memcpy(slots.slots, record, 8);
            memset(map, 0, sizeof(map));
            map[3u * 64u + 4u + moving] = 0xa0u;
            size_t offset;
            CaptivePlacementDeferredReason reason;
            uint16_t party = (uint16_t)(0x0304u + moving);
            assert(!captive_cappo_placement_expire_pass_at_party(&slots, 0, &offset,
                module, size, map, sizeof(map), 3, NULL, &reason, NULL, UINT16_MAX, 4u));
            assert(captive_cappo_placement_expire_pass_at_party(&slots, 0, &offset,
                module, size, map, sizeof(map), 3, NULL, &reason, NULL, party, 4u));
            assert(slots.slots[0] == 4u + moving && slots.slots[5] == (moving ? 0xcau : 10u)
                && slots.slots[6] == 3u && map[3u * 64u + 4u + moving] == 0xa0u);
        }
        module[pointer] = 0u;
        module[data + 0x1001u] = 2u;
        CaptiveCappoPlacementSlots slots;
        assert(captive_cappo_placement_reset(&slots, 0u));
        const uint8_t record[8] = {4, 3, 0x22, 0, 0, 0, 4, 0};
        memcpy(slots.slots, record, 8);
        memset(map, 0, sizeof(map));
        map[196] = 0xa0u;
        size_t offset;
        assert(!captive_cappo_placement_expire_pass_at_party(&slots, 0, &offset,
            module, size, map, sizeof(map), 3, NULL, NULL, NULL, 0x0304u, 4u));
        assert(!memcmp(slots.slots, record, 8));
        /* Only the first facing has a matching party selector. */
        module[data + 0x5e28u] = 2u;
        memset(module + data + 0x5e2cu, 0, 4u);
        module[data + 0x1001u] = 2u;
        module[table] = 10u;
        module[data + 0x9c90u] = 0u;
        module[data + 0x9c91u] = 0x10u;
        assert(captive_cappo_placement_expire_pass_at_party(&slots, 0, &offset,
            module, size, map, sizeof(map), 3, NULL, NULL, NULL, 0x0305u, 0u));
        assert(slots.slots[6] == 3u && map[196] == 0xa0u);
        memcpy(slots.slots, record, 8);
        assert(!captive_cappo_placement_expire_pass_at_party(&slots, 0, &offset,
            module, size, map, sizeof(map), 3, NULL, NULL, NULL, 0x0304u, 0u));
        assert(captive_cappo_placement_expire_pass_at_party(&slots, 0, &offset,
            module, size, map, sizeof(map), 3, NULL, NULL, NULL, 0x0304u, 1u));
        assert(slots.slots[6] == 3u && map[196] == 0xa0u);
        /* The matching display position belongs to physical slot 2. A
         * disconnected slot must not intercept the placement. */
        CaptivePlacementParty party = {0x0304u, 0u, {3u, 2u, 1u, 0u}, 0u};
        const uint8_t order_row[4] = {0u, 2u, 6u, 8u};
        memcpy(module + data + 0x5e28u, order_row, sizeof(order_row));
        memcpy(slots.slots, record, 8);
        assert(!captive_cappo_placement_expire_pass_with_party(&slots, 0, &offset,
            module, size, map, sizeof(map), 3, NULL, NULL, NULL, &party));
        party.inactive_mask = 1u << 2;
        assert(captive_cappo_placement_expire_pass_with_party(&slots, 0, &offset,
            module, size, map, sizeof(map), 3, NULL, NULL, NULL, &party));
        assert(slots.slots[6] == 3u);
        /* 4CFC stores the table result before 4E76 calls 8933. */
        const uint8_t selected[8] = {4, 3, 0x22, 0, 0, 5, 4, 0};
        memcpy(slots.slots, selected, sizeof(selected));
        module[table + 5u] = 10u;
        module[data + 0x9c90u + 10u] = 0u;
        module[data + 0x9c91u + 10u] = 0x11u;
        module[data + 0x9c90u + 20u] = 0u;
        module[data + 0x9c91u + 20u] = 0x10u;
        module[data + 0x1100u] = 0u;
        module[data + 0x1101u] = 0xffu;
        module[data + 0x1001u] = 2u;
        party.inactive_mask = 0u;
        assert(!captive_cappo_placement_expire_pass_with_party(&slots, 0, &offset,
            module, size, map, sizeof(map), 3, NULL, NULL, NULL, &party));
        assert(!memcmp(slots.slots, selected, sizeof(selected)));
        memcpy(slots.slots, selected, sizeof(selected));
        module[data + 0x1101u] = 2u;
        module[data + 0x1001u] = 0xffu;
        assert(captive_cappo_placement_expire_pass_with_party(&slots, 0, &offset,
            module, size, map, sizeof(map), 3, NULL, NULL, NULL, &party));
        assert(slots.slots[6] == 3u);
        /* Live hits receive the selected list and decremented timer. A
         * rejected handler must leave the entire placement ring unchanged. */
        CaptivePassageRecord bank[4] = {0};
        HitCheck hit = {.accept = false};
        CaptivePlacementPassages effects = {.records = bank, .party_hit = check_party_hit,
                                             .party_hit_context = &hit};
        const uint8_t selected_hit[8] = {4, 3, 0x70, 9, 0, 5, 4, 0};
        memset(slots.slots, 0x80, sizeof(slots.slots));
        slots.cursor = 240u;
        module[data + 0xa15fu] = 0x6fu; /* appended redraw skips selection */
        memcpy(slots.slots, selected_hit, sizeof(selected_hit));
        map[196] = 0xa0u;
        module[data + 0x1001u] = 2u;
        assert(!captive_cappo_placement_expire_pass_with_passages(&slots, 0, &offset,
            module, size, map, sizeof(map), 3, NULL, NULL, NULL, &party, &effects));
        assert(hit.calls == 1u && hit.selector == 10u && hit.damage == 3u);
        assert(hit.source_type == 0x70u && hit.source_variant == 9u);
        assert(!memcmp(slots.slots, selected_hit, sizeof(selected_hit)));
        hit.accept = true;
        assert(captive_cappo_placement_expire_pass_with_passages(&slots, 0, &offset,
            module, size, map, sizeof(map), 3, NULL, NULL, NULL, &party, &effects));
        assert(hit.calls == 2u && slots.slots[6] == 1u);
        free(module);
    }
    {
        const size_t data = 0x0e3fu * 16u + 0xa15eu;
        uint8_t *module = calloc(data + 4u, 1u);
        uint8_t map[2048] = {0};
        assert(module);
        module[data + 1u] = 0x6fu;
        module[data + 2u] = 0x12u;
        module[data + 3u] = 0x34u;
        CaptiveCappoPlacementSlots slots;
        assert(captive_cappo_placement_reset(&slots, 0u));
        const uint8_t pending[8] = {4, 3, 0x69, 0x81, 0, 0x55, 255, 0};
        memcpy(slots.slots + 248u, pending, 8u);
        size_t deferred;
        assert(captive_cappo_placement_expire_pass_on_map(&slots, 0u, &deferred,
            module, data + 4u, map, sizeof(map), 3u, NULL));
        const uint8_t appended[8] = {4, 3, 0x6f, 0x12, 0x34, 0x45, 2, 0};
        assert(slots.cursor == 8u && !memcmp(slots.slots + 8u, appended, 8u));
        assert(slots.slots[248] == 0xc0u && slots.slots[249] == 0xc0u &&
               slots.slots[251] == 1u && slots.slots[253] == 0x45u &&
               slots.slots[254] == 254u);
        assert(captive_cappo_placement_reset(&slots, 0u));
        const uint8_t low_pending[8] = {4, 3, 0x22, 0x81, 0, 0x55, 2, 0};
        memcpy(slots.slots + 248u, low_pending, 8u);
        map[196] = 0x1bu;
        CaptiveStepRecords steps;
        captive_step_records_init(&steps);
        steps.code_1b[0].position = 0x0304u;
        assert(captive_cappo_placement_expire_pass_on_map(&slots, 0u, &deferred,
            module, data + 4u, map, sizeof(map), 3u, &steps));
        assert(steps.code_1b[0].position == 0x0304u && map[196] == 0x1bu);
        assert(slots.slots[248] == 0xc0u && slots.slots[249] == 0xc0u &&
               slots.slots[251] == 0x81u && slots.slots[254] == 1u);
        assert(captive_cappo_placement_reset(&slots, 0u));
        module[0x0e3fu * 16u + 0x9c0cu] = 0x80u;
        const uint8_t blocked[8] = {20, 12, 0x69, 0x81, 0, 0, 4, 0};
        memcpy(slots.slots + 248u, blocked, 8u);
        map[12u * 64u + 20u] = 0x20u;
        map[11u * 64u + 20u] = 0x80u;
        assert(captive_cappo_placement_expire_pass_on_map(&slots, 0u, &deferred,
            module, data + 4u, map, sizeof(map), 3u, NULL));
        assert(slots.cursor == 8u && slots.slots[8] == 20u && slots.slots[9] == 12u &&
               slots.slots[10] == 0x6fu && slots.slots[14] == 2u);
        assert(slots.slots[248] == 0xc0u && slots.slots[249] == 0xc0u &&
               slots.slots[251] == 1u && slots.slots[254] == 3u &&
               map[11u * 64u + 20u] == 0x80u);
        /* Low records retain byte 3 on the rejected-step redraw path. */
        for (unsigned code = 0x22u; code <= 0x60u; code += 0x3eu) {
            assert(captive_cappo_placement_reset(&slots, 0u));
            const uint8_t low[8] = {20, 12, (uint8_t)code, 0x81, 0, 0, 4, 0};
            memcpy(slots.slots + 248u, low, 8u);
            map[12u * 64u + 20u] = 2u;
            assert(captive_cappo_placement_expire_pass_on_map(&slots, 0u, &deferred,
                module, data + 4u, map, sizeof(map), 3u, NULL));
            assert(slots.slots[251] == 0x81u && slots.slots[254] == 3u);
            if (code == 0x60u) {
                assert(slots.cursor == 0u && slots.slots[248] == 20u && slots.slots[253] == 0x80u);
            } else {
                assert(slots.cursor == 8u && slots.slots[248] == 0xc0u && slots.slots[8] == 20u);
            }
        }
        map[12u * 64u + 20u] = 0x20u;
        /* 6Ch toggles its redraw flag in place, while 6Dh appends a redraw. */
        for (unsigned code = 0x6cu; code <= 0x6du; ++code) {
            assert(captive_cappo_placement_reset(&slots, 0u));
            const uint8_t high[8] = {20, 12, (uint8_t)code, 0x81, 0, 0, 4, 0};
            memcpy(slots.slots + 248u, high, 8u);
            assert(captive_cappo_placement_expire_pass_on_map(&slots, 0u, &deferred,
                module, data + 4u, map, sizeof(map), 3u, NULL));
            assert(slots.slots[254] == 3u && slots.slots[251] == 1u);
            if (code == 0x6cu) {
                assert(slots.cursor == 0u && slots.slots[248] == 20u &&
                       slots.slots[253] == 0x80u);
            } else {
                assert(slots.cursor == 8u && slots.slots[248] == 0xc0u &&
                       slots.slots[249] == 0xc0u && slots.slots[8] == 20u);
            }
        }
        /* 19h resumes with different register values for selector 4 and
         * the direction-table match. */
        for (unsigned source = 0u; source < 3u; ++source)
        for (unsigned selector = 1u; selector <= 4u; selector += 3u) {
            assert(captive_cappo_placement_reset(&slots, 0u));
            size_t table = 0x0e3fu * 16u + 0x9c0cu;
            module[table + selector] = 0x87u;
            module[0x0e3fu * 16u + 0x9c3au] = 1u;
            const uint8_t sources[] = {0x69u, 0x70u, 0x72u};
            const uint8_t special[8] = {20, 12, sources[source], 0x81, 0,
                (uint8_t)(0x20u | selector), 4, 0};
            memcpy(slots.slots + 248u, special, 8u);
            map[11u * 64u + 20u] = 0x19u;
            assert(captive_cappo_placement_expire_pass_on_map(&slots, 0u, &deferred,
                module, data + 4u, map, sizeof(map), 3u, NULL));
            assert(slots.slots[248] == 20u && slots.slots[249] == (selector == 4u ? 11u : 0u) &&
                   slots.slots[253] == 0x27u && slots.slots[254] == 3u);
            assert(slots.slots[251] == 1u && map[11u * 64u + 20u] == 0x19u);
        }
        /* 1Bh clears the first free step-bank position only when no
         * matching position exists. The placement redraw stays at its origin. */
        for (unsigned matching = 0u; matching < 2u; ++matching) {
            assert(captive_cappo_placement_reset(&slots, 0u));
            captive_step_records_init(&steps);
            if (matching) {
                steps.code_1b[0].position = 0x0b14u;
                steps.code_1b[0].state = 0u;
            }
            const uint8_t special[8] = {20, 12, 0x69, 0x81, 0, 0x24, 4, 0};
            memcpy(slots.slots + 248u, special, 8u);
            map[11u * 64u + 20u] = 0x1bu;
            assert(captive_cappo_placement_expire_pass_on_map(&slots, 0u, &deferred,
                module, data + 4u, map, sizeof(map), 3u, &steps));
            assert(steps.code_1b[0].position == (matching ? 0x0b14u : 0u));
            assert(slots.slots[8] == 20u && slots.slots[9] == 12u);
        }
        free(module);
    }
    {
        CaptiveStepRecord step = {0x0303u, 3u, 0x10u};
        uint8_t cell = 0x57u;
        captive_step_record_50_idle_tick(&step);
        assert(step.flags == 0u && step.state == 0x1eu);
        for (unsigned i = 0u; i < 31u; ++i)
            assert(captive_step_record_50_countdown(&step, &cell));
        assert(step.position == 0xffffu && step.state == 0xffu &&
               step.flags == 0u && cell == 0x47u);
        step = (CaptiveStepRecord){0x0303u, 1u, 5u};
        cell = 0xd7u;
        assert(!captive_step_record_50_countdown(&step, &cell));
        assert(step.state == 1u && cell == 0xd7u);
        step = (CaptiveStepRecord){0x0303u, 0u, 1u};
        assert(!captive_step_record_50_countdown(&step, &cell));
    }
    {
        const size_t table = 0x0e3fu * 16u + 0x9c0cu;
        uint8_t *module = calloc(table + 0x800u, 1u);
        uint8_t map[2048] = {0};
        uint8_t record[8] = {4, 3, 0x22, 0x81, 0, 0x42, 4, 0};
        {
            uint8_t expiring[8] = {4, 3, 0x22, 0x81, 0, 0x52, 1, 0};
            map[3u * 64u + 4u] = 0x93u;
            assert(captive_cappo_placement_expire_on_map(expiring, module, table + 160u,
                map, sizeof(map), 3u, NULL) == CAPTIVE_PLACEMENT_EXPIRED);
            assert(expiring[0] == 0xc0u && expiring[1] == 0xc0u &&
                expiring[3] == 0x81u && expiring[6] == 0u && map[196] == 0x93u);
            expiring[0] = 4u; expiring[1] = 3u; expiring[6] = 1u;
            map[196] = 0x1bu;
            assert(captive_cappo_placement_expire_on_map(expiring, module, table + 160u,
                map, sizeof(map), 3u, NULL) == CAPTIVE_PLACEMENT_DEFERRED);
            assert(expiring[0] == 4u && expiring[6] == 1u);
            CaptiveStepRecords expiry_steps;
            captive_step_records_init(&expiry_steps);
            expiry_steps.code_1b[2].position = 0x0304u;
            assert(captive_cappo_placement_expire_on_map(expiring, module, table + 160u,
                map, sizeof(map), 3u, &expiry_steps) == CAPTIVE_PLACEMENT_EXPIRED);
            assert(expiring[0] == 0xc0u && map[196] == 0x1bu &&
                expiry_steps.code_1b[2].position == 0x0304u);
            expiring[0] = 4u; expiring[1] = 3u; expiring[6] = 1u;
            expiry_steps.code_1b[2].position = 0xffffu;
            assert(captive_cappo_placement_expire_on_map(expiring, module, table + 160u,
                map, sizeof(map), 3u, &expiry_steps) == CAPTIVE_PLACEMENT_EXPIRED);
            assert(expiring[0] == 0xc0u && expiring[6] == 0u);
            expiring[0] = 4u; expiring[1] = 3u; expiring[6] = 1u;
            map[196] = 0xacu;
            assert(captive_cappo_placement_expire_on_map(expiring, module, table + 160u,
                map, sizeof(map), 2u, NULL) == CAPTIVE_PLACEMENT_EXPIRED);
            expiring[0] = 4u; expiring[1] = 3u; expiring[6] = 1u;
            assert(captive_cappo_placement_expire_on_map(expiring, module, table + 160u,
                map, sizeof(map), 3u, NULL) == CAPTIVE_PLACEMENT_EXPIRED);
            assert(expiring[0] == 0xc0u && map[196] == 0xacu);
            map[196] = 0u;
            const uint8_t special_cells[] = {0x1eu, 0x26u, 0x27u};
            const uint8_t special_sources[] = {0x59u, 0x1au, 0x5au};
            for (unsigned i = 0u; i < 3u; ++i) {
                expiring[0] = 4u; expiring[1] = 3u; expiring[6] = 1u;
                expiring[2] = special_sources[i]; map[196] = special_cells[i];
                assert(captive_cappo_placement_expire_on_map(expiring, module, table + 160u,
                    map, sizeof(map), 3u, NULL) == CAPTIVE_PLACEMENT_EXPIRED);
                assert(expiring[0] == 0xc0u && expiring[6] == 0u &&
                    map[196] == (special_cells[i] & 0xfeu));
            }
        }
        assert(module);
        {
            uint8_t positioned[8] = {4, 3, 0x72, 0, 0, 0x42, 4, 0};
            module[table + 11u] = 0x85u;
            map[195] = 0x43u;
            assert(captive_cappo_placement_expire_on_map(positioned, module, table + 160u,
                map, sizeof(map), 3u, NULL) == CAPTIVE_PLACEMENT_UPDATED);
            assert(positioned[0] == 3u && positioned[5] == 0x45u);
            positioned[0] = 4u; positioned[2] = 0x70u;
            positioned[5] = 0x42u; positioned[6] = 4u;
            assert(captive_cappo_placement_expire_on_map(positioned, module, table + 160u,
                map, sizeof(map), 3u, NULL) == CAPTIVE_PLACEMENT_UPDATED);
            assert(positioned[0] == 3u && positioned[5] == 0x55u);
            for (unsigned source = 0x70u; source <= 0x72u; source += 2u) {
                positioned[0] = 4u; positioned[2] = (uint8_t)source;
                positioned[3] = 0x80u; positioned[5] = 0x42u; positioned[6] = 4u;
                map[195] = 0xa2u;
                assert(captive_cappo_placement_expire_on_map(positioned, module, table + 160u,
                    map, sizeof(map), 3u, NULL) == CAPTIVE_PLACEMENT_UPDATED);
                assert(positioned[0] == 3u && positioned[5] == 0x45u && map[195] == 0xa2u);
            }
            CaptiveStepRecords movement_steps;
            captive_step_records_init(&movement_steps);
            positioned[0] = 4u; positioned[2] = 0x70u; positioned[3] = 0u;
            positioned[5] = 0x42u; positioned[6] = 4u; map[195] = 0x47u;
            assert(captive_cappo_placement_expire_on_map(positioned, module, table + 160u,
                map, sizeof(map), 3u, &movement_steps) == CAPTIVE_PLACEMENT_UPDATED);
            assert(positioned[0] == 3u && positioned[5] == 0x55u && map[195] == 0x57u &&
                movement_steps.code_50[0].position == 0x0303u);
            captive_step_records_init(&movement_steps);
            positioned[0] = 4u; positioned[5] = 0x42u; positioned[6] = 4u;
            map[195] = 0x48u;
            assert(captive_cappo_placement_expire_on_map(positioned, module, table + 160u,
                map, sizeof(map), 3u, &movement_steps) == CAPTIVE_PLACEMENT_UPDATED);
            assert(positioned[0] == 3u && positioned[5] == 0xc5u && map[195] == 0x58u &&
                movement_steps.code_50[0].position == 0x0303u);
            const uint8_t sources[] = {0x22u, 0x66u, 0x69u, 0x6cu};
            for (unsigned i = 0u; i < sizeof(sources); ++i) {
                captive_step_records_init(&movement_steps);
                positioned[0] = 4u; positioned[2] = sources[i]; positioned[3] = 0u;
                positioned[5] = 0x42u; positioned[6] = 4u; map[195] = 0x48u;
                assert(captive_cappo_placement_expire_on_map(positioned, module, table + 160u,
                    map, sizeof(map), 3u, &movement_steps) == CAPTIVE_PLACEMENT_UPDATED);
                assert(positioned[0] == 3u && positioned[5] == 0xc5u && map[195] == 0x58u);
            }
            positioned[0] = 4u; positioned[5] = 0x42u; positioned[6] = 4u;
            assert(captive_cappo_placement_expire_on_map(positioned, module, table + 160u,
                map, sizeof(map), 3u, &movement_steps) == CAPTIVE_PLACEMENT_UPDATED);
            assert(positioned[0] == 3u && positioned[5] == 0xc5u && map[195] == 0x58u &&
                movement_steps.code_50[0].position == 0x0303u);
            map[195] = 0u;
        }
        module[table + 11u] = 5u;
        {
            uint8_t positioned[8] = {4, 3, 0x70, 0x81, 0, 0x42, 4, 0};
            assert(captive_cappo_placement_expire_on_map(positioned, module, table + 160u,
                map, sizeof(map), 3u, NULL) == CAPTIVE_PLACEMENT_UPDATED);
            assert(positioned[0] == 4u && positioned[1] == 3u && positioned[3] == 1u &&
                   positioned[5] == 0x45u && positioned[6] == 3u);
        }
        map[3u * 64u + 4u] = 0x80u;
        assert(captive_cappo_placement_expire_on_map(record, module, table + 160u,
            map, sizeof(map), 3u, NULL) == CAPTIVE_PLACEMENT_DEFERRED);
        assert(record[3] == 0x81u && record[5] == 0x42u && record[6] == 4u);
        map[3u * 64u + 4u] = 0u;
        assert(captive_cappo_placement_expire_on_map(record, module, table + 160u,
            map, sizeof(map), 3u, NULL) == CAPTIVE_PLACEMENT_UPDATED);
        assert(record[3] == 0x81u && record[5] == 0x45u && record[6] == 3u);
        record[5] = 0x42u;
        record[6] = 4u;
        module[table + 11u] = 0x87u;
        {
            uint8_t positioned[8] = {4, 3, 0x70, 0x81, 0, 0x42, 4, 0};
            map[195] = 0x23u;
            assert(captive_cappo_placement_expire_on_map(positioned, module, table + 160u,
                map, sizeof(map), 3u, NULL) == CAPTIVE_PLACEMENT_UPDATED);
            assert(positioned[0] == 3u && positioned[5] == 0x47u && positioned[6] == 3u);
            map[195] = 0u;
        }
        map[3u * 64u + 4u] = 0x80u;
        map[3u * 64u + 3u] = 0x20u;
        assert(captive_cappo_placement_expire_on_map(record, module, table + 160u,
            map, sizeof(map), 3u, NULL) == CAPTIVE_PLACEMENT_UPDATED);
        assert(record[0] == 3u && record[1] == 3u && record[5] == 0x47u && record[6] == 3u);
        record[0] = 4u;
        record[5] = 0x42u;
        record[6] = 4u;
        map[3u * 64u + 3u] = 0x2Eu;
        assert(captive_cappo_placement_expire_on_map(record, module, table + 160u,
            map, sizeof(map), 3u, NULL) == CAPTIVE_PLACEMENT_DEFERRED);
        assert(captive_cappo_placement_expire_on_map(record, module, table + 160u,
            map, sizeof(map), 1u, NULL) == CAPTIVE_PLACEMENT_UPDATED);
        assert(record[0] == 3u && record[5] == 0x47u && record[6] == 3u);
        record[0] = 4u;
        record[5] = 0x42u;
        record[6] = 4u;
        map[3u * 64u + 3u] = 0x43u;
        assert(captive_cappo_placement_expire_on_map(record, module, table + 160u,
            map, sizeof(map), 3u, NULL) == CAPTIVE_PLACEMENT_UPDATED);
        assert(record[0] == 3u && record[5] == 0x57u && record[6] == 3u);
        record[0] = 4u;
        record[5] = 0x42u;
        record[6] = 4u;
        map[3u * 64u + 3u] = 0x53u;
        CaptiveStepRecords steps;
        captive_step_records_init(&steps);
        steps.code_50[0] = (CaptiveStepRecord){0x0303u, 1u, 0u};
        assert(captive_cappo_placement_expire_on_map(record, module, table + 160u,
            map, sizeof(map), 3u, NULL) == CAPTIVE_PLACEMENT_DEFERRED);
        assert(captive_cappo_placement_expire_on_map(record, module, table + 160u,
            map, sizeof(map), 3u, &steps) == CAPTIVE_PLACEMENT_UPDATED);
        assert(record[0] == 3u && record[5] == 0x57u);
        {
            CaptiveCappoPlacementSlots pass = {0};
            memset(pass.slots, 0x80, sizeof(pass.slots));
            const uint8_t move[8] = {4, 3, 0x22, 0, 0, 0x42, 4, 0};
            const uint8_t stop[8] = {4, 3, 0x22, 0, 0, 0, 1, 0};
            uint8_t prior_table = module[table + 11u], prior_origin = map[196];
            memcpy(pass.slots, move, 8u);
            memcpy(pass.slots + 8u, stop, 8u);
            captive_step_records_init(&steps);
            map[3u * 64u + 3u] = 0x47u;
            map[196] = 0xa2u; /* Passage expiration still needs a map effect. */
            size_t deferred = 0u;
            CaptivePlacementDeferredReason reason = CAPTIVE_PLACEMENT_REASON_NONE;
            CaptivePlacementFailureSnapshot snapshot;
            assert(!captive_cappo_placement_expire_pass_inspect(&pass, 0u, &deferred,
                module, table + 160u, map, sizeof(map), 3u, &steps, &reason, &snapshot));
            assert(deferred == 8u && reason == CAPTIVE_PLACEMENT_REASON_EXPIRATION_EFFECT);
            assert(snapshot.valid && snapshot.record[0] == 4u && snapshot.record[1] == 3u &&
                snapshot.map_cell == 0xa2u && snapshot.target_cell == map[196u - 64u]);
            pass.slots[8 + 5] = 0x10u;
            pass.slots[8 + 6] = 2u;
            assert(!captive_cappo_placement_expire_pass_detailed(&pass, 0u, &deferred,
                module, table + 160u, map, sizeof(map), 3u, &steps, &reason));
            assert(deferred == 8u && reason == CAPTIVE_PLACEMENT_REASON_PENDING_REDRAW);
            pass.slots[8 + 5] = 0u;
            pass.slots[8 + 2] = 0x70u;
            module[table] = 0x80u;
            uint8_t prior_target = map[132];
            map[132] = 0xc7u;
            assert(!captive_cappo_placement_expire_pass_detailed(&pass, 0u, &deferred,
                module, table + 160u, map, sizeof(map), 3u, &steps, &reason));
            assert(deferred == 8u && reason == CAPTIVE_PLACEMENT_REASON_DESTINATION_MARKER);
            map[132] = prior_target;
            module[table] = 0u;
            memcpy(pass.slots + 8u, stop, 8u);
            assert(map[195] == 0x47u && steps.code_50[0].position == 0xffffu);
            assert(!captive_cappo_placement_expire_pass_on_map(&pass, 0u, &deferred,
                module, table + 160u, map, sizeof(map), 3u, &steps));
            assert(deferred == 8u && map[195] == 0x47u &&
                steps.code_50[0].position == 0xffffu);
            pass.slots[8] = 0x80u;
            assert(captive_cappo_placement_expire_pass_on_map(&pass, 0u, &deferred,
                module, table + 160u, map, sizeof(map), 3u, &steps));
            assert(map[195] == 0x57u && steps.code_50[0].position == 0x0303u &&
                steps.code_50[0].state == 0u && steps.code_50[0].flags == 0x17u);
            assert(captive_cappo_placement_expire_pass_detailed(&pass, 1u, &deferred,
                module, table + 160u, map, sizeof(map), 3u, &steps, &reason));
            assert(reason == CAPTIVE_PLACEMENT_REASON_NONE);
            memcpy(pass.slots, move, 8u);
            map[195] = 0x80u;
            assert(!captive_cappo_placement_expire_pass_detailed(&pass, 0u, &deferred,
                module, table + 160u, map, sizeof(map), 3u, &steps, &reason));
            assert(deferred == 0u && reason == CAPTIVE_PLACEMENT_REASON_DESTINATION_MARKER);
            assert(map[195] == 0x80u);
            module[table + 11u] = 5u;
            map[3u * 64u + 4u] = 0x80u;
            assert(!captive_cappo_placement_expire_pass_detailed(&pass, 0u, &deferred,
                module, table + 160u, map, sizeof(map), 3u, &steps, &reason));
            assert(deferred == 0u && reason == CAPTIVE_PLACEMENT_REASON_SOURCE_MARKER);
            module[table + 11u] = prior_table;
            map[196] = prior_origin;
        }
        record[0] = 4u;
        record[5] = 0x42u;
        record[6] = 4u;
        map[3u * 64u + 3u] = 0x3Cu;
        assert(captive_cappo_placement_expire_on_map(record, module, table + 160u,
            map, sizeof(map), 3u, NULL) == CAPTIVE_PLACEMENT_UPDATED);
        assert(record[0] == 3u && record[5] == 0x07u);
        record[0] = 4u;
        record[5] = 0x42u;
        record[6] = 4u;
        map[3u * 64u + 3u] = 0x3Du;
        assert(captive_cappo_placement_expire_on_map(record, module, table + 160u,
            map, sizeof(map), 3u, NULL) == CAPTIVE_PLACEMENT_UPDATED);
        assert(record[0] == 3u && record[5] == 0x87u);
        record[0] = 4u;
        record[5] = 0x42u;
        record[6] = 4u;
        assert(captive_cappo_placement_expire_on_map(record, module, table + 160u,
            map, sizeof(map), 1u, NULL) == CAPTIVE_PLACEMENT_UPDATED);
        assert(record[0] == 3u && record[5] == 0x47u);
        record[0] = 4u;
        record[2] = 0x68u;
        record[3] = 0x81u;
        record[5] = 0x42u;
        record[6] = 4u;
        module[table + 11u] = 5u;
        assert(captive_cappo_placement_expire_on_map(record, module, table + 160u,
            map, sizeof(map), 3u, NULL) == CAPTIVE_PLACEMENT_UPDATED);
        assert(record[0] == 4u && record[3] == 1u && record[5] == 0x45u);
        {
            uint8_t positioned[8] = {4, 3, 0x70, 0x81, 0, 0x42, 4, 0};
            assert(captive_cappo_placement_expire_on_map(positioned, module, table + 160u,
                map, sizeof(map), 3u, NULL) == CAPTIVE_PLACEMENT_UPDATED);
            assert(positioned[3] == 1u && positioned[5] == 0x45u &&
                   positioned[6] == 3u && map[196] == 0x80u);
            positioned[0] = 62u;
            positioned[3] = 0x81u;
            positioned[5] = 0x42u;
            positioned[6] = 4u;
            map[254] = 0x80u;
            assert(captive_cappo_placement_expire_on_map(positioned, module, table + 160u,
                map, sizeof(map), 3u, NULL) == CAPTIVE_PLACEMENT_DEFERRED);
            map[254] = 0u;
        }
        record[0] = 62u;
        record[5] = 0x42u;
        map[3u * 64u + 62u] = 0x80u;
        assert(captive_cappo_placement_expire_on_map(record, module, table + 160u,
            map, sizeof(map), 3u, NULL) == CAPTIVE_PLACEMENT_DEFERRED);
        CaptiveCappoPlacementSlots slots = {0};
        memset(slots.slots, 0x80, sizeof(slots.slots));
        const uint8_t first[8] = {62, 3, 0x6d, 0x81, 0, 0x42, 4, 0};
        const uint8_t pending[8] = {4, 3, 0x22, 0, 0, 0, 1, 0};
        map[196] = 0x1bu; /* A cell requiring the deferred expiration effect. */
        memcpy(slots.slots, first, 8u);
        memcpy(slots.slots + 8u, pending, 8u);
        size_t offset = 0u;
        assert(!captive_cappo_placement_expire_pass_on_map(&slots, 0u, &offset,
            module, table + 160u, map, sizeof(map), 3u, NULL));
        assert(offset == 8u && map[254] == 0x80u && !memcmp(slots.slots, first, 8u));
        slots.slots[8] = 0x80u;
        assert(captive_cappo_placement_expire_pass_on_map(&slots, 0u, &offset,
            module, table + 160u, map, sizeof(map), 3u, NULL));
        assert(map[254] == 0u && slots.slots[3] == 1u);
        /* 6Eh also clears the FE marker without appending a redraw slot. */
        memset(slots.slots, 0x80, sizeof(slots.slots));
        memcpy(slots.slots, first, 8u);
        slots.slots[2] = 0x6eu;
        map[254] = 0xabu;
        assert(captive_cappo_placement_expire_pass_on_map(&slots, 0u, &offset,
            module, table + 160u, map, sizeof(map), 3u, NULL));
        assert(map[254] == 0x2bu && slots.slots[3] == 1u &&
               slots.slots[6] == 3u && slots.slots[8] == 0x80u);
        /* 69h appends a redraw, while 6Fh and 71h skip selection entirely. */
        for (unsigned code = 0x69u; code <= 0x71u; ++code) {
            if (code != 0x69u && code != 0x6fu && code != 0x71u) continue;
            memset(&slots, 0x80, sizeof(slots));
            slots.cursor = 248u;
            memcpy(slots.slots + 248u, first, 8u);
            slots.slots[250] = (uint8_t)code;
            map[254] = 0xabu;
            assert(captive_cappo_placement_expire_pass_on_map(&slots, 0u, &offset,
                module, table + 0x800u, map, sizeof(map), 3u, NULL));
            if (code == 0x69u) {
                assert(map[254] == 0x2bu && slots.slots[254] == 1u &&
                       slots.cursor == 0u && slots.slots[0] == 62u);
            } else {
                assert(map[254] == 0xabu && slots.slots[254] == 3u &&
                       slots.cursor == 248u);
            }
        }
        memset(&slots, 0, sizeof(slots));
        memset(slots.slots, 0x80, sizeof(slots.slots));
        module[0x0e3fu * 16u + 0xa15fu] = 0x6fu;
        const uint8_t unflagged[8] = {4, 3, 0x70, 0, 0, 0x42, 4, 0};
        memcpy(slots.slots, unflagged, 8u);
        map[196] = 0xa0u;
        CaptivePlacementParty party = {0x0304u, 0u, {0u, 1u, 2u, 3u}, 15u};
        assert(captive_cappo_placement_expire_pass_with_party(&slots, 0u, &offset,
            module, table + 0x800u, map, sizeof(map), 3u, NULL, NULL, NULL, &party));
        assert(slots.slots[5] == 0x45u && slots.slots[6] == 3u && map[196] == 0xa0u);
        memcpy(slots.slots, unflagged, 8u);
        party.inactive_mask = 0u;
        assert(captive_cappo_placement_expire_pass_with_party(&slots, 0u, &offset,
            module, table + 0x800u, map, sizeof(map), 3u, NULL, NULL, NULL, &party));
        assert(slots.slots[6] == 1u && slots.cursor == 8u && slots.slots[10] == 0x6fu);
        memset(&slots, 0, sizeof(slots));
        memset(slots.slots, 0x80, sizeof(slots.slots));
        memcpy(slots.slots, unflagged, 8u);
        party.order[1] = party.order[0];
        assert(!captive_cappo_placement_expire_pass_with_party(&slots, 0u, &offset,
            module, table + 0x800u, map, sizeof(map), 3u, NULL, NULL, NULL, &party));
        assert(!memcmp(slots.slots, unflagged, 8u) && slots.cursor == 0u);
        /* A marked destination can still advance when 4E76 returns
         * immediately for the record's sign flag. */
        const uint8_t marked[8] = {4, 3, 0x69, 0x80, 0, 0x42, 2, 0};
        memcpy(record, marked, sizeof(record));
        module[table + 11u] = 0x87u;
        map[195] = 0xccu;
        assert(captive_cappo_placement_expire_on_map(record, module, table + 160u,
            map, sizeof(map), 3u, NULL) == CAPTIVE_PLACEMENT_UPDATED);
        assert(record[0] == 3u && record[3] == 0u && record[5] == 0x57u &&
               record[6] == 1u && map[195] == 0xccu);
        memcpy(record, marked, sizeof(record));
        record[3] = 0u;
        assert(captive_cappo_placement_expire_on_map(record, module, table + 160u,
            map, sizeof(map), 3u, NULL) == CAPTIVE_PLACEMENT_DEFERRED);
        free(module);
    }
    CaptiveCappoPlacementSlots ring = {0};
    memset(ring.slots, 0x80, sizeof(ring.slots));
    ring.cursor = 24u;
    ring.slots[0] = 4u;
    ring.slots[2] = 0x67u;
    ring.slots[3] = 0x81u;
    ring.slots[6] = 1u;
    ring.slots[8] = 2u;
    CaptiveCappoPlacementSlots before = ring;
    size_t deferred = 0u;
    assert(captive_cappo_placement_expire_pass(&ring, 1u, &deferred));
    assert(deferred == sizeof(ring.slots) && memcmp(&ring, &before, sizeof(ring)) == 0);
    assert(!captive_cappo_placement_expire_pass(&ring, 0u, &deferred));
    assert(deferred == 8u && memcmp(&ring, &before, sizeof(ring)) == 0);
    ring.slots[8] = 0x80u;
    assert(captive_cappo_placement_expire_pass(&ring, 0u, &deferred));
    assert(deferred == sizeof(ring.slots) && ring.cursor == 24u);
    assert(ring.slots[0] == 0xc0u && ring.slots[1] == 0xc0u &&
           ring.slots[3] == 1u && ring.slots[6] == 0u);
    assert(captive_cappo_placement_expire(NULL) == CAPTIVE_PLACEMENT_DEFERRED);
    for (volatile unsigned source = 0u; source < 256u; ++source) {
        for (unsigned timer = 0u; timer < 256u; ++timer) {
            uint8_t record[8] = {23u, 17u, (uint8_t)source, 0x81u,
                                 4u, 0u, (uint8_t)timer, 9u};
            uint8_t expected[8];
            memcpy(expected, record, sizeof(expected));
            CaptivePlacementExpiry result = captive_cappo_placement_expire(record);
            if (timer != 1u && (source == 0x6fu || source == 0x71u || source == 0x6au)) {
                expected[3] = 1u;
                expected[6] = (uint8_t)(timer - 1u);
                assert(result == CAPTIVE_PLACEMENT_UPDATED);
            } else if (timer == 1u && source > 0x66u) {
                expected[0] = expected[1] = 0xc0u;
                expected[3] = 1u;
                expected[6] = 0u;
                if (result != CAPTIVE_PLACEMENT_EXPIRED)
                    fprintf(stderr, "Expiry mismatch source=%u timer=%u result=%d\n",
                            source, timer, (int)result);
                assert(result == CAPTIVE_PLACEMENT_EXPIRED);
            } else assert(result == CAPTIVE_PLACEMENT_DEFERRED);
            assert(memcmp(record, expected, sizeof(expected)) == 0);
        }
    }
    for (volatile unsigned source = 0u; source < 256u; ++source) {
        for (unsigned timer = 0u; timer < 256u; ++timer) {
            uint8_t record[8] = {23u, 17u, (uint8_t)source, 0x81u,
                                 4u, 0x10u, (uint8_t)timer, 9u};
            uint8_t original[8];
            memcpy(original, record, sizeof(record));
            CaptivePlacementExpiry result = captive_cappo_placement_expire(record);
            if (source > 0x66u && timer == 1u) {
                assert(result == CAPTIVE_PLACEMENT_EXPIRED);
                original[0] = original[1] = 0xC0u;
                original[3] = 1u;
                original[6] = 0u;
            } else if (timer != 1u && (source == 0x60u || source == 0x61u || source == 0x6Cu)) {
                assert(result == CAPTIVE_PLACEMENT_UPDATED);
                original[5] = 0x80u;
                original[6] = (uint8_t)(timer - 1u);
                if (source > 0x66u) original[3] &= 0x7Fu;
            } else assert(result == CAPTIVE_PLACEMENT_DEFERRED);
            assert(memcmp(record, original, sizeof(record)) == 0);
            record[0] = 0x80u;
            memcpy(original, record, sizeof(record));
            assert(captive_cappo_placement_expire(record) == CAPTIVE_PLACEMENT_SKIPPED);
            assert(memcmp(record, original, sizeof(record)) == 0);
        }
    }
    CaptiveSpawnSpecial special_result = captive_spawn_special_begin(0x1234u, 0xFFu, 0xA3u, 0u);
    assert(special_result.position == 0x1234u && special_result.group_flags == 0xDFu &&
           special_result.cell == 0xA1u && special_result.action == CAPTIVE_SPECIAL_EFFECT_THEN_FINALIZE);
    special_result = captive_spawn_special_begin(0u, 0x20u, 0x24u, 1u);
    assert(special_result.cell == 0x24u && special_result.action == CAPTIVE_SPECIAL_EFFECT_THEN_RECHECK);
    special_result = captive_spawn_special_begin(0u, 0x20u, 0x24u, 0u);
    assert(special_result.action == CAPTIVE_SPECIAL_RETURN);
    CaptiveCappoPlacementSlots reset_slots;
    assert(captive_cappo_placement_reset(&reset_slots, 24u));
    assert(reset_slots.cursor == 24u);
    for (size_t i = 0; i < sizeof(reset_slots.slots); ++i)
        assert(reset_slots.slots[i] == ((i % 8u < 2u) ? 0x88u : 0u));
    assert(!captive_cappo_placement_reset(&reset_slots, 1u));
    for (unsigned i = 0; i < 256u; ++i)
        assert(captive_spawn_dispatch_scan_begin((uint8_t)i) == (i >> 7u));
    CaptiveSpawnClock clock = {.random_word = 0u, .latched_word = 123u};
    captive_spawn_schedule_begin(&clock);
    assert(clock.random_word == 0x29u && clock.active_word == 123u);
    clock.mode_word = 1u;
    captive_spawn_schedule_begin(&clock);
    assert(clock.active_word == clock.rotated_word && clock.latched_word == clock.rotated_word);
    uint8_t schedule[36] = {0};
    schedule[2] = schedule[18] = 16u;
    schedule[6] = 2u; schedule[7] = 1u;
    schedule[22] = 255u; schedule[23] = 255u;
    schedule[34] = 0x81u; schedule[35] = 0x88u;
    size_t cursor = 0u, due = 99u;
    assert(captive_spawn_schedule_next(schedule, sizeof(schedule), &cursor, &due) ==
           CAPTIVE_SCHEDULE_DUE && due == 0u && schedule[6] == 0u);
    assert(captive_spawn_schedule_next(schedule, sizeof(schedule), &cursor, &due) ==
           CAPTIVE_SCHEDULE_DONE && cursor == 32u && schedule[22] == 0u);
    cursor = 0u; schedule[2] = 0u;
    assert(captive_spawn_schedule_next(schedule, sizeof(schedule), &cursor, &due) ==
           CAPTIVE_SCHEDULE_INVALID);
    CaptiveStepRecords step_records;
    captive_step_records_init(&step_records);
    CaptiveSpawnPositionInput position_input = {
        .cell = 0x24u, .group_flags = 0x1Cu, .candidate = 7u,
        .player_x = 10u, .player_y = 10u, .target_x = 10u, .target_y = 10u,
        .dungeon_mode = 3u
    };
    CaptiveSpawnPositionResult position_result;
    assert(captive_spawn_check_position(0x24u, 0x0A0Au, 2u, &step_records,
                                         &position_input, &position_result));
    assert(position_result.accepted && position_result.group_flags == 0x1Eu);
    position_input.cell = 0xA4u;
    assert(captive_spawn_check_position(0x24u, 0x0A0Au, 2u, &step_records,
                                         &position_input, &position_result));
    assert(!position_result.accepted && position_result.group_flags == 0x1Cu);
    assert(!captive_spawn_check_position(0x24u, 0x0B0Au, 2u, &step_records,
                                          &position_input, &position_result));
    uint8_t selectors[24] = {0};
    selectors[1] = selectors[9] = selectors[17] = 0xffu;
    uint16_t selector_random = 0u;
    assert(captive_cappo_spawn_prepare_selectors(0u, selectors, 3u, &selector_random));
    assert(selector_random == 0u && selectors[1] == 0xffu);
    assert(captive_cappo_spawn_prepare_selectors(4u, selectors, 3u, &selector_random));
    assert(selector_random == 0x29u && selectors[1] == 0x9fu &&
           selectors[9] == 0x9fu && selectors[17] == 0x9fu);
    assert(!captive_cappo_spawn_prepare_selectors(4u, selectors, 0u, &selector_random));
    const size_t base = 0x0E3Fu * 16u;
    const size_t size = base + 0xA400u;
    uint8_t *module = calloc(size, 1u);
    assert(module);
    size_t entry = base + 0xA32Fu + 2u * 7u;
    module[entry] = 0xB0u;
    module[entry + 1u] = 0xA3u;
    module[base + 0xA3B0u] = 2u;
    for (size_t i = 0; i < 10u; ++i)
        module[base + 0xA3B1u + i] = (uint8_t)(i + 1u);
    CaptiveCappoSpawnTemplate decoded = {0};
    assert(captive_cappo_spawn_template_decode(module, size, 7u, &decoded));
    assert(decoded.count == 2u && decoded.rows[0][0] == 1u &&
           decoded.rows[1][4] == 10u);
    CaptiveCappoSpawnTemplate previous = decoded;
    assert(!captive_cappo_spawn_template_decode(module, size, 64u, &decoded));
    assert(!captive_cappo_spawn_template_decode(module, base + 0xA3B4u, 7u, &decoded));
    module[base + 0xA3B0u] = 4u;
    assert(!captive_cappo_spawn_template_decode(module, size, 7u, &decoded));
    assert(memcmp(&previous, &decoded, sizeof(decoded)) == 0);
    module[base + 0xA3B0u] = 255u;
    assert(captive_cappo_spawn_template_decode(module, size, 7u, &decoded));
    assert(decoded.special_path && decoded.count == 0u);
    module[base + 0xA3B0u] = 0u;
    assert(captive_cappo_spawn_template_decode(module, size, 7u, &decoded));
    assert(decoded.count == 0u);
    uint8_t *directions = module + base + 0xA30Fu;
    directions[8u + 1u] = 9u;
    directions[8u + 4u] = 12u;
    uint8_t placement = 0xFFu;
    assert(captive_cappo_spawn_direction_placement(module, size, 1u, 0x29u, &placement));
    assert(placement == 9u);
    assert(captive_cappo_spawn_direction_placement(module, size, 1u, 12u, &placement));
    assert(placement == 9u);
    assert(!captive_cappo_spawn_direction_placement(module, size, 4u, 12u, &placement));
    assert(!captive_cappo_spawn_direction_placement(module, base + 0xA32Eu,
                                                   1u, 12u, &placement));
    /* Synthetic rows exercise the resolver without copying CAPPO data. */
    module[base + 0xA3B0u] = 1u;
    uint8_t *row = module + base + 0xA3B1u;
    row[0] = 0xFFu; row[2] = 3u; row[3] = 4u; row[4] = 0x80u;
    module[base + 0xA2A7u + 3u] = 0x12u;
    module[base + 0xA2A7u + 4u] = 0x34u;
    CaptiveCappoSpawnPlacement resolved[9];
    uint16_t random_word = 0u;
    size_t count = 0u;
    bool special = false;
    assert(captive_cappo_spawn_resolve(module, size, 7u, 9u, 255u, 1u,
                                      &random_word, resolved, &count, &special));
    assert(!special && count == 3u && random_word == 0x29u);
    for (size_t i = 0; i < count; ++i) {
        assert(resolved[i].ordinal == i && resolved[i].source == 0x6Au);
        assert(resolved[i].packed_placement == 0x69u && resolved[i].value == 0x1234u);
    }
    assert(captive_cappo_spawn_resolve(module, size, 7u, 31u, 255u, 1u,
                                      &random_word, resolved, &count, &special));
    assert(count == 0u && random_word == 0x29u);
    module[base + 0xA3B0u] = 255u;
    assert(captive_cappo_spawn_resolve(module, size, 7u, 9u, 0u, 1u,
                                      &random_word, resolved, &count, &special));
    assert(special && count == 0u);
    uint8_t instances[16] = {7u, 9u, 0u, 0u, 0u, 255u,
                             0u, 0u, 7u, 31u, 0u, 0u, 0u, 255u, 0u, 0u};
    CaptiveCappoSpawnInstanceResult results[2];
    module[base + 0xA3B0u] = 1u;
    random_word = 0u;
    assert(captive_cappo_spawn_resolve_group(module, size, 0x14u, instances,
                                             2u, 1u, &random_word, results, 2u));
    assert(results[0].count == 3u && results[0].selector_flags == 0xA0u);
    assert(results[1].count == 0u && results[1].selector_flags == 0u);
    assert(random_word == 0x29u);
    {
        const uint8_t retired[] = {1u, 0u};
        uint8_t both[16];
        memcpy(both, instances, sizeof(both));
        memcpy(both + 8u, instances, 8u);
        random_word = 0u;
        assert(captive_cappo_spawn_resolve_group_live(module, size, 0x14u, both,
            retired, 2u, 1u, &random_word, results, 2u));
        assert(!results[0].count && !results[0].special_path &&
               results[1].count == 3u && random_word == 0x29u);
    }
    assert(captive_cappo_spawn_resolve_group(module, size, 0u, instances,
                                             2u, 1u, &random_word, results, 2u));
    assert(results[0].count == 0u && random_word == 0x29u);
    assert(!captive_cappo_spawn_resolve_group(module, size, 0x10u, instances,
                                              2u, 1u, &random_word, results, 1u));
    assert(random_word == 0x29u);
    module[base + 0xA3B0u] = 0xFFu;
    assert(captive_cappo_spawn_resolve_group(module, size, 0x14u, instances,
                                             2u, 1u, &random_word, results, 2u));
    assert(results[0].special_path && results[0].selector_flags == 0x20u);
    assert(!results[1].special_path && results[1].selector_flags == 0u);
    CaptiveCappoPlacementSlots slots = {0};
    slots.cursor = 248u;
    slots.slots[9] = 0x80u;
    CaptiveCappoSpawnPlacement item = {0x42u, 2u, 0x69u, 0x1234u};
    assert(captive_cappo_placement_write(&slots, 0x1234u, 0x56u, &item));
    assert(slots.cursor == 8u);
    const uint8_t expected_slot[8] = {0x34u, 0x12u, 0x42u, 0x56u,
                                      2u, 0x69u, 0x12u, 0x34u};
    assert(memcmp(slots.slots + 8, expected_slot, 8u) == 0);
    assert(!captive_cappo_placement_write(&slots, 0u, 0u, &item));
    assert(slots.cursor == 8u);
    slots.cursor = 1u;
    assert(!captive_cappo_placement_write(&slots, 0u, 0u, &item));
    memset(&slots, 0, sizeof(slots));
    slots.slots[9] = 0x80u;
    CaptiveCappoSpawnInstanceResult batch[2] = {0};
    batch[0].count = 1u;
    batch[0].placements[0] = item;
    batch[1].count = 1u;
    batch[1].placements[0] = item;
    CaptiveCappoPlacementWrites writes;
    assert(captive_cappo_placement_write_group(&slots, 0x1234u, 0x56u,
                                               batch, 2u, &writes));
    assert(writes.written == 1u && writes.rejected == 1u);
    batch[1].count = 10u;
    assert(!captive_cappo_placement_write_group(&slots, 0u, 0u, batch, 2u, &writes));

    /* Feed a generated multi-instance group through the same bounded adapter
     * used for CAPPO placement. The template and instance values are synthetic. */
    CaptiveGmWork *work = malloc(sizeof(*work));
    assert(work);
    captive_gm_generate(work, 1u, 0u, 0u, 0u);
    CaptiveGmSpawnGroup groups[512];
    size_t group_count = 0u, index = 0u;
    assert(captive_gm_spawn_groups_decode(work, groups, 512u, &group_count));
    /* Compare the persistent wrapper with the verified CAPPO scan over
     * independent mutable copies, including a mid-scan round trip. */
    CaptiveDungeonSchedule runtime_schedule;
    CaptiveSpawnClock initial_clock = {.random_word = 42u, .mode_word = 1u};
    assert(captive_dungeon_schedule_init(&runtime_schedule, work, initial_clock));
    {
        bool tested = false;
        for (size_t g = 0u; g < group_count && !tested; ++g) {
            if (groups[g].instance_count < 2u) continue;
            CaptiveDungeonSchedule partial = runtime_schedule;
            uint16_t offset = groups[g].record_offset, pos = groups[g].packed_position;
            if (!captive_dungeon_schedule_retire_instance(&partial, offset, 0u, pos) ||
                !captive_dungeon_schedule_retire_instance(&partial, offset, 1u, pos)) continue;
            uint8_t retired[511];
            assert(captive_dungeon_schedule_retired_instances(&partial, offset, retired, 511u));
            assert(retired[0] && retired[1]);
            assert(!captive_dungeon_schedule_retired_instances(&partial, offset, retired, 1u));
            bool all_retired = true;
            for (uint16_t i = 2u; i < groups[g].instance_count; ++i)
                if (!captive_dungeon_schedule_retire_instance(&partial, offset, i, pos))
                    all_retired = false;
            if (all_retired) {
                for (unsigned tick = 0u; tick < 300u; ++tick) {
                    assert(captive_dungeon_schedule_begin(&partial));
                    CaptiveGmSpawnGroup due;
                    CaptiveSpawnScheduleResult result;
                    while ((result = captive_dungeon_schedule_next(&partial, &due)) == CAPTIVE_SCHEDULE_DUE)
                        assert(due.record_offset != offset);
                    assert(result == CAPTIVE_SCHEDULE_DONE);
                }
            }
            tested = true;
        }
        assert(tested);
    }
    {
        CaptiveDungeonSchedule retired = runtime_schedule, restored;
        size_t chosen = 0u;
        while (chosen < group_count && groups[chosen].instance_count != 1u) ++chosen;
        assert(chosen < group_count);
        uint16_t offset = groups[chosen].record_offset;
        uint16_t position = groups[chosen].packed_position;
        assert(!captive_dungeon_schedule_retire_instance(&retired, offset, 1u, position));
        assert(!captive_dungeon_schedule_retire_instance(&retired, offset, 0u, position ^ 1u));
        assert(captive_dungeon_schedule_retire_instance(&retired, offset, 0u, position));
        assert(!captive_dungeon_schedule_retire_instance(&retired, offset, 0u, position));
        uint8_t encoded[CAPTIVE_DUNGEON_RECORD_CAPACITY + 16u];
        size_t bytes = captive_dungeon_schedule_encode(&retired, encoded, sizeof(encoded));
        assert(bytes && captive_dungeon_schedule_decode(&restored, encoded, bytes, work));
        assert(!memcmp(retired.records, restored.records, retired.size));
        for (unsigned tick = 0u; tick < 300u; ++tick) {
            assert(captive_dungeon_schedule_begin(&restored));
            CaptiveGmSpawnGroup due;
            CaptiveSpawnScheduleResult result;
            while ((result = captive_dungeon_schedule_next(&restored, &due)) == CAPTIVE_SCHEDULE_DUE)
                assert(due.record_offset != offset);
            assert(result == CAPTIVE_SCHEDULE_DONE);
        }
    }
    uint8_t reference[CAPTIVE_DUNGEON_RECORD_CAPACITY];
    memcpy(reference, runtime_schedule.records, runtime_schedule.size);
    for (unsigned tick = 0; tick < 200u; ++tick) {
        size_t ref_cursor = 0u, ref_due;
        captive_spawn_schedule_begin(&initial_clock);
        assert(captive_dungeon_schedule_begin(&runtime_schedule));
        assert(!captive_dungeon_schedule_begin(&runtime_schedule));
        for (;;) {
            CaptiveGmSpawnGroup due_group;
            CaptiveSpawnScheduleResult expected = captive_spawn_schedule_next(
                reference, runtime_schedule.size, &ref_cursor, &ref_due);
            CaptiveSpawnScheduleResult actual = captive_dungeon_schedule_next(
                &runtime_schedule, &due_group);
            assert(actual == expected && runtime_schedule.cursor == ref_cursor);
            assert(memcmp(reference, runtime_schedule.records, runtime_schedule.size) == 0);
            if (actual == CAPTIVE_SCHEDULE_DONE) break;
            assert(actual == CAPTIVE_SCHEDULE_DUE);
            assert(due_group.record_offset == 0x3FE4u + ref_due);
            assert(captive_dungeon_schedule_restore_work(&runtime_schedule, work));
            assert(captive_dungeon_schedule_capture_work(&runtime_schedule, work));
        }
        assert(runtime_schedule.clock.random_word == initial_clock.random_word &&
               runtime_schedule.clock.active_word == initial_clock.active_word);
    }
    /* Snapshot a scan after a due record, then resume both copies. */
    captive_gm_generate(work, 1u, 0u, 0u, 0u);
    assert(captive_dungeon_schedule_begin(&runtime_schedule));
    CaptiveGmSpawnGroup snapshot_group;
    assert(captive_dungeon_schedule_next(&runtime_schedule, &snapshot_group) ==
           CAPTIVE_SCHEDULE_DUE);
    uint8_t snapshot[CAPTIVE_DUNGEON_RECORD_CAPACITY + 16u];
    size_t snapshot_size = captive_dungeon_schedule_encode(&runtime_schedule,
        snapshot, sizeof(snapshot));
    assert(snapshot_size == runtime_schedule.size + 16u);
    assert(!captive_dungeon_schedule_encode(&runtime_schedule, snapshot, 1u));
    CaptiveDungeonSchedule resumed;
    assert(captive_dungeon_schedule_decode(&resumed, snapshot, snapshot_size, work));
    assert(!captive_dungeon_schedule_decode(&resumed, snapshot, snapshot_size - 1u, work));
    snapshot[4] ^= 1u;
    assert(!captive_dungeon_schedule_decode(&resumed, snapshot, snapshot_size, work));
    snapshot[4] ^= 1u;
    snapshot[18] ^= 8u;
    assert(!captive_dungeon_schedule_decode(&resumed, snapshot, snapshot_size, work));
    snapshot[18] ^= 8u;
    for (;;) {
        CaptiveGmSpawnGroup a, b;
        CaptiveSpawnScheduleResult ra = captive_dungeon_schedule_next(&runtime_schedule, &a);
        CaptiveSpawnScheduleResult rb = captive_dungeon_schedule_next(&resumed, &b);
        assert(ra == rb && runtime_schedule.cursor == resumed.cursor);
        assert(memcmp(runtime_schedule.records, resumed.records, runtime_schedule.size) == 0);
        if (ra == CAPTIVE_SCHEDULE_DONE) break;
        assert(ra == CAPTIVE_SCHEDULE_DUE && a.record_offset == b.record_offset);
    }
    CaptiveDungeonSchedule corrupt = runtime_schedule;
    corrupt.cursor = 1u;
    assert(!captive_dungeon_schedule_begin(&corrupt));
    corrupt = runtime_schedule;
    corrupt.records[2] ^= 1u;
    assert(!captive_dungeon_schedule_begin(&corrupt));
    assert(captive_dungeon_schedule_restore_work(&runtime_schedule, work));
    work->b[0x3FE6u] ^= 8u;
    assert(!captive_dungeon_schedule_capture_work(&runtime_schedule, work));
    assert(captive_dungeon_schedule_restore_work(&runtime_schedule, work));

    captive_gm_generate(work, 1u, 0u, 0u, 0u);
    while (index < group_count && groups[index].instance_count < 2u) ++index;
    assert(index < group_count);
    CaptiveGmSpawnGroup *group = &groups[index];
    group->header_bytes[1] = 0x14u;
    work->b[group->record_offset + 5u] = 0x14u;
    for (size_t i = 0; i < group->instance_count; ++i) {
        uint8_t *instance = work->b + group->record_offset + 8u + i * 8u;
        memset(instance, 0, 8u);
        instance[0] = 7u;
        instance[1] = 9u;
        instance[5] = 255u;
    }
    module[base + 0xA3B0u] = 1u;
    memset(&slots, 0, sizeof(slots));
    for (size_t i = 0; i < 32u; ++i) slots.slots[i * 8u + 1u] = 0x80u;
    CaptiveCappoSpawnInstanceResult *group_results = calloc(group->instance_count,
                                                            sizeof(*group_results));
    assert(group_results);
    random_word = 0u;
    assert(captive_gm_spawn_place_group(module, size, work, group, 1u, &random_word,
                                         0x56u, &slots, group_results,
                                         group->instance_count, &writes));
    assert(writes.written == group->instance_count * 3u && writes.rejected == 0u);
    assert(group_results[0].selector_flags == 0xA0u);
    uint16_t saved_random = random_word;
    CaptiveCappoPlacementSlots saved_slots = slots;
    group->header_bytes[0] ^= 1u;
    assert(!captive_gm_spawn_place_group(module, size, work, group, 1u, &random_word,
                                          0x56u, &slots, group_results,
                                          group->instance_count, &writes));
    assert(random_word == saved_random && memcmp(&slots, &saved_slots, sizeof(slots)) == 0);
    group->header_bytes[0] ^= 1u;
    /* A group one cell ahead is dispatched using its encoded direction. */
    unsigned x = group->packed_position & 255u;
    unsigned y = group->packed_position >> 8u;
    unsigned direction = x ? 1u : 3u;
    group->header_bytes[1] = (uint8_t)(0x1Cu | direction);
    work->b[group->record_offset + 5u] = group->header_bytes[1];
    directions[direction * 8u + 1u] = 9u;
    memset(&slots, 0x80, sizeof(slots));
    slots.cursor = 0u;
    uint8_t dispatch_state = 0u;
    CaptiveSpawnDispatchResult dispatch;
    assert(captive_gm_spawn_dispatch_group(module, size, work, group,
        (uint8_t)(x ? x - 1u : x + 1u), (uint8_t)y, 0u, &random_word, &selector_random,
        &dispatch_state, &slots, group_results, group->instance_count, &writes, &dispatch, 3u));
    assert(dispatch.boundary == CAPTIVE_SPAWN_PLACE &&
           dispatch.direction == direction && dispatch_state == 3u);
    assert(selector_random == 0x5E5u * 0x29u + 0x29u);
    for (size_t i = 0; i < group->instance_count; ++i)
        assert((work->b[group->record_offset + 9u + i * 8u] &
                group_results[i].selector_flags) == group_results[i].selector_flags);
    saved_random = random_word;
    saved_slots = slots;
    assert(captive_gm_spawn_dispatch_group(module, size, work, group,
        (uint8_t)x, (uint8_t)y, 0u, &random_word, &selector_random, &dispatch_state, &slots,
        group_results, group->instance_count, &writes, &dispatch, 3u));
    CaptiveSpawnRandomStep step = captive_spawn_random_step(saved_random,
        group->header_bytes[1], (uint8_t)direction);
    assert(dispatch.boundary == (step.check_position ? CAPTIVE_SPAWN_CHECK_POSITION :
        CAPTIVE_SPAWN_UPDATE) && writes.written == 0u);
    assert(random_word == step.random_word &&
           memcmp(&slots, &saved_slots, sizeof(slots)) == 0);
    saved_random = random_word;
    uint16_t saved_selector_random = selector_random;
    uint8_t saved_selector = work->b[group->record_offset + 9u];
    assert(!captive_gm_spawn_dispatch_group(module, size, work, group,
        (uint8_t)(x ? x - 1u : x + 1u), (uint8_t)y, 0u,
        &random_word, &selector_random, &dispatch_state, &slots, group_results,
        0u, &writes, &dispatch, 3u));
    assert(selector_random == saved_selector_random &&
           work->b[group->record_offset + 9u] == saved_selector &&
           random_word == saved_random && memcmp(&slots, &saved_slots, sizeof(slots)) == 0);
    uint8_t map[2048];
    memset(map, 0x24, sizeof(map));
    dispatch.boundary = CAPTIVE_SPAWN_CHECK_POSITION;
    dispatch.check_direction_word = x < 63u ? 3u : 1u;
    assert(captive_gm_spawn_complete_position(module, size, work, group, map,
        sizeof(map), 10u, 10u, &step_records, &dispatch, &position_result, 3u));
    assert(position_result.accepted &&
           (group->header_bytes[1] & 3u) == dispatch.check_direction_word);
    dispatch.boundary = CAPTIVE_SPAWN_UPDATE;
    dispatch.direction = x < 63u ? 3u : 1u;
    unsigned next_x = x < 63u ? x + 1u : x - 1u;
    map[y * 64u + x] |= 0x80u;
    CaptiveSpawnUpdate update;
    assert(captive_gm_spawn_update_group(module, size, work, group, map, sizeof(map),
        10u, 10u, &step_records, &dispatch, 0u, &update, 3u));
    assert(update.action == CAPTIVE_SPAWN_MOVED &&
           group->packed_position == ((y << 8u) | next_x) &&
           map[y * 64u + x] == 0x24u && map[y * 64u + next_x] == 0xA4u);
    dispatch.direction = x < 63u ? 1u : 3u;
    map[y * 64u + x] = 0x44u;
    assert(captive_gm_spawn_update_group(module, size, work, group, map, sizeof(map),
        10u, 10u, &step_records, &dispatch, 0u, &update, 3u));
    assert(update.action == CAPTIVE_SPAWN_TURNED && update.timer == group->header_bytes[3] / 2u);
    map[y * 64u + x] = 0x24u;
    module[base + 0xA227u + 14u] = 0x00u;
    module[base + 0xA227u + 15u] = 0x10u;
    assert(captive_gm_spawn_update_group(module, size, work, group, map, sizeof(map),
        10u, 10u, &step_records, &dispatch, 0u, &update, 3u));
    assert(update.action == CAPTIVE_SPAWN_EVENT);
    group->header_bytes[1] |= 0x20u;
    work->b[group->record_offset + 5u] = group->header_bytes[1];
    assert(captive_gm_spawn_dispatch_group(module, size, work, group,
        (uint8_t)x, (uint8_t)y, 0u, &random_word, &selector_random, &dispatch_state,
        &slots, group_results, group->instance_count, &writes, &dispatch, 3u));
    assert(dispatch.boundary == CAPTIVE_SPAWN_SPECIAL &&
           selector_random == saved_selector_random &&
           work->b[group->record_offset + 9u] == saved_selector);
    /* A cardinal mismatch turns the group without touching the ring.
     * The separate oracle also checks the placement branch. */
    captive_gm_generate(work, 1u, 0u, 0u, 0u);
    assert(captive_gm_spawn_groups_decode(work, groups, 512u, &group_count));
    group = &groups[0];
    unsigned gx = group->packed_position & 255u;
    unsigned gy = group->packed_position >> 8u;
    uint8_t target = gx ? 1u : 3u;
    group->header_bytes[1] = (uint8_t)(0x18u | ((target + 1u) & 3u));
    work->b[group->record_offset + 5u] = group->header_bytes[1];
    work->b[group->record_offset + 8u] = 7u;
    random_word = 0xffffu;
    saved_slots = slots;
    dispatch_state = 0u;
    assert(captive_gm_spawn_dispatch_group(module, size, work, group,
        (uint8_t)(gx ? gx - 1u : 1u), (uint8_t)gy, 0u, &random_word,
        &selector_random, &dispatch_state, &slots, group_results,
        group->instance_count, &writes, &dispatch, 3u));
    assert(dispatch.boundary == CAPTIVE_SPAWN_DIRECTION_TURNED &&
           (group->header_bytes[1] & 3u) == target &&
           random_word == 0xffffu && memcmp(&slots, &saved_slots, sizeof(slots)) == 0);
    /* The low-random branch places in the corrected direction. */
    captive_gm_generate(work, 1u, 0u, 0u, 0u);
    assert(captive_gm_spawn_groups_decode(work, groups, 512u, &group_count));
    size_t single = 0u;
    while (single < group_count && groups[single].instance_count != 1u) ++single;
    assert(single < group_count);
    group = &groups[single];
    gx = group->packed_position & 255u;
    gy = group->packed_position >> 8u;
    target = gx ? 1u : 3u;
    group->header_bytes[1] = (uint8_t)(0x18u | ((target + 1u) & 3u));
    work->b[group->record_offset + 5u] = group->header_bytes[1];
    work->b[group->record_offset + 8u] = 7u;
    work->b[group->record_offset + 9u] = 9u;
    work->b[group->record_offset + 13u] = 255u;
    module[base + 0xA2CFu + 7u] = 1u;
    module[base + 0xA30Fu + target * 8u] = 9u;
    module[base + 0xA3B0u] = 1u;
    random_word = 0u;
    assert(captive_gm_spawn_dispatch_group(module, size, work, group,
        (uint8_t)(gx ? gx - 1u : 1u), (uint8_t)gy, 0u, &random_word,
        &selector_random, &dispatch_state, &slots, group_results,
        group->instance_count, &writes, &dispatch, 3u));
    assert(dispatch.boundary == CAPTIVE_SPAWN_PLACE && dispatch.direction == target &&
           (group->header_bytes[1] & 3u) == target);
    /* The check-position branch falls through to the movement update. */
    captive_gm_generate(work, 1u, 0u, 0u, 0u);
    assert(captive_gm_spawn_groups_decode(work, groups, 512u, &group_count));
    group = &groups[0];
    gx = group->packed_position & 255u;
    gy = group->packed_position >> 8u;
    uint8_t motion_direction = gx < 63u ? 3u : 1u;
    work->b[group->record_offset + 8u] = 7u;
    module[base + 0xA227u + 14u] = module[base + 0xA227u + 15u] = 0u;
    memset(map, 0x24, sizeof(map));
    map[gy * 64u + gx] |= 0x80u;
    dispatch = (CaptiveSpawnDispatchResult){CAPTIVE_SPAWN_CHECK_POSITION,
        motion_direction, 0u, motion_direction};
    CaptiveSpawnUpdate motion;
    assert(captive_gm_spawn_continue_motion(module, size, work, group, map,
        sizeof(map), 10u, 10u, &step_records, &dispatch, 0u, &position_result, &motion, 3u));
    assert(position_result.accepted && motion.action == CAPTIVE_SPAWN_MOVED);
    assert(group->packed_position == ((gy << 8u) | (gx < 63u ? gx + 1u : gx - 1u)));
    /* The original redirects edge lookups to its zero sentinel. */
    captive_gm_generate(work, 1u, 0u, 0u, 0u);
    assert(captive_gm_spawn_groups_decode(work, groups, 512u, &group_count));
    group = &groups[0];
    group->packed_position = 0u;
    captive_gm_wset(work, group->record_offset, 0u);
    work->b[group->record_offset + 8u] = 7u;
    memset(map, 0x24, sizeof(map));
    map[0] |= 0x80u;
    dispatch = (CaptiveSpawnDispatchResult){CAPTIVE_SPAWN_CHECK_POSITION, 1u, 0u, 1u};
    assert(captive_gm_spawn_continue_motion(module, size, work, group, map,
        sizeof(map), 10u, 10u, &step_records, &dispatch, 0u, &position_result, &motion, 3u));
    assert(!position_result.accepted && motion.action == CAPTIVE_SPAWN_TURNED &&
           group->packed_position == 0u && map[0] == 0xA4u);
    module[base + 0x1321u] = 1u;
    assert(!captive_gm_spawn_continue_motion(module, size, work, group, map,
        sizeof(map), 10u, 10u, &step_records, &dispatch, 0u, &position_result, &motion, 3u));
    free(group_results);
    free(work);
    free(module);
    return 0;
}
