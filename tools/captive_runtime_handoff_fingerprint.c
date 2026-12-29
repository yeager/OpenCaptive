/* Local runtime handoff comparison helper. No original data is embedded. */
#include "captive_dungeon_runtime.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

int main(int argc, char **argv) {
    if (argc == 2 && strcmp(argv[1], "--group-remove") == 0) {
        unsigned header, instance;
        char hex[8185];
        uint8_t groups[0xffc];
        while (scanf("%u %u %8184s", &header, &instance, hex) == 3) {
            size_t n = strlen(hex) / 2u;
            if ((strlen(hex) & 1u) || n > sizeof(groups)) return 2;
            for (size_t i = 0; i < n; ++i) {
                unsigned byte;
                if (sscanf(hex + 2u*i, "%2x", &byte) != 1) return 2;
                groups[i] = (uint8_t)byte;
            }
            CaptiveGroupRemoval r;
            if (!captive_cappo_group_remove(groups, &n, header, instance, &r)) {
                puts("invalid");
                continue;
            }
            printf("%zu %zu %u ", r.removed_at, r.removed_bytes, r.removed_header);
            for (size_t i = 0; i < n; ++i) printf("%02x", groups[i]);
            putchar('\n');
        }
        return ferror(stdin) ? 2 : 0;
    }
    if (argc == 2 && strcmp(argv[1], "--death-continuation") == 0) {
        uint8_t table[64];
        if (fread(table, 1u, sizeof(table), stdin) != sizeof(table)) return 2;
        unsigned length, flags, value, depth, effect, selector;
        while (scanf("%u %u %u %u %u %u", &length, &flags, &value, &depth,
                     &effect, &selector) == 6) {
            CaptiveDeathContinuation c;
            if (length > 65535u || flags > 255u || value > 255u || depth > 65535u ||
                effect > 65535u || selector > 65535u ||
                !captive_cappo_death_continuation(table, (uint16_t)length,
                    (uint8_t)flags, (uint8_t)value, (uint16_t)depth,
                    (uint16_t)effect, (uint16_t)selector, &c)) return 2;
            printf("%u %u %u", c.remove_group, c.clear_group_flag, c.redraw_count);
            for (unsigned i = 0; i < c.redraw_count; ++i)
                printf(" %u %u", (unsigned)c.redraw[i].dx, (unsigned)c.redraw[i].al);
            putchar('\n');
        }
        return ferror(stdin) ? 2 : 0;
    }
    if (argc == 2 && strcmp(argv[1], "--death-placement") == 0) {
        uint32_t size;
        if (fread(&size, sizeof(size), 1u, stdin) != 1u || size > 2u * 1024u * 1024u)
            return 2;
        uint8_t *module = malloc(size);
        if (!module || fread(module, 1u, size, stdin) != size) { free(module); return 2; }
        unsigned state, selector, source;
        while (scanf("%u %u %u", &state, &selector, &source) == 3) {
            CaptiveCappoSpawnPlacement p;
            uint8_t high;
            if (state > 255u || selector > 255u || source > 255u ||
                !captive_cappo_death_placement(module, size, (uint8_t)state,
                    (uint8_t)selector, (uint8_t)source, &p, &high)) { free(module); return 2; }
            printf("%u %u %u %u %u\n", (unsigned)p.source, (unsigned)high,
                (unsigned)p.ordinal, (unsigned)p.packed_placement, (unsigned)p.value);
        }
        free(module);
        return ferror(stdin) ? 2 : 0;
    }
    if (argc == 2 && strcmp(argv[1], "--death-rewards") == 0) {
        unsigned state, flags, value, depth, kills, result;
        while (scanf("%u %u %u %u %u %u", &state, &flags, &value, &depth,
                     &kills, &result) == 6) {
            if (state > 255u || flags > 255u || value > 255u ||
                depth > 65535u || result > 65535u) return 2;
            CaptiveDeathRewards r = {.kills = kills, .return_result = (uint16_t)result};
            for (unsigned i = 0; i < 4u; ++i) {
                unsigned xp, inactive, wisdom;
                if (scanf("%u %u %u", &xp, &inactive, &wisdom) != 3 ||
                    inactive > 65535u || wisdom > 255u) return 2;
                r.party[i] = (CaptiveDeathPartySlot){xp, (uint16_t)inactive, (uint8_t)wisdom};
            }
            if (!captive_cappo_death_rewards(&r, (uint8_t)state, (uint8_t)flags,
                                             (uint8_t)value, (uint16_t)depth)) return 2;
            printf("%u %u", (unsigned)r.kills, (unsigned)r.return_result);
            for (unsigned i = 0; i < 4u; ++i) printf(" %u", (unsigned)r.party[i].xp);
            putchar('\n');
        }
        return ferror(stdin) ? 2 : 0;
    }
    bool neighbour_mode = (argc >= 2 && argc <= 4) && strcmp(argv[1], "--group-neighbour-death") == 0;
    unsigned cell_code = 0u;
    if (neighbour_mode && argc >= 3) {
        char *end = NULL;
        unsigned long value = strtoul(argv[2], &end, 0);
        if (!end || *end || value > 127u) return 2;
        cell_code = (unsigned)value;
    }
    bool step_match = neighbour_mode && argc == 4 && strcmp(argv[3], "match") == 0;
    bool special_5354 = argc == 2 && strcmp(argv[1], "--group-special-death") == 0;
    bool death_mode = neighbour_mode || special_5354 ||
        (argc == 2 && strcmp(argv[1], "--group-death") == 0);
    if (death_mode || (argc == 2 && strcmp(argv[1], "--group-pass") == 0)) {
        uint32_t size;
        if (fread(&size, sizeof(size), 1u, stdin) != 1u || size > 2u * 1024u * 1024u) return 2;
        uint8_t *module = malloc(size);
        if (!module || fread(module, 1u, size, stdin) != size) { free(module); return 2; }
        unsigned depth, high, sr, er, n;
        while (scanf("%u %u %u %u %u", &depth, &high, &sr, &er, &n) == 5) {
            if (!n || n > 3u || depth > 15u || high > 255u || sr > 65535u || er > 65535u)
                { free(module); return 2; }
            uint8_t groups[36] = {20u, 12u, (uint8_t)(8u + 8u*n), 0u, 0u, 2u};
            if (neighbour_mode) groups[0] = 19u;
            if (death_mode && n == 1u) groups[4] = (high & 1u) ? 0x80u : 0u;
            for (unsigned i = 0u; i < n; ++i) {
                unsigned state, selector, hp, resistance;
                if (scanf("%u %u %u %u", &state, &selector, &hp, &resistance) != 4 ||
                    state > 255u || selector > 255u || hp > 65535u || resistance > 255u)
                    { free(module); return 2; }
                uint8_t *p = groups + 8u + 8u*i;
                p[0] = (uint8_t)state; p[1] = (uint8_t)selector;
                p[2] = (uint8_t)hp; p[3] = (uint8_t)(hp >> 8u); p[4] = (uint8_t)resistance;
            }
            memcpy(groups + 8u + 8u*n, "\x82\x88\x81\x88", 4u);
            uint8_t map[2048] = {0}, dispatch = 0u;
            map[12u*64u+20u] = 0x22u;
            if (neighbour_mode) map[12u*64u+19u] = (uint8_t)(cell_code | (n == 1u ? 0x80u : 0u));
            uint8_t redraw_tables[36] = {0};
            redraw_tables[4] = 2u; redraw_tables[5] = 3u; redraw_tables[18] = 16u;
            if (neighbour_mode && cell_code >= 0x30u && cell_code <= 0x32u)
                map[12u*64u+3u] = 0xa1u;
            CaptiveCappoPlacementSlots slots;
            if (!captive_cappo_placement_reset(&slots, 0u)) { free(module); return 2; }
            memcpy(slots.slots, (uint8_t[]){20u,12u,0x30u,0u,0u,0u,1u,0u}, 8u);
            CaptivePassageRecord bank[4];
            for (unsigned i = 0; i < 4u; ++i) bank[i] = (CaptivePassageRecord){UINT16_MAX,255u,255u,0u};
            CaptiveGroupFeedback feedback = {0};
            CaptiveDungeonSchedule schedule = {.valid = true, .size = 12u + 8u*n};
            memcpy(schedule.records, groups, schedule.size);
            for (unsigned i = 0u; i <= n; ++i) schedule.origin_blocks[i] = (uint16_t)i;
            for (unsigned i = 0u; i < n; ++i) {
                schedule.initial_selectors[i] = (uint8_t)(0x80u | (groups[9u + 8u*i] & 31u));
                schedule.initial_health[i] = (uint16_t)(groups[10u+8u*i] | ((unsigned)groups[11u+8u*i] << 8u));
            }
            CaptiveDeathRewards rewards = {.party = {{0,0,2},{0,0,3},{0,2,4},{0,0,5}}};
            CaptivePlacementParty party = {0x0101u, 0u, {0,1,2,3}, 0u};
            if (neighbour_mode) { party.position = 0x0113u; party.inactive_mask = 15u; }
            CaptiveStepRecords steps;
            captive_step_records_init(&steps);
            if (step_match) steps.code_1b[2] = (CaptiveStepRecord){0x0c13u, 1u, 0x10u};
            uint16_t selector = (uint16_t)sr, effect = (uint16_t)er;
            CaptivePlacementPassages p = {bank, (uint16_t)depth, (uint8_t)high,
                groups, 12u + 8u*n, &dispatch, &selector, &effect, &feedback};
            p.redraw_tables = redraw_tables;
            p.special_5354 = special_5354;
            bool track_zero = !death_mode && size > 0xe3fu * 16u + 0x92adu &&
                module[0xe3fu * 16u + 0x92adu] != 0u;
            p.forced_damage = track_zero;
            if (track_zero) {
                p.groups = schedule.records;
                p.schedule = &schedule;
            }
            if (death_mode) {
                p.groups = schedule.records;
                p.schedule = &schedule;
                p.death_rewards = &rewards;
                p.remove_instance = captive_dungeon_schedule_remove_instance;
            }
            bool ok = captive_cappo_placement_expire_pass_with_passages(&slots, 0u, NULL,
                module, size, map, sizeof(map), 3u, &steps, NULL, NULL, &party, &p);
            printf("%u %u %u %u %u %u ", ok, dispatch, selector, effect, feedback.head, feedback.count);
            for (unsigned i = 0; i < feedback.count; ++i)
                printf("%u %u ", feedback.entries[i].ordinal, feedback.entries[i].damage);
            if (death_mode) {
                for (size_t i = 0; i < schedule.size; ++i) printf("%02x", schedule.records[i]);
                printf(" %u %u", (unsigned)rewards.kills, (unsigned)rewards.return_result);
                for (unsigned i = 0; i < 4u; ++i) printf(" %u", (unsigned)rewards.party[i].xp);
                putchar(' ');
                unsigned slot = neighbour_mode ? 8u : 16u;
                for (unsigned i = slot; i < slot + 8u; ++i) printf("%02x", slots.slots[i]);
                printf(" %u", (unsigned)map[12u*64u+(neighbour_mode ? 19u : 20u)]);
                printf(" %u", (unsigned)map[12u*64u+3u]);
                putchar(' ');
                for (unsigned i = slot + 8u; i < slot + 32u; ++i) printf("%02x", slots.slots[i]);
            } else for (unsigned i = 0; i < 8u + 8u*n; ++i) printf("%02x", track_zero ? schedule.records[i] : groups[i]);
            putchar('\n');
        }
        free(module);
        return ferror(stdin) ? 2 : 0;
    }
    if (argc == 2 && strcmp(argv[1], "--group-hit-mode") == 0) {
        unsigned state, health, random, accumulated, resistance, strength, damage, hit_mode;
        while (scanf("%u %u %u %u %u %u %u %u", &state, &health, &random,
                     &accumulated, &resistance, &strength, &damage, &hit_mode) == 8) {
            if (state > 255u || health > 65535u || random > 65535u ||
                resistance > 255u || strength > 65535u || damage > 1u || hit_mode > 1u) return 2;
            CaptiveGroupHitState hit = {(uint8_t)state, (uint16_t)health,
                (uint16_t)random, (uint32_t)accumulated};
            int result = captive_cappo_group_hit_mode(&hit, (uint8_t)resistance,
                (uint16_t)strength, damage != 0u, hit_mode != 0u);
            printf("%d %u %u %u %u\n", result, (unsigned)hit.state,
                (unsigned)hit.health, (unsigned)hit.random, (unsigned)hit.accumulated);
        }
        return ferror(stdin) ? 2 : 0;
    }
    if (argc == 2 && strcmp(argv[1], "--group-hit") == 0) {
        unsigned state, health, random, accumulated, resistance, strength;
        while (scanf("%u %u %u %u %u %u", &state, &health, &random,
                     &accumulated, &resistance, &strength) == 6) {
            if (state > 255u || health > 65535u || random > 65535u ||
                resistance > 255u || strength > 65535u) return 2;
            CaptiveGroupHitState hit = {(uint8_t)state, (uint16_t)health,
                (uint16_t)random, (uint32_t)accumulated};
            int result = captive_cappo_group_hit(&hit, (uint8_t)resistance, (uint16_t)strength);
            printf("%d %u %u %u %u\n", result, (unsigned)hit.state,
                (unsigned)hit.health, (unsigned)hit.random, (unsigned)hit.accumulated);
        }
        return ferror(stdin) ? 2 : 0;
    }
    if (argc != 4 && argc != 5) return 2;
    unsigned long values[4] = {0};
    for (unsigned i = 0u; i < (unsigned)(argc - 1); ++i) {
        char *end = NULL;
        errno = 0;
        values[i] = strtoul(argv[i + 1u], &end, 0);
        if (errno || !end || end == argv[i + 1u] || *end || values[i] > 65535ul)
            return 2;
    }
    if (values[0] > 4ul) return 2;
    CaptiveGmWork *work = malloc(sizeof(*work));
    if (!work) return 2;
    captive_gm_generate(work, 6u, 67u, 0u, 0u);
    CaptiveCappoPlacementSlots slots;
    CaptiveDungeonRuntime runtime;
    if (!captive_cappo_placement_reset(&slots, 0u) ||
        !captive_dungeon_runtime_init(&runtime, work, (CaptiveSpawnClock){0}, &slots, 0u, 0u)) {
        free(work);
        return 2;
    }
    runtime.return_clock = (CaptiveNavigationReturnClock){(uint16_t)values[0], (uint16_t)values[1]};
    runtime.return_position = (uint16_t)values[2];
    if (values[3] > 1ul) { free(work); return 2; }
    runtime.placement_gate = values[3] != 0ul;
    bool ok = captive_dungeon_runtime_enter_level(&runtime, work);
    free(work);
    if (!ok) return 2;
    printf("%u %u %u", (unsigned)runtime.return_clock.phase,
           (unsigned)runtime.return_clock.countdown, (unsigned)runtime.return_position);
    if (argc == 5) printf(" %u", (unsigned)runtime.placement_gate);
    putchar('\n');
    return 0;
}
