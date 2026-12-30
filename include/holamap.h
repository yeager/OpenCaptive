#ifndef HOLAMAP_H
#define HOLAMAP_H

#include "game_state.h"
#include "captive_dos_map.h"
#include "captive_navigation.h"
#include "captive_navigation_points.h"
#include "captive_cappo_navigation_data.h"
#include <stdint.h>

#define HOLAMAP_WIDTH  256
#define HOLAMAP_HEIGHT 128
#define HOLAMAP_MAX_BASES 16

typedef struct {
    int x, y;
    bool revealed;
    bool destroyed;
} HolamapBase;

typedef struct {
    /* Surface/base fields remain zero until the original planet resources
     * are decoded. Zero means "not available", never a generated terrain. */
    uint8_t surface[HOLAMAP_HEIGHT][HOLAMAP_WIDTH];
    HolamapBase bases[HOLAMAP_MAX_BASES];
    int num_bases;
    int cursor_x, cursor_y;
    /* CAPPO's signed 16.16 ship coordinates, stored as raw 32-bit words. */
    uint32_t ship_world_x_16_16, ship_world_y_16_16;
    uint16_t ship_heading;
    /* CAPPO's independently verified view transform. The screen cursor is
     * fixed while the original arrow keys pan these map offsets. */
    CaptiveDosNavigationState navigation;
    /* Points generated from the current CAPPO navigation seed. */
    CaptiveNavigationPointSets navigation_points;
    bool navigation_points_valid;
    /* Coordinates baked into the local opening reference frame. */
    CaptiveNavigationPointSets reference_navigation_points;
    bool reference_navigation_points_valid;
    CaptiveDosNavigationRelativePoint eight_point_pattern[8];
    bool eight_point_pattern_valid;
    CaptiveCappoFixedLabel scale4_label;
    const CaptiveCappoNavigationLabels *navigation_labels;
    uint16_t six_point_pattern[CAPTIVE_DOS_NAV_SIX_POINT_PATTERN_COUNT];
    bool six_point_pattern_valid;
    /* Runtime symmetric D3F2 offsets for scales 0, 1, 2 and 4, decoded from
     * the authenticated local CAPPO image. The inner arrays are max-sized. */
    uint16_t symmetric_patterns[CAPTIVE_DOS_NAV_SYMMETRIC_PATTERN_SET_COUNT]
                               [CAPTIVE_DOS_NAV_SYMMETRIC_PATTERN_MAX_COUNT];
    bool symmetric_patterns_valid;
    /* D710's observed no-label continuation guard at the initial Mission 1
     * holomap state. Other states are not rendered by the native callback. */
    uint8_t navigation_symbol_mode;
    uint16_t navigation_symbol_limit;
    /* Original CAPPO point-table index selected as the current flight route.
     * 0xFFFF means that no route has been accepted yet. */
    uint16_t flight_target_index;
    uint32_t seed;
    uint16_t discovery_mask;
    /* A probe-focused marker follows zoom until the player pans manually. */
    uint8_t focused_discovery;
    /* Borrowed, verified GAMESCRN.PL5 pixels. The atlas owns this buffer. */
    const uint32_t *shell_pixels;
    /* Verified DOSBox-X frame captured from the original CAPPO holomap. */
    const uint8_t *reference_rgba;
    int reference_width, reference_height;
} Holamap;

/* Copy the navigation buttons from the verified ICONS.PL5 atlas onto a
 * 320x200 game-screen canvas. The center button belongs to GAMESCRN.PL5. */
bool holamap_draw_navigation_icons(uint32_t *framebuffer, int width, int height,
                                    const uint32_t *icons);
/* Copy the dungeon's movement, turn, sleep and utility buttons. */
bool holamap_draw_dungeon_control_icons(uint32_t *framebuffer, int width,
                                          int height, const uint32_t *icons);
/* Draw the four coloured party controls. Bar lengths are in pixels, 0 to 16. */
bool holamap_draw_dungeon_party_controls(uint32_t *framebuffer, int width, int height,
    const uint32_t *icons, const uint8_t health[4], const uint8_t energy[4],
    int selected_slot);
/* Set the optional 320x200 original game-screen shell. The caller retains
 * ownership and must clear it before freeing the atlas. */
void holamap_set_shell(Holamap *hm, const uint32_t *pixels);
void holamap_init(Holamap *hm, uint32_t mission_seed);
/* Center a pixel in the native 320x200 map work area using the same
 * four-pixel pan lattice as the keyboard controls. */
bool holamap_center_map_pixel(Holamap *hm, int canvas_x, int canvas_y);
bool holamap_contains_map_pixel(int canvas_x, int canvas_y);
/* Pan by a canvas drag displacement on the native four-pixel lattice.
 * Sub-step displacement is retained by the caller. */
bool holamap_drag_pan(Holamap *hm, int dx, int dy);
typedef struct {
    bool active, dragged;
    int x, y, applied_x, applied_y;
} HolamapDrag;
bool holamap_drag_begin(HolamapDrag *drag, int x, int y);
void holamap_drag_update(Holamap *hm, HolamapDrag *drag, int x, int y);
/* Finish a gesture. A click is valid only when released inside the map. */
bool holamap_drag_end(Holamap *hm, HolamapDrag *drag, bool on_canvas, int x, int y);
void holamap_set_navigation_points(
    Holamap *hm, const CaptiveNavigationPointSets *points);
void holamap_set_discovery_mask(Holamap *hm, uint16_t mask);
bool holamap_route_discovered(const Holamap *hm, uint16_t route);
/* Move the view toward a discovered marker at the current zoom. */
bool holamap_focus_discovery(Holamap *hm, uint8_t marker_type);
/* Zoom and pan to a specific discovered landing point. Leaves the view
 * unchanged if the point cannot pass CAPPO's landing gate. */
bool holamap_focus_landing_route(Holamap *hm, uint16_t point_index);
/* Restore the landing view on arrival, publishing the target only if the
 * cursor resolves to the requested route. Failure leaves the view unchanged. */
bool holamap_prepare_landing_view(Holamap *hm, uint16_t point_index);
/* Find a discovered route marker near a canvas pixel without changing the view.
 * The native reserved-destination indicator is selectable as route zero. */
bool holamap_pick_landing_route(const Holamap *hm, int canvas_x, int canvas_y,
                                uint16_t *point_index);
/* Browse discovered, selectable landing points in either direction. A zero
 * starting index begins at the corresponding end of the point table. */
bool holamap_focus_next_route(Holamap *hm, uint16_t after, bool reverse,
                              uint16_t *point_index);
void holamap_set_reference_navigation_points(
    Holamap *hm, const CaptiveNavigationPointSets *points);
/* Restore the view and its rendering state. Older saves lack the symbol gate
 * and use the observed gate for the restored zoom scale. */
void holamap_restore_view(Holamap *hm, uint16_t scale, uint16_t x, uint16_t y,
                          bool symbols_valid, uint8_t symbol_mode,
                          uint16_t symbol_limit);
void holamap_set_scale4_label(Holamap *hm, const CaptiveCappoFixedLabel *label);
/* The authenticated label data must outlive the holomap. */
void holamap_set_navigation_labels(Holamap *hm,
                                   const CaptiveCappoNavigationLabels *labels);
void holamap_set_eight_point_pattern(
    Holamap *hm, const CaptiveDosNavigationRelativePoint pattern[8]);
void holamap_set_six_point_pattern(
    Holamap *hm,
    const uint16_t pattern[CAPTIVE_DOS_NAV_SIX_POINT_PATTERN_COUNT]);
void holamap_set_symmetric_patterns(
    Holamap *hm,
    const uint16_t patterns[CAPTIVE_DOS_NAV_SYMMETRIC_PATTERN_SET_COUNT]
                           [CAPTIVE_DOS_NAV_SYMMETRIC_PATTERN_MAX_COUNT]);
/* Resolve the point currently under CAPPO's fixed map cursor. The returned
 * index uses CAPPO's 151-entry table numbering (0 is reserved). */
bool holamap_route_point_under_cursor(const Holamap *hm,
                                      uint16_t *point_index);
/* Apply CAPPO's original cursor-to-point conversion and typed marker DDEF
 * gate to one original point-table entry. */
bool holamap_landing_point_under_cursor(const Holamap *hm,
                                        uint16_t point_index);
/* Resolve the first matching point and apply CAPPO's typed landing gate. */
bool holamap_landing_target_under_cursor(const Holamap *hm,
                                         uint16_t *point_index);
/* Decode the selected landing point's CAPPO planet name and level.
 * A previously visited point has no LAND-LEV label in the original panel. */
bool holamap_landing_label(const Holamap *hm, char name[16],
                            uint8_t *level, bool *has_level);
typedef enum {
    HOLAMAP_TARGET_PLANET,
    HOLAMAP_TARGET_MOON,
    HOLAMAP_TARGET_STATION
} HolamapTargetKind;
typedef struct {
    HolamapTargetKind kind;
    char name[16];
    uint8_t level;
    bool has_level;
} HolamapTargetLabel;
/* Resolve the same target used by CAPPO's planet, moon and station panel. */
bool holamap_target_label(const Holamap *hm, HolamapTargetLabel *label);
/* Resolve the selected marker into CAPPO's surface and GM handoff words. */
bool holamap_landing_handoff_under_cursor(
    const Holamap *hm, uint16_t *point_index,
    CaptiveNavigationSurfaceSelection *selection,
    CaptiveNavigationGmHandoff *handoff);
/* Record an authentic route target at the fixed cursor. */
bool holamap_set_flight_target(Holamap *hm);
void holamap_set_reference_frame(Holamap *hm, const uint8_t *rgba,
                                 int width, int height);
/* Copy an authenticated original frame without drawing anything on top of it. */
void holamap_render_reference_frame(const uint8_t *rgba, int reference_width,
                                    int reference_height, uint32_t *framebuffer,
                                    int fb_width, int fb_height);
/* Apply one original navigation-arrow action to the real holomap cursor.
 * This changes input state only; it never creates surface or base data. */
void holamap_move_cursor(Holamap *hm, int dx, int dy);
/* Map an absolute point in CAPPO's verified 320x200 holomap frame to the
 * original cursor coordinates. Returns false outside the map panel. */
bool holamap_set_cursor_from_frame(Holamap *hm, int frame_x, int frame_y);
void holamap_center_cursor(Holamap *hm);
/* Apply one source-backed CAPPO map pan/zoom command to the native transform. */
void holamap_apply_navigation_action(Holamap *hm,
                                    CaptiveNavigationAction action);
void holamap_zoom_in(Holamap *hm);
void holamap_zoom_out(Holamap *hm);
void holamap_reveal_base(Holamap *hm, int base_idx);
void holamap_render(const Holamap *hm, uint32_t *framebuffer,
                    int fb_width, int fb_height);
/* Overlay the CAPPO probe polyline on the already rendered map. */
/* Draw CFDE's ship and optional phase-1/2 destination on the map work area. */
void holamap_render_flight_markers(const Holamap *hm,
    const CaptiveCappoFlightStyle *style, const CaptiveNavigationFlight *flight,
    uint32_t *framebuffer, int width, int height);
void holamap_render_landing_motion(const Holamap *hm,
    const CaptiveCappoFlightStyle *style, const CaptiveNavigationLandingMotion *motion,
    uint16_t heading, uint32_t *framebuffer, int width, int height);
void holamap_render_probe_reveal(const Holamap *hm,
    const CaptiveNavigationReveal *reveal, const CaptiveCappoRevealStyle *style,
    uint32_t *framebuffer, int fb_width, int fb_height);
/* Returns false when the current callback composition is unsupported. */
bool holamap_render_navigation_points(const Holamap *hm, uint32_t *framebuffer,
                                      int fb_width, int fb_height);

/* Render only the recovered CAPPO Mission 0001 point layers over the
 * original DOS VGA frame. Unsupported callback compositions fail closed. */
bool holamap_render_cappo_points(const uint8_t *memory, size_t memory_size,
                                 uint16_t ds_segment, uint16_t cs_segment,
                                 uint32_t *framebuffer, int fb_width,
                                 int fb_height);

#endif
