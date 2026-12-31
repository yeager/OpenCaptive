/* Native movement classifications for the optional local CAPPO oracle. */
#include "captive_gm_translate.h"
#include "captive_gm_generator.h"
#include "captive_dos_map_load.h"
#include "captive_dungeon_runtime.h"
#include "captive_direction.h"
#include "captive_data.h"
#include "game_state.h"
#include "captive_navigation.h"
#include "captive_spawn_dispatch.h"
#include "sha256.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Movement classification requires a powered party. These probes test terrain
 * independently of the campaign's droid activation state. */
static void power_movement_probe(GameState *gs) {
    gs->droids[0].hp_max = 0;
    gs->droids[0].chip_installed = true;
    gs->droids[0].energy_max = 1;
    gs->droids[0].energy = 1;
}

int main(int argc, char **argv) {
    if (argc == 2 && !strcmp(argv[1], "--character-names")) {
        char name[64];
        while (fgets(name, sizeof(name), stdin)) {
            size_t length = strcspn(name, "\r\n");
            if (length == sizeof(name) - 1u) return 2;
            name[length] = '\0';
            Droid droid = {0};
            if (!captive_droid_initialize_character(&droid, name) ||
                strcmp(droid.name, name)) return 2;
            printf("%u %u %u %u %u\n", droid.character_values[0],
                   droid.character_values[1], droid.character_values[2],
                   droid.skill_levels[0], droid.skill_levels[1]);
        }
        return ferror(stdin) ? 2 : 0;
    }
    if (argc >= 4 && !strcmp(argv[1], "--snapshot-walk")) {
        char *end = NULL;
        errno = 0;
        unsigned long segment = strtoul(argv[3], &end, 16);
        if (errno || !end || end == argv[3] || *end || segment > UINT16_MAX)
            return 2;
        FILE *file = fopen(argv[2], "rb");
        uint8_t *memory = malloc(0x100000u);
        GameState *gs = calloc(1u, sizeof(*gs));
        if (!file || !memory || !gs) {
            if (file) fclose(file);
            free(memory); free(gs);
            return 1;
        }
        bool read_ok = fread(memory, 1, 0x100000u, file) == 0x100000u &&
                       fgetc(file) == EOF && !ferror(file);
        fclose(file);
        game_state_init(gs, GAME_CAPTIVE, 1);
        bool imported = read_ok && game_state_new_captive_dos_snapshot(
            gs, memory, 0x100000u, (uint16_t)segment);
        free(memory);
        if (!imported) { free(gs); return 1; }
        /* Movement classification depends on the GM selector and source
         * records. Do not compare a map whose provenance could not be rebuilt. */
        if (gs->levels[0].cells[gs->party_y][gs->party_x].gm_source_type == UINT16_MAX) {
            free(gs);
            return 1;
        }
        /* The standalone DOS importer deliberately has no native scheduler.
         * Exercise the live movement gate and marker lifecycle in this probe. */
        gs->captive_runtime_active = 1u;
        gs->captive_runtime.party_marker_underlay = false;
        power_movement_probe(gs);
        static const int dx[] = {0, 1, 0, -1}, dy[] = {-1, 0, 1, 0};
        printf("start %d %d %u\n", gs->party_x, gs->party_y,
               captive_raw_direction(gs->party_dir));
        for (int i = 4; i < argc; ++i) {
            bool moved;
            if (!strcmp(argv[i], "47") || !strcmp(argv[i], "49")) {
                moved = game_state_turn_party(gs, !strcmp(argv[i], "47") ? -1 : 1);
            } else if (!strcmp(argv[i], "48") || !strcmp(argv[i], "50") ||
                       !strcmp(argv[i], "4B") || !strcmp(argv[i], "4D")) {
                unsigned offset = !strcmp(argv[i], "50") ? 2u :
                                  !strcmp(argv[i], "4B") ? 3u :
                                  !strcmp(argv[i], "4D") ? 1u : 0u;
                unsigned direction = ((unsigned)gs->party_dir + offset) % 4u;
                moved = game_state_move_party(gs, dx[direction], dy[direction]);
            } else {
                free(gs);
                return 2;
            }
            printf("%s %u %d %d %u\n", argv[i], (unsigned)moved,
                   gs->party_x, gs->party_y, captive_raw_direction(gs->party_dir));
        }
        free(gs);
        return 0;
    }
    if (argc == 2 && !strcmp(argv[1], "--passage-probe")) {
        unsigned source, target, direction, mode, matched, state;
        static const int dx[] = {0, -1, 0, 1}, dy[] = {-1, 0, 1, 0};
        while (scanf("%u %u %u %u %u %u", &source, &target, &direction,
                     &mode, &matched, &state) == 6) {
            if (source > 255u || target > 255u || direction > 3u || mode > 65535u ||
                matched > 1u || state > 255u) return 2;
            uint16_t pos = (uint16_t)(((16 + dy[direction]) << 8) | (32 + dx[direction]));
            CaptiveStepRecords records;
            captive_step_records_init(&records);
            if (matched) {
                records.code_1b[0].position = records.code_50[0].position = pos;
                records.code_1b[0].state = records.code_50[0].state = (uint8_t)state;
            }
            bool equal;
            if (!captive_spawn_passage_probe_equal((uint8_t)source, (uint8_t)target,
                    (uint8_t)direction, pos, (uint16_t)mode, &records, &equal)) return 2;
            printf("%u\n", (unsigned)equal);
        }
        return ferror(stdin) ? 2 : 0;
    }
    if (argc == 5 && (!strcmp(argv[1], "--setup-origin-roundtrip") ||
                      !strcmp(argv[1], "--entry-steps"))) {
        bool entry_steps = !strcmp(argv[1], "--entry-steps");
        uint16_t params[3];
        for (unsigned i = 0u; i < 3u; ++i) {
            char *end = NULL;
            errno = 0;
            unsigned long value = strtoul(argv[i + 2], &end, 0);
            if (errno || !end || end == argv[i + 2] || *end || value > UINT16_MAX) return 2;
            params[i] = (uint16_t)value;
        }
        static GameState initial, probe;
        game_state_init(&initial, GAME_CAPTIVE, 1);
        if (!game_state_new_captive_mission_at_landing(&initial, 1, params[0], params[1], 2u, params[2]) ||
            !game_state_relocate_party(&initial, initial.captive_setup_x, initial.captive_setup_y)) return 2;
        initial.captive_route_index = 1u;
        if (!game_state_captive_advance_setup(&initial)) return 2;
        if (entry_steps) {
            CaptiveGmWork *work = malloc(sizeof(*work));
            if (!work) return 2;
            captive_gm_generate(work, initial.captive_gm_ax, initial.captive_gm_bx,
                initial.captive_gm_cx, initial.captive_gm_dx);
            /* Movement uses the same generated links as runtime initialization. */
            size_t doors = captive_gm_wget(work, 0x3590u);
            size_t links = captive_gm_wget(work, 0x3592u);
            bool ready = doors + sizeof(initial.captive_runtime.door_links) <= sizeof(work->b) &&
                links + sizeof(initial.captive_runtime.links) <= sizeof(work->b);
            if (ready) {
                memcpy(initial.captive_runtime.door_links, work->b + doors,
                       sizeof(initial.captive_runtime.door_links));
                memcpy(initial.captive_runtime.links, work->b + links,
                       sizeof(initial.captive_runtime.links));
            }
            free(work);
            if (!ready) return 2;
        }
        initial.captive_runtime_active = 1u;
        initial.captive_runtime.party_marker_underlay =
            (initial.levels[0].cells[initial.party_y][initial.party_x].captive_code & 0x80u) != 0u;
        power_movement_probe(&initial);
        static const int dx[] = {0, -1, 0, 1}, dy[] = {-1, 0, 1, 0};
        if (entry_steps) printf("%d %d\n", initial.party_x, initial.party_y);
        for (unsigned d = 0u; d < 4u; ++d) {
            if (entry_steps) {
                probe = initial;
                bool moved = game_state_move_party(&probe, dx[d], dy[d]);
                unsigned marker = moved ?
                    (probe.levels[0].cells[initial.party_y][initial.party_x].flags >> 7u) & 1u : 0u;
                printf("%u %d %d %u\n", (unsigned)moved, probe.party_x, probe.party_y, marker);
                continue;
            }
            int x = initial.party_x + dx[d], y = initial.party_y + dy[d];
            bool eligible = x >= 0 && x < MAP_WIDTH && y >= 0 && y < MAP_HEIGHT &&
                (initial.levels[0].cells[initial.party_y][initial.party_x].captive_code & 0x7fu) == 0x20u &&
                (initial.levels[0].cells[y][x].captive_code & 0x7fu) == 0x20u;
            bool moved = false, returned = false;
            unsigned marker = 0u;
            if (eligible) {
                probe = initial;
                moved = game_state_move_party(&probe, dx[d], dy[d]);
                if (moved) {
                    marker = (probe.levels[0].cells[initial.party_y][initial.party_x].flags >> 7u) & 1u;
                    returned = game_state_move_party(&probe, -dx[d], -dy[d]) &&
                        probe.party_x == initial.party_x && probe.party_y == initial.party_y;
                }
            }
            printf("%u %u %u %u\n", (unsigned)eligible, (unsigned)moved,
                   (unsigned)returned, marker);
        }
        return 0;
    }
    if (argc == 2 && !strcmp(argv[1], "--party-origin-markers")) {
        static GameState gs;
        static const int dx[] = {0, -1, 0, 1}, dy[] = {-1, 0, 1, 0};
        for (unsigned direction = 0u; direction < 4u; ++direction)
            for (unsigned marker = 0u; marker < 2u; ++marker) {
                game_state_init(&gs, GAME_CAPTIVE, 1);
                gs.num_levels = 1;
                gs.captive_runtime_active = 1u;
                gs.party_x = gs.party_y = 10;
                gs.captive_runtime.party_marker_underlay = marker != 0u;
                power_movement_probe(&gs);
                MapCell *origin = &gs.levels[0].cells[10][10];
                MapCell *target = &gs.levels[0].cells[10 + dy[direction]][10 + dx[direction]];
                origin->type = target->type = CELL_FLOOR;
                origin->captive_code = (uint8_t)(0x20u | marker << 7u);
                origin->flags = 0x80u;
                target->captive_code = 0x20u;
                bool moved = game_state_move_party(&gs, dx[direction], dy[direction]);
                printf("%u %d %d %u\n", (unsigned)moved, gs.party_x, gs.party_y,
                       (unsigned)((origin->flags >> 7u) & 1u));
            }
        return 0;
    }
    if ((argc == 2 || (argc == 3 && !strcmp(argv[2], "--all-sources"))) &&
        (!strcmp(argv[1], "--setup-player") || !strcmp(argv[1], "--dungeon-player"))) {
        static GameState gs;
        game_state_init(&gs, GAME_CAPTIVE, 1);
        gs.num_levels = 1;
        gs.captive_runtime_active = 1u;
        gs.captive_gm_cx = !strcmp(argv[1], "--setup-player") ? 2u : 0u;
        power_movement_probe(&gs);
        captive_step_records_init(&gs.captive_step_records);
        gs.party_x = gs.party_y = 10;
        static const int dx[] = {0, -1, 0, 1}, dy[] = {-1, 0, 1, 0};
        static const unsigned sources[] = {0x20u, 0x38u, 0x39u, 0x3au};
        for (unsigned s = 0u; s < (argc == 3 ? 128u : 4u); ++s)
            for (unsigned code = 0u; code < 128u; ++code)
                for (unsigned dir = 0u; dir < 4u; ++dir)
                    for (unsigned marker = 0u; marker < 2u; ++marker) {
                        gs.levels[0].cells[10][10].captive_code =
                            (uint8_t)(argc == 3 ? s : sources[s]);
                        MapCell *cell = &gs.levels[0].cells[10 + dy[dir]][10 + dx[dir]];
                        cell->gm_source_type = 0u;
                        cell->captive_code = (uint8_t)code;
                        cell->flags = (uint8_t)(marker << 7u);
                        cell->type = captive_is_door_code((uint8_t)code) ? CELL_DOOR :
                            captive_gm_output_cell_is_blocked((uint8_t)code) ? CELL_WALL : CELL_FLOOR;
                        printf("%u\n", (unsigned)game_state_can_move_party(&gs, dx[dir], dy[dir]));
                    }
        return 0;
    }
    if (argc == 2 && !strcmp(argv[1], "--special-steps")) {
        static GameState gs;
        game_state_init(&gs, GAME_CAPTIVE, 1);
        gs.num_levels = 1;
        gs.captive_runtime_active = 1u;
        gs.captive_gm_cx = 0u;
        power_movement_probe(&gs);
        static const int dx[] = {0, -1, 0, 1}, dy[] = {-1, 0, 1, 0};
        static const uint8_t codes[] = {0x1c, 0x1d, 0x26, 0x27, 0x30, 0x3c, 0x3d};
        for (unsigned c = 0; c < sizeof(codes); ++c)
            for (unsigned dir = 0; dir < 4; ++dir)
                for (unsigned facing = 0; facing < 4; ++facing)
                    for (unsigned marker = 0; marker < 2; ++marker) {
                        gs.party_x = gs.party_y = 10;
                        gs.party_dir = captive_native_direction(facing);
                        MapCell *origin = &gs.levels[0].cells[10][10];
                        MapCell *target = &gs.levels[0].cells[10 + dy[dir]][10 + dx[dir]];
                        origin->captive_code = 0x20u;
                        target->gm_source_type = 0u;
                        target->type = CELL_WALL;
                        target->captive_code = codes[c];
                        target->flags = marker ? 0x80u : 0u;
                        bool moved = game_state_move_party(&gs, dx[dir], dy[dir]);
                        printf("%u %u\n", (unsigned)moved, captive_raw_direction(gs.party_dir));
                    }
        return 0;
    }
    if (argc == 5 && (!strcmp(argv[1], "--setup-result") ||
                      !strcmp(argv[1], "--landing-result") ||
                      !strcmp(argv[1], "--reentry-result") ||
                      !strcmp(argv[1], "--return-chain-result"))) {
        bool reentry = !strcmp(argv[1], "--reentry-result");
        bool return_chain = !strcmp(argv[1], "--return-chain-result");
        if (return_chain) reentry = true;
        uint16_t params[3];
        for (unsigned i = 0u; i < 3u; ++i) {
            char *end = NULL;
            errno = 0;
            unsigned long value = strtoul(argv[i + 2], &end, 0);
            if (errno || !end || end == argv[i + 2] || *end || value > UINT16_MAX) return 2;
            params[i] = (uint16_t)value;
        }
        static GameState gs;
        game_state_init(&gs, GAME_CAPTIVE, 1);
        if (return_chain) {
            if (!game_state_new_captive_mission_at_landing(
                    &gs, 1, params[0], params[1], 2u, params[2]) ||
                !game_state_relocate_party(&gs, gs.captive_setup_x, gs.captive_setup_y)) return 2;
            gs.captive_route_index = 1u;
            if (!game_state_captive_advance_setup(&gs) || gs.captive_gm_cx != 0u) return 2;
            CaptiveNavigationPointSets points = {0};
            CaptiveNavigationReturnState state = {
                .dirty = 0xffu, .phase = 3u, .return_phase = 3u, .point_index = 1u
            };
            points.metadata_a[0].type = 1u;
            if (captive_navigation_return_dispatch(&points, &state) != CAPTIVE_RETURN_REENTER ||
                state.phase != 1u || state.dirty || !(points.metadata_a[0].flags & 2u) ||
                state.marked_count != 1u) return 2;
        }
        if (reentry) {
            uint16_t route = gs.captive_route_index;
            if (!game_state_new_captive_mission_with_gm_params(
                    &gs, 1, return_chain ? gs.captive_gm_ax : params[0],
                    return_chain ? gs.captive_gm_bx : params[1], 2u,
                    return_chain ? gs.captive_gm_dx : params[2]) ||
                !game_state_relocate_party(&gs, gs.captive_setup_x, gs.captive_setup_y)) return 2;
            if (return_chain) gs.captive_route_index = route;
            CaptiveNavigationReentryState continuation = {0};
            captive_navigation_finish_reentry(&continuation, (uint16_t)gs.party_x,
                                               (uint16_t)gs.party_y);
            gs.captive_runtime.return_clock.phase = continuation.return_phase;
            gs.captive_runtime.return_clock.countdown = continuation.countdown;
        } else if (!strcmp(argv[1], "--landing-result")) {
            if (!game_state_new_captive_mission_at_landing(
                    &gs, 1, params[0], params[1], 2u, params[2])) return 2;
        } else {
            if (!game_state_new_captive_mission_at_landing(
                    &gs, 1, params[0], params[1], 2u, params[2])) return 2;
            gs.captive_route_index = 1u;
            if (!game_state_relocate_party(&gs, gs.captive_setup_x, gs.captive_setup_y) ||
                !game_state_captive_advance_setup(&gs)) return 2;
        }
        uint8_t map[2048], digest[32];
        for (unsigned i = 0u; i < sizeof(map); ++i)
            map[i] = gs.levels[0].cells[i / 64u][i % 64u].captive_code;
        sha256_digest(map, sizeof(map), digest);
        if (!strcmp(argv[1], "--landing-result"))
            printf("%d %d %u ", gs.captive_setup_x, gs.captive_setup_y, gs.captive_gm_cx);
        else
            printf("%d %d %u %u ", gs.party_x, gs.party_y, (unsigned)gs.party_dir, gs.captive_gm_cx);
        for (unsigned i = 0u; i < sizeof(digest); ++i) printf("%02x", digest[i]);
        printf(" %u %u ", gs.captive_runtime.return_clock.phase,
               gs.captive_runtime.return_clock.countdown);
        /* The desktop initializes runtime tables from the generated work segment
         * when it enters the dungeon. Compare the same source buffers here. */
        static CaptiveGmWork work;
        captive_gm_generate(&work, gs.captive_gm_ax, gs.captive_gm_bx,
                            gs.captive_gm_cx, gs.captive_gm_dx);
        unsigned doors = captive_gm_wget(&work, 0x3590u);
        unsigned links = captive_gm_wget(&work, 0x3592u);
        if (doors + 128u > sizeof(work.b) || links + 96u > sizeof(work.b)) return 2;
        sha256_digest(work.b + doors, 128u, digest);
        for (unsigned i = 0u; i < sizeof(digest); ++i) printf("%02x", digest[i]);
        putchar(' ');
        sha256_digest(work.b + links, 96u, digest);
        for (unsigned i = 0u; i < sizeof(digest); ++i) printf("%02x", digest[i]);
        putchar('\n');
        return 0;
    }
    if (argc == 2 && !strcmp(argv[1], "--setup-facing")) {
        static GameState gs;
        for (unsigned facing = 0u; facing < 4u; ++facing) {
            game_state_init(&gs, GAME_CAPTIVE, 1);
            if (!game_state_new_captive_mission_at_landing(&gs, 1, 0, 0, 2, 0)) return 2;
            gs.captive_route_index = 1u;
            if (!game_state_relocate_party(&gs, gs.captive_setup_x, gs.captive_setup_y)) return 2;
            gs.party_dir = (Direction)facing;
            if (!game_state_captive_advance_setup(&gs)) return 2;
            printf("%u\n", (unsigned)gs.party_dir);
        }
        return 0;
    }
    if (argc == 6 && !strcmp(argv[1], "--generated-boundary-steps")) {
        uint16_t params[4];
        for (unsigned i = 0u; i < 4u; ++i) {
            char *end = NULL;
            errno = 0;
            unsigned long value = strtoul(argv[i + 2], &end, 0);
            if (errno || !end || end == argv[i + 2] || *end || value > UINT16_MAX) return 2;
            params[i] = (uint16_t)value;
        }
        static GameState gs;
        game_state_init(&gs, GAME_CAPTIVE, 1);
        if (!game_state_new_captive_mission_with_gm_params(
                &gs, 1, params[0], params[1], params[2], params[3])) return 2;
        gs.captive_runtime_active = 1u;
        power_movement_probe(&gs);
        gs.captive_runtime.party_marker_underlay =
            (gs.levels[0].cells[gs.party_y][gs.party_x].captive_code & 0x80u) != 0u;
        static const int dx[] = {0, -1, 0, 1}, dy[] = {-1, 0, 1, 0};
        printf("%d %d", gs.party_x, gs.party_y);
        for (unsigned d = 0u; d < 4u; ++d)
            printf(" %d", !game_state_can_move_party(&gs, dx[d], dy[d]));
        putchar('\n');
        return 0;
    }
    if ((argc == 2 || (argc == 3 && !strcmp(argv[2], "--all-sources"))) &&
                     (!strcmp(argv[1], "--setup-direct") ||
                      !strcmp(argv[1], "--dungeon-direct"))) {
        static GameState gs;
        game_state_init(&gs, GAME_CAPTIVE, 1);
        gs.num_levels = 1;
        gs.captive_runtime_active = 1u;
        gs.captive_gm_cx = !strcmp(argv[1], "--setup-direct") ? 2u : 0u;
        power_movement_probe(&gs);
        gs.party_x = gs.party_y = 10;
        captive_step_records_init(&gs.captive_step_records);
        static const int dx[] = {0, -1, 0, 1}, dy[] = {-1, 0, 1, 0};
        static const unsigned sources[] = {0u, 0x38u, 0x39u, 0x3au};
        for (unsigned s = 0; s < (argc == 3 ? 128u : 4u); ++s)
            for (unsigned code = 0; code < 128u; ++code)
                for (unsigned dir = 0; dir < 4u; ++dir)
                    for (unsigned marker = 0; marker < 2u; ++marker) {
                        gs.levels[0].cells[10][10].captive_code =
                            (uint8_t)(argc == 3 ? s : sources[s]);
                        MapCell *cell = &gs.levels[0].cells[10 + dy[dir]][10 + dx[dir]];
                        cell->gm_source_type = 0u;
                        cell->captive_code = (uint8_t)code;
                        cell->flags = (uint8_t)(marker << 7u);
                        cell->type = captive_gm_cell_is_blocked((uint8_t)code)
                            ? CELL_WALL : CELL_FLOOR;
                        printf("%d\n", !game_state_can_move_party(&gs, dx[dir], dy[dir]));
                    }
        return 0;
    }
    if (argc == 2 && !strcmp(argv[1], "--countdown-records-1b")) {
        static const uint8_t states[] = {0, 1, 2, 3, 4, 0x7f, 0x80, 0x81, 0xff};
        for (size_t s = 0u; s < sizeof(states); ++s)
            for (unsigned flags = 0u; flags < 256u; ++flags) {
                if (!(flags & 0x10u)) continue;
                for (unsigned marker = 0u; marker < 2u; ++marker) {
                    CaptiveStepRecord record = {0x1020u, states[s], (uint8_t)flags};
                    uint16_t position = 0xaaaau;
                    bool done = captive_step_record_1b_countdown(&record,
                        (uint8_t)(marker << 7u), &position);
                    printf("%u %u %u %u %u\n", (unsigned)done, (unsigned)position,
                           (unsigned)record.state, (unsigned)record.flags,
                           (unsigned)record.position);
                }
            }
        return 0;
    }
    if (argc == 2 && !strcmp(argv[1], "--idle-records-50-map")) {
        unsigned state, flags, cell;
        while (scanf("%u %u %u", &state, &flags, &cell) == 3) {
            if (state > 255u || flags > 255u || cell > 255u) return 2;
            CaptiveStepRecord record = {0x1020u, (uint8_t)state, (uint8_t)flags};
            uint8_t raw = (uint8_t)cell;
            bool done = captive_step_record_50_countdown(&record, &raw);
            printf("%u %u %u %u %u\n", (unsigned)done, (unsigned)record.position,
                   (unsigned)record.state, (unsigned)record.flags, (unsigned)raw);
        }
        return ferror(stdin) ? 1 : 0;
    }
    if (argc == 2 && !strcmp(argv[1], "--idle-records-50")) {
        static const uint8_t states[] = {0, 1, 2, 3, 4, 0x1e, 0x7f, 0x80, 0xfe, 0xff};
        for (size_t s = 0; s < sizeof(states); ++s)
            for (unsigned flags = 0; flags < 256u; ++flags) {
                if (!(flags & 0x10u)) continue;
                CaptiveStepRecord record = {0x1020u, states[s], (uint8_t)flags};
                captive_step_record_50_idle_tick(&record);
                printf("%u %u %u\n", record.position, record.state, record.flags);
            }
        return 0;
    }
    if (argc == 2 && !strcmp(argv[1], "--idle-records")) {
        static const uint8_t states[] = {0, 1, 2, 3, 4, 0x1e, 0x7f, 0x80, 0xfe, 0xff};
        for (size_t s = 0; s < sizeof(states); ++s)
            for (unsigned flags = 0; flags < 256u; ++flags) {
                if (flags & 0x10u) continue;
                CaptiveStepRecord record = {0x1020u, states[s], (uint8_t)flags};
                captive_step_record_idle_tick(&record);
                printf("%u %u\n", record.state, record.flags);
            }
        return 0;
    }
    if (argc == 2 && !strcmp(argv[1], "--live-direct")) {
        static GameState gs;
        game_state_init(&gs, GAME_CAPTIVE, 1);
        gs.num_levels = 1;
        gs.captive_runtime_active = 1u;
        power_movement_probe(&gs);
        gs.party_x = gs.party_y = 10;
        static const int vx[] = {0, 1, 0, -1}, vy[] = {-1, 0, 1, 0};
        for (unsigned code = 0; code < 128u; ++code)
            for (unsigned dir = 0; dir < 4u; ++dir)
                for (unsigned baseline = 0; baseline < 2u; ++baseline)
                    for (unsigned marker = 0; marker < 2u; ++marker) {
                        MapCell *cell = &gs.levels[0].cells[10 + vy[dir]][10 + vx[dir]];
                        cell->type = CELL_FLOOR;
                        cell->gm_source_type = 0;
                        cell->captive_code = (uint8_t)(code | (baseline << 7u));
                        cell->flags = (uint8_t)(marker << 7u);
                        printf("%d\n", !game_state_can_move_party(&gs, vx[dir], vy[dir]));
                    }
        return 0;
    }
    bool iris_records = argc == 3 && !strcmp(argv[1], "--player-iris-record-steps");
    bool player_records = argc == 3 && (iris_records || !strcmp(argv[1], "--player-record-steps")) &&
        (!strcmp(argv[2], "setup") || !strcmp(argv[2], "dungeon"));
    if ((argc == 2 && !strcmp(argv[1], "--live-record-steps")) || player_records) {
        static GameState gs;
        game_state_init(&gs, GAME_CAPTIVE, 1);
        gs.num_levels = 1;
        if (player_records) {
            gs.captive_runtime_active = 1u;
            gs.captive_gm_cx = !strcmp(argv[2], "setup") ? 2u : 0u;
            power_movement_probe(&gs);
        }
        captive_step_records_init(&gs.captive_step_records);
        unsigned code, marker, position;
        while (scanf("%u %u %u", &code, &marker, &position) == 3) {
            if (code > 255u || marker > 1u || position > 65535u) return 2;
            unsigned x = position & 255u, y = position >> 8u;
            if (x == 0u || x >= MAP_WIDTH || y >= MAP_HEIGHT) return 2;
            gs.party_x = (int)x - 1;
            gs.party_y = (int)y;
            gs.levels[0].cells[y][x - 1u].captive_code = 0x20u;
            MapCell *cell = &gs.levels[0].cells[y][x];
            cell->type = CELL_FLOOR;
            cell->gm_source_type = 0;
            cell->captive_code = (uint8_t)code;
            cell->flags = marker ? 0x80u : 0u;
            cell->captive_iris_index = 0u;
            if (iris_records && ((code & 0x7fu) == 0x54u || (code & 0x7fu) == 0x5cu)) {
                cell->type = CELL_IRIS_LOCKED_0;
                cell->captive_iris_index = 1u;
            }
            CaptiveStepRecord *records = (code & 0x7Fu) == 0x1Bu
                ? gs.captive_step_records.code_1b : gs.captive_step_records.code_50;
            for (unsigned i = 0; i < 4u; ++i) {
                unsigned key, state;
                if (scanf("%u %u", &key, &state) != 2 || key > 65535u || state > 255u)
                    return 2;
                records[i] = (CaptiveStepRecord){(uint16_t)key, (uint8_t)state};
            }
            printf("%d\n", !game_state_can_move_party(&gs, 1, 0));
        }
        return ferror(stdin) ? 2 : 0;
    }
    static const int dx[4] = {0, 1, 0, -1};
    static const int dy[4] = {-1, 0, 1, 0};
    if (argc == 6 && (!strcmp(argv[1], "--generated-landing") ||
                      !strcmp(argv[1], "--generated-map-steps") ||
                      !strcmp(argv[1], "--generated-live-steps") ||
                      !strcmp(argv[1], "--generated-setup-steps"))) {
        uint16_t params[4];
        for (int i = 0; i < 4; ++i) {
            char *end = NULL;
            errno = 0;
            unsigned long value = strtoul(argv[i + 2], &end, 0);
            if (errno || !end || *end || end == argv[i + 2] || value > UINT16_MAX)
                return 2;
            params[i] = (uint16_t)value;
        }
        static GameState gs;
        game_state_init(&gs, GAME_CAPTIVE, 1);
        bool live_steps = !strcmp(argv[1], "--generated-live-steps");
        bool generated = live_steps
            ? game_state_new_captive_mission_with_gm_params(
                &gs, 1, params[0], params[1], params[2], params[3])
            : game_state_new_captive_mission_at_landing(
                &gs, 1, params[0], params[1], params[2], params[3]);
        if (!generated) return 2;
        /* Print in CAPPO direction order, matching --landing. */
        static const int map_dx[4] = {0, -1, 0, 1};
        bool setup_steps = !strcmp(argv[1], "--generated-setup-steps");
        bool fresh_steps = !strcmp(argv[1], "--generated-map-steps");
        if (setup_steps && params[2] != 2u) return 2;
        if (live_steps && params[2] != 0u) return 2;
        if (live_steps || fresh_steps) {
            gs.captive_runtime_active = 1u;
            /* The plain 6284 oracle uses phase three, independently of
             * the parameters that generated this fresh map. */
            if (fresh_steps) gs.captive_gm_cx = 0u;
            power_movement_probe(&gs);
            /* Compare the fresh generated map before any party marker or
             * runtime changes, matching the original oracle's input. */
            for (int y = 0; y < MAP_HEIGHT; ++y)
                for (int x = 0; x < MAP_WIDTH; ++x) {
                    MapCell *cell = &gs.levels[0].cells[y][x];
                    cell->flags = (uint8_t)((cell->flags & 0x7fu) | (cell->captive_code & 0x80u));
                }
        }
        if (setup_steps) {
            gs.captive_runtime_active = 1u;
            power_movement_probe(&gs);
            /* The probe visits every origin independently. Restore the
             * generated landing cell's marker before comparing the map. */
            MapCell *entry = &gs.levels[0].cells[gs.party_y][gs.party_x];
            entry->flags = (uint8_t)((entry->flags & 0x7fu) | (entry->captive_code & 0x80u));
        }
        if (!strcmp(argv[1], "--generated-map-steps") || setup_steps || live_steps) {
            for (int y = 0; y < MAP_HEIGHT; ++y) {
                for (int x = 0; x < MAP_WIDTH; ++x) {
                    gs.party_x = x;
                    gs.party_y = y;
                    for (unsigned d = 0; d < 4; ++d)
                        printf("%d ", !game_state_can_move_party(&gs, map_dx[d], dy[d]));
                }
            }
            putchar('\n');
            return 0;
        }
        for (unsigned d = 0; d < 4; ++d)
            printf("%d\n", !game_state_can_move_party(&gs, map_dx[d], dy[d]));
        return 0;
    }
    if (argc == 2 && !strcmp(argv[1], "--init-records")) {
        CaptiveStepRecords records;
        captive_step_records_init(&records);
        for (unsigned bank = 0; bank < 2; ++bank) {
            const CaptiveStepRecord *items = bank ? records.code_50 : records.code_1b;
            for (unsigned i = 0; i < 4; ++i)
                printf("%u %u\n", items[i].position, items[i].state);
        }
        return records.valid == 1u ? 0 : 1;
    }
    if (argc == 2 && !strcmp(argv[1], "--record-cases")) {
        unsigned code, position, keys[4], states[4];
        while (scanf("%u %u", &code, &position) == 2) {
            CaptiveStepRecord records[4];
            if (code > 255u || position > 65535u) return 2;
            for (unsigned i = 0; i < 4u; ++i) {
                if (scanf("%u %u", &keys[i], &states[i]) != 2 ||
                    keys[i] > 65535u || states[i] > 255u) return 2;
                records[i].position = (uint16_t)keys[i];
                records[i].state = (uint8_t)states[i];
            }
            printf("%d\n", captive_step_record_blocks((uint8_t)code,
                (uint16_t)position, records));
        }
        return ferror(stdin) ? 2 : 0;
    }
    if (argc == 2 && !strcmp(argv[1], "--landing")) {
        uint8_t input[2050];
        if (fread(input, 1, sizeof(input), stdin) != sizeof(input) ||
            input[2048] >= 64u || input[2049] >= 32u) return 2;
        /* CAPPO's map X axis is reversed relative to its direction codes. */
        static const int map_dx[4] = {0, -1, 0, 1};
        for (unsigned d = 0; d < 4; ++d) {
            int x = input[2048] + map_dx[d], y = input[2049] + dy[d];
            int blocked = x < 0 || x >= 64 || y < 0 || y >= 32 ||
                captive_gm_cell_blocks_step(input[y * 64 + x], map_dx[d], dy[d]);
            printf("%d\n", blocked != 0);
        }
        return 0;
    }
    if (argc != 1) return 2;
    for (unsigned code = 0; code < 128u; ++code)
        for (unsigned direction = 0; direction < 4u; ++direction)
            printf("%d\n", captive_gm_cell_blocks_step((uint8_t)code,
                dx[direction], dy[direction]) != 0);
    return 0;
}
