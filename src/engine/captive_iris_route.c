#include "captive_iris.h"

bool captive_iris_can_open_for_step(GameState *gs, int dx, int dy) {
    if (!gs || gs->game_type != GAME_CAPTIVE || gs->current_level < 0 ||
        gs->current_level >= gs->num_levels || gs->current_level >= MAX_LEVELS ||
        dx < -1 || dx > 1 || dy < -1 || dy > 1 || (dx == 0) == (dy == 0))
        return false;
    int x = gs->party_x + dx, y = gs->party_y + dy;
    if (x < 0 || x >= MAP_WIDTH || y < 0 || y >= MAP_HEIGHT) return false;
    MapCell *cell = &gs->levels[gs->current_level].cells[y][x];
    if (!captive_iris_is_locked(cell->type) || !cell->captive_iris_index ||
        cell->captive_iris_index > 24u) return false;
    MapCell original = *cell;
    CaptiveStepRecords original_records = gs->captive_step_records;
    uint8_t corners[5];
    unsigned count = 0u;
    bool reset = cell->type >= CELL_IRIS_INVALID_1 && cell->type <= CELL_IRIS_INVALID_14;
    bool opened = captive_iris_input_sequence(cell, corners, &count);
    for (unsigned i = 0u; opened && i < count; ++i) {
        bool accepted = captive_iris_press(cell, corners[i]);
        opened = accepted || (reset && i == 0u && cell->type == CELL_IRIS_LOCKED_0);
    }
    if (opened && captive_iris_is_open(cell->type)) {
        uint16_t position = (uint16_t)((y << 8) | x);
        captive_iris_apply_open(cell, &gs->captive_step_records, position);
        /* Planning asks whether the passage can open after its animation. */
        for (unsigned i = 0u; i < 4u; ++i)
            if (gs->captive_step_records.code_50[i].position == position &&
                gs->captive_step_records.code_50[i].state < 2u)
                gs->captive_step_records.code_50[i].state = 2u;
    }
    bool passable = opened && captive_iris_is_open(cell->type) &&
        game_state_can_move_party(gs, dx, dy);
    *cell = original;
    gs->captive_step_records = original_records;
    return passable;
}
