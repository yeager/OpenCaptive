#include "captive_probe_slots.h"
#include "save_load.h"
#include "save_thumbnail.h"
#include "save_file_sync.h"
#include "save_checksum.h"
#include "save_format.h"
#include "inventory.h"
#include "captive_carried_items.h"
#include "captive_gm_translate.h"
#include "captive_iris.h"
#include "captive_landing_event.h"
#include "captive_dos_map_load.h"
#include "captive_combat_math.h"
#include "captive_direction.h"
#ifdef _WIN32
#include <windows.h>
#endif
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool current_save_layout(uint32_t version) {
    return version == SAVE_VERSION || version == SAVE_VERSION_EXTENDED_ACTORS ||
           version == SAVE_VERSION_COMPONENTS ||
           version == SAVE_VERSION_COMPONENTS_EXTENDED ||
           version == SAVE_VERSION_ENERGY_FRACTION ||
           version == SAVE_VERSION_ENERGY_FRACTION_EXTENDED ||
           version == SAVE_VERSION_DISABLED_DROIDS ||
           version == SAVE_VERSION_DISABLED_DROIDS_EXTENDED ||
           version == SAVE_VERSION_FLOOR_COMPONENTS ||
           version == SAVE_VERSION_FLOOR_COMPONENTS_EXTENDED ||
           version == SAVE_VERSION_DROP_MARKS ||
           version == SAVE_VERSION_DROP_MARKS_EXTENDED ||
           version == SAVE_VERSION_CARRIED_FLOOR ||
           version == SAVE_VERSION_CARRIED_FLOOR_EXTENDED ||
           version == SAVE_VERSION_CARRIED_BANK || version == SAVE_VERSION_CARRIED_BANK_EXTENDED;
}

static bool extended_save_layout(uint32_t version) {
    return version == SAVE_VERSION_EXTENDED_ACTORS ||
           version == SAVE_VERSION_COMPONENTS_EXTENDED ||
           version == SAVE_VERSION_ENERGY_FRACTION_EXTENDED ||
           version == SAVE_VERSION_DISABLED_DROIDS_EXTENDED ||
           version == SAVE_VERSION_FLOOR_COMPONENTS_EXTENDED ||
           version == SAVE_VERSION_DROP_MARKS_EXTENDED ||
           version == SAVE_VERSION_CARRIED_FLOOR_EXTENDED || version == SAVE_VERSION_CARRIED_BANK_EXTENDED;
}

#define SAVE_VERSION_IRIS_INDEX 17
#define SAVE_INTEGRITY_MAGIC 0x31435243u /* "CRC1" */
#define SAVE_INTEGRITY_SIZE 8L
#define SAVE_VERSION_IRIS_MASK 16
#define SAVE_VERSION_NAVIGATION 15
#define SAVE_VERSION_PREVIOUS_NAV 14
#define SAVE_VERSION_VISITED 14
#define SAVE_VERSION_COOLDOWN 13
#define SAVE_VERSION_PREVIOUS_CHARACTER 12
#define SAVE_VERSION_PREVIOUS_IRIS 11
#define SAVE_VERSION_IRIS 11
#define SAVE_VERSION_DROID_CHARACTER 12
#define SAVE_VERSION_DROID_NAME_20 10
#define SAVE_VERSION_PREVIOUS_NAME_16 9
#define SAVE_VERSION_GM_SOURCE 9
#define SAVE_VERSION_CELLS_RAW 7
#define SAVE_VERSION_GM_AX 8
#define SAVE_VERSION_GM_PARAMS 6
#define SAVE_VERSION_PREVIOUS 5
#define SAVE_VERSION_RAW 4
#define SAVE_VERSION_LEGACY 3

/* Version 3/4 saves wrote this C struct directly. Keep its 16-byte name
 * layout separate from the current 20-byte runtime Droid. */
typedef struct {
    char name[16];
    int16_t hp, hp_max, energy, energy_max;
    uint8_t body_parts[6], body_part_hp[6], weapons[2], shield;
    int16_t shield_hp;
    uint8_t status, poison_timer, stun_timer;
    uint8_t items[10], skill_levels[10];
    uint32_t xp;
    uint16_t weapon_damage;
} LegacyDroidV4;

/* Optional trailer appended after the v3-v10 payload: a small preview of
 * the screen at the moment of saving, shown next to a save slot in menu
 * UI. It is intentionally NOT a member of SaveHeader -- that struct is
 * `fread` directly into for legacy version 3/4 files
 * (`(uint8_t *)hdr + 8`), and growing it by 16000 bytes would make that
 * raw copy read far past the end of an old, smaller save file. Keeping
 * the thumbnail as a distinct, self-describing trailer (written/read by
 * save_thumbnail.c) means saves without one (every file written before
 * this feature) still load unmodified: load_game() accepts either zero
 * trailing bytes or exactly one well-formed thumbnail block. */
#define SAVE_THUMB_MAGIC 0x424D5443u /* "CTMB", matches save_thumbnail.c */
#define SAVE_THUMB_BLOCK_SIZE (4 + (long)SAVE_THUMB_PIXELS * 4)

/* Captive runtime state was added as a self-describing trailer so the fixed
 * v5 header and droid records remain readable on older installations. */
#define SAVE_STATE_MAGIC 0x3154534Fu /* "OST1" */
#define SAVE_STATE_VERSION 27u
#define SAVE_STATE_NAV_FRACTION_VERSION 26u
#define SAVE_STATE_BANK_VIEW_VERSION 25u
#define SAVE_STATE_PROBE_VIEW_VERSION 24u
#define SAVE_STATE_MAP_VIEW_VERSION 23u
#define SAVE_STATE_WAYPOINT_VERSION 22u
#define SAVE_STATE_CURSOR_VERSION 21u
#define SAVE_STATE_RETAINED_ORBIT_VERSION 20u
#define SAVE_STATE_FRACTION_VERSION 19u
#define SAVE_STATE_PARTY_ORDER_VERSION 18u
#define SAVE_STATE_FLAGS_VERSION 17u
#define SAVE_STATE_MARKED_VERSION 16u
#define SAVE_STATE_REVEAL_VERSION 15u
#define SAVE_STATE_ORBIT_VERSION 14u
#define SAVE_STATE_FOCUSED_VERSION 13u
#define SAVE_STATE_V12_VERSION 12u
#define SAVE_STATE_V11_VERSION 11u
#define SAVE_STATE_V10_VERSION 10u
#define SAVE_STATE_V9_VERSION 9u
#define SAVE_STATE_V8_VERSION 8u
#define SAVE_STATE_V7_VERSION 7u
#define SAVE_STATE_V6_VERSION 6u
#define SAVE_STATE_V5_VERSION 5u
#define SAVE_STATE_V4_VERSION 4u
#define SAVE_STATE_V3_VERSION 3u
#define SAVE_STATE_V2_VERSION 2u
#define SAVE_STATE_V1_VERSION 1u
#define SAVE_STATE_V1_BLOCK_SIZE 40L
#define SAVE_STATE_V2_BLOCK_SIZE 168L
#define SAVE_STATE_V3_BLOCK_SIZE 169L
#define SAVE_STATE_V4_BLOCK_SIZE 171L
#define SAVE_STATE_V5_BLOCK_SIZE 175L
#define SAVE_STATE_V6_BLOCK_SIZE 185L
#define SAVE_STATE_V7_BLOCK_SIZE 210L
#define SAVE_STATE_V8_BLOCK_SIZE 217L
#define SAVE_STATE_V9_BLOCK_SIZE 262L
#define SAVE_STATE_V10_BLOCK_SIZE 266L
#define SAVE_STATE_V11_BLOCK_SIZE 268L
#define SAVE_STATE_V12_BLOCK_SIZE 421L
#define SAVE_STATE_FLAGS_BLOCK_SIZE 463L
#define SAVE_STATE_BLOCK_SIZE 477L
#define SAVE_STATE_NAV_FRACTION_BLOCK_SIZE 476L
#define SAVE_STATE_BANK_VIEW_BLOCK_SIZE 475L
#define SAVE_STATE_PROBE_VIEW_BLOCK_SIZE 474L
#define SAVE_STATE_CURSOR_BLOCK_SIZE 471L
#define SAVE_STATE_RETAINED_ORBIT_BLOCK_SIZE 468L
#define SAVE_STATE_FRACTION_BLOCK_SIZE 467L
#define SAVE_STATE_MARKED_BLOCK_SIZE 455L
#define SAVE_STATE_REVEAL_BLOCK_SIZE 453L
#define SAVE_STATE_ORBIT_BLOCK_SIZE 422L
#define SAVE_RUNTIME_MAGIC 0x31524443u /* CDR1 */
#define SAVE_RUNTIME_MARKERS_MAGIC 0x32524443u /* CDR2 */
#define SAVE_RUNTIME_BINDINGS_MAGIC 0x33524443u /* CDR3 */
#define SAVE_RUNTIME_INSTANCES_MAGIC 0x34524443u /* CDR4 */
#define SAVE_RUNTIME_CARVING_MAGIC 0x35524443u /* CDR5 */
#define SAVE_RUNTIME_LINKS_MAGIC 0x36524443u /* CDR6 */
#define SAVE_RUNTIME_RETURN_MAGIC 0x37524443u /* CDR7 */
#define SAVE_RUNTIME_DOORS_MAGIC 0x38524443u /* CDR8 */
#define SAVE_RUNTIME_PANELS_MAGIC 0x39524443u /* CDR9 */
#define SAVE_RUNTIME_PASSAGES_MAGIC 0x41524443u /* CDRA */
#define SAVE_RUNTIME_COMBAT_MAGIC 0x42524443u /* CDRB */
#define SAVE_RUNTIME_FEEDBACK_MAGIC 0x44524443u /* CDRD */
#define SAVE_RUNTIME_COMPACT_MAGIC 0x45524443u /* CDRE */
#define SAVE_RUNTIME_EFFECT_MAGIC 0x43524443u /* CDRC */
#define SAVE_LEGACY_ACTORS 64u
#define SAVE_EXTRA_ACTORS_MAGIC 0x31584143u /* CAX1 */
#define SAVE_RUNTIME_BINDINGS_BYTES (SAVE_LEGACY_ACTORS * 2u)
#define SAVE_RUNTIME_BINDINGS_BLOCK_SIZE (SAVE_RUNTIME_MARKERS_BLOCK_SIZE + SAVE_RUNTIME_BINDINGS_BYTES)
#define SAVE_RUNTIME_MARKER_BYTES (MAP_WIDTH * MAP_HEIGHT / 8u)
#define SAVE_RUNTIME_MARKERS_BLOCK_SIZE (SAVE_RUNTIME_BLOCK_SIZE + SAVE_RUNTIME_MARKER_BYTES)
#define SAVE_RUNTIME_BLOCK_SIZE (526L + 16L + CAPTIVE_DUNGEON_RECORD_CAPACITY - 255L)
#define SAVE_RUNTIME_CARVING_BLOCK_SIZE (SAVE_RUNTIME_INSTANCES_BLOCK_SIZE + 6L)
#define SAVE_RUNTIME_LINKS_BLOCK_SIZE (SAVE_RUNTIME_CARVING_BLOCK_SIZE + 96L)
#define SAVE_RUNTIME_RETURN_BLOCK_SIZE (SAVE_RUNTIME_LINKS_BLOCK_SIZE + 6L)
#define SAVE_RUNTIME_DOORS_BLOCK_SIZE (SAVE_RUNTIME_RETURN_BLOCK_SIZE + 128L)
#define SAVE_RUNTIME_PANELS_BLOCK_SIZE (SAVE_RUNTIME_DOORS_BLOCK_SIZE + 1L)
#define SAVE_RUNTIME_PASSAGES_BLOCK_SIZE (SAVE_RUNTIME_PANELS_BLOCK_SIZE + 20L)
#define SAVE_RUNTIME_COMBAT_BLOCK_SIZE (SAVE_RUNTIME_PASSAGES_BLOCK_SIZE + 2L)
#define SAVE_RUNTIME_EFFECT_BLOCK_SIZE (SAVE_RUNTIME_COMBAT_BLOCK_SIZE + 2L)
#define SAVE_RUNTIME_FEEDBACK_BLOCK_SIZE (SAVE_RUNTIME_EFFECT_BLOCK_SIZE + 52L)
#define SAVE_RUNTIME_COMPACT_BLOCK_SIZE (SAVE_RUNTIME_FEEDBACK_BLOCK_SIZE + 2L * (CAPTIVE_DUNGEON_RECORD_CAPACITY / 8u))
#define SAVE_RUNTIME_INSTANCES_BLOCK_SIZE (SAVE_RUNTIME_BINDINGS_BLOCK_SIZE)

typedef struct {
    uint32_t magic;
    uint32_t version;
    uint32_t game_type;
    uint32_t mission;
    uint32_t mission_seed;
    uint32_t base_id;
    int32_t  party_x;
    int32_t  party_y;
    uint32_t party_dir;
    int32_t  current_level;
    int32_t  num_levels;
    int32_t  generators_total;
    int32_t  generators_destroyed;
    int32_t  gold;
    int32_t  num_creatures;
    int32_t  num_puzzles;
    uint32_t tick;
    int32_t  selected_droid;
    uint32_t captive_gm_ax;
    uint32_t captive_gm_bx;
    uint32_t captive_gm_cx;
    uint32_t captive_gm_dx;
} SaveHeader;

static bool write_u16_le(FILE *f, uint16_t value) {
    uint8_t bytes[2] = {(uint8_t)value, (uint8_t)(value >> 8)};
    return f && fwrite(bytes, 1, sizeof(bytes), f) == sizeof(bytes);
}

static bool write_u32_le(FILE *f, uint32_t value) {
    uint8_t bytes[4] = {(uint8_t)value, (uint8_t)(value >> 8),
                        (uint8_t)(value >> 16), (uint8_t)(value >> 24)};
    return f && fwrite(bytes, 1, sizeof(bytes), f) == sizeof(bytes);
}

static bool write_i16_le(FILE *f, int16_t value) {
    return write_u16_le(f, (uint16_t)value);
}

static bool write_i32_le(FILE *f, int32_t value) {
    return write_u32_le(f, (uint32_t)value);
}

static bool read_u16_le(FILE *f, uint16_t *value) {
    uint8_t bytes[2];
    if (!f || !value || fread(bytes, 1, sizeof(bytes), f) != sizeof(bytes)) return false;
    *value = (uint16_t)bytes[0] | ((uint16_t)bytes[1] << 8);
    return true;
}

static bool read_u32_le(FILE *f, uint32_t *value) {
    uint8_t bytes[4];
    if (!f || !value || fread(bytes, 1, sizeof(bytes), f) != sizeof(bytes)) return false;
    *value = (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8) |
             ((uint32_t)bytes[2] << 16) | ((uint32_t)bytes[3] << 24);
    return true;
}

static bool verify_save_payload_crc(FILE *f) {
    long position = ftell(f);
    if (position < 0 || fseek(f, 0, SEEK_END) != 0) return false;
    long end = ftell(f);
    size_t max_size = sizeof(GameState) + sizeof(CreatureList) + sizeof(PuzzleList) +
                      (size_t)SAVE_THUMB_BLOCK_SIZE + 4096u;
    if (end < SAVE_INTEGRITY_SIZE || (unsigned long)end > max_size) return false;
    /* A payload can itself contain the thumbnail magic at the position where
     * a preview would start. Try the unadorned footer first. */
    for (unsigned preview = 0; preview < 2u; ++preview) {
        long footer_end = end - (preview ? SAVE_THUMB_BLOCK_SIZE : 0L);
        uint32_t magic, stored, actual;
        if (footer_end < SAVE_INTEGRITY_SIZE) continue;
        /* A damaged optional preview must not invalidate an intact,
         * checksummed payload. The loader still requires the exact trailer
         * size and validates the payload layout independently. */
        if (fseek(f, footer_end - SAVE_INTEGRITY_SIZE, SEEK_SET) != 0 ||
            !read_u32_le(f, &magic) || magic != SAVE_INTEGRITY_MAGIC ||
            !read_u32_le(f, &stored) ||
            !save_payload_crc(f, footer_end - SAVE_INTEGRITY_SIZE, &actual) ||
            actual != stored) continue;
        return fseek(f, position, SEEK_SET) == 0;
    }
    return false;
}

static bool read_i16_le(FILE *f, int16_t *value) {
    uint16_t raw;
    if (!read_u16_le(f, &raw)) return false;
    *value = (int16_t)raw;
    return true;
}

static bool read_i32_le(FILE *f, int32_t *value) {
    uint32_t raw;
    if (!read_u32_le(f, &raw)) return false;
    *value = (int32_t)raw;
    return true;
}

static bool valid_droid_runtime_state(const ItemDatabase *db, const Droid *d) {
    if (!db || !d || d->shield_hp < 0 ||
        (d->status & ~(STATUS_POISON | STATUS_STUN | STATUS_DRAIN)) != 0)
        return false;
    if (d->shield == 0) return true;
    const Item *shield = item_db_get(db, d->shield);
    return shield && shield->category == ITEM_SHIELD;
}

static bool valid_saved_orbit(const CaptiveNavigationFlight *flight) {
    if (!flight || !flight->active || flight->phase < 1u || flight->phase > 6u ||
        flight->route_index > CAPTIVE_NAVIGATION_ROUTE_POINT_COUNT ||
        (flight->target_heading & 1u) ||
        (flight->orbit_leg_active && flight->phase != 6u)) return false;
    /* E0AD initializes the orbit angle to zero before phase 5. Each
     * subsequent leg advances its low byte by two and derives the heading
     * from that angle. Reject checkpoints that cannot follow this sequence. */
    if (flight->phase == 5u &&
        (flight->orbit_angle != 0u || flight->target_heading != 0x40u)) return false;
    if (flight->phase == 6u &&
        (flight->orbit_angle > 0xFEu || (flight->orbit_angle & 1u) ||
         flight->target_heading != (uint8_t)(flight->orbit_angle + 0x40u))) return false;
    /* Turning advances in two-unit steps and clears bit zero. An odd
     * target cannot be reached by the native flight update. */
    /* Before orbit begins, the first transit targets the route point and
     * the second targets the approach point directly above it. */
    if (flight->phase <= 5u) {
        uint16_t expected_y = (uint16_t)flight->point_y;
        if (flight->phase >= 3u)
            expected_y = (uint16_t)(expected_y -
                (flight->route_index && flight->route_index <= 50u ? 0x50u : 0x20u));
        if (flight->target_x != flight->point_x ||
            (uint16_t)flight->target_y != expected_y) return false;
    }
    /* Phase 1 is initialized by flight_start_from before a transit vector
     * exists. All later phases retain a prepared transit schedule. */
    if (flight->phase == 1u)
        return flight->schedule.step_count == 0u &&
            flight->schedule.remaining == 0u && flight->schedule.step_delay == 0u &&
            flight->vector.x == 0u && flight->vector.y == 0u &&
            flight->vector.magnitude == 0u && flight->target_x == flight->point_x &&
            flight->target_y == flight->point_y;
    /* A signed 16-bit coordinate difference has magnitude at most 32768.
     * During an active transit the remaining budget can only decrease.
     * Completed legs retain the underflow sentinel until the next leg. */
    if (!captive_navigation_vector_valid(&flight->vector) ||
        ((flight->phase == 2u || flight->phase == 4u || flight->orbit_leg_active) &&
         flight->schedule.remaining > flight->vector.magnitude)) return false;
    return flight->schedule.step_count >= 1u &&
        flight->schedule.step_count <= CAPTIVE_NAVIGATION_TRANSIT_STEP_THRESHOLD_COUNT &&
        flight->schedule.step_delay >= 1u && flight->schedule.step_delay <= 10u;
}

static bool valid_saved_orbit_context(const GameState *gs,
                                      const CaptiveNavigationFlight *flight) {
    return valid_saved_orbit(flight) &&
        (gs->num_levels == 0 ||
         (flight->phase == 6u && gs->game_type == GAME_CAPTIVE && gs->num_levels == 1 &&
          gs->captive_route_index == flight->route_index &&
          (flight->route_index ||
           (gs->captive_gm_cx == 1u &&
            gs->captive_gm_ax == (uint16_t)(gs->captive_gm_dx * 11u + 10u)))));
}

static bool write_saved_orbit(FILE *f, const GameState *gs) {
    const CaptiveNavigationFlight empty = {0};
    const CaptiveNavigationFlight *v = gs->captive_saved_orbit_valid
        ? &gs->captive_saved_orbit : &empty;
    if (gs->captive_saved_orbit_valid > 1u ||
        (gs->captive_saved_orbit_valid &&
         !valid_saved_orbit_context(gs, v))) return false;
    uint8_t active = v->active ? 1u : 0u;
    uint8_t leg = v->orbit_leg_active ? 1u : 0u;
    const uint16_t words[] = {
        v->phase, v->route_index, v->orbit_angle, v->heading, v->target_heading,
        (uint16_t)v->point_x, (uint16_t)v->point_y,
        (uint16_t)v->target_x, (uint16_t)v->target_y
    };
    if (fwrite(&gs->captive_saved_orbit_valid, 1, 1, f) != 1 ||
        fwrite(&active, 1, 1, f) != 1 || fwrite(&leg, 1, 1, f) != 1) return false;
    for (size_t i = 0; i < sizeof(words) / sizeof(words[0]); ++i)
        if (!write_u16_le(f, words[i])) return false;
    return write_u32_le(f, v->ship_x_16_16) && write_u32_le(f, v->ship_y_16_16) &&
        write_u32_le(f, v->vector.x) && write_u32_le(f, v->vector.y) &&
        write_u16_le(f, v->vector.magnitude) &&
        write_u16_le(f, v->schedule.remaining) &&
        write_u16_le(f, v->schedule.step_count) &&
        write_u16_le(f, v->schedule.step_delay);
}

static bool read_saved_orbit(FILE *f, GameState *gs) {
    CaptiveNavigationFlight *v = &gs->captive_saved_orbit;
    uint8_t active, leg;
    uint16_t words[9];
    if (fread(&gs->captive_saved_orbit_valid, 1, 1, f) != 1 ||
        gs->captive_saved_orbit_valid > 1u ||
        fread(&active, 1, 1, f) != 1 || active > 1u ||
        fread(&leg, 1, 1, f) != 1 || leg > 1u) return false;
    for (size_t i = 0; i < sizeof(words) / sizeof(words[0]); ++i)
        if (!read_u16_le(f, &words[i])) return false;
    v->active = active != 0u;
    v->orbit_leg_active = leg != 0u;
    v->phase = words[0];
    v->route_index = words[1];
    v->orbit_angle = words[2];
    v->heading = words[3];
    v->target_heading = words[4];
    v->point_x = (int16_t)words[5];
    v->point_y = (int16_t)words[6];
    v->target_x = (int16_t)words[7];
    v->target_y = (int16_t)words[8];
    if (!read_u32_le(f, &v->ship_x_16_16) || !read_u32_le(f, &v->ship_y_16_16) ||
        !read_u32_le(f, &v->vector.x) || !read_u32_le(f, &v->vector.y) ||
        !read_u16_le(f, &v->vector.magnitude) ||
        !read_u16_le(f, &v->schedule.remaining) ||
        !read_u16_le(f, &v->schedule.step_count) ||
        !read_u16_le(f, &v->schedule.step_delay)) return false;
    return !gs->captive_saved_orbit_valid || valid_saved_orbit(v);
}

/* A reveal destination differs from the current map only in its view and mask. */
static bool valid_saved_reveal(const GameState *gs) {
    const CaptiveNavigationReveal *r = &gs->captive_saved_reveal;
    uint8_t next_type = 0u;
    bool next_discovery = captive_navigation_next_discovery(gs->captive_discovery_mask,
                                                            &next_type);
    uint16_t expected_mask = next_discovery
        ? (uint16_t)(gs->captive_discovery_mask | (1u << (next_type - 1u))) : 0u;
    /* Each active reveal starts with a signed 16-bit distance and advances
     * along its dominant axis by exactly one 16.16 unit per substep. */
    bool x_dominant = r->step_x == 0x10000u || r->step_x == 0xffff0000u;
    bool y_dominant = r->step_y == 0x10000u || r->step_y == 0xffff0000u;
    bool x_bounded = r->step_x <= 0x10000u || r->step_x >= 0xffff0000u;
    bool y_bounded = r->step_y <= 0x10000u || r->step_y >= 0xffff0000u;
    return !r->active ||
        (r->remaining <= 0x8000u && x_bounded && y_bounded &&
         (x_dominant || y_dominant) && captive_navigation_reveal_consistent(r) &&
         gs->game_type == GAME_CAPTIVE && (gs->num_levels == 0 || gs->num_levels == 1) &&
         (!gs->captive_saved_orbit_valid ||
          (gs->num_levels == 1 && valid_saved_orbit_context(gs, &gs->captive_saved_orbit))) &&
         next_discovery &&
         gs->captive_view_valid && gs->captive_reveal_scale <= 8u &&
         gs->captive_reveal_scale == gs->captive_view_scale &&
         gs->captive_reveal_x == gs->captive_view_x &&
         gs->captive_reveal_y == gs->captive_view_y &&
         gs->captive_reveal_mask <= 0x07FFu &&
         gs->captive_reveal_mask == expected_mask &&
         captive_navigation_symbol_gate_valid(gs->captive_reveal_symbol_mode,
                                             gs->captive_reveal_symbol_limit) &&
         gs->captive_reveal_focus <= 11u &&
         (!gs->captive_reveal_focus || captive_navigation_marker_discovered(
             gs->captive_reveal_mask, gs->captive_reveal_focus)));
}

static bool write_saved_reveal(FILE *f, const GameState *gs) {
    const CaptiveNavigationReveal *r = &gs->captive_saved_reveal;
    uint8_t active = r->active ? 1u : 0u;
    return valid_saved_reveal(gs) && fwrite(&active, 1, 1, f) == 1 &&
        write_u32_le(f, r->x) && write_u32_le(f, r->y) &&
        write_u32_le(f, r->step_x) && write_u32_le(f, r->step_y) &&
        write_u16_le(f, r->remaining) && write_u16_le(f, gs->captive_reveal_mask) &&
        write_u16_le(f, gs->captive_reveal_scale) && write_u16_le(f, gs->captive_reveal_x) &&
        write_u16_le(f, gs->captive_reveal_y) &&
        fwrite(&gs->captive_reveal_symbol_mode, 1, 1, f) == 1 &&
        write_u16_le(f, gs->captive_reveal_symbol_limit) &&
        fwrite(&gs->captive_reveal_focus, 1, 1, f) == 1;
}

static bool read_saved_reveal(FILE *f, GameState *gs) {
    CaptiveNavigationReveal *r = &gs->captive_saved_reveal;
    uint8_t active;
    if (fread(&active, 1, 1, f) != 1 || active > 1u ||
        !read_u32_le(f, &r->x) || !read_u32_le(f, &r->y) ||
        !read_u32_le(f, &r->step_x) || !read_u32_le(f, &r->step_y) ||
        !read_u16_le(f, &r->remaining) || !read_u16_le(f, &gs->captive_reveal_mask) ||
        !read_u16_le(f, &gs->captive_reveal_scale) ||
        !read_u16_le(f, &gs->captive_reveal_x) || !read_u16_le(f, &gs->captive_reveal_y) ||
        fread(&gs->captive_reveal_symbol_mode, 1, 1, f) != 1 ||
        !read_u16_le(f, &gs->captive_reveal_symbol_limit) ||
        fread(&gs->captive_reveal_focus, 1, 1, f) != 1) return false;
    r->active = active != 0u;
    return valid_saved_reveal(gs);
}

static bool write_step_record_flags(FILE *f, const CaptiveStepRecords *records) {
    for (unsigned bank = 0; bank < 2u; ++bank) {
        const CaptiveStepRecord *items = bank ? records->code_50 : records->code_1b;
        for (unsigned i = 0; i < 4u; ++i)
            if (fwrite(&items[i].flags, 1, 1, f) != 1) return false;
    }
    return true;
}

static bool write_save_state_extension(FILE *f, const GameState *gs,
                                       const CreatureList *creatures) {
    if (!f || !gs || gs->secondary_obj_type > 3 ||
        gs->secondary_obj_done > 1 || !creatures ||
        creatures->num_creatures < 0 || creatures->num_creatures > MAX_CREATURES)
        return false;
    unsigned seen = 0u;
    for (unsigned i = 0u; i < 4u; ++i) {
        unsigned value = gs->captive_party_order[i];
        if (value >= 4u || (seen & (1u << value))) return false;
        seen |= 1u << value;
    }
    if (!write_u32_le(f, SAVE_STATE_MAGIC) ||
        !write_u16_le(f, (uint16_t)SAVE_STATE_VERSION) ||
        !write_u16_le(f, (uint16_t)SAVE_STATE_BLOCK_SIZE) ||
        !write_u32_le(f, gs->score) ||
        fwrite(&gs->secondary_obj_type, 1, 1, f) != 1 ||
        fwrite(&gs->secondary_obj_done, 1, 1, f) != 1 ||
        !write_u16_le(f, gs->secondary_obj_param)) return false;
    for (size_t i = 0; i < sizeof(gs->droids) / sizeof(gs->droids[0]); ++i) {
        const Droid *d = &gs->droids[i];
        if (fwrite(&d->shield, 1, 1, f) != 1 ||
            !write_i16_le(f, d->shield_hp) ||
            fwrite(&d->status, 1, 1, f) != 1 ||
            fwrite(&d->poison_timer, 1, 1, f) != 1 ||
            fwrite(&d->stun_timer, 1, 1, f) != 1) return false;
    }
    for (size_t i = 0; i < SAVE_LEGACY_ACTORS; ++i) {
        uint8_t status = 0;
        uint8_t boss = 0;
        if (i < (size_t)creatures->num_creatures) {
            const Creature *c = &creatures->creatures[i];
            if ((c->status_attack & ~(STATUS_POISON | STATUS_STUN | STATUS_DRAIN)) != 0)
                return false;
            status = c->status_attack;
            boss = c->is_boss ? 1 : 0;
        }
        if (fwrite(&status, 1, 1, f) != 1 ||
            fwrite(&boss, 1, 1, f) != 1) return false;
    }
    if (gs->captive_discovery_mask > 0x07FFu ||
        fwrite(&gs->difficulty, 1, 1, f) != 1 ||
        !write_u16_le(f, gs->captive_discovery_mask) ||
        gs->move_cooldown > CAPTIVE_MOVE_COOLDOWN_MAX ||
        gs->captive_move_fraction >= 1000u ||
        (!gs->move_cooldown && gs->captive_move_fraction) ||
        /* State v19 stores the fractional cooldown in the upper word.
         * The lower word retains the v18 tick count and block size. */
        !write_u32_le(f, gs->move_cooldown | ((uint32_t)gs->captive_move_fraction << 16u)) ||
        !write_u32_le(f, gs->captive_ship_x_16_16) ||
        !write_u32_le(f, gs->captive_ship_y_16_16) ||
        !write_u16_le(f, gs->captive_ship_heading)) return false;
    if (gs->captive_step_records.valid > 1u ||
        fwrite(&gs->captive_step_records.valid, 1, 1, f) != 1) return false;
    for (unsigned bank = 0; bank < 2u; ++bank) {
        const CaptiveStepRecord *records = bank ? gs->captive_step_records.code_50
                                                 : gs->captive_step_records.code_1b;
        for (unsigned i = 0; i < 4u; ++i)
            if (!write_u16_le(f, records[i].position) ||
                fwrite(&records[i].state, 1, 1, f) != 1) return false;
    }
    if (gs->captive_view_valid > 1u ||
        (gs->captive_view_valid && gs->captive_view_scale > 8u) ||
        fwrite(&gs->captive_view_valid, 1, 1, f) != 1 ||
        !write_u16_le(f, gs->captive_view_scale) ||
        !write_u16_le(f, gs->captive_view_x) ||
        !write_u16_le(f, gs->captive_view_y)) return false;
    if (gs->captive_view_symbols_valid > 1u ||
        (gs->captive_view_symbols_valid &&
         (!gs->captive_view_valid ||
          !captive_navigation_symbol_gate_valid(gs->captive_view_symbol_mode,
                                                  gs->captive_view_symbol_limit))))
        return false;
    if (gs->captive_route_index > CAPTIVE_NAVIGATION_ROUTE_POINT_COUNT ||
        (gs->captive_route_index && (gs->game_type != GAME_CAPTIVE || gs->num_levels != 1)))
        return false;
    if (gs->captive_navigation_snapshot.valid > 1u ||
        gs->captive_view_focused_discovery > 11u ||
        (gs->captive_view_focused_discovery &&
         (!gs->captive_view_valid ||
          !captive_navigation_marker_discovered(gs->captive_discovery_mask,
                                               gs->captive_view_focused_discovery))))
        return false;
    if (gs->captive_saved_retained_orbit > 1u ||
        (gs->captive_saved_retained_orbit &&
         (!gs->captive_runtime_active || gs->num_levels != 1 ||
          !gs->captive_saved_orbit_valid || gs->captive_saved_orbit.phase != 6u)))
        return false;
    if (!captive_probe_view_valid(gs, gs->captive_saved_probe_view) ||
        (gs->captive_saved_probe_view &&
         (gs->game_type != GAME_CAPTIVE || !gs->captive_runtime_active ||
          gs->num_levels != 1 || gs->current_level != 0))) return false;
    uint8_t bank_probe_view = gs->captive_saved_probe_view >= 42u ? gs->captive_saved_probe_view : 0u;
    uint8_t primary_probe_view = bank_probe_view ? 1u : gs->captive_saved_probe_view;
    uint8_t view_flags = gs->captive_waypoint_valid |
        ((gs->game_type == GAME_CAPTIVE && gs->captive_runtime_active &&
          gs->num_levels == 1 && (gs->mode == STATE_GAME || gs->mode == STATE_PAUSE ||
              (gs->mode == STATE_ORBIT && gs->captive_saved_retained_orbit)) &&
          gs->map_overlay) ? 2u : 0u) | (primary_probe_view << 2u);
    return write_saved_orbit(f, gs) &&
        fwrite(&gs->captive_view_symbols_valid, 1, 1, f) == 1 &&
        fwrite(&gs->captive_view_symbol_mode, 1, 1, f) == 1 &&
        write_u16_le(f, gs->captive_view_symbol_limit) &&
        write_u16_le(f, gs->captive_route_index) &&
        fwrite(&gs->captive_navigation_snapshot.valid, 1, 1, f) == 1 &&
        write_u16_le(f, gs->captive_navigation_snapshot.map_seed) &&
        fwrite(gs->captive_navigation_snapshot.flags, 1,
               CAPTIVE_NAVIGATION_POINT_COUNT, f) == CAPTIVE_NAVIGATION_POINT_COUNT &&
        fwrite(&gs->captive_view_focused_discovery, 1, 1, f) == 1 &&
        write_saved_reveal(f, gs) && write_u16_le(f, gs->captive_marked_count) &&
        write_step_record_flags(f, &gs->captive_step_records) &&
        fwrite(gs->captive_party_order, 1, 4, f) == 4 &&
        fwrite(&gs->captive_saved_retained_orbit, 1, 1, f) == 1 &&
        gs->captive_view_cursor_valid <= 1u &&
        (!gs->captive_view_cursor_valid ||
         (gs->captive_view_valid && gs->captive_view_cursor_y < 128u)) &&
        fwrite(&gs->captive_view_cursor_valid, 1, 1, f) == 1 &&
        fwrite(&gs->captive_view_cursor_x, 1, 1, f) == 1 &&
        fwrite(&gs->captive_view_cursor_y, 1, 1, f) == 1 &&
        gs->captive_waypoint_valid <= 1u &&
        (!gs->captive_waypoint_valid ||
         (gs->game_type == GAME_CAPTIVE && gs->captive_runtime_active &&
          gs->num_levels == 1 && gs->current_level == 0 &&
          gs->captive_waypoint_x < MAP_WIDTH && gs->captive_waypoint_y < MAP_HEIGHT)) &&
        /* Bit zero retains the waypoint. Bit one records the dungeon map view. */
        fwrite(&view_flags, 1, 1, f) == 1 &&
        fwrite(&gs->captive_waypoint_x, 1, 1, f) == 1 &&
        fwrite(&gs->captive_waypoint_y, 1, 1, f) == 1 &&
        fwrite(&bank_probe_view, 1, 1, f) == 1 &&
        gs->captive_navigation_fraction_ms < 74u &&
        (!gs->captive_navigation_fraction_ms ||
         (gs->game_type == GAME_CAPTIVE &&
          (gs->captive_saved_orbit_valid || gs->captive_saved_reveal.active))) &&
        fwrite(&gs->captive_navigation_fraction_ms, 1, 1, f) == 1 &&
        gs->captive_saved_guide <= 3u &&
        (!gs->captive_saved_guide ||
         (gs->game_type == GAME_CAPTIVE && gs->captive_runtime_active &&
          gs->num_levels == 1 && gs->current_level == 0)) &&
        fwrite(&gs->captive_saved_guide, 1, 1, f) == 1;
}

static bool read_save_state_extension(FILE *f, GameState *gs,
                                      CreatureList *creatures) {
    uint32_t magic, score;
    uint16_t version, size, secondary_param;
    if (!f || !gs || !read_u32_le(f, &magic) ||
        !read_u16_le(f, &version) || !read_u16_le(f, &size) ||
        magic != SAVE_STATE_MAGIC ||
        ((version != SAVE_STATE_V1_VERSION || size != SAVE_STATE_V1_BLOCK_SIZE) &&
         (version != SAVE_STATE_V2_VERSION || size != SAVE_STATE_V2_BLOCK_SIZE) &&
         (version != SAVE_STATE_V3_VERSION || size != SAVE_STATE_V3_BLOCK_SIZE) &&
         (version != SAVE_STATE_V4_VERSION || size != SAVE_STATE_V4_BLOCK_SIZE) &&
         (version != SAVE_STATE_V5_VERSION || size != SAVE_STATE_V5_BLOCK_SIZE) &&
         (version != SAVE_STATE_V6_VERSION || size != SAVE_STATE_V6_BLOCK_SIZE) &&
         (version != SAVE_STATE_V7_VERSION || size != SAVE_STATE_V7_BLOCK_SIZE) &&
         (version != SAVE_STATE_V8_VERSION || size != SAVE_STATE_V8_BLOCK_SIZE) &&
         (version != SAVE_STATE_V9_VERSION || size != SAVE_STATE_V9_BLOCK_SIZE) &&
         (version != SAVE_STATE_V10_VERSION || size != SAVE_STATE_V10_BLOCK_SIZE) &&
         (version != SAVE_STATE_V11_VERSION || size != SAVE_STATE_V11_BLOCK_SIZE) &&
         (version != SAVE_STATE_V12_VERSION || size != SAVE_STATE_V12_BLOCK_SIZE) &&
         (version != SAVE_STATE_FOCUSED_VERSION || size != SAVE_STATE_ORBIT_BLOCK_SIZE) &&
         (version != SAVE_STATE_ORBIT_VERSION || size != SAVE_STATE_ORBIT_BLOCK_SIZE) &&
         (version != SAVE_STATE_REVEAL_VERSION || size != SAVE_STATE_REVEAL_BLOCK_SIZE) &&
         (version != SAVE_STATE_MARKED_VERSION || size != SAVE_STATE_MARKED_BLOCK_SIZE) &&
         (version != SAVE_STATE_FLAGS_VERSION || size != SAVE_STATE_FLAGS_BLOCK_SIZE) &&
         (version != SAVE_STATE_FRACTION_VERSION || size != SAVE_STATE_FRACTION_BLOCK_SIZE) &&
         (version != SAVE_STATE_PARTY_ORDER_VERSION || size != SAVE_STATE_FRACTION_BLOCK_SIZE) &&
         (version != SAVE_STATE_RETAINED_ORBIT_VERSION || size != SAVE_STATE_RETAINED_ORBIT_BLOCK_SIZE) &&
         (version != SAVE_STATE_CURSOR_VERSION || size != SAVE_STATE_CURSOR_BLOCK_SIZE) &&
         (version != SAVE_STATE_WAYPOINT_VERSION || size != SAVE_STATE_PROBE_VIEW_BLOCK_SIZE) &&
         (version != SAVE_STATE_MAP_VIEW_VERSION || size != SAVE_STATE_PROBE_VIEW_BLOCK_SIZE) &&
         (version != SAVE_STATE_PROBE_VIEW_VERSION || size != SAVE_STATE_PROBE_VIEW_BLOCK_SIZE) &&
         (version != SAVE_STATE_BANK_VIEW_VERSION || size != SAVE_STATE_BANK_VIEW_BLOCK_SIZE) &&
         (version != SAVE_STATE_NAV_FRACTION_VERSION || size != SAVE_STATE_NAV_FRACTION_BLOCK_SIZE) &&
         (version != SAVE_STATE_VERSION || size != SAVE_STATE_BLOCK_SIZE)) ||
        !read_u32_le(f, &score) ||
        fread(&gs->secondary_obj_type, 1, 1, f) != 1 ||
        fread(&gs->secondary_obj_done, 1, 1, f) != 1 ||
        !read_u16_le(f, &secondary_param) || gs->secondary_obj_type > 3 ||
        gs->secondary_obj_done > 1) return false;
    gs->score = score;
    gs->secondary_obj_param = secondary_param;
    for (size_t i = 0; i < sizeof(gs->droids) / sizeof(gs->droids[0]); ++i) {
        Droid *d = &gs->droids[i];
        if (fread(&d->shield, 1, 1, f) != 1 ||
            !read_i16_le(f, &d->shield_hp) ||
            fread(&d->status, 1, 1, f) != 1 ||
            fread(&d->poison_timer, 1, 1, f) != 1 ||
            fread(&d->stun_timer, 1, 1, f) != 1) return false;
    }
    if (version >= SAVE_STATE_V2_VERSION) {
        if (!creatures) return false;
        for (size_t i = 0; i < SAVE_LEGACY_ACTORS; ++i) {
            Creature *c = &creatures->creatures[i];
            uint8_t boss;
            if (fread(&c->status_attack, 1, 1, f) != 1 ||
                fread(&boss, 1, 1, f) != 1 ||
                c->status_attack & ~(STATUS_POISON | STATUS_STUN | STATUS_DRAIN) ||
                boss > 1) return false;
            if (i < (size_t)creatures->num_creatures) {
                c->is_boss = boss != 0;
            } else {
                c->status_attack = STATUS_NONE;
                c->is_boss = false;
            }
        }
    }
    if (version >= SAVE_STATE_V3_VERSION) {
        if (fread(&gs->difficulty, 1, 1, f) != 1 ||
            gs->difficulty > 2) return false;
    }
    if (version >= SAVE_STATE_V4_VERSION &&
        (!read_u16_le(f, &gs->captive_discovery_mask) ||
         gs->captive_discovery_mask > 0x07FFu)) return false;
    if (version >= SAVE_STATE_V5_VERSION) {
        uint32_t movement;
        if (!read_u32_le(f, &movement)) return false;
        gs->captive_move_fraction = version >= SAVE_STATE_FRACTION_VERSION ? (uint16_t)(movement >> 16u) : 0u;
        gs->move_cooldown = version >= SAVE_STATE_FRACTION_VERSION ? movement & 0xffffu : movement;
        if (gs->move_cooldown > CAPTIVE_MOVE_COOLDOWN_MAX ||
            gs->captive_move_fraction >= 1000u ||
            (!gs->move_cooldown && gs->captive_move_fraction)) return false;
    }
    if (version >= SAVE_STATE_V6_VERSION &&
        (!read_u32_le(f, &gs->captive_ship_x_16_16) ||
         !read_u32_le(f, &gs->captive_ship_y_16_16) ||
         !read_u16_le(f, &gs->captive_ship_heading))) return false;
    if (version >= SAVE_STATE_V7_VERSION) {
        if (fread(&gs->captive_step_records.valid, 1, 1, f) != 1 ||
            gs->captive_step_records.valid > 1u) return false;
        for (unsigned bank = 0; bank < 2u; ++bank) {
            CaptiveStepRecord *records = bank ? gs->captive_step_records.code_50
                                               : gs->captive_step_records.code_1b;
            for (unsigned i = 0; i < 4u; ++i)
                if (!read_u16_le(f, &records[i].position) ||
                    fread(&records[i].state, 1, 1, f) != 1) return false;
        }
    }
    if (version >= SAVE_STATE_V8_VERSION &&
        (fread(&gs->captive_view_valid, 1, 1, f) != 1 ||
         gs->captive_view_valid > 1u ||
         !read_u16_le(f, &gs->captive_view_scale) ||
         !read_u16_le(f, &gs->captive_view_x) ||
         !read_u16_le(f, &gs->captive_view_y) ||
         (gs->captive_view_valid && gs->captive_view_scale > 8u))) return false;
    if (version >= SAVE_STATE_V9_VERSION &&
        (!read_saved_orbit(f, gs) ||
         (version < SAVE_STATE_ORBIT_VERSION && gs->captive_saved_orbit_valid &&
          gs->captive_saved_orbit.phase != 6u))) return false;
    if (version >= SAVE_STATE_V10_VERSION &&
        (fread(&gs->captive_view_symbols_valid, 1, 1, f) != 1 ||
         gs->captive_view_symbols_valid > 1u ||
         fread(&gs->captive_view_symbol_mode, 1, 1, f) != 1 ||
         !read_u16_le(f, &gs->captive_view_symbol_limit) ||
         (gs->captive_view_symbols_valid &&
          (!gs->captive_view_valid ||
           !captive_navigation_symbol_gate_valid(gs->captive_view_symbol_mode,
                                                 gs->captive_view_symbol_limit)))))
        return false;
    if (version >= SAVE_STATE_V11_VERSION &&
        (!read_u16_le(f, &gs->captive_route_index) ||
         gs->captive_route_index > CAPTIVE_NAVIGATION_ROUTE_POINT_COUNT ||
         (gs->captive_route_index &&
          (gs->game_type != GAME_CAPTIVE || gs->num_levels != 1)))) return false;
    if (gs->captive_saved_orbit_valid &&
        !valid_saved_orbit_context(gs, &gs->captive_saved_orbit)) return false;
    if (version >= SAVE_STATE_V12_VERSION &&
        (fread(&gs->captive_navigation_snapshot.valid, 1, 1, f) != 1 ||
         gs->captive_navigation_snapshot.valid > 1u ||
         !read_u16_le(f, &gs->captive_navigation_snapshot.map_seed) ||
         fread(gs->captive_navigation_snapshot.flags, 1,
               CAPTIVE_NAVIGATION_POINT_COUNT, f) != CAPTIVE_NAVIGATION_POINT_COUNT))
        return false;
    if (version >= SAVE_STATE_FOCUSED_VERSION &&
        (fread(&gs->captive_view_focused_discovery, 1, 1, f) != 1 ||
         gs->captive_view_focused_discovery > 11u ||
         (gs->captive_view_focused_discovery &&
          (!gs->captive_view_valid ||
           !captive_navigation_marker_discovered(gs->captive_discovery_mask,
                                                 gs->captive_view_focused_discovery)))))
        return false;
    if (version >= SAVE_STATE_REVEAL_VERSION && !read_saved_reveal(f, gs)) return false;
    if (version >= SAVE_STATE_MARKED_VERSION && !read_u16_le(f, &gs->captive_marked_count)) return false;
    for (unsigned bank = 0; bank < 2u; ++bank) {
        CaptiveStepRecord *records = bank ? gs->captive_step_records.code_50
                                           : gs->captive_step_records.code_1b;
        for (unsigned i = 0; i < 4u; ++i) {
            records[i].flags = 0xffu;
            if (version >= SAVE_STATE_FLAGS_VERSION && fread(&records[i].flags, 1, 1, f) != 1)
                return false;
        }
    }
    if (version >= SAVE_STATE_PARTY_ORDER_VERSION) {
        uint8_t order[4];
        unsigned seen = 0u;
        if (fread(order, 1, sizeof(order), f) != sizeof(order)) return false;
        for (unsigned i = 0u; i < 4u; ++i) {
            if (order[i] >= 4u || (seen & (1u << order[i]))) return false;
            seen |= 1u << order[i];
        }
        memcpy(gs->captive_party_order, order, sizeof(order));
    }
    if (version >= SAVE_STATE_RETAINED_ORBIT_VERSION &&
        (fread(&gs->captive_saved_retained_orbit, 1, 1, f) != 1 ||
         gs->captive_saved_retained_orbit > 1u ||
         (gs->captive_saved_retained_orbit &&
          (gs->game_type != GAME_CAPTIVE || gs->num_levels != 1 ||
           !gs->captive_saved_orbit_valid || gs->captive_saved_orbit.phase != 6u))))
        return false;
    if (version >= SAVE_STATE_CURSOR_VERSION &&
        (fread(&gs->captive_view_cursor_valid, 1, 1, f) != 1 ||
         gs->captive_view_cursor_valid > 1u ||
         fread(&gs->captive_view_cursor_x, 1, 1, f) != 1 ||
         fread(&gs->captive_view_cursor_y, 1, 1, f) != 1 ||
         (gs->captive_view_cursor_valid &&
          (!gs->captive_view_valid || gs->captive_view_cursor_y >= 128u))))
        return false;
    if (version >= SAVE_STATE_WAYPOINT_VERSION) {
        uint8_t view_flags;
        if (fread(&view_flags, 1, 1, f) != 1 ||
            view_flags > (version >= SAVE_STATE_PROBE_VIEW_VERSION ? 167u :
                          version >= SAVE_STATE_MAP_VIEW_VERSION ? 3u : 1u)) return false;
        gs->captive_waypoint_valid = view_flags & 1u;
        gs->captive_saved_probe_view = version >= SAVE_STATE_PROBE_VIEW_VERSION ? view_flags >> 2u : 0u;
        if (gs->captive_saved_probe_view &&
            (gs->game_type != GAME_CAPTIVE || gs->num_levels != 1 || gs->current_level != 0 ||
             (gs->captive_saved_probe_view > 1u &&
              !captive_probe_view_valid(gs, gs->captive_saved_probe_view))))
            return false;
        /* Older saves opened the map whenever a waypoint was restored. */
        gs->map_overlay = version >= SAVE_STATE_MAP_VIEW_VERSION ? (view_flags & 2u) != 0u
            : gs->captive_waypoint_valid != 0u && !gs->captive_saved_retained_orbit;
        if (gs->map_overlay &&
            (gs->game_type != GAME_CAPTIVE || gs->num_levels != 1 ||
             gs->current_level != 0)) return false;
        if (fread(&gs->captive_waypoint_x, 1, 1, f) != 1 ||
            fread(&gs->captive_waypoint_y, 1, 1, f) != 1 ||
            (gs->captive_waypoint_valid &&
             (gs->game_type != GAME_CAPTIVE ||
              gs->num_levels != 1 || gs->current_level != 0 ||
              gs->captive_waypoint_x >= MAP_WIDTH || gs->captive_waypoint_y >= MAP_HEIGHT)))
            return false;
        if (version >= SAVE_STATE_BANK_VIEW_VERSION) {
            uint8_t bank_probe_view;
            if (fread(&bank_probe_view, 1, 1, f) != 1) return false;
            if (bank_probe_view) {
                if (bank_probe_view < 42u || gs->captive_saved_probe_view != 1u ||
                    !captive_probe_view_valid(gs, bank_probe_view)) return false;
                gs->captive_saved_probe_view = bank_probe_view;
            }
        }
        if (version >= SAVE_STATE_NAV_FRACTION_VERSION &&
            (fread(&gs->captive_navigation_fraction_ms, 1, 1, f) != 1 ||
             gs->captive_navigation_fraction_ms >= 74u ||
             (gs->captive_navigation_fraction_ms &&
              (gs->game_type != GAME_CAPTIVE ||
               (!gs->captive_saved_orbit_valid && !gs->captive_saved_reveal.active)))))
            return false;
        if (version >= SAVE_STATE_VERSION &&
            (fread(&gs->captive_saved_guide, 1, 1, f) != 1 ||
             gs->captive_saved_guide > 3u ||
             (gs->captive_saved_guide &&
              (gs->game_type != GAME_CAPTIVE ||
               gs->num_levels != 1 || gs->current_level != 0)))) return false;
    }
    return true;
}

/* Optional fixed-size block following the current state extension. Older
 * saves remain unchanged when no dungeon runtime has been initialized. */
static bool runtime_actor_bindings_valid(const CaptiveDungeonSchedule *schedule,
                                         const CreatureList *actors) {
    if (!actors || actors->num_creatures < 0 || actors->num_creatures > MAX_CREATURES)
        return false;
    for (int i = 0; i < actors->num_creatures; ++i) {
        const Creature *actor = &actors->creatures[i];
        if (!actor->captive_group_offset) {
            if (actor->captive_group_instance) return false;
            continue;
        }
        uint8_t species;
        if (!captive_dungeon_schedule_instance_species(schedule, actor->captive_group_offset,
                actor->captive_group_instance, &species) ||
            species != (unsigned)actor->type || actor->level != 0) return false;
        uint8_t retired[511u];
        if (!captive_dungeon_schedule_retired_instances(schedule, actor->captive_group_offset,
                retired, sizeof(retired)) ||
            (retired[actor->captive_group_instance] &&
             (actor->active || actor->respawn_timer))) return false;
        /* Live actors move with their scheduled group. A mismatched save
         * would otherwise fail on the next group-motion continuation. Dead
         * actors may retain their last position after the group moves. */
        if (actor->active) {
            CaptiveGmSpawnGroup group;
            uint8_t first_species;
            uint16_t hp;
            if (!captive_dungeon_schedule_group_at(schedule, actor->captive_group_offset,
                    &group, &first_species) ||
                (!actor->hp && (!captive_dungeon_schedule_instance_stats(schedule,
                    actor->captive_group_offset, actor->captive_group_instance, &first_species, &hp)
                    || hp != 0u)) ||
                actor->x != (group.packed_position & 255u) ||
                actor->y != (group.packed_position >> 8u)) return false;
        }
        for (int j = 0; j < i; ++j)
            if (actors->creatures[j].captive_group_offset == actor->captive_group_offset &&
                actors->creatures[j].captive_group_instance == actor->captive_group_instance)
                return false;
    }
    return true;
}

/* Older saves can contain a damaged actor beside its original GM health.
 * Preserve that damage in the mutable schedule when restoring the actor. */
static void runtime_reconcile_actor_health(CaptiveDungeonSchedule *schedule,
                                            const CreatureList *actors) {
    if (!schedule || !actors) return;
    for (int i = 0; i < actors->num_creatures && i < MAX_CREATURES; ++i) {
        const Creature *actor = &actors->creatures[i];
        if (!actor->active || actor->hp <= 0 || !actor->captive_group_offset ||
            actor->level != 0 || actor->x < 0 || actor->x >= MAP_WIDTH ||
            actor->y < 0 || actor->y >= MAP_HEIGHT) continue;
        uint8_t species;
        if (captive_dungeon_schedule_instance_species(schedule, actor->captive_group_offset,
                actor->captive_group_instance, &species) && species == (unsigned)actor->type)
            (void)captive_dungeon_schedule_update_health(schedule, actor->captive_group_offset,
                actor->captive_group_instance, (uint16_t)((actor->y << 8) | actor->x),
                (uint16_t)actor->hp);
    }
}

/* CDR4 stores the group's first instance token plus eight bytes per instance.
 * The token must resolve inside a record, never into its header or terminator. */
static bool runtime_decode_instance_token(const CaptiveDungeonSchedule *schedule,
    uint16_t token, uint16_t *offset, uint16_t *instance) {
    for (size_t at = 0u; at + 4u < schedule->size;) {
        const uint8_t *record = schedule->records + at;
        unsigned length = record[2] | ((unsigned)record[3] << 8u);
        if (length & 0x8000u) break;
        unsigned start = (unsigned)(CAPTIVE_DUNGEON_RECORD_START + at);
        if (token >= start && token < start + length && !((token - start) & 7u)) {
            *offset = (uint16_t)start;
            *instance = (uint16_t)((token - start) / 8u);
            return true;
        }
        at += length;
    }
    return false;
}

/* Older saves lack instance tokens. Bind only unique position/species matches,
 * and leave both actors unbound if they resolve to the same instance. */
static void runtime_bind_legacy_actors(const CaptiveDungeonSchedule *schedule,
                                       CreatureList *actors) {
    uint16_t offsets[MAX_CREATURES] = {0}, instances[MAX_CREATURES] = {0};
    for (int i = 0; i < actors->num_creatures; ++i) {
        Creature *actor = &actors->creatures[i];
        actor->captive_group_offset = 0u;
        actor->captive_group_instance = 0u;
        if (actor->level == 0 && actor->x >= 0 && actor->x < 64 &&
            actor->y >= 0 && actor->y < 32 && actor->type >= 0 && actor->type < 32)
            captive_dungeon_schedule_find_unique_instance(schedule,
                (uint8_t)actor->x, (uint8_t)actor->y, (uint8_t)actor->type,
                &offsets[i], &instances[i]);
    }
    for (int i = 0; i < actors->num_creatures; ++i) {
        if (!offsets[i]) continue;
        bool unique = true;
        for (int j = 0; j < actors->num_creatures; ++j)
            if (i != j && offsets[i] == offsets[j] && instances[i] == instances[j])
                unique = false;
        if (unique) {
            actors->creatures[i].captive_group_offset = offsets[i];
            actors->creatures[i].captive_group_instance = instances[i];
        }
    }
}

/* A preview is tied to the facing direction that produced it. A stale
 * direction would restore a hidden camera state that cannot be displayed. */
static bool valid_runtime_camera_context(const GameState *gs) {
    return !gs->captive_runtime.camera_preview ||
        (gs->captive_runtime.return_clock.phase == 4u &&
         gs->captive_runtime.camera_preview_direction <= DIR_WEST &&
         gs->captive_runtime.camera_preview_direction == (unsigned)gs->party_dir);
}

static bool write_dungeon_runtime(FILE *f, const GameState *gs, const CreatureList *actors) {
    if (!gs->captive_runtime_active) return true;
    if (gs->captive_runtime_active != 1u || gs->game_type != GAME_CAPTIVE ||
        gs->num_levels != 1 || gs->current_level != 0 ||
        !valid_runtime_camera_context(gs)) return false;
    uint8_t data[CAPTIVE_DUNGEON_RUNTIME_MAX_BYTES] = {0};
    size_t size = captive_dungeon_runtime_encode(&gs->captive_runtime, data, sizeof(data));
    if (!size || !runtime_actor_bindings_valid(&gs->captive_runtime.schedule, actors))
        return false;
    /* A save must be readable against the same generated record layout. */
    CaptiveGmWork *generated = malloc(sizeof(*generated));
    if (!generated) return false;
    captive_gm_generate(generated, gs->captive_gm_ax, gs->captive_gm_bx,
                        gs->captive_gm_cx, gs->captive_gm_dx);
    CaptiveDungeonRuntime checked;
    bool valid = captive_dungeon_runtime_decode(&checked, data, size, generated);
    free(generated);
    if (!valid || size > UINT16_MAX || !write_u32_le(f, SAVE_RUNTIME_COMPACT_MAGIC) ||
        !write_u16_le(f, (uint16_t)size) || fwrite(data, 1, sizeof(data), f) != sizeof(data))
        return false;
    /* The raw code retains GM's original high bit. Live occupancy changes
     * independently as groups move, so persist the current marker plane. */
    uint8_t markers[SAVE_RUNTIME_MARKER_BYTES] = {0};
    for (size_t i = 0; i < MAP_WIDTH * MAP_HEIGHT; ++i)
        if (gs->levels[0].cells[i / MAP_WIDTH][i % MAP_WIDTH].flags & 0x80u)
            markers[i / 8u] |= (uint8_t)(1u << (i % 8u));
    if (fwrite(markers, 1, sizeof(markers), f) != sizeof(markers)) return false;
    for (int i = 0; i < (int)SAVE_LEGACY_ACTORS; ++i) {
        uint16_t offset = 0u;
        if (i < actors->num_creatures && actors->creatures[i].captive_group_offset)
            offset = (uint16_t)(actors->creatures[i].captive_group_offset +
                                8u * actors->creatures[i].captive_group_instance);
        if (!write_u16_le(f, offset)) return false;
    }
    return true;
}

static bool read_dungeon_runtime(FILE *f, GameState *gs, CreatureList *actors) {
    uint32_t magic;
    uint16_t size;
    uint8_t data[CAPTIVE_DUNGEON_RUNTIME_MAX_BYTES];
    if (gs->game_type != GAME_CAPTIVE || gs->num_levels != 1 ||
        gs->current_level != 0 || !read_u32_le(f, &magic) ||
        (magic != SAVE_RUNTIME_MAGIC && magic != SAVE_RUNTIME_MARKERS_MAGIC &&
         magic != SAVE_RUNTIME_BINDINGS_MAGIC && magic != SAVE_RUNTIME_INSTANCES_MAGIC &&
         magic != SAVE_RUNTIME_CARVING_MAGIC && magic != SAVE_RUNTIME_LINKS_MAGIC &&
         magic != SAVE_RUNTIME_RETURN_MAGIC && magic != SAVE_RUNTIME_DOORS_MAGIC &&
         magic != SAVE_RUNTIME_PANELS_MAGIC && magic != SAVE_RUNTIME_PASSAGES_MAGIC &&
         magic != SAVE_RUNTIME_COMBAT_MAGIC && magic != SAVE_RUNTIME_EFFECT_MAGIC &&
         magic != SAVE_RUNTIME_FEEDBACK_MAGIC && magic != SAVE_RUNTIME_COMPACT_MAGIC) ||
         !read_u16_le(f, &size)) return false;
    size_t feedback_max = sizeof(data) - 2u * (CAPTIVE_DUNGEON_RECORD_CAPACITY / 8u);
    size_t legacy_max = feedback_max - 54u;
    size_t old_max = legacy_max - 151u;
    size_t stored = magic == SAVE_RUNTIME_COMPACT_MAGIC ? sizeof(data) :
        magic == SAVE_RUNTIME_FEEDBACK_MAGIC ? feedback_max :
        magic == SAVE_RUNTIME_EFFECT_MAGIC ? feedback_max - 52u :
        magic == SAVE_RUNTIME_COMBAT_MAGIC ? legacy_max :
        magic == SAVE_RUNTIME_PASSAGES_MAGIC ? legacy_max - 2u :
        magic == SAVE_RUNTIME_PANELS_MAGIC ? legacy_max - 22u :
        magic == SAVE_RUNTIME_DOORS_MAGIC ? legacy_max - 23u :
        magic == SAVE_RUNTIME_RETURN_MAGIC ? old_max :
        magic == SAVE_RUNTIME_LINKS_MAGIC ? old_max - 6u :
        magic == SAVE_RUNTIME_CARVING_MAGIC ? old_max - 102u : old_max - 108u;
    if (size > stored || fread(data, 1, stored, f) != stored)
        return false;
    bool feedback_format = magic == SAVE_RUNTIME_FEEDBACK_MAGIC || magic == SAVE_RUNTIME_COMPACT_MAGIC;
    bool effect_format = magic == SAVE_RUNTIME_EFFECT_MAGIC || feedback_format;
    bool combat_format = magic == SAVE_RUNTIME_COMBAT_MAGIC || effect_format;
    if (combat_format) {
        if (effect_format ? (feedback_format ? (data[0] != 18u && data[0] != 19u && data[0] != 20u) :
            data[0] != 17u) : (data[0] != 15u && data[0] != 16u)) return false;
        magic = SAVE_RUNTIME_DOORS_MAGIC;
    } else if (magic == SAVE_RUNTIME_PASSAGES_MAGIC) {
        if (data[0] != 14u) return false;
        magic = SAVE_RUNTIME_DOORS_MAGIC;
    } else if (magic == SAVE_RUNTIME_PANELS_MAGIC) {
        if (data[0] != 13u) return false;
        magic = SAVE_RUNTIME_DOORS_MAGIC;
    } else if (magic == SAVE_RUNTIME_DOORS_MAGIC && data[0] > 12u) {
        return false;
    }
    /* The outer block determines which fields follow it. Reject a runtime
     * header from a different format before interpreting those fields. */
    if (!size || (magic == SAVE_RUNTIME_DOORS_MAGIC &&
                  (data[0] < 11u || data[0] > (feedback_format ? 20u : effect_format ? 17u : combat_format ? 16u : 14u))) ||
        (magic == SAVE_RUNTIME_RETURN_MAGIC && (data[0] < 9u || data[0] > 10u)) ||
        (magic == SAVE_RUNTIME_LINKS_MAGIC && data[0] != 8u) ||
        (magic == SAVE_RUNTIME_CARVING_MAGIC && (data[0] < 4u || data[0] > 7u)) ||
        (magic != SAVE_RUNTIME_DOORS_MAGIC && magic != SAVE_RUNTIME_RETURN_MAGIC && magic != SAVE_RUNTIME_LINKS_MAGIC &&
         magic != SAVE_RUNTIME_CARVING_MAGIC && data[0] > 3u))
        return false;
    for (size_t i = size; i < stored; ++i) if (data[i]) return false;
    CaptiveGmWork *generated = malloc(sizeof(*generated));
    if (!generated) return false;
    captive_gm_generate(generated, gs->captive_gm_ax, gs->captive_gm_bx,
                        gs->captive_gm_cx, gs->captive_gm_dx);
    bool ok = captive_dungeon_runtime_decode(&gs->captive_runtime, data, size, generated);
    free(generated);
    if (!ok || !valid_runtime_camera_context(gs)) return false;
    /* Older runtime snapshots did not retain the party's underlying bit. */
    if (data[0] == 1u)
        gs->captive_runtime.party_marker_underlay =
            (gs->levels[0].cells[gs->party_y][gs->party_x].captive_code & 0x80u) != 0u;
    if (magic == SAVE_RUNTIME_MARKERS_MAGIC || magic == SAVE_RUNTIME_BINDINGS_MAGIC ||
        magic == SAVE_RUNTIME_INSTANCES_MAGIC || magic == SAVE_RUNTIME_CARVING_MAGIC ||
        magic == SAVE_RUNTIME_LINKS_MAGIC || magic == SAVE_RUNTIME_RETURN_MAGIC || magic == SAVE_RUNTIME_DOORS_MAGIC) {
        uint8_t markers[SAVE_RUNTIME_MARKER_BYTES];
        if (fread(markers, 1, sizeof(markers), f) != sizeof(markers)) return false;
        for (size_t i = 0; i < MAP_WIDTH * MAP_HEIGHT; ++i) {
            MapCell *cell = &gs->levels[0].cells[i / MAP_WIDTH][i % MAP_WIDTH];
            cell->flags = (uint8_t)((cell->flags & 0x7Fu) |
                ((markers[i / 8u] & (1u << (i % 8u))) ? 0x80u : 0u));
        }
    }
    if (magic == SAVE_RUNTIME_BINDINGS_MAGIC || magic == SAVE_RUNTIME_INSTANCES_MAGIC ||
        magic == SAVE_RUNTIME_CARVING_MAGIC || magic == SAVE_RUNTIME_LINKS_MAGIC ||
        magic == SAVE_RUNTIME_RETURN_MAGIC || magic == SAVE_RUNTIME_DOORS_MAGIC) {
        for (int i = 0; i < (int)SAVE_LEGACY_ACTORS; ++i) {
            uint16_t offset;
            if (!read_u16_le(f, &offset) || (i >= actors->num_creatures && offset)) return false;
            if (i < actors->num_creatures) {
                Creature *actor = &actors->creatures[i];
                actor->captive_group_instance = 0u;
                actor->captive_group_offset = offset;
                if (offset && (magic == SAVE_RUNTIME_INSTANCES_MAGIC || magic == SAVE_RUNTIME_CARVING_MAGIC ||
                    magic == SAVE_RUNTIME_LINKS_MAGIC || magic == SAVE_RUNTIME_RETURN_MAGIC || magic == SAVE_RUNTIME_DOORS_MAGIC) &&
                    !runtime_decode_instance_token(&gs->captive_runtime.schedule, offset,
                        &actor->captive_group_offset, &actor->captive_group_instance)) return false;
            }
        }
        if (!runtime_actor_bindings_valid(&gs->captive_runtime.schedule, actors)) return false;
    } else {
        runtime_bind_legacy_actors(&gs->captive_runtime.schedule, actors);
    }
    gs->captive_runtime_active = 1u;
    return true;
}

/* Version 19 keeps the original fixed 64-entry blocks intact and stores
 * metadata for the remaining actor records after the runtime trailer. */
static bool write_extra_actors(FILE *f, const GameState *gs, const CreatureList *actors) {
    unsigned count = (unsigned)actors->num_creatures - SAVE_LEGACY_ACTORS;
    if (!write_u32_le(f, SAVE_EXTRA_ACTORS_MAGIC) || !write_u16_le(f, (uint16_t)count)) return false;
    for (unsigned i = SAVE_LEGACY_ACTORS; i < (unsigned)actors->num_creatures; ++i) {
        const Creature *actor = &actors->creatures[i];
        uint8_t boss = actor->is_boss ? 1u : 0u;
        uint16_t token = gs->captive_runtime_active && actor->captive_group_offset
            ? (uint16_t)(actor->captive_group_offset + 8u * actor->captive_group_instance) : 0u;
        if ((actor->status_attack & ~(STATUS_POISON | STATUS_STUN | STATUS_DRAIN)) ||
            fwrite(&actor->status_attack, 1, 1, f) != 1 || fwrite(&boss, 1, 1, f) != 1 ||
            !write_u16_le(f, token)) return false;
    }
    return true;
}

static bool read_extra_actors(FILE *f, const GameState *gs, CreatureList *actors) {
    uint32_t magic;
    uint16_t count;
    if (!read_u32_le(f, &magic) || magic != SAVE_EXTRA_ACTORS_MAGIC ||
        !read_u16_le(f, &count) || count != actors->num_creatures - SAVE_LEGACY_ACTORS) return false;
    for (unsigned i = SAVE_LEGACY_ACTORS; i < (unsigned)actors->num_creatures; ++i) {
        Creature *actor = &actors->creatures[i];
        uint8_t boss;
        uint16_t token;
        if (fread(&actor->status_attack, 1, 1, f) != 1 || fread(&boss, 1, 1, f) != 1 ||
            (actor->status_attack & ~(STATUS_POISON | STATUS_STUN | STATUS_DRAIN)) || boss > 1u ||
            !read_u16_le(f, &token)) return false;
        actor->is_boss = boss != 0u;
        if (token && (!gs->captive_runtime_active ||
            !runtime_decode_instance_token(&gs->captive_runtime.schedule, token,
                &actor->captive_group_offset, &actor->captive_group_instance))) return false;
    }
    return !gs->captive_runtime_active || runtime_actor_bindings_valid(&gs->captive_runtime.schedule, actors);
}

static bool write_header_current(FILE *f, const SaveHeader *hdr) {
    const uint32_t fields[] = {
        hdr->magic, hdr->version, hdr->game_type, hdr->mission,
        hdr->mission_seed, hdr->base_id, (uint32_t)hdr->party_x,
        (uint32_t)hdr->party_y, hdr->party_dir, (uint32_t)hdr->current_level,
        (uint32_t)hdr->num_levels, (uint32_t)hdr->generators_total,
        (uint32_t)hdr->generators_destroyed, (uint32_t)hdr->gold,
        (uint32_t)hdr->num_creatures, (uint32_t)hdr->num_puzzles,
        hdr->tick, (uint32_t)hdr->selected_droid,
    };
    for (size_t i = 0; i < sizeof(fields) / sizeof(fields[0]); ++i)
        if (!write_u32_le(f, fields[i])) return false;
    return write_u32_le(f, hdr->captive_gm_ax) &&
           write_u32_le(f, hdr->captive_gm_bx) &&
           write_u32_le(f, hdr->captive_gm_cx) &&
           write_u32_le(f, hdr->captive_gm_dx);
}

static bool read_header(FILE *f, SaveHeader *hdr) {
    uint32_t first[2];
    if (!hdr) return false;
    memset(hdr, 0, sizeof(*hdr));
    if (!read_u32_le(f, &first[0]) || !read_u32_le(f, &first[1])) return false;
    hdr->magic = first[0];
    hdr->version = first[1];
    if (current_save_layout(hdr->version) ||
        hdr->version == SAVE_VERSION_IRIS_INDEX ||
        hdr->version == SAVE_VERSION_IRIS_MASK ||
        hdr->version == SAVE_VERSION_NAVIGATION ||
        hdr->version == SAVE_VERSION_PREVIOUS_NAV ||
        hdr->version == SAVE_VERSION_COOLDOWN ||
        hdr->version == SAVE_VERSION_PREVIOUS_CHARACTER ||
        hdr->version == SAVE_VERSION_PREVIOUS_IRIS ||
        hdr->version == SAVE_VERSION_PREVIOUS_NAME_16 || hdr->version == 8u ||
        hdr->version == SAVE_VERSION_CELLS_RAW ||
        hdr->version == SAVE_VERSION_GM_PARAMS ||
        hdr->version == SAVE_VERSION_PREVIOUS) {
        uint32_t fields[16];
        for (size_t i = 0; i < sizeof(fields) / sizeof(fields[0]); ++i)
            if (!read_u32_le(f, &fields[i])) return false;
        hdr->game_type = fields[0];
        hdr->mission = fields[1];
        hdr->mission_seed = fields[2];
        hdr->base_id = fields[3];
        hdr->party_x = (int32_t)fields[4];
        hdr->party_y = (int32_t)fields[5];
        hdr->party_dir = fields[6];
        hdr->current_level = (int32_t)fields[7];
        hdr->num_levels = (int32_t)fields[8];
        hdr->generators_total = (int32_t)fields[9];
        hdr->generators_destroyed = (int32_t)fields[10];
        hdr->gold = (int32_t)fields[11];
        hdr->num_creatures = (int32_t)fields[12];
        hdr->num_puzzles = (int32_t)fields[13];
        hdr->tick = fields[14];
        hdr->selected_droid = (int32_t)fields[15];
        hdr->captive_gm_ax = hdr->mission;
        if (hdr->version >= SAVE_VERSION_GM_PARAMS) {
            if (hdr->version >= SAVE_VERSION_GM_AX &&
                (!read_u32_le(f, &hdr->captive_gm_ax) ||
                 hdr->captive_gm_ax > UINT16_MAX)) return false;
            if (!read_u32_le(f, &hdr->captive_gm_bx) ||
                !read_u32_le(f, &hdr->captive_gm_cx) ||
                !read_u32_le(f, &hdr->captive_gm_dx) ||
                hdr->captive_gm_bx > UINT16_MAX ||
                hdr->captive_gm_cx > UINT16_MAX ||
                hdr->captive_gm_dx > UINT16_MAX) return false;
        }
        return true;
    }
    /* Version 3/4 used the native SaveHeader layout.  Keep this compatibility
     * path for existing saves; new files never use it. */
    memset((uint8_t *)hdr + sizeof(uint32_t) * 2, 0,
           sizeof(*hdr) - sizeof(uint32_t) * 2);
    return fread((uint8_t *)hdr + sizeof(uint32_t) * 2, 1, 16u * 4u, f) ==
           16u * 4u;
}

static bool write_droid_v5(FILE *f, const Droid *d) {
    char legacy_name[16] = {0};
    snprintf(legacy_name, sizeof(legacy_name), "%s", d->name);
    return fwrite(legacy_name, 1, sizeof(legacy_name), f) == sizeof(legacy_name) &&
           write_i16_le(f, d->hp) && write_i16_le(f, d->hp_max) &&
           write_u16_le(f, (uint16_t)d->energy) && write_u16_le(f, (uint16_t)d->energy_max) &&
           fwrite(d->body_parts, 1, sizeof(d->body_parts), f) == sizeof(d->body_parts) &&
           fwrite(d->body_part_hp, 1, sizeof(d->body_part_hp), f) == sizeof(d->body_part_hp) &&
           fwrite(d->weapons, 1, sizeof(d->weapons), f) == sizeof(d->weapons) &&
           fwrite(d->items, 1, sizeof(d->items), f) == sizeof(d->items) &&
           fwrite(d->skill_levels, 1, sizeof(d->skill_levels), f) == sizeof(d->skill_levels) &&
           write_u32_le(f, d->xp) && write_u16_le(f, d->weapon_damage);
}

/* Legacy records store signed energy. CAPPO component records later
 * reinterpret these words as unsigned after their validity flag is read. */
static bool read_droid_energy_legacy(FILE *f, Droid *d) {
    int16_t energy, maximum;
    if (!read_i16_le(f, &energy) || !read_i16_le(f, &maximum)) return false;
    d->energy = energy;
    d->energy_max = maximum;
    return true;
}

static bool read_droid_v5(FILE *f, Droid *d) {
    char legacy_name[16];
    if (fread(legacy_name, 1, sizeof(legacy_name), f) != sizeof(legacy_name))
        return false;
    memcpy(d->name, legacy_name, sizeof(legacy_name));
    d->name[sizeof(d->name) - 1] = '\0';
    return read_i16_le(f, &d->hp) && read_i16_le(f, &d->hp_max) &&
           read_droid_energy_legacy(f, d) &&
           fread(d->body_parts, 1, sizeof(d->body_parts), f) == sizeof(d->body_parts) &&
           fread(d->body_part_hp, 1, sizeof(d->body_part_hp), f) == sizeof(d->body_part_hp) &&
           fread(d->weapons, 1, sizeof(d->weapons), f) == sizeof(d->weapons) &&
           fread(d->items, 1, sizeof(d->items), f) == sizeof(d->items) &&
           fread(d->skill_levels, 1, sizeof(d->skill_levels), f) == sizeof(d->skill_levels) &&
           read_u32_le(f, &d->xp) && read_u16_le(f, &d->weapon_damage);
}

static bool write_droid_v6(FILE *f, const Droid *d) {
    return fwrite(d->name, 1, sizeof(d->name), f) == sizeof(d->name) &&
           write_i16_le(f, d->hp) && write_i16_le(f, d->hp_max) &&
           write_u16_le(f, (uint16_t)d->energy) && write_u16_le(f, (uint16_t)d->energy_max) &&
           fwrite(d->body_parts, 1, sizeof(d->body_parts), f) == sizeof(d->body_parts) &&
           fwrite(d->body_part_hp, 1, sizeof(d->body_part_hp), f) == sizeof(d->body_part_hp) &&
           fwrite(d->weapons, 1, sizeof(d->weapons), f) == sizeof(d->weapons) &&
           fwrite(d->items, 1, sizeof(d->items), f) == sizeof(d->items) &&
           fwrite(d->skill_levels, 1, sizeof(d->skill_levels), f) == sizeof(d->skill_levels) &&
           write_u32_le(f, d->xp) && write_u16_le(f, d->weapon_damage);
}

static bool read_droid_v6(FILE *f, Droid *d) {
    return fread(d->name, 1, sizeof(d->name), f) == sizeof(d->name) &&
           read_i16_le(f, &d->hp) && read_i16_le(f, &d->hp_max) &&
           read_droid_energy_legacy(f, d) &&
           fread(d->body_parts, 1, sizeof(d->body_parts), f) == sizeof(d->body_parts) &&
           fread(d->body_part_hp, 1, sizeof(d->body_part_hp), f) == sizeof(d->body_part_hp) &&
           fread(d->weapons, 1, sizeof(d->weapons), f) == sizeof(d->weapons) &&
           fread(d->items, 1, sizeof(d->items), f) == sizeof(d->items) &&
           fread(d->skill_levels, 1, sizeof(d->skill_levels), f) == sizeof(d->skill_levels) &&
           read_u32_le(f, &d->xp) && read_u16_le(f, &d->weapon_damage);
}

static bool write_droid_v7(FILE *f, const Droid *d) {
    return write_droid_v6(f, d) &&
           fwrite(d->character_values, 1, sizeof(d->character_values), f) ==
               sizeof(d->character_values);
}

static bool read_droid_v7(FILE *f, Droid *d) {
    return read_droid_v6(f, d) &&
           fread(d->character_values, 1, sizeof(d->character_values), f) ==
               sizeof(d->character_values);
}

static bool write_droid_v8(FILE *f, const Droid *d) {
    uint8_t installed = d->chip_installed ? 1u : 0u;
    return write_droid_v7(f, d) && fwrite(&installed, 1, 1, f) == 1;
}

static bool read_droid_v8(FILE *f, Droid *d) {
    uint8_t installed;
    if (!read_droid_v7(f, d) || fread(&installed, 1, 1, f) != 1 || installed > 1u)
        return false;
    d->chip_installed = installed != 0u;
    return true;
}

static bool write_droid_v9(FILE *f, const Droid *d) {
    uint8_t valid = d->captive_components_valid ? 1u : 0u;
    return write_droid_v8(f, d) && fwrite(&valid, 1, 1, f) == 1 &&
           fwrite(d->captive_components, 1, sizeof(d->captive_components), f) ==
               sizeof(d->captive_components);
}

static bool read_droid_v9(FILE *f, Droid *d) {
    uint8_t valid;
    if (!read_droid_v8(f, d) || fread(&valid, 1, 1, f) != 1 || valid > 1u ||
        fread(d->captive_components, 1, sizeof(d->captive_components), f) !=
            sizeof(d->captive_components)) return false;
    d->captive_components_valid = valid != 0u;
    if (d->captive_components_valid) {
        d->energy = (uint16_t)d->energy;
        d->energy_max = (uint16_t)d->energy_max;
    }
    d->captive_energy_fraction = 0u;
    d->captive_disabled = false;
    d->captive_drop_resolved = false;
    d->captive_disable_energy = 0u;
    return true;
}

static bool write_droid_v10(FILE *f, const Droid *d) {
    return write_droid_v9(f, d) && fwrite(&d->captive_energy_fraction, 1, 1, f) == 1;
}

static bool read_droid_v10(FILE *f, Droid *d) {
    return read_droid_v9(f, d) && fread(&d->captive_energy_fraction, 1, 1, f) == 1;
}

static bool write_droid_v11(FILE *f, const Droid *d) {
    uint8_t disabled = d->captive_disabled ? 1u : 0u;
    return (!disabled || d->captive_components_valid) &&
           write_droid_v10(f, d) && fwrite(&disabled, 1, 1, f) == 1;
}

static bool read_droid_v11(FILE *f, Droid *d) {
    uint8_t disabled;
    if (!read_droid_v10(f, d) || fread(&disabled, 1, 1, f) != 1 ||
        disabled > 1u || (disabled && !d->captive_components_valid)) return false;
    d->captive_disabled = disabled != 0u;
    d->captive_drop_resolved = d->captive_disabled;
    return true;
}

static bool write_droid_v12(FILE *f, const Droid *d) {
    uint8_t resolved = d->captive_drop_resolved ? 1u : 0u;
    return (!resolved || d->captive_disabled) && write_droid_v11(f, d) &&
           fwrite(&resolved, 1, 1, f) == 1 && write_u32_le(f, d->captive_disable_energy);
}

static bool read_droid_v12(FILE *f, Droid *d, bool with_energy) {
    uint8_t resolved;
    if (!read_droid_v11(f, d) || fread(&resolved, 1, 1, f) != 1 ||
        resolved > 1u || (resolved && !d->captive_disabled) ||
        (with_energy && !read_u32_le(f, &d->captive_disable_energy)) ||
        d->captive_disable_energy > 0xffffffu) return false;
    /* Earlier saves prepared records at disable time without storing energy. */
    d->captive_drop_resolved = with_energy ? resolved != 0u : d->captive_disabled;
    return true;
}

static bool carried_bank_valid(const Droid *d) {
    if (droid_captive_carried_count(d) > CAPTIVE_CARRIED_SLOT_COUNT) return false;
    for (unsigned i = 0u; i < CAPTIVE_CARRIED_SLOT_COUNT; ++i)
        if (d->captive_carried_extra[i][1] > 113u) return false;
    return true;
}

static bool write_droid_bank(FILE *f, const Droid *d) {
    return carried_bank_valid(d) && write_droid_v12(f, d) &&
        fwrite(d->captive_carried_extra, 1, sizeof(d->captive_carried_extra), f) ==
            sizeof(d->captive_carried_extra);
}

static bool read_droid_bank(FILE *f, Droid *d) {
    return read_droid_v12(f, d, true) &&
        fread(d->captive_carried_extra, 1, sizeof(d->captive_carried_extra), f) ==
            sizeof(d->captive_carried_extra) && carried_bank_valid(d);
}

static bool write_floor_components(FILE *f, const GameState *gs) {
    unsigned count = gs->captive_floor_component_count;
    if (count > CAPTIVE_FLOOR_COMPONENT_CAPACITY ||
        fwrite(&gs->captive_floor_component_count, 1, 1, f) != 1) return false;
    for (unsigned i = 0; i < count; ++i) {
        const CaptiveFloorComponent *p = &gs->captive_floor_components[i];
        uint8_t mark = p->restore_mark ? 1u : 0u;
        if (p->x >= MAP_WIDTH || p->y >= MAP_HEIGHT ||
            !captive_floor_record_supported(p->raw) || fwrite(&p->x, 1, 1, f) != 1 ||
            fwrite(&p->y, 1, 1, f) != 1 || fwrite(p->raw, 1, 4, f) != 4 ||
            fwrite(&mark, 1, 1, f) != 1) return false;
    }
    return true;
}

static bool read_floor_components(FILE *f, GameState *gs, bool with_marks, bool carried) {
    uint8_t count;
    if (fread(&count, 1, 1, f) != 1 || count > CAPTIVE_FLOOR_COMPONENT_CAPACITY)
        return false;
    for (unsigned i = 0; i < count; ++i) {
        CaptiveFloorComponent *p = &gs->captive_floor_components[i];
        uint8_t mark = 1u; /* Version 26/27 only placed on initially unmarked floor. */
        if (fread(&p->x, 1, 1, f) != 1 || fread(&p->y, 1, 1, f) != 1 ||
            fread(p->raw, 1, 4, f) != 4 || p->x >= MAP_WIDTH ||
            p->y >= MAP_HEIGHT || !captive_floor_record_supported(p->raw) ||
            (!carried && p->raw[1] > 24u) ||
            (with_marks && (fread(&mark, 1, 1, f) != 1 || mark > 1u))) return false;
        p->restore_mark = mark != 0u;
    }
    gs->captive_floor_component_count = count;
    return true;
}

static bool write_creature_v5(FILE *f, const Creature *c) {
    return write_u32_le(f, (uint32_t)c->type) &&
           write_u16_le(f, c->hp) && write_u16_le(f, c->hp_max) &&
           write_i16_le(f, c->damage_min) && write_i16_le(f, c->damage_max) &&
           write_i16_le(f, c->defense) && fwrite(&c->speed, 1, 1, f) == 1 &&
           fwrite(&c->range, 1, 1, f) == 1 && write_i32_le(f, c->x) &&
           write_i32_le(f, c->y) && write_i32_le(f, c->level) &&
           fwrite(&c->cooldown, 1, 1, f) == 1 && fwrite(&c->active, 1, 1, f) == 1 &&
           fwrite(&c->alerted, 1, 1, f) == 1 && write_u16_le(f, c->respawn_timer);
}

static bool read_creature_v5(FILE *f, Creature *c) {
    uint32_t type;
    uint8_t active, alerted;
    if (!read_u32_le(f, &type) || !read_u16_le(f, &c->hp) ||
        !read_u16_le(f, &c->hp_max) || !read_i16_le(f, &c->damage_min) ||
        !read_i16_le(f, &c->damage_max) || !read_i16_le(f, &c->defense) ||
        fread(&c->speed, 1, 1, f) != 1 || fread(&c->range, 1, 1, f) != 1 ||
        !read_i32_le(f, &c->x) || !read_i32_le(f, &c->y) ||
        !read_i32_le(f, &c->level) || fread(&c->cooldown, 1, 1, f) != 1 ||
        fread(&active, 1, 1, f) != 1 || fread(&alerted, 1, 1, f) != 1 ||
        !read_u16_le(f, &c->respawn_timer) || active > 1 || alerted > 1)
        return false;
    c->captive_group_offset = 0u;
    c->captive_group_instance = 0u;
    c->type = (CreatureType)type;
    c->active = active != 0;
    c->alerted = alerted != 0;
    return true;
}

static bool validate_captive_save(const char *path, bool require_dungeon,
                                  CaptiveSaveSummary *summary) {
    if (!path) return false;
    /* Use the same validation as Continue, including the complete payload.
     * A valid header alone can belong to a truncated or damaged save. */
    GameState *state = calloc(1, sizeof(*state));
    if (!state) return false;
    CreatureList creatures = {0};
    PuzzleList puzzles = {0};
    bool valid = load_game(state, &creatures, &puzzles, path) &&
                 (!require_dungeon || state->num_levels > 0);
    if (valid && summary) {
        *summary = (CaptiveSaveSummary){
            .mission = state->mission, .level = state->current_level,
            .party_x = state->party_x, .party_y = state->party_y,
            .mode = state->mode, .has_dungeon = state->num_levels > 0
        };
    }
    free(state);
    return valid;
}

bool save_game_captive_summary(const char *path, CaptiveSaveSummary *summary) {
    return summary && validate_captive_save(path, false, summary);
}

bool save_game_is_captive(const char *path) {
    return validate_captive_save(path, false, NULL);
}

bool save_game_is_captive_dungeon(const char *path) {
    return validate_captive_save(path, true, NULL);
}

static bool write_puzzle_v5(FILE *f, const Puzzle *p) {
    return write_u32_le(f, (uint32_t)p->type) && write_i32_le(f, p->x) &&
           write_i32_le(f, p->y) && write_i32_le(f, p->level) &&
           write_i32_le(f, p->face) && fwrite(&p->state, 1, 1, f) == 1 &&
           fwrite(&p->solution, 1, 1, f) == 1 && write_i32_le(f, p->target_x) &&
           write_i32_le(f, p->target_y) && fwrite(&p->solved, 1, 1, f) == 1;
}

static bool read_puzzle_v5(FILE *f, Puzzle *p) {
    uint32_t type;
    uint8_t solved;
    bool ok = read_u32_le(f, &type) && (p->type = (PuzzleType)type, true) &&
           read_i32_le(f, &p->x) && read_i32_le(f, &p->y) &&
           read_i32_le(f, &p->level) && read_i32_le(f, &p->face) &&
           fread(&p->state, 1, 1, f) == 1 && fread(&p->solution, 1, 1, f) == 1 &&
           read_i32_le(f, &p->target_x) && read_i32_le(f, &p->target_y) &&
           fread(&solved, 1, 1, f) == 1 && solved <= 1;
    if (ok) p->solved = solved != 0;
    return ok;
}

static bool valid_puzzle_target(const Puzzle *p) {
    if (!p) return false;
    if ((p->target_x == -1) != (p->target_y == -1)) return false;
    return (p->target_x == -1 && p->target_y == -1) ||
           (p->target_x >= 0 && p->target_x < MAP_WIDTH &&
            p->target_y >= 0 && p->target_y < MAP_HEIGHT);
}

static OrnamentType puzzle_ornament(PuzzleType type) {
    switch (type) {
        case PUZZLE_BUTTON: return ORNAMENT_BUTTON;
        case PUZZLE_BARS: return ORNAMENT_SCREEN;
        case PUZZLE_LEVER:
        case PUZZLE_TRIPLE_LEVER:
        case PUZZLE_BUTTON_COMBO:
        case PUZZLE_WALL_ELECTRIC: return ORNAMENT_PANEL;
        case PUZZLE_HIDDEN_BUTTON: return ORNAMENT_VENT;
        case PUZZLE_POWER_SOCKET: return ORNAMENT_PIPE;
        default: return ORNAMENT_NONE;
    }
}

static void restore_puzzle_ornaments(GameState *gs, const PuzzleList *puzzles) {
    if (!gs || !puzzles || puzzles->num_puzzles < 0 ||
        puzzles->num_puzzles > MAX_PUZZLES) return;
    for (int i = 0; i < puzzles->num_puzzles; i++) {
        const Puzzle *p = &puzzles->puzzles[i];
        OrnamentType ornament = puzzle_ornament(p->type);
        if (ornament == ORNAMENT_NONE || p->level < 0 ||
            p->level >= gs->num_levels || p->level >= MAX_LEVELS ||
            p->x < 0 || p->x >= MAP_WIDTH || p->y < 0 || p->y >= MAP_HEIGHT ||
            p->face < DIR_NORTH || p->face > DIR_WEST) continue;
        gs->levels[p->level].cells[p->y][p->x].ornament[p->face] = ornament;
    }
}

static bool valid_runtime_position(const GameState *gs, int level,
                                   int x, int y) {
    if (!gs || level < 0 || level >= gs->num_levels || level >= MAX_LEVELS ||
        x < 0 || x >= MAP_WIDTH || y < 0 || y >= MAP_HEIGHT)
        return false;
    CellType type = gs->levels[level].cells[y][x].type;
    return type != CELL_WALL && type != CELL_DOOR &&
           type != CELL_DOOR_LOCKED && !captive_iris_is_locked(type);
}

static bool valid_gm_source_metadata(const MapCell *cell, bool carving);

static bool valid_consumed_link_cell(const GameState *gs, int level, int x, int y) {
    if (!gs->captive_runtime_active || !gs->captive_runtime.map_carved ||
        level != 0 || x < 0 || x >= MAP_WIDTH || y < 0 || y >= MAP_HEIGHT)
        return false;
    const MapCell *cell = &gs->levels[0].cells[y][x];
    if (cell->type != CELL_FLOOR || (cell->captive_code & 0x7fu) != 0u ||
        cell->gm_source_type == UINT16_MAX) return false;
    for (unsigned i = 0u; i < 16u; ++i) {
        const uint8_t *link = gs->captive_runtime.links + i * 6u;
        if (link[0] != 0xffu || link[1] > 0x7fu || link[2] != x || link[3] != y)
            continue;
        MapCell before = *cell;
        before.captive_code = link[1];
        if (valid_gm_source_metadata(&before, true)) return true;
    }
    return false;
}

/* A brush can change the cell beneath an already placed party or actor.
 * Preserve that position across saves even when the new code blocks entry. */
static bool valid_carved_position(const GameState *gs, int level, int x, int y) {
    if (!gs || gs->game_type != GAME_CAPTIVE || !gs->captive_runtime_active ||
        (!gs->captive_runtime.map_carved &&
         (gs->captive_runtime.return_clock.phase < 2u ||
          gs->captive_runtime.return_clock.phase > 3u)) || level != 0 ||
        x < 0 || x >= MAP_WIDTH || y < 0 || y >= MAP_HEIGHT) return false;
    const MapCell *cell = &gs->levels[level].cells[y][x];
    if (cell->gm_source_type == UINT16_MAX || !valid_gm_source_metadata(cell, true))
        return false;
    uint8_t original = captive_gm_translate_cell((uint8_t)cell->gm_source_type,
        (uint8_t)(cell->gm_source_type >> 8u), cell->gm_selector) & 0x7fu;
    return original != (cell->captive_code & 0x7fu) &&
        !captive_gm_output_cell_is_blocked(original);
}

static bool valid_party_position(const GameState *gs, int level, int x, int y) {
    if (valid_runtime_position(gs, level, x, y)) return true;
    if (valid_carved_position(gs, level, x, y)) return true;
    /* A consumed link can clear even a previously blocked destination. */
    if (gs->game_type == GAME_CAPTIVE && !gs->captive_runtime.party_marker_underlay &&
        valid_consumed_link_cell(gs, level, x, y)) return true;
    /* A panel can close while the party is on its still-open passage, or
     * the timer can close the passage beneath the party. */
    if (gs && gs->game_type == GAME_CAPTIVE && gs->captive_runtime_active &&
        level == 0 && gs->num_levels > 0 && x >= 0 && x < MAP_WIDTH &&
        y >= 0 && y < MAP_HEIGHT && x == gs->party_x && y == gs->party_y &&
        !gs->captive_runtime.party_marker_underlay) {
        const MapCell *cell = &gs->levels[0].cells[y][x];
        uint8_t code = cell->captive_code & 0x7fu;
        if ((cell->flags & 0x80u) && cell->captive_iris_index &&
            cell->captive_iris_index <= 24u && captive_iris_is_locked(cell->type) &&
            (code == 0x44u || code == 0x4cu || code == 0x54u || code == 0x5cu) &&
            (cell->gm_source_type & 0xffu) == 0x15u && cell->gm_selector == 1u &&
            valid_gm_source_metadata(cell, gs->captive_runtime.map_carved)) return true;
    }
    /* Phase three can enter these directional cells even when their display
     * type is WALL. A save taken after that step must retain the position. */
    if (gs && gs->game_type == GAME_CAPTIVE && gs->captive_runtime_active &&
        gs->captive_gm_cx == 0u && level == 0 && gs->num_levels > 0 &&
        x >= 0 && x < MAP_WIDTH && y >= 0 && y < MAP_HEIGHT &&
        !gs->captive_runtime.party_marker_underlay) {
        const MapCell *cell = &gs->levels[0].cells[y][x];
        uint8_t code = cell->captive_code & 0x7fu;
        uint8_t feature = code & 0x7eu;
        if (cell->type == CELL_WALL && cell->gm_source_type != UINT16_MAX &&
            valid_gm_source_metadata(cell, false) &&
            (feature == 0x1cu || feature == 0x3cu || code == 0x30u ||
             (code >= 0x38u && code <= 0x3au))) return true;
    }
    if (gs && gs->game_type == GAME_CAPTIVE && gs->captive_runtime_active &&
        gs->captive_gm_cx == 2u && level == 0 && x >= 0 && x < MAP_WIDTH &&
        y >= 0 && y < MAP_HEIGHT && gs->num_levels > 0) {
        const MapCell *cell = &gs->levels[0].cells[y][x];
        uint8_t code = cell->captive_code & 0x7fu;
        if (cell->gm_source_type != UINT16_MAX && cell->type == CELL_WALL &&
            !gs->captive_runtime.party_marker_underlay && code > 0x1bu &&
            !(code >= 0x40u && code <= 0x5fu)) return true;
    }
    if (!gs || gs->game_type != GAME_CAPTIVE || !gs->captive_step_records.valid ||
        level < 0 || level >= gs->num_levels || level >= MAX_LEVELS ||
        x < 0 || x >= MAP_WIDTH || y < 0 || y >= MAP_HEIGHT) return false;
    const MapCell *cell = &gs->levels[level].cells[y][x];
    uint8_t code = cell->captive_code;
    /* A GM marker may have moved since generation. The party's own live
     * marker is represented separately by party_marker_underlay. */
    if (gs->captive_runtime_active)
        code = (uint8_t)((code & 0x7Fu) |
            (gs->captive_runtime.party_marker_underlay ? 0x80u : 0u));
    if (cell->type != CELL_WALL || (code & 0x80u) ||
        (code != 0x1Bu && (code < 0x50u || code > 0x5Fu))) return false;
    const CaptiveStepRecord *records = code == 0x1Bu
        ? gs->captive_step_records.code_1b : gs->captive_step_records.code_50;
    return !captive_step_record_blocks(code, (uint16_t)((y << 8) | x), records);
}

static bool valid_creature_position(const GameState *gs, int level, int x, int y) {
    if (valid_runtime_position(gs, level, x, y)) return true;
    if (valid_carved_position(gs, level, x, y)) return true;
    return gs && level >= 0 && level < gs->num_levels && level < MAX_LEVELS &&
           x >= 0 && x < MAP_WIDTH && y >= 0 && y < MAP_HEIGHT &&
           captive_gm_is_wall_spawn_cell(&gs->levels[level].cells[y][x]);
}

/* A scheduled actor can remain on a blocked surface or a closing iris.
 * Require its live group binding and translated cell to agree. */
static bool valid_actor_position(const GameState *gs, const Creature *actor) {
    if (!gs || !actor) return false;
    if (valid_creature_position(gs, actor->level, actor->x, actor->y)) return true;
    if (!gs->captive_runtime_active || !actor->active || !actor->captive_group_offset ||
        actor->level != 0 || actor->x < 0 || actor->x >= MAP_WIDTH ||
        actor->y < 0 || actor->y >= MAP_HEIGHT) return false;
    const MapCell *cell = &gs->levels[0].cells[actor->y][actor->x];
    CaptiveGmSpawnGroup group;
    uint8_t species;
    uint8_t code = cell->captive_code & 0x7fu;
    bool closed_iris = captive_iris_is_locked(cell->type) &&
        cell->captive_iris_index && cell->captive_iris_index <= 24u &&
        (cell->gm_source_type & 0xffu) == 0x15u && cell->gm_selector == 1u &&
        (code == 0x44u || code == 0x4cu || code == 0x54u || code == 0x5cu);
    if ((cell->type != CELL_WALL && !closed_iris) ||
        cell->gm_source_type == UINT16_MAX ||
        !valid_gm_source_metadata(cell, closed_iris && gs->captive_runtime.map_carved) ||
        !captive_dungeon_schedule_group_at(&gs->captive_runtime.schedule,
            actor->captive_group_offset, &group, &species) ||
        !captive_dungeon_schedule_instance_species(&gs->captive_runtime.schedule,
            actor->captive_group_offset, actor->captive_group_instance, &species) ||
        species != (unsigned)actor->type) return false;
    return actor->x == (group.packed_position & 255u) &&
           actor->y == (group.packed_position >> 8u);
}

static bool valid_creature_runtime_state(const Creature *c) {
    return c && c->speed >= 0 && c->speed <= 60 && c->range >= 0 &&
           c->range <= 7 && c->cooldown >= 0 && c->cooldown <= 60 &&
           c->respawn_timer >= 0 && c->respawn_timer <= 600 &&
           ((!c->active && c->hp == 0) ||
            (c->active && (c->hp > 0 || (c->hp == 0 && c->captive_group_offset))));
}

static bool valid_scheduled_actor_binding(const GameState *gs, const Creature *actor) {
    CaptiveGmSpawnGroup group;
    uint8_t species;
    return gs->captive_runtime_active && actor->active && actor->level == 0 &&
        actor->captive_group_offset &&
        captive_dungeon_schedule_group_at(&gs->captive_runtime.schedule,
            actor->captive_group_offset, &group, &species) &&
        group.packed_position == (uint16_t)((actor->y << 8) | actor->x) &&
        captive_dungeon_schedule_instance_species(&gs->captive_runtime.schedule,
            actor->captive_group_offset, actor->captive_group_instance, &species) &&
        species == (unsigned)actor->type;
}

static bool valid_creature_placement(const CreatureList *creatures, int index,
                                     const GameState *gs) {
    if (!creatures || !gs || index < 0 || index >= creatures->num_creatures)
        return false;
    const Creature *current = &creatures->creatures[index];
    if (!current->active) return true;
    bool native_groups = gs->captive_runtime_active == 1u;
    if (current->level == gs->current_level && current->x == gs->party_x &&
        current->y == gs->party_y) {
        /* Native steps may enter a cell containing an unmarked scheduled
         * actor. The party's own marker must have replaced an unmarked cell. */
        uint8_t species;
        if (!native_groups || gs->captive_runtime.party_marker_underlay ||
            !current->captive_group_offset ||
            !captive_dungeon_schedule_instance_species(&gs->captive_runtime.schedule,
                current->captive_group_offset, current->captive_group_instance, &species) ||
            species != (unsigned)current->type) return false;
    }
    for (int other_index = 0; other_index < index; other_index++) {
        const Creature *other = &creatures->creatures[other_index];
        if (other->active && other->level == current->level &&
            other->x == current->x && other->y == current->y &&
            !(native_groups && valid_scheduled_actor_binding(gs, current) &&
              valid_scheduled_actor_binding(gs, other) &&
              (current->captive_group_offset != other->captive_group_offset ||
               current->captive_group_instance != other->captive_group_instance)))
            return false;
    }
    return true;
}

static bool valid_item_id(const ItemDatabase *db, uint8_t item_id) {
    return item_id == 0 || (db && item_db_get(db, item_id) != NULL);
}

static bool valid_body_part_id(const ItemDatabase *db, size_t slot,
                               uint8_t item_id) {
    if (item_id == 0) return true;
    const Item *item = db ? item_db_get(db, item_id) : NULL;
    return item && slot < 6 &&
           item->category == (ItemCategory)(ITEM_ARMOR_HEAD + slot);
}

static bool valid_weapon_id(const ItemDatabase *db, uint8_t item_id) {
    if (item_id == 0) return true;
    const Item *item = db ? item_db_get(db, item_id) : NULL;
    return item && item->category >= ITEM_WEAPON_MELEE &&
           item->category <= ITEM_WEAPON_SPRAY;
}

static bool valid_droid_items(const ItemDatabase *db, const Droid *d) {
    if (!db || !d) return false;
    for (size_t i = 0; i < sizeof(d->body_parts); ++i)
        if (!valid_body_part_id(db, i, d->body_parts[i])) return false;
    for (size_t i = 0; i < sizeof(d->weapons); ++i)
        if (!valid_weapon_id(db, d->weapons[i])) return false;
    for (size_t i = 0; i < sizeof(d->items); ++i)
        if (!valid_item_id(db, d->items[i])) return false;
    return true;
}

static void recalc_weapon_damage(const ItemDatabase *db, Droid *d) {
    if (!db || !d) return;
    uint16_t best = 0;
    int best_damage = 0;
    for (size_t i = 0; i < sizeof(d->weapons); ++i) {
        const Item *item = item_db_get(db, d->weapons[i]);
        if (!item || item->damage_min < 0 || item->damage_min > UINT8_MAX ||
            item->damage_max < 0 || item->damage_max > UINT8_MAX)
            continue;
        uint8_t lo = (uint8_t)item->damage_min;
        uint8_t hi = (uint8_t)item->damage_max;
        uint16_t encoded = (uint16_t)lo | ((uint16_t)hi << 8);
        int damage = (int)lo * (int)hi;
        if (damage > best_damage || (damage == best_damage && encoded > best)) {
            best_damage = damage;
            best = encoded;
        }
    }
    d->weapon_damage = best;
}

static bool valid_gm_source_metadata(const MapCell *cell, bool carving) {
    if (!cell) return false;
    if (cell->gm_source_type == UINT16_MAX)
        return cell->gm_selector == UINT16_MAX;
    uint8_t original = captive_gm_translate_cell((uint8_t)cell->gm_source_type,
        (uint8_t)(cell->gm_source_type >> 8), cell->gm_selector);
    /* CAPPO mutates bit 7 during play. The low seven bits retain the GM
     * translation and are the part authenticated by this provenance. */
    uint8_t baseline = original & 0x7Fu;
    uint8_t current = cell->captive_code & 0x7Fu;
    /* CAPPO 9853 opens this passage by subtracting two. Preserve the
     * authenticated GM inputs while accepting that one live map mutation. */
    return baseline == current ||
        /* 7237/74A5 can toggle the drawing marker on these cells. */
        (carving && captive_combat_drop_marks_tile(baseline) &&
         current == (baseline ^ 1u) &&
         cell->type == (captive_is_door_code(current) ? CELL_DOOR :
             captive_gm_output_cell_is_blocked(current) ? CELL_WALL : CELL_FLOOR)) ||
        (carving && current != baseline &&
         current == captive_landing_redraw_cell(baseline) &&
         cell->type == (captive_gm_output_cell_is_blocked(current) ? CELL_WALL : CELL_FLOOR)) ||
        /* 6E37 marks a 20h/21h passage before 9853 opens it. */
        (carving && (baseline & 0x7eu) == 0x20u && current == (baseline | 2u) &&
         cell->type == (captive_gm_output_cell_is_blocked(current) ? CELL_WALL : CELL_FLOOR)) ||
        /* 6E51 sets bit 2 and 6E88 clears it on a passage cell. */
        (carving && (((baseline & 0x7eu) == 0x20u && current == (baseline | 4u)) ||
                     ((baseline & 0x7eu) == 0x24u && current == (baseline & 0x7bu))) &&
         cell->type == (captive_gm_output_cell_is_blocked(current) ? CELL_WALL : CELL_FLOOR)) ||
        ((uint8_t)cell->gm_source_type == 0x22u &&
         baseline >= 0x10u && baseline <= 0x13u &&
         current == (baseline | 4u) && cell->type == CELL_FLOOR) ||
        ((baseline & 0x7Eu) == 0x22u && current == baseline - 2u &&
         cell->type == CELL_FLOOR) ||
        (carving && (baseline == 0x44u || baseline == 0x4cu) &&
         current == (baseline | 0x10u) && cell->captive_iris_index &&
         (captive_iris_is_open(cell->type) || captive_iris_is_locked(cell->type))) ||
        (carving && (current == 0x26u ||
         ((baseline & 0x7Eu) == 0x28u && current == baseline - 2u) ||
         (baseline == 0x1Bu && current == 0x20u) ||
         (baseline > 0x17u && (baseline & 0x10u) && current == (baseline & 0x6Fu)) ||
         ((baseline == 0x48u || baseline == 0x4Bu || baseline == 0x40u ||
           baseline == 0x43u || baseline == 0x47u || baseline == 0x4Fu) &&
          current == (baseline | 0x10u))));
}

/* A consumed link clears its destination. Its retired record retains the
 * destination coordinates and the previous low-seven-bit cell value. */
static bool valid_gm_cell_for_save(const GameState *gs, int level, int x, int y) {
    const MapCell *cell = &gs->levels[level].cells[y][x];
    bool carving = gs->captive_runtime_active &&
        (gs->captive_runtime.map_carved ||
         (gs->captive_runtime.return_clock.phase >= 2u &&
          gs->captive_runtime.return_clock.phase <= 4u));
    if (valid_gm_source_metadata(cell, carving)) return true;
    if (!gs->captive_runtime_active || !gs->captive_runtime.map_carved || level != 0 ||
        cell->gm_source_type == UINT16_MAX || cell->type != CELL_FLOOR)
        return false;
    if ((cell->captive_code & 0x7fu) == 0x20u) {
        /* Consumed door links retain their destination in the native
         * snapshot even though CAPPO clears all four record bytes. */
        for (unsigned i = 0u; i < 32u; ++i) {
            const uint8_t *link = gs->captive_runtime.door_links + i * 4u;
            if (link[0] == 0xffu && link[1] == 0xffu && link[2] == x && link[3] == y)
                return true;
        }
        return false;
    }
    return valid_consumed_link_cell(gs, level, x, y);
}

static bool save_game_internal(const GameState *gs, const CreatureList *creatures,
    const PuzzleList *puzzles, const char *path, const uint32_t *framebuffer,
    int width, int height) {
    /* A rejected state has no filesystem error. Callers may inspect errno
     * after failure to explain a write error to the player. */
    errno = 0;
    bool navigation = gs && gs->num_levels == 0 && gs->mode == STATE_HOLAMAP &&
                      gs->current_level == 0 && creatures && puzzles &&
                      creatures->num_creatures == 0 && puzzles->num_puzzles == 0;
    if (!gs || !creatures || !puzzles || !path || gs->game_type != GAME_CAPTIVE ||
        (gs->captive_saved_reveal.active && gs->num_levels != 0 &&
         !gs->captive_runtime_active) ||
        gs->mission <= 0 || gs->base_id < 0 ||
        (!navigation && (gs->num_levels < 1 || gs->current_level < 0 ||
                         gs->current_level >= gs->num_levels)) ||
        gs->num_levels > MAX_LEVELS ||
        gs->party_x < 0 || gs->party_x >= MAP_WIDTH ||
        gs->party_y < 0 || gs->party_y >= MAP_HEIGHT ||
        gs->party_dir < DIR_NORTH || gs->party_dir > DIR_WEST ||
        gs->selected_droid < 0 || gs->selected_droid >= 4 ||
        gs->generators_total < 0 ||
        gs->generators_destroyed < 0 ||
        gs->generators_destroyed > gs->generators_total || gs->gold < 0) return false;
    if (!navigation && !valid_party_position(gs, gs->current_level, gs->party_x,
                                             gs->party_y)) return false;
    if (creatures->num_creatures < 0 || creatures->num_creatures > MAX_CREATURES ||
        puzzles->num_puzzles < 0 || puzzles->num_puzzles > MAX_PUZZLES) return false;
    for (int i = 0; i < creatures->num_creatures; i++) {
        const Creature *c = &creatures->creatures[i];
        if (c->type < CREATURE_NONE || c->type >= CREATURE_COUNT ||
            c->x < 0 || c->x >= MAP_WIDTH || c->y < 0 || c->y >= MAP_HEIGHT ||
            c->level < 0 || c->level >= gs->num_levels ||
            c->hp > c->hp_max || c->damage_min < 0 ||
            c->damage_max < c->damage_min || c->defense < 0 ||
            !valid_actor_position(gs, c) ||
            !valid_creature_runtime_state(c) ||
            !valid_creature_placement(creatures, i, gs))
            return false;
    }
    for (int i = 0; i < puzzles->num_puzzles; i++) {
        const Puzzle *p = &puzzles->puzzles[i];
        if (p->type < PUZZLE_NONE || p->type > PUZZLE_WALL_ELECTRIC ||
            p->x < 0 || p->x >= MAP_WIDTH || p->y < 0 || p->y >= MAP_HEIGHT ||
            p->level < 0 || p->level >= gs->num_levels ||
            p->face < 0 || p->face > DIR_WEST ||
            !valid_puzzle_target(p))
            return false;
    }
    ItemDatabase item_db;
    item_db_init(&item_db);
    for (int i = 0; i < 4; i++) {
        const Droid *d = &gs->droids[i];
        if (d->hp < 0 || d->hp_max < 0 || d->hp > d->hp_max ||
            d->energy < 0 || d->energy_max < 0 || d->energy > d->energy_max ||
            d->energy_max > (d->captive_components_valid ? UINT16_MAX : INT16_MAX) ||
            !valid_droid_items(&item_db, d) ||
            !valid_droid_runtime_state(&item_db, d))
            return false;
    }
    for (int level = 0; level < gs->num_levels; level++) {
        for (int y = 0; y < MAP_HEIGHT; y++) {
            for (int x = 0; x < MAP_WIDTH; x++) {
                CellType type = gs->levels[level].cells[y][x].type;
                if (type < CELL_WALL || type > CELL_IRIS_INVALID_14) return false;
                uint8_t iris_index = gs->levels[level].cells[y][x].captive_iris_index;
                if (iris_index > 24u || (iris_index &&
                    !captive_iris_is_locked(type) && !captive_iris_is_open(type)))
                    return false;
                if (!valid_item_id(&item_db, gs->levels[level].cells[y][x].item_id))
                    return false;
                if (!valid_gm_cell_for_save(gs, level, x, y))
                    return false;
            }
        }
    }
    size_t path_length = strlen(path);
    const size_t suffix_capacity = (sizeof(unsigned) + sizeof(unsigned long)) * CHAR_BIT +
                                   sizeof(".tmp..");
    if (path_length > SIZE_MAX - suffix_capacity) return false;
    char *temporary_path = malloc(path_length + suffix_capacity);
    if (!temporary_path) return false;

    /* Only the writer that created a temporary file may replace or remove it.
     * A stale file or another process must never be truncated. */
    FILE *f = NULL;
    for (unsigned attempt = 0; attempt < 128u; ++attempt) {
        snprintf(temporary_path, path_length + suffix_capacity, "%s.tmp.%u", path, attempt);
        f = fopen(temporary_path, "w+bx");
        if (f || errno != EEXIST) break;
    }
    if (!f && errno == EEXIST) {
        for (unsigned attempt = 0; attempt < 128u; ++attempt) {
            snprintf(temporary_path, path_length + suffix_capacity, "%s.tmp.%lu.%u",
                     path, save_process_id(), attempt);
            f = fopen(temporary_path, "w+bx");
            if (f || errno != EEXIST) break;
        }
    }
    if (!f) {
        free(temporary_path);
        return false;
    }
    errno = 0; /* Ignore any earlier temporary-name collisions. */

    SaveHeader hdr = {
        .magic = SAVE_MAGIC,
        .version = creatures->num_creatures > (int)SAVE_LEGACY_ACTORS
            ? SAVE_VERSION_EXTENDED_ACTORS : SAVE_VERSION,
        .game_type = gs->game_type,
        .mission = gs->mission,
        .mission_seed = gs->mission_seed,
        .base_id = gs->base_id,
        .party_x = gs->party_x,
        .party_y = gs->party_y,
        .party_dir = gs->party_dir,
        .current_level = gs->current_level,
        .num_levels = gs->num_levels,
        .generators_total = gs->generators_total,
        .generators_destroyed = gs->generators_destroyed,
        .gold = gs->gold,
        .num_creatures = creatures->num_creatures,
        .num_puzzles = puzzles->num_puzzles,
        .tick = gs->tick,
        .selected_droid = gs->selected_droid,
        .captive_gm_ax = gs->captive_gm_ax,
        .captive_gm_bx = gs->captive_gm_bx,
        .captive_gm_cx = gs->captive_gm_cx,
        .captive_gm_dx = gs->captive_gm_dx,
    };

    for (unsigned i = 0; i < 4u; ++i) {
        if (gs->droids[i].captive_components_valid) {
            hdr.version = extended_save_layout(hdr.version)
                ? SAVE_VERSION_DROP_MARKS_EXTENDED : SAVE_VERSION_DROP_MARKS;
            break;
        }
    }

    for (unsigned i = 0; i < gs->captive_floor_component_count &&
                         i < CAPTIVE_FLOOR_COMPONENT_CAPACITY; ++i) {
        if (gs->captive_floor_components[i].raw[1] > 24u) {
            hdr.version = extended_save_layout(hdr.version)
                ? SAVE_VERSION_CARRIED_FLOOR_EXTENDED : SAVE_VERSION_CARRIED_FLOOR;
            break;
        }
    }

    for (unsigned d = 0u; d < 4u; ++d)
        for (unsigned i = 0u; i < CAPTIVE_CARRIED_SLOT_COUNT; ++i)
            if (gs->droids[d].captive_carried_extra[i][1])
                hdr.version = extended_save_layout(hdr.version)
                    ? SAVE_VERSION_CARRIED_BANK_EXTENDED : SAVE_VERSION_CARRIED_BANK;

    bool ok = write_header_current(f, &hdr);
    for (size_t i = 0; ok && i < sizeof(gs->droids) / sizeof(gs->droids[0]); ++i)
        ok = hdr.version >= SAVE_VERSION_CARRIED_BANK
            ? write_droid_bank(f, &gs->droids[i]) : hdr.version >= SAVE_VERSION_DROP_MARKS
            ? write_droid_v12(f, &gs->droids[i]) : write_droid_v8(f, &gs->droids[i]);
    if (ok && hdr.version >= SAVE_VERSION_DROP_MARKS)
        ok = write_floor_components(f, gs);

    // Save dungeon state (doors opened, generators destroyed, etc.)
    for (int i = 0; ok && i < gs->num_levels; i++) {
        for (int y = 0; ok && y < MAP_HEIGHT; y++) {
            for (int x = 0; ok && x < MAP_WIDTH; x++) {
                uint8_t cell_state[4] = {
                    (uint8_t)(gs->levels[i].cells[y][x].type |
                        ((gs->game_type == GAME_CAPTIVE &&
                          (gs->levels[i].cells[y][x].flags & MAP_CELL_FLAG_VISITED))
                            ? 0x80u : 0u)),
                    gs->levels[i].cells[y][x].item_id,
                    gs->levels[i].cells[y][x].captive_code,
                    gs->levels[i].cells[y][x].captive_aux
                };
                /* Some stdio implementations can report a full buffered
                 * write while also setting the stream error indicator. */
                if (fwrite(cell_state, 1, sizeof(cell_state), f) != sizeof(cell_state) ||
                    ferror(f))
                    ok = false;
                if (ok)
                    ok = write_u16_le(f,
                        gs->levels[i].cells[y][x].gm_source_type) &&
                        write_u16_le(f,
                        gs->levels[i].cells[y][x].gm_selector) &&
                        fwrite(&gs->levels[i].cells[y][x].captive_iris_index, 1, 1, f) == 1;
            }
        }
    }

    for (int i = 0; ok && i < creatures->num_creatures; ++i)
        ok = write_creature_v5(f, &creatures->creatures[i]);
    for (int i = 0; ok && i < puzzles->num_puzzles; ++i)
        ok = write_puzzle_v5(f, &puzzles->puzzles[i]);
    if (ok) ok = write_save_state_extension(f, gs, creatures);
    if (ok) ok = write_dungeon_runtime(f, gs, creatures);
    if (ok && extended_save_layout(hdr.version)) ok = write_extra_actors(f, gs, creatures);
    if (ok) {
        long length = ftell(f);
        uint32_t crc;
        ok = length >= 0 && fflush(f) == 0 && save_payload_crc(f, length, &crc) &&
             fseek(f, length, SEEK_SET) == 0 && write_u32_le(f, SAVE_INTEGRITY_MAGIC) &&
             write_u32_le(f, crc);
    }
    if (ok && framebuffer)
        ok = save_thumbnail_write_stream(f, framebuffer, width, height);

    if (ok) ok = save_file_sync(f);
    int error = ok ? 0 : errno;
    if (fclose(f) != 0) {
        if (!error) error = errno;
        ok = false;
    }
    if (!ok) {
        remove(temporary_path);
        free(temporary_path);
        errno = error;
        return false;
    }
    ok = save_replace_file(temporary_path, path);
    error = ok ? 0 : errno;
    if (!ok) remove(temporary_path);
    free(temporary_path);
    errno = error;
    return ok;
}

bool save_game(const GameState *gs, const CreatureList *creatures,
               const PuzzleList *puzzles, const char *path) {
    return save_game_internal(gs, creatures, puzzles, path, NULL, 0, 0);
}

bool save_game_with_thumbnail(const GameState *gs, const CreatureList *creatures,
                              const PuzzleList *puzzles, const char *path,
                              const uint32_t *framebuffer, int width, int height) {
    if (!framebuffer || width <= 0 || height <= 0) return false;
    return save_game_internal(gs, creatures, puzzles, path, framebuffer, width, height);
}

bool load_game(GameState *gs, CreatureList *creatures, PuzzleList *puzzles,
               const char *path) {
    if (!gs || !creatures || !puzzles || !path) return false;
    /* Display/runtime options are not part of the save format.  Preserve the
     * active configuration while replacing the gameplay state below; this
     * keeps F10 settings and the selected data root intact after loading. */
    OpenCaptiveConfig active_config = gs->config;
    FILE *f = fopen(path, "rb");
    if (!f) return false;

    SaveHeader hdr;
    if (!read_header(f, &hdr)) { fclose(f); return false; }
    if (hdr.magic != SAVE_MAGIC ||
        (!current_save_layout(hdr.version) &&
         hdr.version != SAVE_VERSION_IRIS_INDEX &&
         hdr.version != SAVE_VERSION_IRIS_MASK &&
         hdr.version != SAVE_VERSION_NAVIGATION &&
         hdr.version != SAVE_VERSION_PREVIOUS_NAV &&
         hdr.version != SAVE_VERSION_COOLDOWN &&
         hdr.version != SAVE_VERSION_PREVIOUS_CHARACTER &&
         hdr.version != SAVE_VERSION_PREVIOUS_IRIS &&
         hdr.version != SAVE_VERSION_PREVIOUS_NAME_16 && hdr.version != 8u &&
         hdr.version != SAVE_VERSION_CELLS_RAW &&
         hdr.version != SAVE_VERSION_GM_PARAMS &&
         hdr.version != SAVE_VERSION_PREVIOUS &&
         hdr.version != SAVE_VERSION_RAW &&
         hdr.version != SAVE_VERSION_LEGACY) ||
        hdr.game_type != GAME_CAPTIVE || hdr.mission == 0 ||
        hdr.mission > INT_MAX || hdr.base_id > INT_MAX ||
        hdr.party_x < 0 || hdr.party_x >= MAP_WIDTH ||
        hdr.party_y < 0 || hdr.party_y >= MAP_HEIGHT ||
        hdr.party_dir > DIR_WEST || hdr.current_level < 0 ||
        hdr.current_level >= MAX_LEVELS ||
        (hdr.num_levels == 0
            ? (hdr.version < SAVE_VERSION_NAVIGATION || hdr.current_level != 0 ||
               hdr.num_creatures != 0 || hdr.num_puzzles != 0)
            : (hdr.num_levels < 0 || hdr.current_level >= hdr.num_levels)) ||
        hdr.num_levels > MAX_LEVELS || hdr.generators_total < 0 ||
        hdr.generators_destroyed < 0 ||
        hdr.generators_destroyed > hdr.generators_total ||
        hdr.gold < 0 ||
        hdr.num_creatures < 0 || hdr.num_creatures > MAX_CREATURES ||
        (extended_save_layout(hdr.version) ? hdr.num_creatures <= (int)SAVE_LEGACY_ACTORS :
            hdr.num_creatures > (int)SAVE_LEGACY_ACTORS) ||
        hdr.num_puzzles < 0 || hdr.num_puzzles > MAX_PUZZLES ||
        hdr.selected_droid < 0 || hdr.selected_droid >= 4) {
        fclose(f);
        return false;
    }
    if ((current_save_layout(hdr.version)) &&
        !verify_save_payload_crc(f)) {
        fclose(f);
        return false;
    }

    // Build a replacement state first.  A truncated or invalid save must not
    // damage the game currently in memory.
    GameState *restored = calloc(1, sizeof(*restored));
    if (!restored) {
        fclose(f);
        return false;
    }
    CreatureList restored_creatures = {0};
    PuzzleList restored_puzzles = {0};
    ItemDatabase item_db;
    item_db_init(&item_db);
#define LOAD_FAIL() do { fclose(f); free(restored); return false; } while (0)
    game_state_init(restored, GAME_CAPTIVE, (int)hdr.mission);
    /* Saves before the party-order extension used the identity mapping.
     * The current extension replaces this fallback when present. */
    for (unsigned i = 0u; i < 4u; ++i) restored->captive_party_order[i] = (uint8_t)i;
    restored->base_id = (int)hdr.base_id;
    /* A one-level Captive save is the native GM.EXE-backed mission path.
     * Rebuild with the same generator before restoring mutable cell state;
     * the ordinary campaign constructor creates an exterior plus base floors
     * and cannot load this save shape. */
    if (hdr.num_levels == 0) {
        restored->mission_seed = hdr.mission_seed;
        /* CAPPO retains the last surface route word in navigation. */
        restored->captive_gm_bx = (uint16_t)hdr.captive_gm_bx;
    } else if (hdr.num_levels == 1 && hdr.current_level == 0) {
        if (!game_state_new_captive_mission_with_gm_params(
                restored, (int)hdr.mission, (uint16_t)hdr.captive_gm_ax,
                (uint16_t)hdr.captive_gm_bx, (uint16_t)hdr.captive_gm_cx,
                (uint16_t)hdr.captive_gm_dx))
            LOAD_FAIL();
        restored->mission_seed = hdr.mission_seed;
    } else if (!game_state_new_mission_seeded(restored, (int)hdr.mission,
                                              hdr.mission_seed)) {
        LOAD_FAIL();
    }
    /* The save stores the authoritative seed for the regular deterministic
     * campaign.  Native GM levels are keyed by mission instead. */
    if (restored->mission_seed != hdr.mission_seed ||
        restored->num_levels != hdr.num_levels ||
        (hdr.num_levels != 0 && hdr.current_level >= restored->num_levels))
        LOAD_FAIL();

    restored->party_x = hdr.party_x;
    restored->party_y = hdr.party_y;
    restored->party_dir = (Direction)hdr.party_dir;
    restored->current_level = hdr.current_level;
    restored->generators_total = hdr.generators_total;
    restored->generators_destroyed = hdr.generators_destroyed;
    restored->gold = hdr.gold;
    restored->tick = hdr.tick;
    restored->selected_droid = hdr.selected_droid;

    if (hdr.version >= SAVE_VERSION_PREVIOUS) {
        for (size_t i = 0; i < sizeof(restored->droids) / sizeof(restored->droids[0]); ++i) {
            bool read_ok = hdr.version >= SAVE_VERSION_CARRIED_BANK
                ? read_droid_bank(f, &restored->droids[i]) : hdr.version >= SAVE_VERSION_FLOOR_COMPONENTS
                ? read_droid_v12(f, &restored->droids[i], hdr.version >= SAVE_VERSION_DROP_MARKS)
                : hdr.version >= SAVE_VERSION_DISABLED_DROIDS
                ? read_droid_v11(f, &restored->droids[i])
                : hdr.version >= SAVE_VERSION_ENERGY_FRACTION
                ? read_droid_v10(f, &restored->droids[i])
                : hdr.version >= SAVE_VERSION_COMPONENTS
                ? read_droid_v9(f, &restored->droids[i])
                : hdr.version >= SAVE_VERSION_COOLDOWN
                ? read_droid_v8(f, &restored->droids[i])
                : hdr.version >= SAVE_VERSION_DROID_CHARACTER
                ? read_droid_v7(f, &restored->droids[i])
                : (hdr.version >= SAVE_VERSION_DROID_NAME_20
                    ? read_droid_v6(f, &restored->droids[i])
                    : read_droid_v5(f, &restored->droids[i]));
            if (!read_ok) LOAD_FAIL();
        }
        if (hdr.version >= SAVE_VERSION_FLOOR_COMPONENTS &&
            !read_floor_components(f, restored, hdr.version >= SAVE_VERSION_DROP_MARKS,
                                   hdr.version >= SAVE_VERSION_CARRIED_FLOOR)) LOAD_FAIL();
    } else {
        LegacyDroidV4 legacy_droids[4];
        if (fread(legacy_droids, sizeof(legacy_droids), 1, f) != 1)
            LOAD_FAIL();
        for (size_t i = 0; i < 4; ++i) {
            Droid *d = &restored->droids[i];
            const LegacyDroidV4 *legacy = &legacy_droids[i];
            memcpy(d->name, legacy->name, sizeof(legacy->name));
            d->name[sizeof(legacy->name)] = '\0';
            d->hp = legacy->hp;
            d->hp_max = legacy->hp_max;
            d->energy = legacy->energy;
            d->energy_max = legacy->energy_max;
            memcpy(d->body_parts, legacy->body_parts, sizeof(d->body_parts));
            memcpy(d->body_part_hp, legacy->body_part_hp,
                   sizeof(d->body_part_hp));
            memcpy(d->weapons, legacy->weapons, sizeof(d->weapons));
            d->shield = legacy->shield;
            d->shield_hp = legacy->shield_hp;
            d->status = legacy->status;
            d->poison_timer = legacy->poison_timer;
            d->stun_timer = legacy->stun_timer;
            memcpy(d->items, legacy->items, sizeof(d->items));
            memcpy(d->skill_levels, legacy->skill_levels,
                   sizeof(d->skill_levels));
            d->xp = legacy->xp;
            d->weapon_damage = legacy->weapon_damage;
        }
    }
    for (size_t i = 0; i < sizeof(restored->droids) / sizeof(restored->droids[0]); ++i) {
        restored->droids[i].name[sizeof(restored->droids[i].name) - 1] = '\0';
        const Droid *droid = &restored->droids[i];
        if (droid->hp < 0 || droid->hp > droid->hp_max ||
            droid->hp_max < 0 || droid->energy < 0 ||
            droid->energy > droid->energy_max || droid->energy_max < 0 ||
            !valid_droid_items(&item_db, droid))
            LOAD_FAIL();
        if (!valid_droid_runtime_state(&item_db, droid)) LOAD_FAIL();
        /* weapon_damage is a derived combat cache, not authoritative save
         * state. Recompute it from validated weapon slots so a modified or
         * stale save cannot grant arbitrary damage after loading. */
        recalc_weapon_damage(&item_db, &restored->droids[i]);
    }

    // Restore cell types (doors opened etc.)
    for (int i = 0; i < restored->num_levels; i++) {
        for (int y = 0; y < MAP_HEIGHT; y++) {
            for (int x = 0; x < MAP_WIDTH; x++) {
                uint8_t type;
                uint8_t max_cell_type = hdr.version >= SAVE_VERSION_IRIS_MASK
                    ? CELL_IRIS_INVALID_14 : hdr.version >= SAVE_VERSION_IRIS
                    ? CELL_IRIS_OPEN : CELL_PIT;
                MapCell *restored_cell = &restored->levels[i].cells[y][x];
                /* The generated map already contains iris indices. Older
                 * payloads omit them, so retain one only after verifying the
                 * saved cell matches the generated panel. */
                MapCell generated_cell = *restored_cell;
                restored_cell->captive_iris_index = 0u;
                if (fread(&type, 1, 1, f) != 1) LOAD_FAIL();
                bool visited = hdr.version >= SAVE_VERSION_VISITED &&
                               hdr.game_type == GAME_CAPTIVE && (type & 0x80u);
                if (visited) type &= 0x7Fu;
                if (type > max_cell_type)
                    LOAD_FAIL();
                restored->levels[i].cells[y][x].type = (CellType)type;
                if (hdr.version >= SAVE_VERSION_RAW) {
                    if (fread(&restored->levels[i].cells[y][x].item_id, 1, 1, f) != 1)
                        LOAD_FAIL();
                    if (!valid_item_id(&item_db,
                                       restored->levels[i].cells[y][x].item_id))
                        LOAD_FAIL();
                }
                if (hdr.version >= SAVE_VERSION_CELLS_RAW) {
                    if (fread(&restored->levels[i].cells[y][x].captive_code, 1, 1, f) != 1 ||
                        fread(&restored->levels[i].cells[y][x].captive_aux, 1, 1, f) != 1)
                        LOAD_FAIL();
                    /* Raw map marker bits are the baseline for live party
                     * markers, including cells away from the party. */
                    restored->levels[i].cells[y][x].flags = (uint8_t)(
                        (restored->levels[i].cells[y][x].captive_code & 0x80u) |
                        (visited ? MAP_CELL_FLAG_VISITED : 0u));
                }
                if (hdr.version >= SAVE_VERSION_GM_SOURCE) {
                    if (!read_u16_le(f,
                            &restored->levels[i].cells[y][x].gm_source_type) ||
                        !read_u16_le(f,
                            &restored->levels[i].cells[y][x].gm_selector))
                        LOAD_FAIL();
                } else {
                    restored->levels[i].cells[y][x].gm_source_type = UINT16_MAX;
                    restored->levels[i].cells[y][x].gm_selector = UINT16_MAX;
                }
                if (hdr.version >= SAVE_VERSION_IRIS_INDEX) {
                    MapCell *cell = &restored->levels[i].cells[y][x];
                    if (fread(&cell->captive_iris_index, 1, 1, f) != 1 ||
                        cell->captive_iris_index > 24u ||
                        (cell->captive_iris_index && !captive_iris_is_locked(cell->type) &&
                         !captive_iris_is_open(cell->type))) LOAD_FAIL();
                }
                /* Older builds classified a marked GM floor as a wall.
                 * Restore its terrain only when the regenerated provenance
                 * agrees. The live marker remains in the separate flags. */
                if (hdr.version >= SAVE_VERSION_GM_SOURCE &&
                    restored_cell->type == CELL_WALL && generated_cell.type == CELL_FLOOR &&
                    generated_cell.gm_source_type != UINT16_MAX &&
                    generated_cell.gm_source_type == restored_cell->gm_source_type &&
                    generated_cell.gm_selector == restored_cell->gm_selector &&
                    (generated_cell.captive_code & 0x80u) &&
                    (generated_cell.captive_code & 0x7fu) ==
                        (restored_cell->captive_code & 0x7fu))
                    restored_cell->type = CELL_FLOOR;
                if (hdr.version < SAVE_VERSION_IRIS_INDEX &&
                    hdr.version >= SAVE_VERSION_GM_SOURCE &&
                    generated_cell.captive_iris_index &&
                    generated_cell.gm_source_type == restored_cell->gm_source_type &&
                    generated_cell.gm_selector == restored_cell->gm_selector &&
                    (generated_cell.captive_code & 0x7Fu) ==
                        (restored_cell->captive_code & 0x7Fu) &&
                    (captive_iris_is_locked(restored_cell->type) ||
                     captive_iris_is_open(restored_cell->type)))
                    restored_cell->captive_iris_index = generated_cell.captive_iris_index;
                /* Earlier builds stored indexed 0x4C panels as walls.
                 * Restore their generated combination only when provenance
                 * and the original cell byte both agree. */
                if (generated_cell.captive_iris_index &&
                    (generated_cell.captive_code & 0x7fu) == 0x4cu &&
                    restored_cell->type == CELL_WALL &&
                    restored_cell->captive_iris_index == 0u &&
                    generated_cell.gm_source_type == restored_cell->gm_source_type &&
                    generated_cell.gm_selector == restored_cell->gm_selector &&
                    (restored_cell->captive_code & 0x7fu) == 0x4cu) {
                    restored_cell->type = CELL_IRIS_LOCKED_0;
                    restored_cell->captive_iris_index = generated_cell.captive_iris_index;
                }
                /* Validate provenance after reading the runtime trailer, which
                 * determines whether CAPPO's map transformations are active. */
            }
        }
    }

    if (restored->num_levels > 0 && restored->levels[restored->current_level]
            .cells[restored->party_y][restored->party_x].gm_source_type != UINT16_MAX)
        restored->levels[restored->current_level]
            .cells[restored->party_y][restored->party_x].flags |= 0x80u;

    restored_creatures.num_creatures = hdr.num_creatures;
    restored_puzzles.num_puzzles = hdr.num_puzzles;
    if (hdr.version >= SAVE_VERSION_PREVIOUS) {
        for (int i = 0; i < restored_creatures.num_creatures; ++i)
            if (!read_creature_v5(f, &restored_creatures.creatures[i])) LOAD_FAIL();
        for (int i = 0; i < restored_puzzles.num_puzzles; ++i)
            if (!read_puzzle_v5(f, &restored_puzzles.puzzles[i])) LOAD_FAIL();
    } else if (fread(restored_creatures.creatures, sizeof(Creature),
                     (size_t)hdr.num_creatures, f) != (size_t)hdr.num_creatures ||
               fread(restored_puzzles.puzzles, sizeof(Puzzle),
                     (size_t)hdr.num_puzzles, f) != (size_t)hdr.num_puzzles) {
        LOAD_FAIL();
    }
    for (int i = 0; i < restored_creatures.num_creatures; i++) {
        const Creature *creature = &restored_creatures.creatures[i];
        if (creature->type < CREATURE_NONE || creature->type >= CREATURE_COUNT ||
            creature->x < 0 || creature->x >= MAP_WIDTH ||
            creature->y < 0 || creature->y >= MAP_HEIGHT ||
            creature->level < 0 || creature->level >= restored->num_levels ||
            creature->hp > creature->hp_max || creature->damage_min < 0 ||
            creature->damage_max < creature->damage_min ||
            creature->defense < 0 ||
            !valid_creature_runtime_state(creature)) {
            LOAD_FAIL();
        }
    }
    for (int i = 0; i < restored_puzzles.num_puzzles; i++) {
        const Puzzle *puzzle = &restored_puzzles.puzzles[i];
        if (puzzle->type < PUZZLE_NONE || puzzle->type > PUZZLE_WALL_ELECTRIC ||
            puzzle->x < 0 || puzzle->x >= MAP_WIDTH ||
            puzzle->y < 0 || puzzle->y >= MAP_HEIGHT ||
            puzzle->level < 0 || puzzle->level >= restored->num_levels ||
            puzzle->face < 0 || puzzle->face > DIR_WEST ||
            !valid_puzzle_target(puzzle)) {
            LOAD_FAIL();
        }
    }
    /* The deterministic map rebuild restores ordinary ornaments, but puzzle
     * panels are generated at runtime and are not part of the cell-type/item
     * payload. Reattach them after validation so Continue/F9 preserves the
     * visible interaction as well as the puzzle state. */
    restore_puzzle_ornaments(restored, &restored_puzzles);

    /* v5 runtime state and the optional thumbnail are self-describing
     * trailers. Older saves have neither trailer and remain loadable. */
    long payload_end = ftell(f);
    if (payload_end < 0 || fseek(f, 0, SEEK_END) != 0) {
        LOAD_FAIL();
    }
    long file_end = ftell(f);
    if (current_save_layout(hdr.version))
        file_end -= SAVE_INTEGRITY_SIZE;
    if (file_end < 0) {
        LOAD_FAIL();
    }
    long trailing = file_end - payload_end;
    long extra_actor_size = extended_save_layout(hdr.version)
        ? 6L + 4L * (hdr.num_creatures - (long)SAVE_LEGACY_ACTORS) : 0L;
    if (trailing < extra_actor_size) LOAD_FAIL();
    trailing -= extra_actor_size;
    /* Classify v15/v16 trailers using the v14 size; the extension reader
     * independently checks the version and its declared length. */
    long state_growth = 0;
    /* Different state and runtime versions can have the same total length.
     * Use the state header to disambiguate before classifying the trailer. */
    uint32_t trailer_magic = 0;
    uint16_t trailer_version = 0, trailer_state_size = 0;
    if (fseek(f, payload_end, SEEK_SET) == 0) {
        if (!read_u32_le(f, &trailer_magic) || !read_u16_le(f, &trailer_version) ||
            !read_u16_le(f, &trailer_state_size) || trailer_magic != SAVE_STATE_MAGIC)
            trailer_state_size = 0;
        if (fseek(f, payload_end, SEEK_SET) != 0) LOAD_FAIL();
    } else LOAD_FAIL();
    const long runtime_sizes[] = {0, SAVE_RUNTIME_BLOCK_SIZE,
        SAVE_RUNTIME_MARKERS_BLOCK_SIZE, SAVE_RUNTIME_BINDINGS_BLOCK_SIZE,
        SAVE_RUNTIME_CARVING_BLOCK_SIZE, SAVE_RUNTIME_LINKS_BLOCK_SIZE, SAVE_RUNTIME_RETURN_BLOCK_SIZE,
        SAVE_RUNTIME_DOORS_BLOCK_SIZE, SAVE_RUNTIME_PANELS_BLOCK_SIZE,
        SAVE_RUNTIME_PASSAGES_BLOCK_SIZE, SAVE_RUNTIME_COMBAT_BLOCK_SIZE,
        SAVE_RUNTIME_EFFECT_BLOCK_SIZE, SAVE_RUNTIME_FEEDBACK_BLOCK_SIZE, SAVE_RUNTIME_COMPACT_BLOCK_SIZE};
    const long state_sizes[] = {SAVE_STATE_BLOCK_SIZE, SAVE_STATE_NAV_FRACTION_BLOCK_SIZE, SAVE_STATE_BANK_VIEW_BLOCK_SIZE, SAVE_STATE_PROBE_VIEW_BLOCK_SIZE, SAVE_STATE_CURSOR_BLOCK_SIZE, SAVE_STATE_RETAINED_ORBIT_BLOCK_SIZE, SAVE_STATE_FRACTION_BLOCK_SIZE, SAVE_STATE_FLAGS_BLOCK_SIZE, SAVE_STATE_MARKED_BLOCK_SIZE,
                                SAVE_STATE_REVEAL_BLOCK_SIZE};
    for (size_t j = 0; j < sizeof(state_sizes) / sizeof(state_sizes[0]) && !state_growth; ++j) {
        if (state_sizes[j] != trailer_state_size) continue;
        for (size_t i = 0; i < sizeof(runtime_sizes) / sizeof(runtime_sizes[0]); ++i) {
            long base = state_sizes[j] + runtime_sizes[i];
            if (trailing == base || trailing == base + SAVE_THUMB_BLOCK_SIZE) {
                state_growth = state_sizes[j] - SAVE_STATE_ORBIT_BLOCK_SIZE;
                trailing -= state_growth;
                break;
            }
        }
    }
    bool runtime_compact = trailing == SAVE_STATE_ORBIT_BLOCK_SIZE + SAVE_RUNTIME_COMPACT_BLOCK_SIZE ||
        trailing == SAVE_STATE_ORBIT_BLOCK_SIZE + SAVE_RUNTIME_COMPACT_BLOCK_SIZE + SAVE_THUMB_BLOCK_SIZE;
    bool runtime_feedback = trailing == SAVE_STATE_ORBIT_BLOCK_SIZE + SAVE_RUNTIME_FEEDBACK_BLOCK_SIZE ||
        trailing == SAVE_STATE_ORBIT_BLOCK_SIZE + SAVE_RUNTIME_FEEDBACK_BLOCK_SIZE + SAVE_THUMB_BLOCK_SIZE;
    bool runtime_effect = trailing == SAVE_STATE_ORBIT_BLOCK_SIZE + SAVE_RUNTIME_EFFECT_BLOCK_SIZE ||
        trailing == SAVE_STATE_ORBIT_BLOCK_SIZE + SAVE_RUNTIME_EFFECT_BLOCK_SIZE + SAVE_THUMB_BLOCK_SIZE;
    bool runtime_combat = trailing == SAVE_STATE_ORBIT_BLOCK_SIZE + SAVE_RUNTIME_COMBAT_BLOCK_SIZE ||
        trailing == SAVE_STATE_ORBIT_BLOCK_SIZE + SAVE_RUNTIME_COMBAT_BLOCK_SIZE + SAVE_THUMB_BLOCK_SIZE;
    bool runtime_passages = trailing == SAVE_STATE_ORBIT_BLOCK_SIZE + SAVE_RUNTIME_PASSAGES_BLOCK_SIZE ||
        trailing == SAVE_STATE_ORBIT_BLOCK_SIZE + SAVE_RUNTIME_PASSAGES_BLOCK_SIZE + SAVE_THUMB_BLOCK_SIZE;
    bool runtime_panels = trailing == SAVE_STATE_ORBIT_BLOCK_SIZE + SAVE_RUNTIME_PANELS_BLOCK_SIZE ||
        trailing == SAVE_STATE_ORBIT_BLOCK_SIZE + SAVE_RUNTIME_PANELS_BLOCK_SIZE + SAVE_THUMB_BLOCK_SIZE;
    bool runtime_doors = trailing == SAVE_STATE_ORBIT_BLOCK_SIZE + SAVE_RUNTIME_DOORS_BLOCK_SIZE ||
        trailing == SAVE_STATE_ORBIT_BLOCK_SIZE + SAVE_RUNTIME_DOORS_BLOCK_SIZE + SAVE_THUMB_BLOCK_SIZE;
    bool runtime_return = trailing == SAVE_STATE_ORBIT_BLOCK_SIZE + SAVE_RUNTIME_RETURN_BLOCK_SIZE ||
        trailing == SAVE_STATE_ORBIT_BLOCK_SIZE + SAVE_RUNTIME_RETURN_BLOCK_SIZE + SAVE_THUMB_BLOCK_SIZE;
    bool runtime_links = trailing == SAVE_STATE_ORBIT_BLOCK_SIZE + SAVE_RUNTIME_LINKS_BLOCK_SIZE ||
        trailing == SAVE_STATE_ORBIT_BLOCK_SIZE + SAVE_RUNTIME_LINKS_BLOCK_SIZE + SAVE_THUMB_BLOCK_SIZE;
    bool runtime_carving = trailing == SAVE_STATE_ORBIT_BLOCK_SIZE + SAVE_RUNTIME_CARVING_BLOCK_SIZE ||
        trailing == SAVE_STATE_ORBIT_BLOCK_SIZE + SAVE_RUNTIME_CARVING_BLOCK_SIZE + SAVE_THUMB_BLOCK_SIZE;
    bool runtime_bindings = trailing == SAVE_STATE_ORBIT_BLOCK_SIZE + SAVE_RUNTIME_BINDINGS_BLOCK_SIZE ||
        trailing == SAVE_STATE_ORBIT_BLOCK_SIZE + SAVE_RUNTIME_BINDINGS_BLOCK_SIZE + SAVE_THUMB_BLOCK_SIZE;
    bool runtime_markers = trailing == SAVE_STATE_ORBIT_BLOCK_SIZE + SAVE_RUNTIME_MARKERS_BLOCK_SIZE ||
        trailing == SAVE_STATE_ORBIT_BLOCK_SIZE + SAVE_RUNTIME_MARKERS_BLOCK_SIZE + SAVE_THUMB_BLOCK_SIZE;
    bool has_runtime = runtime_compact || runtime_feedback || runtime_effect || runtime_combat || runtime_passages || runtime_panels || runtime_doors || runtime_return || runtime_links || runtime_carving || runtime_bindings || runtime_markers ||
        trailing == SAVE_STATE_ORBIT_BLOCK_SIZE + SAVE_RUNTIME_BLOCK_SIZE ||
        trailing == SAVE_STATE_ORBIT_BLOCK_SIZE + SAVE_RUNTIME_BLOCK_SIZE + SAVE_THUMB_BLOCK_SIZE;
    long state_size = 0;
    if (has_runtime) state_size = SAVE_STATE_ORBIT_BLOCK_SIZE +
        (runtime_compact ? SAVE_RUNTIME_COMPACT_BLOCK_SIZE : runtime_feedback ? SAVE_RUNTIME_FEEDBACK_BLOCK_SIZE : runtime_effect ? SAVE_RUNTIME_EFFECT_BLOCK_SIZE : runtime_combat ? SAVE_RUNTIME_COMBAT_BLOCK_SIZE : runtime_passages ? SAVE_RUNTIME_PASSAGES_BLOCK_SIZE : runtime_panels ? SAVE_RUNTIME_PANELS_BLOCK_SIZE : runtime_doors ? SAVE_RUNTIME_DOORS_BLOCK_SIZE : runtime_return ? SAVE_RUNTIME_RETURN_BLOCK_SIZE : runtime_links ? SAVE_RUNTIME_LINKS_BLOCK_SIZE :
         runtime_carving ? SAVE_RUNTIME_CARVING_BLOCK_SIZE :
         runtime_bindings ? SAVE_RUNTIME_BINDINGS_BLOCK_SIZE :
         runtime_markers ? SAVE_RUNTIME_MARKERS_BLOCK_SIZE : SAVE_RUNTIME_BLOCK_SIZE);
    else if (trailing == SAVE_STATE_V1_BLOCK_SIZE ||
        trailing == SAVE_STATE_V1_BLOCK_SIZE + SAVE_THUMB_BLOCK_SIZE)
        state_size = SAVE_STATE_V1_BLOCK_SIZE;
    else if (trailing == SAVE_STATE_V2_BLOCK_SIZE ||
             trailing == SAVE_STATE_V2_BLOCK_SIZE + SAVE_THUMB_BLOCK_SIZE)
        state_size = SAVE_STATE_V2_BLOCK_SIZE;
    else if (trailing == SAVE_STATE_V3_BLOCK_SIZE ||
             trailing == SAVE_STATE_V3_BLOCK_SIZE + SAVE_THUMB_BLOCK_SIZE)
        state_size = SAVE_STATE_V3_BLOCK_SIZE;
    else if (trailing == SAVE_STATE_V4_BLOCK_SIZE ||
             trailing == SAVE_STATE_V4_BLOCK_SIZE + SAVE_THUMB_BLOCK_SIZE)
        state_size = SAVE_STATE_V4_BLOCK_SIZE;
    else if (trailing == SAVE_STATE_V5_BLOCK_SIZE ||
             trailing == SAVE_STATE_V5_BLOCK_SIZE + SAVE_THUMB_BLOCK_SIZE)
        state_size = SAVE_STATE_V5_BLOCK_SIZE;
    else if (trailing == SAVE_STATE_V6_BLOCK_SIZE ||
             trailing == SAVE_STATE_V6_BLOCK_SIZE + SAVE_THUMB_BLOCK_SIZE)
        state_size = SAVE_STATE_V6_BLOCK_SIZE;
    else if (trailing == SAVE_STATE_V7_BLOCK_SIZE ||
             trailing == SAVE_STATE_V7_BLOCK_SIZE + SAVE_THUMB_BLOCK_SIZE)
        state_size = SAVE_STATE_V7_BLOCK_SIZE;
    else if (trailing == SAVE_STATE_V8_BLOCK_SIZE ||
             trailing == SAVE_STATE_V8_BLOCK_SIZE + SAVE_THUMB_BLOCK_SIZE)
        state_size = SAVE_STATE_V8_BLOCK_SIZE;
    else if (trailing == SAVE_STATE_V9_BLOCK_SIZE ||
             trailing == SAVE_STATE_V9_BLOCK_SIZE + SAVE_THUMB_BLOCK_SIZE)
        state_size = SAVE_STATE_V9_BLOCK_SIZE;
    else if (trailing == SAVE_STATE_V10_BLOCK_SIZE ||
             trailing == SAVE_STATE_V10_BLOCK_SIZE + SAVE_THUMB_BLOCK_SIZE)
        state_size = SAVE_STATE_V10_BLOCK_SIZE;
    else if (trailing == SAVE_STATE_V11_BLOCK_SIZE ||
             trailing == SAVE_STATE_V11_BLOCK_SIZE + SAVE_THUMB_BLOCK_SIZE)
        state_size = SAVE_STATE_V11_BLOCK_SIZE;
    else if (trailing == SAVE_STATE_V12_BLOCK_SIZE ||
             trailing == SAVE_STATE_V12_BLOCK_SIZE + SAVE_THUMB_BLOCK_SIZE)
        state_size = SAVE_STATE_V12_BLOCK_SIZE;
    else if (trailing == SAVE_STATE_ORBIT_BLOCK_SIZE ||
             trailing == SAVE_STATE_ORBIT_BLOCK_SIZE + SAVE_THUMB_BLOCK_SIZE)
        state_size = SAVE_STATE_ORBIT_BLOCK_SIZE;
    bool has_state = state_size != 0;
    bool has_thumb = trailing == SAVE_THUMB_BLOCK_SIZE ||
                     trailing == SAVE_STATE_ORBIT_BLOCK_SIZE + SAVE_RUNTIME_COMPACT_BLOCK_SIZE + SAVE_THUMB_BLOCK_SIZE ||
                     trailing == SAVE_STATE_ORBIT_BLOCK_SIZE + SAVE_RUNTIME_FEEDBACK_BLOCK_SIZE + SAVE_THUMB_BLOCK_SIZE ||
                     trailing == SAVE_STATE_ORBIT_BLOCK_SIZE + SAVE_RUNTIME_EFFECT_BLOCK_SIZE + SAVE_THUMB_BLOCK_SIZE ||
                     trailing == SAVE_STATE_ORBIT_BLOCK_SIZE + SAVE_RUNTIME_COMBAT_BLOCK_SIZE + SAVE_THUMB_BLOCK_SIZE ||
                     trailing == SAVE_STATE_ORBIT_BLOCK_SIZE + SAVE_RUNTIME_PASSAGES_BLOCK_SIZE + SAVE_THUMB_BLOCK_SIZE ||
                     trailing == SAVE_STATE_ORBIT_BLOCK_SIZE + SAVE_RUNTIME_PANELS_BLOCK_SIZE + SAVE_THUMB_BLOCK_SIZE ||
                     trailing == SAVE_STATE_ORBIT_BLOCK_SIZE + SAVE_RUNTIME_DOORS_BLOCK_SIZE + SAVE_THUMB_BLOCK_SIZE ||
                     trailing == SAVE_STATE_ORBIT_BLOCK_SIZE + SAVE_RUNTIME_RETURN_BLOCK_SIZE + SAVE_THUMB_BLOCK_SIZE ||
                     trailing == SAVE_STATE_ORBIT_BLOCK_SIZE + SAVE_RUNTIME_LINKS_BLOCK_SIZE + SAVE_THUMB_BLOCK_SIZE ||
                     trailing == SAVE_STATE_ORBIT_BLOCK_SIZE + SAVE_RUNTIME_CARVING_BLOCK_SIZE + SAVE_THUMB_BLOCK_SIZE ||
                     trailing == SAVE_STATE_ORBIT_BLOCK_SIZE + SAVE_RUNTIME_BINDINGS_BLOCK_SIZE + SAVE_THUMB_BLOCK_SIZE ||
                     trailing == SAVE_STATE_ORBIT_BLOCK_SIZE + SAVE_RUNTIME_MARKERS_BLOCK_SIZE + SAVE_THUMB_BLOCK_SIZE ||
                     trailing == SAVE_STATE_ORBIT_BLOCK_SIZE + SAVE_RUNTIME_BLOCK_SIZE + SAVE_THUMB_BLOCK_SIZE ||
                     trailing == SAVE_STATE_V1_BLOCK_SIZE + SAVE_THUMB_BLOCK_SIZE ||
                     trailing == SAVE_STATE_V2_BLOCK_SIZE + SAVE_THUMB_BLOCK_SIZE ||
                     trailing == SAVE_STATE_V3_BLOCK_SIZE + SAVE_THUMB_BLOCK_SIZE ||
                     trailing == SAVE_STATE_V4_BLOCK_SIZE + SAVE_THUMB_BLOCK_SIZE ||
                     trailing == SAVE_STATE_V5_BLOCK_SIZE + SAVE_THUMB_BLOCK_SIZE ||
                     trailing == SAVE_STATE_V6_BLOCK_SIZE + SAVE_THUMB_BLOCK_SIZE ||
                     trailing == SAVE_STATE_V7_BLOCK_SIZE + SAVE_THUMB_BLOCK_SIZE ||
                     trailing == SAVE_STATE_V8_BLOCK_SIZE + SAVE_THUMB_BLOCK_SIZE ||
                     trailing == SAVE_STATE_V9_BLOCK_SIZE + SAVE_THUMB_BLOCK_SIZE ||
                     trailing == SAVE_STATE_V10_BLOCK_SIZE + SAVE_THUMB_BLOCK_SIZE ||
                     trailing == SAVE_STATE_V11_BLOCK_SIZE + SAVE_THUMB_BLOCK_SIZE ||
                     trailing == SAVE_STATE_V12_BLOCK_SIZE + SAVE_THUMB_BLOCK_SIZE ||
                     trailing == SAVE_STATE_ORBIT_BLOCK_SIZE + SAVE_THUMB_BLOCK_SIZE;
    if (trailing != 0 && !has_state && !has_thumb) {
        LOAD_FAIL();
    }
    if (has_state) {
        uint32_t state_magic;
        uint16_t state_version, declared_size;
        long expected_size = has_runtime ? SAVE_STATE_ORBIT_BLOCK_SIZE : state_size;
        expected_size += state_growth;
        if (fseek(f, payload_end, SEEK_SET) != 0 ||
            !read_u32_le(f, &state_magic) || !read_u16_le(f, &state_version) ||
            !read_u16_le(f, &declared_size) || declared_size != expected_size ||
            fseek(f, payload_end, SEEK_SET) != 0 ||
            !read_save_state_extension(f, restored, &restored_creatures) ||
            ftell(f) != payload_end + expected_size) LOAD_FAIL();
    }
    if (has_runtime) {
        long runtime_start = ftell(f);
        if (!read_dungeon_runtime(f, restored, &restored_creatures) ||
            ftell(f) != runtime_start + (runtime_compact ? SAVE_RUNTIME_COMPACT_BLOCK_SIZE : runtime_feedback ? SAVE_RUNTIME_FEEDBACK_BLOCK_SIZE : runtime_effect ? SAVE_RUNTIME_EFFECT_BLOCK_SIZE : runtime_combat ? SAVE_RUNTIME_COMBAT_BLOCK_SIZE : runtime_passages ? SAVE_RUNTIME_PASSAGES_BLOCK_SIZE : runtime_panels ? SAVE_RUNTIME_PANELS_BLOCK_SIZE : runtime_doors ? SAVE_RUNTIME_DOORS_BLOCK_SIZE : runtime_return ? SAVE_RUNTIME_RETURN_BLOCK_SIZE : runtime_links ? SAVE_RUNTIME_LINKS_BLOCK_SIZE :
         runtime_carving ? SAVE_RUNTIME_CARVING_BLOCK_SIZE :
                runtime_bindings ? SAVE_RUNTIME_BINDINGS_BLOCK_SIZE :
                runtime_markers ? SAVE_RUNTIME_MARKERS_BLOCK_SIZE : SAVE_RUNTIME_BLOCK_SIZE)) LOAD_FAIL();
    }
    if (extra_actor_size && !read_extra_actors(f, restored, &restored_creatures)) LOAD_FAIL();
    if (has_runtime)
        runtime_reconcile_actor_health(&restored->captive_runtime.schedule, &restored_creatures);
    if (restored->captive_saved_guide && !restored->captive_runtime_active) LOAD_FAIL();
    for (int level = 0; level < restored->num_levels; ++level)
        for (int y = 0; y < MAP_HEIGHT; ++y)
            for (int x = 0; x < MAP_WIDTH; ++x)
                if (!valid_gm_cell_for_save(restored, level, x, y)) LOAD_FAIL();
    for (int i = 0; i < restored_creatures.num_creatures; ++i)
        if (!valid_actor_position(restored, &restored_creatures.creatures[i]) ||
            !valid_creature_placement(&restored_creatures, i, restored))
            LOAD_FAIL();
    if (hdr.num_levels == 0 && state_size != SAVE_STATE_ORBIT_BLOCK_SIZE &&
        state_size != SAVE_STATE_V12_BLOCK_SIZE &&
        state_size != SAVE_STATE_V11_BLOCK_SIZE &&
        state_size != SAVE_STATE_V10_BLOCK_SIZE &&
        state_size != SAVE_STATE_V9_BLOCK_SIZE &&
        state_size != SAVE_STATE_V8_BLOCK_SIZE &&
        state_size != SAVE_STATE_V7_BLOCK_SIZE) LOAD_FAIL();
    if (restored->num_levels > 0 &&
        !valid_party_position(restored, restored->current_level,
                              restored->party_x, restored->party_y)) LOAD_FAIL();
    for (size_t i = 0; i < sizeof(restored->droids) / sizeof(restored->droids[0]); ++i)
        if (!valid_droid_runtime_state(&item_db, &restored->droids[i])) LOAD_FAIL();
    if (has_thumb) {
        uint32_t thumb_magic;
        long thumb_offset = payload_end + state_size + state_growth + extra_actor_size +
                            ((current_save_layout(hdr.version))
                                ? SAVE_INTEGRITY_SIZE : 0L);
        if (fseek(f, thumb_offset, SEEK_SET) != 0 ||
            !read_u32_le(f, &thumb_magic) ||
            (thumb_magic != SAVE_THUMB_MAGIC && !current_save_layout(hdr.version))) {
            LOAD_FAIL();
        }
    }
    if (fclose(f) != 0) {
        free(restored);
        return false;
    }
    if ((restored->captive_waypoint_valid || restored->map_overlay) &&
        restored->game_type == GAME_CAPTIVE && !restored->captive_runtime_active) {
        free(restored);
        return false;
    }
    if (restored->captive_saved_retained_orbit && !restored->captive_runtime_active) {
        free(restored);
        return false;
    }
    if (restored->captive_saved_reveal.active && restored->num_levels != 0 &&
        !restored->captive_runtime_active) {
        free(restored);
        return false;
    }
    restored->mode = restored->num_levels == 0
        ? (restored->captive_saved_orbit_valid
           ? (restored->captive_saved_orbit.phase < 6u ? STATE_SPACE_FLIGHT : STATE_ORBIT)
           : STATE_HOLAMAP)
        : restored->captive_saved_retained_orbit ? STATE_ORBIT : STATE_GAME;
    restored->captive_saved_retained_orbit = 0u;
    restored->config = active_config;
    *gs = *restored;
    free(restored);
    *creatures = restored_creatures;
    *puzzles = restored_puzzles;
#undef LOAD_FAIL
    return true;
}

/* save_game_write_thumbnail() and save_read_thumbnail() are implemented in
 * save_thumbnail.c, a dependency-free translation unit shared with the
 * start menu (which previews a save slot without linking the rest of the
 * engine). Declared for callers via save_load.h -> save_thumbnail.h. */
