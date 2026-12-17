#ifndef CAPTIVE_DOS_MAP_LOAD_H
#define CAPTIVE_DOS_MAP_LOAD_H

#include <stdint.h>

#include "captive_dos_map.h"
#include "captive_gm_translate.h"
#include "game_state.h"

/*
 * Convert a captured Captive DOS map (the 64x32 byte grid at DS:0x7CB3, e.g.
 * pulled from a DOSBox-X savestate by opencaptive-re/capsnap/extract_map.py)
 * into the engine's DungeonLevel so the existing captive_view_window +
 * compositor can render the REAL, game-generated dungeon.
 *
 * Cell semantics used here are the ones confirmed by static RE of CAPPO (see
 * docs/CAPTIVE_DOS_DUNGEON_RE.md): a cell is solid/drawn when (byte & 0x7F) >
 * 0x1A (this is exactly the holomap renderer's test at 0x4BAF4), otherwise it
 * is open floor.  Finer cell-type distinctions (doors, teleporters, stairs)
 * require more cell-semantic RE and are intentionally NOT guessed here; the
 * conversion is deliberately conservative so it never invents structure the
 * original data does not encode.
 *
 * `bytes` must point to CAPTIVE_DOS_RAW_MAP_SIZE (2048) bytes, row-major with a
 * 64-wide stride (index = y*64 + x), matching CAPPO's layout.
 */
#define CAPTIVE_DOS_RAW_MAP_SIZE 2048

/* GM may place an entity on a marked 0x23/0x26 surface. The marker is
 * retained without changing the wall into a walkable cell. */
static inline bool captive_gm_is_wall_spawn_cell(const MapCell *cell) {
    return cell && cell->type == CELL_WALL && cell->gm_source_type == 0x00A3u &&
           cell->gm_selector != UINT16_MAX && cell->captive_code == 0xA6u;
}

void captive_dos_map_to_level(DungeonLevel *out, const uint8_t *bytes);

/* Convert GM.EXE's translated output map using the common state-3 movement
 * outcomes recovered from CAPPO CS:6284. The generic holomap draw threshold
 * is not a movement classifier. Position-list-dependent feature cells remain
 * blocked until the runtime lists are available to the native engine. */
void captive_gm_output_map_to_level(DungeonLevel *out,
                                    const uint8_t *bytes);

/*
 * Generate the dungeon for `mission` with the native GM.EXE port and convert its output
 * map into `out`.  This is the real, byte-exact game generator feeding the engine's
 * renderer — no captured map, no DOSBox, no original code.  Returns 0 on success.
 */
int captive_gm_build_level(DungeonLevel *out, uint16_t mission);

/* As above, also return GM.EXE's generated entry position.  The entry is
 * selected by pass 0x526 and stamped by the generator; callers should not
 * substitute an arbitrary first floor cell.  Either coordinate may be NULL. */
int captive_gm_build_level_with_entry(DungeonLevel *out, uint16_t mission,
                                      int *entry_x, int *entry_y);

/* Build from all four words CAPPO passes to GM.EXE.  This is the data-backed
 * path for a caller that has decoded an authenticated CAPPO generation
 * handoff; the convenience mission-only APIs above use zero for bx/cx/dx. */
int captive_gm_build_level_with_params(DungeonLevel *out,
                                       const CaptiveDosGmParams *params,
                                       int *entry_x, int *entry_y);

/* Return the GM landing marker from words 306C/306E, distinct from the
 * boundary placement used by the generator's corridor walk. */
int captive_gm_build_level_with_landing(DungeonLevel *out,
                                       const CaptiveDosGmParams *params,
                                       int *landing_x, int *landing_y);

/* Also return GM's raw boundary word, copied to CAPPO DS:7CAF and then
 * retained at DS:5E7E. It is independent of the landing marker. */
int captive_gm_build_level_with_return_target(DungeonLevel *out,
    const CaptiveDosGmParams *params, bool at_landing, int *x, int *y,
    uint16_t *return_target);

/* Read the setup waypoint from the same GM work buffer as the map.
 * Rejects an out-of-bounds waypoint before the caller publishes the map. */
int captive_gm_build_level_with_waypoint(DungeonLevel *out,
    const CaptiveDosGmParams *params, bool at_landing, int *x, int *y,
    uint16_t *return_target, int *waypoint_x, int *waypoint_y);

/* CAPPO's first dungeon waypoint comes from the GM header words at
 * 3068/306A. It is distinct from the landing marker and north boundary. */
bool captive_gm_dungeon_waypoint(const CaptiveDosGmParams *params, int *x, int *y);
/* Read the generated landing coordinates from GM header words 306C/306E. */
bool captive_gm_landing_position(const CaptiveDosGmParams *params, int *x, int *y);

/* True when a captured cell byte is a solid/drawn wall: (byte & 0x7F) > 0x1A. */
static inline int captive_dos_cell_is_wall(uint8_t cell) {
    return (uint8_t)(cell & 0x7Fu) > 0x1Au;
}

/* CAPPO's state-3 cell-step result, conservatively resolving list-dependent
 * values as blocked. */
static inline int captive_gm_output_cell_is_blocked(uint8_t cell) {
    return captive_gm_cell_is_blocked(cell);
}

#endif /* CAPTIVE_DOS_MAP_LOAD_H */
