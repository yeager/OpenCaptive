#ifndef TEST_GAME_STATE_FIXTURE_H
#define TEST_GAME_STATE_FIXTURE_H

#include "game_state.h"

#include <stdio.h>
#include <string.h>

/* Explicit deterministic party for unit tests that exercise droid gameplay.
 * Production Captive initialization intentionally does not use this fixture. */
static inline void test_game_state_init_with_droids(
    GameState *gs, GameType type, int mission) {
    game_state_init(gs, type, mission);
    if (!gs || type != GAME_CAPTIVE) return;

    for (int i = 0; i < 4; ++i) {
        snprintf(gs->droids[i].name, sizeof(gs->droids[i].name),
                 "TEST-DROID-%d", i + 1);
        gs->droids[i].hp = 100;
        gs->droids[i].hp_max = 100;
        gs->droids[i].energy = 100;
        gs->droids[i].energy_max = 100;
        gs->droids[i].character_values[0] = 10;
        gs->droids[i].character_values[1] = 10;
        gs->droids[i].character_values[2] = 1;
        gs->droids[i].xp = 1024;
        gs->droids[i].weapons[0] = 13;
        gs->droids[i].weapon_damage = 0x2104;
        for (int part = 0; part < 6; ++part) {
            gs->droids[i].body_parts[part] = (uint8_t)(part + 1);
            gs->droids[i].body_part_hp[part] = UINT8_MAX;
        }
    }
}

#endif
