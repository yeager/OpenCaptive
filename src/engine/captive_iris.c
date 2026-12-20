#include "captive_iris.h"

static const int iris_corner_bounds[4][4] = {
    {0x42, 0x4c, 0x4c, 0x55}, {0x82, 0x8c, 0x4c, 0x55},
    {0x42, 0x4c, 0x8b, 0x97}, {0x82, 0x8c, 0x8b, 0x97}
};

bool captive_iris_corner_bounds(unsigned corner, int bounds[4]) {
    if (corner >= 4u || !bounds) return false;
    for (unsigned i = 0u; i < 4u; ++i) bounds[i] = iris_corner_bounds[corner][i];
    return true;
}

bool captive_iris_corner_at(int x, int y, unsigned *corner) {
    if (!corner) return false;
    for (unsigned i = 0u; i < 4u; ++i) {
        const int *b = iris_corner_bounds[i];
        if (x >= b[0] && x <= b[1] && y >= b[2] && y <= b[3]) {
            *corner = i;
            return true;
        }
    }
    return false;
}

bool captive_iris_is_locked(CellType type) {
    return (type >= CELL_IRIS_LOCKED_0 && type <= CELL_IRIS_LOCKED_3) ||
           (type >= CELL_IRIS_INVALID_1 && type <= CELL_IRIS_INVALID_14);
}

bool captive_iris_is_open(CellType type) {
    return type == CELL_IRIS_OPEN;
}

unsigned captive_iris_pressed_count(CellType type) {
    if (type >= CELL_IRIS_LOCKED_0 && type <= CELL_IRIS_LOCKED_3)
        return (unsigned)(type - CELL_IRIS_LOCKED_0);
    if (type == CELL_IRIS_OPEN) return 4u;
    if (type < CELL_IRIS_INVALID_1 || type > CELL_IRIS_INVALID_14) return 0u;
    unsigned mask = (unsigned)(type - CELL_IRIS_INVALID_1) + 1u, count = 0u;
    for (; mask; mask >>= 1u) count += mask & 1u;
    return count;
}

bool captive_iris_sequence_from_record(uint16_t record, uint8_t sequence[4]) {
    unsigned index = ((record >> 12u) & 15u) | ((record & 1u) << 4u);
    if (!sequence || index >= 24u) return false;
    /* CAPPO compares the packed first three corners in increasing byte
     * order. The last corner is the only one not yet used. */
    for (unsigned third = 0; third < 4u; ++third)
        for (unsigned second = 0; second < 4u; ++second)
            for (unsigned first = 0; first < 4u; ++first) {
                if (first == second || first == third || second == third) continue;
                if (index-- != 0u) continue;
                unsigned mask = (1u << first) | (1u << second) | (1u << third);
                sequence[0] = (uint8_t)first;
                sequence[1] = (uint8_t)second;
                sequence[2] = (uint8_t)third;
                for (unsigned last = 0; last < 4u; ++last)
                    if (!(mask & (1u << last))) sequence[3] = (uint8_t)last;
                return true;
            }
    return false;
}

unsigned captive_iris_pressed_mask(const MapCell *cell) {
    if (!cell) return 0u;
    if (captive_iris_is_open(cell->type)) return 15u;
    if (cell->type >= CELL_IRIS_INVALID_1 && cell->type <= CELL_IRIS_INVALID_14)
        return (unsigned)(cell->type - CELL_IRIS_INVALID_1) + 1u;
    if (cell->type < CELL_IRIS_LOCKED_0 || cell->type > CELL_IRIS_LOCKED_3 ||
        !cell->captive_iris_index || cell->captive_iris_index > 24u) return 0u;
    unsigned index = cell->captive_iris_index - 1u;
    uint16_t record = (uint16_t)(((index & 15u) << 12u) | (index >> 4u));
    uint8_t sequence[4];
    if (!captive_iris_sequence_from_record(record, sequence)) return 0u;
    unsigned mask = 0u;
    for (unsigned i = 0u; i < (unsigned)(cell->type - CELL_IRIS_LOCKED_0); ++i)
        mask |= 1u << sequence[i];
    return mask;
}

bool captive_iris_restore_record(MapCell *cell, uint16_t record, bool open) {
    uint8_t sequence[4];
    if (!cell || !captive_iris_sequence_from_record(record, sequence)) return false;
    unsigned index = ((record >> 12u) & 15u) | ((record & 1u) << 4u);
    unsigned mask = (record >> 8u) & 15u;
    CellType type = open ? CELL_IRIS_OPEN : CELL_IRIS_LOCKED_0;
    if (!open && mask) {
        unsigned count = 0u, decoded_mask = 0u;
        bool prefix = true;
        for (unsigned i = 0; i < 4u; ++i) {
            if (!(mask & (1u << i))) continue;
            ++count;
        }
        if (count >= 4u) return false;
        for (unsigned i = 0; i < count; ++i) {
            unsigned corner = (record >> (2u * (i + 1u))) & 3u;
            if (decoded_mask & (1u << corner)) return false;
            decoded_mask |= 1u << corner;
            if (corner != sequence[i]) prefix = false;
        }
        if (decoded_mask != mask) return false;
        type = prefix ? (CellType)(CELL_IRIS_LOCKED_0 + count)
                      : (CellType)(CELL_IRIS_INVALID_1 + mask - 1u);
    }
    cell->type = type;
    cell->captive_iris_index = (uint8_t)(index + 1u);
    return true;
}

bool captive_iris_input_sequence(const MapCell *cell, uint8_t corners[5], unsigned *count) {
    if (!cell || !corners || !count || !captive_iris_is_locked(cell->type) ||
        !cell->captive_iris_index || cell->captive_iris_index > 24u) return false;
    unsigned index = cell->captive_iris_index - 1u;
    uint16_t record = (uint16_t)(((index & 15u) << 12u) | (index >> 4u));
    uint8_t sequence[4];
    if (!captive_iris_sequence_from_record(record, sequence)) return false;
    unsigned n = 0u, start = 0u;
    if (cell->type <= CELL_IRIS_LOCKED_3) {
        start = (unsigned)(cell->type - CELL_IRIS_LOCKED_0);
    } else {
        unsigned mask = (unsigned)(cell->type - CELL_IRIS_INVALID_1) + 1u;
        unsigned corner = 0u;
        while (!(mask & (1u << corner))) ++corner;
        corners[n++] = (uint8_t)corner;
    }
    for (unsigned i = start; i < 4u; ++i) corners[n++] = sequence[i];
    *count = n;
    return true;
}

bool captive_iris_mark_locked(MapCell *cell) {
    if (!cell || ((cell->captive_code & 0x7Fu) != 0x44u &&
        !((cell->captive_code & 0x7fu) == 0x4cu &&
          cell->gm_source_type == 0x0c15u && cell->gm_selector == 1u &&
          cell->captive_iris_index && cell->captive_iris_index <= 24u)) ||
        cell->gm_source_type == UINT16_MAX ||
        cell->gm_selector == UINT16_MAX)
        return false;
    cell->type = CELL_IRIS_LOCKED_0;
    if (cell->captive_iris_index > 24u) cell->captive_iris_index = 0u;
    return true;
}

unsigned captive_iris_mark_level(DungeonLevel *level) {
    if (!level) return 0u;
    unsigned count = 0u;
    for (int y = 0; y < MAP_HEIGHT; ++y) {
        for (int x = 0; x < MAP_WIDTH; ++x) {
            MapCell *cell = &level->cells[y][x];
            /* A translated tile alone does not establish a panel. The GM
             * iris table supplies the combination index during level import. */
            if ((cell->gm_source_type & 0xffu) != 0x15u || cell->gm_selector != 1u ||
                !cell->captive_iris_index || cell->captive_iris_index > 24u)
                continue;
            if (captive_iris_is_locked(cell->type) || captive_iris_is_open(cell->type))
                ++count;
            else if (captive_iris_mark_locked(cell))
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
    if (!cell || !cell->captive_iris_index || cell->captive_iris_index > 24u)
        return false;
    unsigned index = cell->captive_iris_index - 1u;
    uint16_t record = (uint16_t)(((index & 15u) << 12u) | (index >> 4u));
    uint8_t sequence[4];
    return captive_iris_sequence_from_record(record, sequence) &&
           captive_iris_press_code(cell, corner, sequence);
}

void captive_iris_apply_open(MapCell *cell, CaptiveStepRecords *records, uint16_t position) {
    if (!cell || !records || !records->valid ||
        (!captive_iris_is_open(cell->type) && !captive_iris_is_locked(cell->type)) ||
        (position & 255u) >= MAP_WIDTH || (position >> 8u) >= MAP_HEIGHT) return;
    uint8_t raw = (uint8_t)((cell->captive_code & 0x7fu) | (cell->flags & 0x80u));
    uint8_t kind = raw & 0x7fu;
    if (kind != 0x44u && kind != 0x4cu && kind != 0x54u && kind != 0x5cu) return;
    /* CAPPO 2316 searches the 50h bank from its highest address downward.
     * Native index zero corresponds to that first address. A matching
     * position or a full bank leaves the map unchanged. */
    int available = -1;
    for (unsigned i = 0u; i < 4u; ++i) {
        uint16_t at = records->code_50[i].position;
        if (at == position) {
            /* CAPPO 74E4 updates an existing open-cell record on a redraw,
             * including when the panel is pressed again to close it. Its
             * matching lookup restores the bank's first address. */
            if (kind & 0x10u) {
                records->code_50[0].position = position;
                records->code_50[0].flags ^= 0x10u;
            }
            return;
        }
        if ((at & 0x8000u) && available < 0) available = (int)i;
    }
    if (available < 0) return;
    if (kind & 0x10u) {
        records->code_50[available] = (CaptiveStepRecord){position, 3u, raw & 15u};
        return;
    }
    records->code_50[available] = (CaptiveStepRecord){position, 0u, (uint8_t)((raw & 15u) | 0x10u)};
    cell->captive_code = (uint8_t)((cell->captive_code & 0x80u) | ((raw | 0x10u) & 0x7fu));
}

static void iris_apply_live_open(GameState *gs, MapCell *cell, int x, int y, bool was_open) {
    if (!gs->captive_runtime_active || (!was_open && !captive_iris_is_open(cell->type))) return;
    uint8_t before = cell->captive_code;
    captive_iris_apply_open(cell, &gs->captive_step_records, (uint16_t)((y << 8) | x));
    if (before != cell->captive_code) gs->captive_runtime.map_carved = true;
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
    MapCell *cell = iris_cell_at(gs, x, y);
    if (!cell) return false;
    bool was_open = captive_iris_is_open(cell->type);
    bool accepted = captive_iris_press(cell, corner);
    if (accepted) iris_apply_live_open(gs, cell, x, y, was_open);
    return accepted;
}

bool captive_iris_press_code_at(GameState *gs, int x, int y, unsigned corner,
                                const uint8_t sequence[4]) {
    MapCell *cell = iris_cell_at(gs, x, y);
    if (!cell) return false;
    bool was_open = captive_iris_is_open(cell->type);
    bool accepted = captive_iris_press_code(cell, corner, sequence);
    if (accepted) iris_apply_live_open(gs, cell, x, y, was_open);
    return accepted;
}
