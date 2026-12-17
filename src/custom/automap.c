#include "custom_features.h"
#include "game_state.h"
#include <string.h>

void automap_init(Automap *am) {
    if (!am) return;
    memset(am->visited, 0, sizeof(am->visited));
}

void automap_mark(Automap *am, int level, int x, int y) {
    if (!am) return;
    if (level < 0 || level >= MAX_LEVELS) return;
    if (x < 0 || x >= MAP_WIDTH || y < 0 || y >= MAP_HEIGHT) return;
    am->visited[level * MAP_WIDTH * MAP_HEIGHT + y * MAP_WIDTH + x] = true;
}

/* CAPPO stores map visibility in bit 7 of the auxiliary byte. The host
 * visited flag records party movement and does not include adjacent cells. */
void automap_sync_captive_level(Automap *am, const DungeonLevel *level) {
    if (!am || !level || level->level < 0 || level->level >= MAX_LEVELS) return;
    for (int y = 0; y < MAP_HEIGHT; ++y)
        for (int x = 0; x < MAP_WIDTH; ++x)
            am->visited[level->level * MAP_WIDTH * MAP_HEIGHT + y * MAP_WIDTH + x] =
                (level->cells[y][x].captive_aux & 0x80u) != 0;
}

void automap_restore_captive(Automap *am, const GameState *gs) {
    if (!am) return;
    automap_init(am);
    if (!gs || gs->game_type != GAME_CAPTIVE ||
        gs->num_levels < 0 || gs->num_levels > MAX_LEVELS) return;
    for (int level = 0; level < gs->num_levels; ++level)
        for (int y = 0; y < MAP_HEIGHT; ++y)
            for (int x = 0; x < MAP_WIDTH; ++x)
                if (gs->levels[level].cells[y][x].captive_aux & 0x80u)
                    automap_mark(am, level, x, y);
}

bool automap_is_visited(const Automap *am, int level, int x, int y) {
    if (!am) return false;
    if (level < 0 || level >= MAX_LEVELS) return false;
    if (x < 0 || x >= MAP_WIDTH || y < 0 || y >= MAP_HEIGHT) return false;
    return am->visited[level * MAP_WIDTH * MAP_HEIGHT + y * MAP_WIDTH + x];
}
