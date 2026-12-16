/* Native movement classifications for the optional local CAPPO oracle. */
#include "captive_gm_translate.h"
#include "game_state.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv) {
    static const int dx[4] = {0, 1, 0, -1};
    static const int dy[4] = {-1, 0, 1, 0};
    if (argc == 6 && (!strcmp(argv[1], "--generated-landing") ||
                      !strcmp(argv[1], "--generated-map-steps"))) {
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
        if (!game_state_new_captive_mission_at_landing(
                &gs, 1, params[0], params[1], params[2], params[3])) return 2;
        /* Print in CAPPO direction order, matching --landing. */
        static const int map_dx[4] = {0, -1, 0, 1};
        if (!strcmp(argv[1], "--generated-map-steps")) {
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
