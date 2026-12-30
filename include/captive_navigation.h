#ifndef CAPTIVE_NAVIGATION_H
#define CAPTIVE_NAVIGATION_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "captive_navigation_points.h"

#define CAPTIVE_NAVIGATION_DIRECTION_THRESHOLD_COUNT 16u
#define CAPTIVE_NAVIGATION_ORBIT_TABLE_COUNT 64u
#define CAPTIVE_NAVIGATION_TRANSIT_STEP_THRESHOLD_COUNT 26u
#define CAPTIVE_NAVIGATION_ROUTE_POINT_COUNT 150u
#define CAPPO_NAVIGATION_CURSOR_X 72u
#define CAPPO_NAVIGATION_CURSOR_Y 56u

/* Format the map cursor in CAPPO's three-digit west/east and north/south
 * units. The coordinates are the raw navigation offsets at the given scale. */
bool captive_navigation_cursor_label(uint16_t x, uint16_t y, uint16_t scale,
                                      char output[10]);
/* D533 stores the clamped, scale-adjusted cursor back into the view. */
uint16_t captive_navigation_cursor_normalize(uint16_t cursor, uint16_t center,
                                             uint16_t scale);
/* A restored view must retain its coordinates after normalization. */
bool captive_navigation_view_valid(uint16_t scale, uint16_t x, uint16_t y);

static inline bool captive_navigation_symbol_gate_valid(uint8_t mode, uint16_t limit) {
    return (mode == 0u && limit == 0x95u) ||
           (mode == 0xFFu && (limit == 0x97u || limit == 0x1Fu || limit == 0x96u));
}

/* CAPPO's reveal routine selects the first undiscovered marker type. */
static inline bool captive_navigation_marker_discovered(uint16_t mask, uint8_t marker_type) {
    return marker_type >= 1u && marker_type <= 11u &&
           (mask & (uint16_t)(1u << (marker_type - 1u))) != 0u;
}
static inline bool captive_navigation_next_discovery(uint16_t mask, uint8_t *marker_type) {
    if (!marker_type) return false;
    for (uint8_t type = 1u; type <= 11u; ++type) {
        if (!captive_navigation_marker_discovered(mask, type)) {
            *marker_type = type;
            return true;
        }
    }
    return false;
}

/* E3C8 commits the selected marker when the reveal finishes. */
static inline bool captive_navigation_commit_discovery(uint16_t *mask, uint8_t marker_type) {
    uint8_t next;
    if (!mask || !captive_navigation_next_discovery(*mask, &next) || next != marker_type)
        return false;
    *mask |= (uint16_t)(1u << (marker_type - 1u));
    return true;
}

/* CAPPO E1A1/E386 reveal interpolation. Coordinates are raw 16.16 words. */
typedef struct {
    uint32_t x, y, step_x, step_y;
    uint16_t remaining;
    bool active;
} CaptiveNavigationReveal;

void captive_navigation_reveal_start(CaptiveNavigationReveal *reveal,
    uint16_t start_x, uint16_t start_y, uint16_t target_x, uint16_t target_y);
/* One original update performs up to 30 substeps. True signals completion. */
/* Verify that the remaining interpolation reaches the selected world point. */
bool captive_navigation_reveal_matches_target(const CaptiveNavigationReveal *reveal,
    uint16_t target_x, uint16_t target_y);
/* Verify that the checkpoint can be reached from an integer starting point
 * after a whole number of 30-substep updates. */
bool captive_navigation_reveal_reachable(const CaptiveNavigationReveal *reveal,
    uint16_t target_x, uint16_t target_y);
/* Check that the stored interpolation can originate from an integer point
 * and reach an integer destination after complete animation updates. The
 * caller must still check the actual selected destination. */
bool captive_navigation_reveal_consistent(const CaptiveNavigationReveal *reveal);
/* Also require a launch pixel inside the visible navigation window. */
bool captive_navigation_reveal_from_view(const CaptiveNavigationReveal *reveal,
    uint16_t target_x, uint16_t target_y, uint16_t scale, uint16_t view_x,
    uint16_t view_y);
bool captive_navigation_reveal_tick(CaptiveNavigationReveal *reveal);
/* E1C7/E1ED advance the landing marker once per frame. The two
 * animated states are 1 (approach) and 4 (final approach). */
typedef struct {
    uint32_t x, y, step_x, step_y;
    uint16_t remaining, state;
} CaptiveNavigationLandingMotion;
bool captive_navigation_landing_motion_start(CaptiveNavigationLandingMotion *motion,
    uint16_t state, uint16_t x, uint16_t y, uint16_t target_x, uint16_t target_y);
/* Returns true when E1ED changes state 1 to 2 or state 4 to 0. */
bool captive_navigation_landing_motion_tick(CaptiveNavigationLandingMotion *motion);
/* CAPPO DCF7 projects the reveal's integer coordinates into map pixels. */
bool captive_navigation_reveal_project(const CaptiveNavigationReveal *reveal,
    uint8_t scale, uint16_t offset_x, uint16_t offset_y,
    uint16_t style_x, uint16_t style_y, uint16_t *pixel_x, uint16_t *pixel_y);
/* CAPPO E2E4 scans the typed point records. Index zero denotes the
 * reserved point for the final mask entry. */
bool captive_navigation_reveal_target(const CaptiveNavigationPointSets *points,
    uint16_t mask, uint8_t *marker_type, uint16_t *point_index,
    uint16_t *encoded_index);
/* CAPPO DDC6/DDEF plots a clipped sequence into the 144x112 work map. */
typedef void (*CaptiveNavigationPixelWriter)(uint16_t x, uint16_t y, void *context);
void captive_navigation_reveal_line(uint16_t x0, uint16_t y0,
    uint16_t x1, uint16_t y1, CaptiveNavigationPixelWriter write_pixel, void *context);

typedef struct {
    /* Raw signed 16.16 deltas as used by CAPPO's transit loop. */
    uint32_t x;
    uint32_t y;
    uint16_t magnitude;
} CaptiveNavigationFixedVector;

typedef struct {
    /* CAPPO E036's remaining dominant-axis distance and adaptive update
     * cadence. `step_count` starts at 10 and can reach 26; `step_delay` starts
     * at 1. */
    uint16_t remaining;
    uint16_t step_count;
    uint16_t step_delay;
} CaptiveNavigationTransitSchedule;

/* CAPPO E240's normal surface selection. These are intermediate values
 * before the later GM.EXE handoff, which can transform them. */
typedef struct {
    uint16_t world_id;
    uint16_t route_word;
    uint16_t seed;
    uint16_t action;
    uint16_t point_index;
} CaptiveNavigationSurfaceSelection;

bool captive_navigation_surface_selection(
    uint16_t seed, uint16_t point_index, uint16_t surface_ordinal,
    uint16_t marker_type, uint8_t point_flags, CaptiveNavigationSurfaceSelection *out);

/* E2B5 accepts the reserved destination after ten marked returns. */
bool captive_navigation_reserved_world(uint16_t seed, uint16_t marked_count,
                                       uint16_t *world_id);

/* CAPPO 64A2..64D2 runs after the caller has passed the return-state
 * gates. The selector and special counter are the raw words at 9320/92F4.
 * Returns whether the navigation seed advanced. Point indices are one-based.
 * This models the marker and seed updates only, not the surrounding dispatcher.
 */
bool captive_navigation_apply_return(
    CaptiveNavigationPointSets *points, uint16_t point_index,
    uint16_t selector, uint16_t special_counter,
    uint16_t *marked_count, uint16_t *seed);

/* State words read or written by CAPPO's 6440 return dispatcher. The result
 * identifies the next original code boundary. Callers must handle the
 * external routines at that boundary before continuing.
 */
typedef struct {
    uint8_t dirty;             /* 9297 */
    uint16_t phase;            /* 8CFD */
    uint16_t context;          /* 8D75 */
    uint16_t return_phase;     /* 931E */
    uint16_t selector;         /* 9320 */
    uint16_t special_counter;  /* 92F4 */
    uint16_t point_index;      /* 92E4 */
    uint16_t marked_count;     /* 92F0 */
    uint16_t seed;             /* 92E0 */
    uint16_t result;           /* 92F6 */
    uint16_t route_aux;        /* 92E2 */
} CaptiveNavigationReturnState;

typedef enum {
    CAPTIVE_RETURN_SELECT = 0x6524,
    CAPTIVE_RETURN_REFRESH = 0x6483,
    CAPTIVE_RETURN_CLEAR_CONTEXT = 0x6480,
    CAPTIVE_RETURN_RESET = 0x64EE,
    CAPTIVE_RETURN_WAIT = 0x64F9,
    CAPTIVE_RETURN_REENTER = 0x6500,
    CAPTIVE_RETURN_INVALID = 0
} CaptiveNavigationReturnBoundary;

CaptiveNavigationReturnBoundary captive_navigation_return_dispatch(
    CaptiveNavigationPointSets *points, CaptiveNavigationReturnState *state);

/* CAPPO 4520..4546 advances setup phase 1 to phase 3 when the party
 * reaches the setup target, unless return phase 4 is active. */
bool captive_navigation_arrived(uint16_t phase, uint16_t return_phase,
                                uint16_t player_x, uint16_t player_y,
                                uint16_t target_x, uint16_t target_y);

/* CAPPO 6500 resumes setup with phase 1, then copies the setup position
 * into the party position and starts return phase 4. The caller supplies
 * the position produced by the external 54FD setup routine. */
typedef struct {
    uint16_t phase, return_phase, countdown;
    uint16_t player_x, player_y;
} CaptiveNavigationReentryState;
void captive_navigation_finish_reentry(CaptiveNavigationReentryState *state,
                                       uint16_t setup_x, uint16_t setup_y);

/* CAPPO 4610 advances the return animation before calling its map routines.
 * The caller handles the indicated map operation at each boundary. */
typedef struct {
    uint16_t phase, countdown;
} CaptiveNavigationReturnClock;

typedef enum {
    CAPTIVE_RETURN_TICK_IDLE,
    CAPTIVE_RETURN_TICK_ENTRY,
    CAPTIVE_RETURN_TICK_FRAME,
    CAPTIVE_RETURN_TICK_STEP
} CaptiveNavigationReturnTick;

CaptiveNavigationReturnTick captive_navigation_return_tick(
    CaptiveNavigationReturnClock *clock, uint16_t *frame);
/* CAPPO's forward-cell click gate at 6F53..7151. The input adapter supplies
 * the original command byte and canvas coordinates. */
bool captive_navigation_return_start(CaptiveNavigationReturnClock *clock,
    uint16_t phase, uint8_t command, int canvas_x, int canvas_y, uint8_t cell);

/* Resolve the adjacent cell in native facing order (north, east, south, west).
 * The packed position uses the low byte for X and high byte for Y. */
bool captive_navigation_return_target(int party_x, int party_y, unsigned facing,
                                       uint16_t *position);

/* Apply the raw map changes at the return-entry boundary (462E..4687).
 * Rendering remains the caller's responsibility. The map is 64 by 32 bytes. */
bool captive_navigation_return_entry_map(uint8_t *map, size_t size, uint16_t target);
/* CAPPO 985C opens the camera cell when its raw code is 22 or 23.
 * The caller performs the subsequent drawing and interaction callbacks. */
bool captive_navigation_return_view_open(uint8_t *map, size_t size,
                                         uint16_t target, bool *opened);
/* CAPPO 98E3 selects a neighboring camera position before drawing. */
/* CAPPO 9972 builds ten projection rows for the current view depth.
 * Tables are supplied from the authenticated runtime image. */
void captive_navigation_projection_rows(uint16_t depth,
    const uint8_t shifts[10], const uint8_t offsets[10],
    const uint8_t limits[10], uint8_t rows[10]);

bool captive_navigation_camera_step(uint16_t player, uint16_t target,
                                    uint16_t *camera);

typedef enum {
    CAPTIVE_RETURN_STEP_INVALID,
    CAPTIVE_RETURN_STEP_MOVED,
    CAPTIVE_RETURN_STEP_FINISHED
} CaptiveNavigationReturnStep;

/* CAPPO 46DD..4733. Tables are the live words at 5E18 (12 words),
 * 7C8F (16 bytes), and 7C9F (8 words). Auxiliary data includes the
 * 32-byte offset used by 4764. Rendering is performed by the caller. */
CaptiveNavigationReturnStep captive_navigation_return_map_step(
    uint8_t *map, size_t map_size, const uint8_t *aux, size_t aux_size,
    const uint16_t direction_words[12], const uint8_t quadrant[16],
    const uint16_t special_words[8], uint16_t *position);

/* Check that the fixed auxiliary-map path reaches the finishing branch. */
bool captive_navigation_return_path_valid(uint16_t position, const uint8_t *aux,
    size_t aux_size, const uint16_t directions[12], const uint8_t quadrant[16],
    const uint16_t special[8]);

typedef struct {
    uint16_t ax, bx, cx, dx;
} CaptiveNavigationGmHandoff;

/* Reserved selection leaves CAPPO's previous route word unchanged. */
bool captive_navigation_reserved_handoff(uint16_t seed, uint16_t marked_count,
    uint16_t previous_route_word, CaptiveNavigationGmHandoff *handoff);

/* CAPPO 4520 promotes a phase-1 setup at its target and invokes GM again.
 * The selected point and world words remain unchanged during this handoff. */
bool captive_navigation_setup_handoff(
    uint16_t phase, uint16_t return_phase, uint16_t player_x, uint16_t player_y,
    uint16_t target_x, uint16_t target_y, uint16_t point_index,
    const CaptiveNavigationGmHandoff *current, CaptiveNavigationGmHandoff *next);

/* CAPPO 6524 writes these words before entering setup at 54FD.
 * The caller handles that setup and the subsequent position update. */
typedef struct {
    uint16_t phase, return_phase, pending_action, context_word;
    uint8_t redraw;
} CaptiveNavigationSelectionState;
bool captive_navigation_dispatch_selection(
    CaptiveNavigationSelectionState *state, uint16_t world_id);

/* CA03 chooses the GM selector after setup, including the zero-point case. */
bool captive_navigation_gm_mode(uint16_t phase, uint16_t point_index,
                                uint16_t *effective_phase, uint16_t *selector);

/* Translate an accepted E240 surface selection into the four GM inputs
 * carried by CAPPO's C9D9 child handoff. */
bool captive_navigation_gm_handoff(
    const CaptiveNavigationSurfaceSelection *selection,
    CaptiveNavigationGmHandoff *handoff);

/* Recover the selected point from the saved GM words. Reject ambiguous
 * wrapped route words and mismatched point metadata. */
bool captive_navigation_handoff_route(
    const CaptiveNavigationPointSets *points,
    const CaptiveNavigationGmHandoff *handoff, uint16_t *route_index);
bool captive_navigation_handoff_matches_route(
    const CaptiveNavigationPointSets *points,
    const CaptiveNavigationGmHandoff *handoff, uint16_t route_index);

/* CAPPO's linked-leg route state. This model is isolated from rendering and
 * only advances when called with the authenticated tables from the local EXE. */
typedef struct {
    bool active;
    bool orbit_leg_active;
    uint16_t phase;
    uint16_t route_index;
    uint16_t orbit_angle;
    uint16_t heading;
    uint16_t target_heading;
    int16_t point_x;
    int16_t point_y;
    int16_t target_x;
    int16_t target_y;
    uint32_t ship_x_16_16;
    uint32_t ship_y_16_16;
    CaptiveNavigationFixedVector vector;
    CaptiveNavigationTransitSchedule schedule;
} CaptiveNavigationFlight;

bool captive_navigation_flight_start(
    CaptiveNavigationFlight *flight, uint16_t route_index,
    const CaptiveNavigationPointSets *points,
    const uint16_t direction_thresholds[
        CAPTIVE_NAVIGATION_DIRECTION_THRESHOLD_COUNT]);
bool captive_navigation_flight_start_from(
    CaptiveNavigationFlight *flight, uint16_t route_index,
    const CaptiveNavigationPointSets *points,
    const uint16_t direction_thresholds[CAPTIVE_NAVIGATION_DIRECTION_THRESHOLD_COUNT],
    uint32_t ship_x_16_16, uint32_t ship_y_16_16, uint16_t heading);
/* Confirm that a saved flight belongs to the restored point table. */
bool captive_navigation_flight_matches_points(const CaptiveNavigationFlight *flight,
    const CaptiveNavigationPointSets *points);
/* Check the target against the orbit table after validating the route point. */
bool captive_navigation_flight_matches_target(const CaptiveNavigationFlight *flight,
    const uint16_t orbit_table[CAPTIVE_NAVIGATION_ORBIT_TABLE_COUNT]);
/* Validate the turn target at stationary phases and alignment at transit phases. */
bool captive_navigation_flight_matches_direction(const CaptiveNavigationFlight *flight,
    const uint16_t thresholds[CAPTIVE_NAVIGATION_DIRECTION_THRESHOLD_COUNT]);
/* A failed update leaves the flight checkpoint unchanged. */
bool captive_navigation_flight_update(
    CaptiveNavigationFlight *flight,
    const uint16_t direction_thresholds[
        CAPTIVE_NAVIGATION_DIRECTION_THRESHOLD_COUNT],
    const uint16_t step_thresholds[
        CAPTIVE_NAVIGATION_TRANSIT_STEP_THRESHOLD_COUNT],
    const uint16_t orbit_table[CAPTIVE_NAVIGATION_ORBIT_TABLE_COUNT]);
/* Schedule flight updates at CAPPO's measured cadence. Long host stalls
 * discard excess ticks so the interface remains responsive. */
unsigned captive_navigation_flight_ticks_due(uint64_t *last_ms, uint64_t now_ms);
/* Persist the sub-update phase without persisting a host clock timestamp. */
uint8_t captive_navigation_tick_fraction(uint64_t last_ms, uint64_t now_ms);
uint64_t captive_navigation_reanchor_ticks(uint64_t now_ms, uint8_t fraction);
/* Accumulate high-resolution wheel motion into at most eight zoom steps. */
int captive_navigation_wheel_steps(float *remainder, float delta);

/* Native GAME SCRN coordinates for the visible navigation button regions in
 * the original 320x200 frame. These rectangles provide native UI hit targets;
 * they do not establish CAPPO's DOS mouse hitboxes or input mapping. Callers
 * perform window-to-canvas scaling separately.
 */
typedef enum {
    CAPTIVE_NAV_ACTION_NONE = 0,
    CAPTIVE_NAV_ACTION_ORBIT,
    CAPTIVE_NAV_ACTION_LAND,
    CAPTIVE_NAV_ACTION_ZOOM_OUT,
    CAPTIVE_NAV_ACTION_ZOOM_IN,
    CAPTIVE_NAV_ACTION_PYRAMID,
    CAPTIVE_NAV_ACTION_UP,
    CAPTIVE_NAV_ACTION_DOWN,
    CAPTIVE_NAV_ACTION_LEFT,
    CAPTIVE_NAV_ACTION_RIGHT,
} CaptiveNavigationAction;

typedef enum {
    CAPTIVE_NAV_NONE = 0,
    CAPTIVE_NAV_UP,
    CAPTIVE_NAV_DOWN,
    CAPTIVE_NAV_LEFT,
    CAPTIVE_NAV_RIGHT,
} CaptiveNavigationDirection;

CaptiveNavigationDirection captive_navigation_direction_at(int x, int y);
CaptiveNavigationAction captive_navigation_action_at(int x, int y);
/* Return the original XT make scan consumed by CAPPO for this control. */
uint8_t captive_navigation_scan_for_action(CaptiveNavigationAction action);

/* Apply CAPPO's 32-bit fixed-point position update primitive. Its transit
 * loop subtracts a signed 16.16 delta from the raw coordinate words using
 * 16-bit SUB/SBB arithmetic, which is modulo 2^32. */
void captive_navigation_subtract_fixed_delta(uint32_t *position,
                                             uint32_t delta);
/* Apply one CAPPO E036 transit update using the 26-word table decoded from
 * the player's local CAPPO.EXE. Returns false for invalid state/table inputs;
 * `arrived` is set when the original movement budget underflows. */
bool captive_navigation_transit_advance(
    CaptiveNavigationTransitSchedule *schedule,
    uint32_t *position_x_16_16, uint32_t *position_y_16_16,
    uint32_t vector_x_16_16, uint32_t vector_y_16_16,
    const uint16_t thresholds[CAPTIVE_NAVIGATION_TRANSIT_STEP_THRESHOLD_COUNT],
    bool *arrived);
/* Port CAPPO's DB A0 direction quantizer. The original threshold words are
 * supplied by the authenticated local CAPPO image rather than embedded here. */
uint16_t captive_navigation_direction_code(
    int16_t current_x, int16_t current_y, int16_t target_x, int16_t target_y,
    const uint16_t thresholds[CAPTIVE_NAVIGATION_DIRECTION_THRESHOLD_COUNT]);
/* Apply one CAPPO DFE3 two-unit heading update. `aligned` corresponds to the
 * original low-byte equality branch that advances the route phase. */
bool captive_navigation_angle_advance(uint16_t *current, uint16_t target,
                                      bool *aligned);
/* Port CAPPO's DDEF signed 16.16 normalized-vector calculation. */
/* Check the normalized 16.16 shape used by a prepared transit. */
bool captive_navigation_vector_valid(const CaptiveNavigationFixedVector *vector);
/* Verify a prepared vector against the target and reconstructed leg origin. */
bool captive_navigation_flight_matches_vector(const CaptiveNavigationFlight *flight);
void captive_navigation_vector_16_16(int16_t current_x, int16_t current_y,
                                    int16_t target_x, int16_t target_y,
                                    CaptiveNavigationFixedVector *vector);

/* Convert relative host motion into CAPPO's discrete pointer actions. The
 * remainder is caller-owned so sub-step motion is preserved between SDL
 * events; no game coordinate is created by this helper. Events exceeding
 * the output capacity discard excess whole steps and retain the fraction.
 * Nonfinite inputs leave the remainder unchanged. */
int captive_navigation_quantize_motion(float *remainder, float delta,
                                       float threshold,
                                       CaptiveNavigationAction negative,
                                       CaptiveNavigationAction positive,
                                       CaptiveNavigationAction *actions,
                                       int action_capacity);

/* CAPPO D681's four pairs of runtime syllable tables. The bytes are
 * supplied by the local executable and are never embedded in the engine. */
typedef struct {
    uint8_t syllables[4][32];
    char fixed[16];
} CaptiveNavigationLabelTables;

/* Generate the D681 label for its DX argument and live 92E0 word. */
bool captive_navigation_label_generate(const CaptiveNavigationLabelTables *tables,
                                       uint16_t seed, uint16_t label_code,
                                       char output[16]);

#endif
