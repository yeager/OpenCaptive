/* Local runtime handoff comparison helper. No original data is embedded. */
#include "captive_dungeon_runtime.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv) {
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
