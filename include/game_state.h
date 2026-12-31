#ifndef GAME_STATE_H
#define GAME_STATE_H

#include "opencaptive.h"
#include "captive_step_records.h"
#include "captive_dungeon_runtime.h"
#include "captive_navigation.h"
#include <stddef.h>
#include <stdint.h>

#define LIBERATION_MISSION_BITMAP_BYTES 32
#define DROID_NAME_MAX_LENGTH 19
#define DROID_NAME_CAPACITY (DROID_NAME_MAX_LENGTH + 1)

// Map dimensions
#define MAP_WIDTH   64
#define MAP_HEIGHT  32
#define MAX_LEVELS  15

/* Host-side exploration state. The original GM marker occupies bit 7. */
#define MAP_CELL_FLAG_VISITED 0x40u

// Cell types
typedef enum {
    CELL_WALL = 0,
    CELL_FLOOR,
    CELL_DOOR,
    CELL_DOOR_LOCKED,
    CELL_STAIRS_UP,
    CELL_STAIRS_DOWN,
    CELL_SHOP,
    CELL_TELEPORTER,
    CELL_GENERATOR,
    CELL_TERMINAL,
    CELL_ELEVATOR,
    CELL_PRESSURE_PLATE,
    CELL_PIT,
    /* Native Mission 0001 first-base iris. Values encode the documented
     * four-button progress so partial input survives ordinary save/load. */
    CELL_IRIS_LOCKED_0,
    CELL_IRIS_LOCKED_1,
    CELL_IRIS_LOCKED_2,
    CELL_IRIS_LOCKED_3,
    CELL_IRIS_OPEN,
    /* A distinct set of buttons was pressed in an incorrect order.
     * The offset from INVALID_1 plus one is the four-bit button mask. */
    CELL_IRIS_INVALID_1,
    CELL_IRIS_INVALID_14 = CELL_IRIS_INVALID_1 + 13,
} CellType;

// Facing directions
typedef enum {
    DIR_NORTH = 0,
    DIR_EAST  = 1,
    DIR_SOUTH = 2,
    DIR_WEST  = 3,
} Direction;

// Wall ornament types
typedef enum {
    ORNAMENT_NONE = 0,
    ORNAMENT_BUTTON,
    ORNAMENT_SCREEN,
    ORNAMENT_VENT,
    ORNAMENT_PIPE,
    ORNAMENT_SIGN,
    ORNAMENT_POSTER,
    ORNAMENT_PANEL,
} OrnamentType;

typedef struct {
    CellType type;
    uint8_t  wall_tex[4];    // wall texture per direction (N/E/S/W)
    uint8_t  floor_tex;
    uint8_t  ceil_tex;
    OrnamentType ornament[4]; // ornament per wall face
    uint8_t  item_id;        // item on floor (0 = none)
    uint8_t  creature_id;    // creature in cell (0 = none)
    uint8_t  flags;          // misc flags
    /* Original Captive DOS map bytes. For GM-generated dungeons these are
     * the 0xEE display code and expanded auxiliary byte; zero on maps that
     * do not originate from CAPPO/GM. Keep them raw until each code's runtime
     * semantics are verified. */
    uint8_t  captive_code;
    uint8_t  captive_aux;
    /* Zero means unknown. Otherwise this is the CAPPO iris index plus one. */
    uint8_t  captive_iris_index;
    /* GM's translator inputs, retained when the native generator can prove
     * them. A copied CAPPO map has no source map, so both fields are UINT16_MAX
     * unless they can be reconstructed from its authenticated GM parameters. */
    uint16_t gm_source_type;
    uint16_t gm_selector;
    uint8_t  ca_segments;    // 5-bit CA wall segments from original 5-byte cell:
                             // bit 0: right wall (byte 0 & 0x10)
                             // bit 1: right-center (byte 1 & 0x10)
                             // bit 2: center/door (byte 2 & 0x08)
                             // bit 3: left-center/ornament (byte 3 & 0x80)
                             // bit 4: left wall (byte 4 & 0x10)
    uint8_t  ca_thickness;   // wall thickness code from CA rules (0x10/0x18/0x80/0xC0)
} MapCell;

#define CAPTIVE_MOVE_COOLDOWN_MAX 20u

typedef struct {
    uint64_t last_update_ms;
    uint32_t tick_millis; /* thousandths of a 60 Hz tick */
    bool initialized;
} GameMoveCooldownClock;

typedef struct {
    uint64_t last_update_ms;
    uint32_t tick_millis; /* thousandths of a tick */
    bool initialized;
} GameNativeTickClock;

typedef struct {
    MapCell cells[MAP_HEIGHT][MAP_WIDTH];
    int     level;
    uint32_t seed;
} DungeonLevel;

// Droid stats
typedef struct Droid {
    char    name[DROID_NAME_CAPACITY];
    uint8_t character_values[3]; // CAPPO name record bytes +9..+0B; third is Wisdom
    bool    chip_installed; /* Captive: own chip connected and name committed */
    /* Original CAPPO inventory records, kept separately from the UI item IDs.
     * Valid only after loading the authenticated local starting templates. */
    bool    captive_components_valid;
    bool    captive_disabled; /* CAPPO droid status word == 2 */
    bool    captive_drop_resolved; /* Disable placement was attempted at the original position. */
    uint32_t captive_disable_energy; /* Energy at the disable transition, for transfer encoding. */
    uint8_t captive_energy_fraction; /* low byte of CAPPO's fixed-point energy */
    uint8_t captive_components[10][4];
    /* Transient 835A forced component transfers, resolved before returning
     * to play. A rejected placement retains the prepared record. */
    uint16_t captive_pending_drop_mask;
    uint8_t captive_pending_drop_prepared[10][4];
    /* Additional carried catalogue records beyond the ten visible slots. */
    uint8_t captive_carried_extra[23][4];
    int16_t hp;
    int16_t hp_max;
    int32_t energy; /* CAPPO high word is unsigned */
    int32_t energy_max;
    uint8_t body_parts[6];   // head, torso, l_arm, r_arm, l_leg, r_leg (item ID)
    uint8_t body_part_hp[6]; // condition per part (0=destroyed, 255=perfect)
    uint8_t weapons[2];      // left/right hand weapon ID
    uint8_t shield;          // equipped shield item ID (0 = none)
    int16_t shield_hp;       // shield durability (absorbs damage first)
    uint8_t status;          // active status effects (StatusEffect bitmask)
    uint8_t poison_timer;    // ticks remaining for poison damage
    uint8_t stun_timer;      // ticks remaining for stun
    uint8_t items[10];       // inventory slots
    uint8_t skill_levels[10]; // per-skill level (0x00-0xFF)
    uint32_t xp;              // 32-bit XP accumulator (max 0xF8FFFFFF)
    uint16_t weapon_damage;   // lo*hi encoding from 0x9BF4
} Droid;

#define CAPTIVE_CARRIED_SLOT_COUNT 23u

static inline unsigned droid_captive_carried_count(const Droid *droid) {
    if (!droid) return 0u;
    unsigned count = 0u;
    for (unsigned i = 0u; i < 10u; ++i)
        count += !!droid->items[i] || (droid->captive_components_valid &&
                                      droid->captive_components[i][1] > 24u);
    for (unsigned i = 0u; i < CAPTIVE_CARRIED_SLOT_COUNT; ++i)
        count += !!droid->captive_carried_extra[i][1];
    return count;
}

/* A Captive slot can hold a legacy item ID or a packed native component. */
static inline bool droid_inventory_slot_occupied(const Droid *droid, unsigned slot) {
    return !droid || slot >= 10u || droid->items[slot] ||
        (droid->captive_components_valid && droid->captive_components[slot][1]);
}

#define CAPTIVE_FLOOR_COMPONENT_GENERAL_CAPACITY 40u
/* Keep room for the two mission probe clipboards when ordinary drops fill
 * the floor bank. */
#define CAPTIVE_FLOOR_COMPONENT_CAPACITY (CAPTIVE_FLOOR_COMPONENT_GENERAL_CAPACITY + 2u)
typedef struct {
    uint8_t x, y;
    uint8_t raw[4];
    bool restore_mark; /* This drop set the map's redraw bit. */
} CaptiveFloorComponent;

typedef enum {
    GAME_CAPTIVE,
    GAME_LIBERATION,
} GameType;

typedef enum {
    STATE_MENU,
    STATE_INTRO,
    STATE_GAME,
    STATE_SHOP,
    STATE_TERMINAL,
    STATE_GAMEOVER,
    STATE_VICTORY,
    STATE_INVENTORY,
    STATE_HOLAMAP,
    STATE_PAUSE,
    STATE_HELP,
    STATE_DROID_CONFIG,
    STATE_CITY_MAP,
    STATE_SPACE_FLIGHT,
    STATE_ORBIT,
    STATE_LANDING,
    STATE_DEMO,
    STATE_STORY,
    STATE_LOADING,
    STATE_BAR,
} GameStateMode;

typedef struct {
    GameType     game_type;
    GameStateMode mode;
    OpenCaptiveConfig config;

    // Party
    Droid       droids[4];
    uint8_t     captive_floor_component_count;
    CaptiveFloorComponent captive_floor_components[CAPTIVE_FLOOR_COMPONENT_CAPACITY];
    int         party_x;
    int         party_y;
    Direction   party_dir;
    int         current_level;
    int         mission;
    /* Four words passed by CAPPO to GM.EXE when a dungeon is generated.
     * Mission-only native entries set ax=mission and bx/cx/dx=0. */
    uint16_t    captive_gm_ax;
    uint16_t    captive_gm_bx;
    uint16_t    captive_gm_cx;
    uint16_t    captive_gm_dx;
    /* Reconstructed from GM's copied boundary word, not the landing position. */
    uint16_t    captive_return_target;
    /* Derived from GM's setup header and reconstructed when loading. */
    int16_t     captive_setup_x, captive_setup_y;
    uint16_t    captive_route_index; /* Recovered from GM words on load. */
    CaptiveStepRecords captive_step_records;
    uint8_t captive_runtime_active;
    CaptiveDungeonRuntime captive_runtime;

    // Dungeon
    DungeonLevel levels[MAX_LEVELS];
    int          num_levels;

    // Mission
    int         base_id;
    uint32_t    mission_seed;
    uint16_t    captive_discovery_mask; /* CAPPO holomap marker discoveries */
    uint16_t    captive_marked_count; /* CAPPO navigation counter 92F0 */
    CaptiveNavigationPointSnapshot captive_navigation_snapshot;
    uint32_t    captive_ship_x_16_16, captive_ship_y_16_16;
    uint16_t    captive_ship_heading;
    /* Optional holomap viewport restored with a navigation save. */
    uint16_t    captive_view_scale, captive_view_x, captive_view_y;
    uint8_t     captive_view_valid;
    uint8_t     captive_view_symbols_valid, captive_view_symbol_mode;
    uint16_t    captive_view_symbol_limit;
    uint8_t     captive_view_focused_discovery;
    uint8_t     captive_view_cursor_valid, captive_view_cursor_x, captive_view_cursor_y;
    /* Optional dungeon map waypoint selected by the player. */
    uint8_t     captive_waypoint_valid, captive_waypoint_x, captive_waypoint_y;
    uint8_t     captive_saved_guide;
    /* Zero outside the dungeon probe view, one with no probe selected.
     * Higher values encode the selected droid and inventory slot. */
    uint8_t     captive_saved_probe_view;
    /* Optional native orbit checkpoint, restored after rebuilding the holomap. */
    uint8_t     captive_saved_orbit_valid;
    /* Elapsed milliseconds within a saved flight or reveal update. */
    uint8_t     captive_navigation_fraction_ms;
    /* A navigation save can retain the dungeon while viewing its orbit. */
    uint8_t     captive_saved_retained_orbit;
    CaptiveNavigationFlight captive_saved_orbit;
    /* Optional checkpoint for a probe reveal in progress. */
    CaptiveNavigationReveal captive_saved_reveal;
    uint16_t captive_reveal_mask, captive_reveal_scale, captive_reveal_x, captive_reveal_y;
    uint8_t captive_reveal_symbol_mode, captive_reveal_focus;
    uint16_t captive_reveal_symbol_limit;
    int         generators_total;
    int         generators_destroyed;
    int         gold;

    // Timing
    uint32_t    tick;
    uint32_t    last_frame_ms;

    // Liberation inventory
    struct {
        char    name[24];
        uint16_t item_type;
    } lib_inventory[40];
    int         lib_inventory_count;

    // Reputation (Liberation)
    int         reputation; // -100 to +100, starts at 0
    uint8_t     lib_mission_complete[LIBERATION_MISSION_BITMAP_BYTES];

    // Difficulty (0=easy, 1=normal, 2=hard)
    uint8_t     difficulty;

    // Secondary objectives
    uint8_t     secondary_obj_type;  // 0=none, 1=collect, 2=no-damage, 3=speed
    uint8_t     secondary_obj_done;
    uint16_t    secondary_obj_param; // target count or tick limit

    // Score
    uint32_t    score;

    // Space navigation
    float       space_x, space_y;
    float       space_vx, space_vy;
    float       space_fuel;
    float       space_target_x, space_target_y;
    float       orbit_angle;
    int         landing_tick;

    // Weather (Liberation city: 0=clear, 1=rain, 2=fog)
    uint8_t     weather;

    // Movement
    uint32_t    move_cooldown;   // ticks until next movement allowed
    uint16_t    captive_move_fraction; /* Thousandths of the current cooldown tick. */

    // Crime system (Liberation)
    uint8_t     crime_level;     // 0-5, increases with crimes
    uint8_t     wanted;          // 0=no, 1=wanted by police

    // Bar mini-game
    uint8_t     bar_number;      // target number 1-10
    uint8_t     bar_guesses;     // attempts remaining

    // UI state
    int         selected_droid;  // 0-3
    uint8_t     captive_party_order[4]; /* CAPPO DS:8DBD, display slot to record. */
    bool        map_overlay;
    bool        paused;
} GameState;

void game_state_init(GameState *gs, GameType type, int mission);
bool game_state_new_mission(GameState *gs, int mission);
bool game_state_new_mission_seeded(GameState *gs, int mission, uint32_t seed);
/* Native Captive dungeon entry using the byte-exact GM.EXE generator (no DOSBox). */
bool game_state_new_captive_mission(GameState *gs, int planet);
bool game_state_new_captive_mission_with_params(GameState *gs, int planet,
                                                 uint16_t bx, uint16_t cx,
                                                 uint16_t dx);
/* Keep the campaign mission identifier separate from CAPPO's GM.EXE ax word.
 * This permits an authenticated generator handoff to retain values such as
 * ax=0x15 without treating that word as a campaign mission number. */
bool game_state_new_captive_mission_with_gm_params(
    GameState *gs, int mission, uint16_t ax, uint16_t bx, uint16_t cx,
    uint16_t dx);
/* Start at GM's landing marker after a CAPPO handoff. */
bool game_state_new_captive_mission_at_landing(
    GameState *gs, int mission, uint16_t ax, uint16_t bx, uint16_t cx,
    uint16_t dx);
/* Apply the verified marker/seed portion of a confirmed CAPPO return.
 * The caller must establish the return dispatch boundary first. */
bool game_state_apply_captive_navigation_return(GameState *gs,
    CaptiveNavigationPointSets *points, uint16_t point_index,
    uint16_t selector, uint16_t special_counter, uint16_t *marked_count,
    bool *seed_advanced);
/* Move one cardinal cell when the destination is inside the current level
 * and is not a wall or closed door. The game loop handles creature and puzzle
 * effects around this shared movement gate. */
/* Query the same movement gate without changing map flags or party state. */
/* Turn the party and discard any camera preview tied to its old facing. */
bool game_state_turn_party(GameState *gs, int quarter_turns);
bool game_state_can_move_party(const GameState *gs, int dx, int dy);
/* True for an adjacent native GM door openable from this side.
 * Occupancy is checked separately by the caller. */
bool game_state_can_enter_after_opening_door(const GameState *gs, int dx, int dy);
/* Open the adjacent GM door only from its encoded facing. */
bool game_state_captive_open_door(GameState *gs);
/* Select the generated computer panel directly ahead, when CAPPO is in
 * its phase-three dungeon. Returns the one-based panel index on success. */
bool game_state_captive_select_panel(GameState *gs, unsigned *selection);
bool game_state_move_party(GameState *gs, int dx, int dy);
/* Check both the stepped cell and any linked destination before committing. */
bool game_state_move_party_guarded(GameState *gs, int dx, int dy,
    bool (*blocked)(const void *context, int level, int x, int y), const void *context);
/* Until Captive's health fields are mapped, a connected chip identifies an
 * active droid when no health capacity is available. */
bool game_state_captive_droid_active(const Droid *droid);
bool game_state_captive_party_defeated(const GameState *gs);
/* Count damaged legs only when the legacy body slot is populated.
 * Unmapped Captive body slots start at zero and carry no health evidence. */
unsigned game_state_captive_known_leg_damage(const Droid *droid);
/* Native runtime movement requires an active droid with power. Legacy maps
 * retain their uninitialized-party behavior for compatibility. */
bool game_state_captive_party_has_power(const GameState *gs);
typedef enum {
    CAPTIVE_PICKUP_EMPTY,
    CAPTIVE_PICKUP_UNAVAILABLE,
    CAPTIVE_PICKUP_FULL,
    CAPTIVE_PICKUP_COLLECTED
} CaptivePickupResult;
/* Collect the item under the party into the selected active droid. */
CaptivePickupResult game_state_captive_collect_floor_item(GameState *gs);
bool game_state_captive_has_floor_component(const GameState *gs);
/* Relocate after the caller validates a teleport or rollback destination.
 * Keeps Captive's live map marker synchronized with the party position. */
bool game_state_relocate_party(GameState *gs, int x, int y);
/* Resolve the endpoint of entering a cell without changing the map or
 * retiring a link. The caller checks movement legality separately. */
void game_state_captive_step_endpoint(const GameState *gs, int x, int y,
                                      int *end_x, int *end_y);
/* Whether the generated dungeon's first waypoint has been visited. */
bool game_state_captive_return_ready(const GameState *gs);
/* Record CAPPO's north-edge dirty flag when the live return gate is reached. */
bool game_state_captive_mark_return_edge(GameState *gs);
/* Advance the phase-1 setup at its target using the next GM handoff. */
bool game_state_captive_setup_pending(const GameState *gs);
bool game_state_captive_advance_setup(GameState *gs);
/* True only at or cardinally adjacent to the generated landing marker. */
bool game_state_captive_near_landing(const GameState *gs);
/* Start a probe flight. Consumes the carried probe and returns the destination
 * type without changing discovery until the flight completes. */
bool game_state_begin_planet_probe(GameState *gs, unsigned droid, unsigned slot,
                                   uint8_t *marker_type);
/* CAPPO D7CC clears probe records when the navigation layout is rebuilt. */
void game_state_clear_navigation_probes(GameState *gs);
/* Drop a carried probe and immediately reveal its marker (diagnostic helper). */
bool game_state_drop_planet_probe(GameState *gs, unsigned droid, unsigned slot,
                                  uint8_t *marker_type);
/* Find the next carried probe in droid/slot order, wrapping at the end.
 * Pass -1 for both indices to start. Outputs are unchanged on failure. */
bool game_state_next_planet_probe(const GameState *gs, int *droid, int *slot);
/* Cycle displayed inventory slots in either direction, wrapping at the ends. */
bool game_state_cycle_planet_probe(const GameState *gs, int *droid, int *slot,
                                   int direction);
/* Advance the native input throttle by one game tick. */
void game_state_tick_move_cooldown(GameState *gs);
/* Advance the native Captive input throttle using elapsed host milliseconds. */
void game_state_update_native_move_cooldown(GameState *gs,
                                            GameMoveCooldownClock *clock,
                                            uint64_t now_ms);
/* Drain only the input throttle during a placement pause. The caller must
 * reanchor the clock when another modal or a focus loss intervenes. */
void game_state_update_placement_move_cooldown(GameState *gs,
                                               GameMoveCooldownClock *clock,
                                               uint64_t now_ms);
/* Advance the native dungeon's elapsed game ticks while play is active. */
void game_state_update_native_ticks(GameState *gs, GameNativeTickClock *clock,
                                    uint64_t now_ms);
/* Reanchor clock->initialized when changing rates. Rates are clamped to 1..8. */
void game_state_update_native_ticks_at_rate(GameState *gs, GameNativeTickClock *clock,
                                            uint64_t now_ms, unsigned rate);
/* Advance the retained dungeon while its probe map is displayed. */
void game_state_update_native_probe_ticks(GameState *gs, GameNativeTickClock *clock,
                                          uint64_t now_ms);
/* Import a complete CAPPO dungeon handoff from a caller-owned DOS memory
 * image. The decoder validates the original entry marker and GM parameters;
 * failure leaves the active game state unchanged. */
bool game_state_new_captive_dos_handoff(GameState *gs,
                                        const uint8_t *memory,
                                        size_t memory_size);
bool game_state_new_captive_dos_handoff_at(GameState *gs,
    const uint8_t *memory, size_t memory_size, uint16_t ds_segment);
/* Import an already-generated live CAPPO dungeon map from a caller-owned
 * runtime image. The active DS is explicit; unresolved GM inputs remain zero
 * and the current campaign mission is retained. */
bool game_state_new_captive_dos_snapshot(GameState *gs,
                                         const uint8_t *memory,
                                         size_t memory_size,
                                         uint16_t ds_segment);
bool game_state_change_floor(GameState *gs, int direction);
/* Resolve a stair destination without changing the party or map. */
bool game_state_floor_destination(const GameState *gs, int direction,
                                  int *level, int *x, int *y);
bool game_state_complete_mission(GameState *gs);

#endif
