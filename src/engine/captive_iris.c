#include "captive_iris.h"

bool captive_iris_is_locked(CellType type) {
    return (type >= CELL_IRIS_LOCKED_0 && type <= CELL_IRIS_LOCKED_3) ||
           (type >= CELL_IRIS_INVALID_1 && type <= CELL_IRIS_INVALID_14);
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

unsigned captive_iris_mark_level(DungeonLevel *level) {
    if (!level) return 0u;
    unsigned count = 0u;
    for (int y = 0; y < MAP_HEIGHT; ++y) {
        for (int x = 0; x < MAP_WIDTH; ++x) {
            MapCell *cell = &level->cells[y][x];
            if (cell->gm_source_type == 0x0415u && cell->gm_selector == 1u &&
                captive_iris_mark_locked(cell))
                ++count;
        }
    }
    return count;
}

bool captive_iris_press_code(MapCell *cell, unsigned corner,
                             const uint8_t sequence[4]) {
    if (!cell || !sequence || corner >= 4u) return false;
    unsigned seen = 0u;
    for (unsigned i = 0; i < 4u; ++i) {
        if (sequence[i] >= 4u || (seen & (1u << sequence[i]))) return false;
        seen |= 1u << sequence[i];
    }

    if (captive_iris_is_open(cell->type)) {
        cell->type = CELL_IRIS_LOCKED_0;
        return true;
    }
    if (!captive_iris_is_locked(cell->type)) return false;

    bool valid_prefix = cell->type <= CELL_IRIS_LOCKED_3;
    unsigned progress = valid_prefix ? (unsigned)(cell->type - CELL_IRIS_LOCKED_0) : 0u;
    unsigned mask = valid_prefix ? 0u : (unsigned)(cell->type - CELL_IRIS_INVALID_1) + 1u;
    if (valid_prefix)
        for (unsigned i = 0; i < progress; ++i) mask |= 1u << sequence[i];

    /* CAPPO clears the panel on a repeated button. A distinct incorrect
     * press remains on the panel until the fourth button is entered. */
    if (mask & (1u << corner)) {
        cell->type = CELL_IRIS_LOCKED_0;
        return false;
    }
    mask |= 1u << corner;
    if (mask == 15u) {
        if (valid_prefix && corner == sequence[3]) {
            cell->type = CELL_IRIS_OPEN;
            return true;
        }
        cell->type = CELL_IRIS_LOCKED_0;
        return false;
    }
    if (valid_prefix && corner == sequence[progress])
        cell->type = (CellType)(CELL_IRIS_LOCKED_0 + progress + 1u);
    else
        cell->type = (CellType)(CELL_IRIS_INVALID_1 + mask - 1u);
    return true;
}

bool captive_iris_press(MapCell *cell, unsigned corner) {
    static const uint8_t first_base_code[4] = {0u, 2u, 1u, 3u};
    return captive_iris_press_code(cell, corner, first_base_code);
}

static MapCell *iris_cell_at(GameState *gs, int x, int y) {
    if (!gs || gs->current_level < 0 || gs->current_level >= gs->num_levels ||
        gs->current_level >= MAX_LEVELS || x < 0 || x >= MAP_WIDTH ||
        y < 0 || y >= MAP_HEIGHT) return NULL;
    MapCell *cell = &gs->levels[gs->current_level].cells[y][x];
    if (captive_iris_is_open(cell->type) && gs->party_x == x && gs->party_y == y)
        return NULL;
    return cell;
}

bool captive_iris_press_at(GameState *gs, int x, int y, unsigned corner) {
    return captive_iris_press(iris_cell_at(gs, x, y), corner);
}

bool captive_iris_press_code_at(GameState *gs, int x, int y, unsigned corner,
                                const uint8_t sequence[4]) {
    return captive_iris_press_code(iris_cell_at(gs, x, y), corner, sequence);
}
