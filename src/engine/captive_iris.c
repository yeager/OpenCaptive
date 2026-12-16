#include "captive_iris.h"

bool captive_iris_is_locked(CellType type) {
    return type >= CELL_IRIS_LOCKED_0 && type <= CELL_IRIS_LOCKED_3;
}

bool captive_iris_is_open(CellType type) {
    return type == CELL_IRIS_OPEN;
}

bool captive_iris_mark_locked(MapCell *cell) {
    if (!cell || (cell->captive_code & 0x7Fu) != 0x44u ||
        cell->gm_source_type == UINT16_MAX ||
        cell->gm_selector == UINT16_MAX)
        return false;
    cell->type = CELL_IRIS_LOCKED_0;
    return true;
}

bool captive_iris_press(MapCell *cell, unsigned corner) {
    static const unsigned first_base_code[4] = {0u, 2u, 1u, 3u};
    if (!cell || corner >= 4u) return false;

    if (captive_iris_is_open(cell->type)) {
        cell->type = CELL_IRIS_LOCKED_0;
        return true;
    }
    if (!captive_iris_is_locked(cell->type)) return false;

    unsigned progress = (unsigned)(cell->type - CELL_IRIS_LOCKED_0);
    if (progress >= 4u) progress = 0u;
    if (corner != first_base_code[progress]) {
        cell->type = corner == first_base_code[0]
            ? CELL_IRIS_LOCKED_1 : CELL_IRIS_LOCKED_0;
        return false;
    }

    progress++;
    cell->type = progress == 4u ? CELL_IRIS_OPEN
                                : (CellType)(CELL_IRIS_LOCKED_0 + progress);
    return true;
}

bool captive_iris_press_at(GameState *gs, int x, int y, unsigned corner) {
    if (!gs || gs->current_level < 0 || gs->current_level >= gs->num_levels ||
        gs->current_level >= MAX_LEVELS || x < 0 || x >= MAP_WIDTH ||
        y < 0 || y >= MAP_HEIGHT) return false;
    MapCell *cell = &gs->levels[gs->current_level].cells[y][x];
    if (captive_iris_is_open(cell->type) && gs->party_x == x && gs->party_y == y)
        return false;
    return captive_iris_press(cell, corner);
}
