#include "captive_dos_map_load.h"
#include "captive_direction.h"
#include "captive_gm_generator.h"

#include <stdlib.h>
#include <string.h>

static void captive_map_to_level(DungeonLevel *out, const uint8_t *bytes,
                                 bool gm_output) {
    if (!out || !bytes)
        return;

    memset(out, 0, sizeof(*out));

    for (int y = 0; y < MAP_HEIGHT; ++y) {
        for (int x = 0; x < MAP_WIDTH; ++x) {
            uint8_t cell = bytes[y * MAP_WIDTH + x];
            MapCell *mc = &out->cells[y][x];
            /* Confirmed holomap semantic: (cell & 0x7F) > 0x1A == drawn/solid. */
            /* GM's high bit is a live occupancy marker. Keep it in flags
             * without baking it into the underlying terrain type. */
            bool blocked = gm_output ? captive_gm_output_cell_is_blocked(cell & 0x7fu)
                                     : captive_dos_cell_is_wall(cell);
            bool gm_door = gm_output && captive_is_door_code(cell);
            mc->type = gm_door ? CELL_DOOR
                               : (blocked ? CELL_WALL : CELL_FLOOR);
            mc->captive_code = cell;
            mc->gm_source_type = UINT16_MAX;
            mc->gm_selector = UINT16_MAX;
            /* Preserve the raw byte's marker bit in flags so later, finer
             * cell-typing RE can refine the mapping without re-capturing. */
            mc->flags = (uint8_t)(cell & 0x80u);
        }
    }
}

void captive_dos_map_to_level(DungeonLevel *out, const uint8_t *bytes) {
    captive_map_to_level(out, bytes, false);
}

void captive_gm_output_map_to_level(DungeonLevel *out,
                                    const uint8_t *bytes) {
    captive_map_to_level(out, bytes, true);
}

int captive_gm_build_level(DungeonLevel *out, uint16_t mission) {
    return captive_gm_build_level_with_entry(out, mission, NULL, NULL);
}

int captive_gm_build_level_with_entry(DungeonLevel *out, uint16_t mission,
                                      int *entry_x, int *entry_y) {
    CaptiveDosGmParams params = {mission, 0u, 0u, 0u};
    return captive_gm_build_level_with_params(out, &params, entry_x, entry_y);
}

static int build_level_with_positions(DungeonLevel *out,
                                       const CaptiveDosGmParams *params,
                                       int *entry_x, int *entry_y,
                                       int *landing_x, int *landing_y,
                                       uint16_t *return_target,
                                       int *waypoint_x, int *waypoint_y) {
    if (!out || !params)
        return -1;
    CaptiveGmWork *w = (CaptiveGmWork *)malloc(sizeof(*w));
    if (!w)
        return -1;
    captive_gm_generate(w, params->ax, params->bx, params->cx, params->dx);
    captive_gm_output_map_to_level(out, &w->b[CAPTIVE_GM_OUTPUT_MAP]);
    /* GM 0xEE writes a parallel auxiliary map at 0x6288. Preserve its
     * original expanded byte alongside the translated display code; its
     * gameplay meaning is still being decoded. */
    for (int i = 0; i < CAPTIVE_DOS_RAW_MAP_SIZE; ++i)
        out->cells[i / MAP_WIDTH][i % MAP_WIDTH].captive_aux =
            w->b[CAPTIVE_GM_SECOND_MAP + (uint16_t)i];
    /* Keep all inputs to GM's non-injective translator. The source type is a
     * word (low byte=cell code, high byte=translator auxiliary); the selector
     * is the original word at 0x0038+2*i. */
    for (int i = 0; i < CAPTIVE_DOS_RAW_MAP_SIZE; ++i) {
        MapCell *cell = &out->cells[i / MAP_WIDTH][i % MAP_WIDTH];
        cell->gm_source_type = captive_gm_wget(
            w, (uint16_t)(0x1048u + (uint16_t)(i * 2)));
        cell->gm_selector = captive_gm_wget(
            w, (uint16_t)(0x0038u + (uint16_t)(i * 2)));
    }
    /* GM writes eight (packed position, combination record) pairs to the
     * buffer copied by CAPPO to its iris table. Preserve each index on the
     * corresponding cell before the temporary work segment is released. */
    uint16_t iris_table = captive_gm_wget(w, 0x3584u);
    for (unsigned i = 0; i < 8u; ++i) {
        uint16_t pos = captive_gm_wget(w, (uint16_t)(iris_table + i * 4u));
        uint16_t record = captive_gm_wget(w, (uint16_t)(iris_table + i * 4u + 2u));
        unsigned ix = pos & 0xFFu, iy = pos >> 8u;
        unsigned index = ((record >> 12u) & 15u) | ((record & 1u) << 4u);
        if ((!pos && !record) || ix >= MAP_WIDTH || iy >= MAP_HEIGHT || index >= 24u)
            continue;
        MapCell *cell = &out->cells[iy][ix];
        uint8_t code = cell->captive_code & 0x7fu;
        if ((code == 0x44u || code == 0x4cu) &&
            (cell->gm_source_type & 0xffu) == 0x15u &&
            code == (uint8_t)(0x40u + (cell->gm_source_type >> 8u)) &&
            cell->gm_selector == 1u) {
            cell->type = CELL_IRIS_LOCKED_0;
            cell->captive_iris_index = (uint8_t)(index + 1u);
        }
    }
    /* Pass 0x526 stores the selected boundary column in word[0x20]. Pass
     * 0xD12 starts there at row zero and the later passes preserve that
     * entry marker into the byte-exact output map. */
    int x = captive_gm_wget(w, 0x0020u);
    /* GM's entry marker is 0xA0 (the translation of source type 0x20). It is
     * a wall code elsewhere, so open only the position selected by pass 0x526. */
    if (!landing_x && !landing_y && x >= 0 && x < MAP_WIDTH)
        out->cells[0][x].type = CELL_FLOOR;
    if (entry_x) *entry_x = x;
    if (entry_y) *entry_y = 0;
    if (landing_x || landing_y) {
        unsigned lx = captive_gm_wget(w, 0x306Cu);
        unsigned ly = captive_gm_wget(w, 0x306Eu);
        if (lx >= MAP_WIDTH || ly >= MAP_HEIGHT ||
            (out->cells[ly][lx].captive_code & 0x7Fu) != 0x2Eu ||
            (out->cells[ly][lx].gm_source_type & 0xFFu) != 0x13u) {
            free(w);
            return -1;
        }
        if (landing_x) *landing_x = (int)lx;
        if (landing_y) *landing_y = (int)ly;
    }
    if (waypoint_x && waypoint_y) {
        unsigned wx = captive_gm_wget(w, 0x3068u);
        unsigned wy = captive_gm_wget(w, 0x306Au);
        if (wx >= MAP_WIDTH || wy >= MAP_HEIGHT) {
            free(w);
            return -1;
        }
        *waypoint_x = (int)wx;
        *waypoint_y = (int)wy;
    }
    if (return_target) *return_target = captive_gm_wget(w, 0x0020u);
    free(w);
    return 0;
}

int captive_gm_build_level_with_params(DungeonLevel *out,
                                       const CaptiveDosGmParams *params,
                                       int *entry_x, int *entry_y) {
    return build_level_with_positions(out, params, entry_x, entry_y, NULL, NULL, NULL, NULL, NULL);
}

int captive_gm_build_level_with_landing(DungeonLevel *out,
                                        const CaptiveDosGmParams *params,
                                        int *landing_x, int *landing_y) {
    if (!landing_x || !landing_y) return -1;
    return build_level_with_positions(out, params, NULL, NULL, landing_x, landing_y, NULL, NULL, NULL);
}

int captive_gm_build_level_with_return_target(DungeonLevel *out,
    const CaptiveDosGmParams *params, bool at_landing, int *x, int *y,
    uint16_t *return_target) {
    if (!x || !y || !return_target) return -1;
    return at_landing
        ? build_level_with_positions(out, params, NULL, NULL, x, y, return_target, NULL, NULL)
        : build_level_with_positions(out, params, x, y, NULL, NULL, return_target, NULL, NULL);
}

int captive_gm_build_level_with_waypoint(DungeonLevel *out,
    const CaptiveDosGmParams *params, bool at_landing, int *x, int *y,
    uint16_t *return_target, int *waypoint_x, int *waypoint_y) {
    if (!x || !y || !return_target || !waypoint_x || !waypoint_y) return -1;
    return at_landing
        ? build_level_with_positions(out, params, NULL, NULL, x, y, return_target,
                                     waypoint_x, waypoint_y)
        : build_level_with_positions(out, params, x, y, NULL, NULL, return_target,
                                     waypoint_x, waypoint_y);
}

static bool captive_gm_header_position(const CaptiveDosGmParams *params,
                                       uint16_t offset, int *x, int *y) {
    if (!params || !x || !y) return false;
    CaptiveGmWork *work = malloc(sizeof(*work));
    if (!work) return false;
    captive_gm_generate(work, params->ax, params->bx, params->cx, params->dx);
    unsigned wx = captive_gm_wget(work, offset);
    unsigned wy = captive_gm_wget(work, (uint16_t)(offset + 2u));
    free(work);
    if (wx >= MAP_WIDTH || wy >= MAP_HEIGHT) return false;
    *x = (int)wx;
    *y = (int)wy;
    return true;
}

bool captive_gm_dungeon_waypoint(const CaptiveDosGmParams *params, int *x, int *y) {
    return captive_gm_header_position(params, 0x3068u, x, y);
}

bool captive_gm_landing_position(const CaptiveDosGmParams *params, int *x, int *y) {
    return captive_gm_header_position(params, 0x306Cu, x, y);
}
