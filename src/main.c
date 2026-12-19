#include "opencaptive.h"
#include "captive_navigation_grid.h"
#ifdef __APPLE__
#include <TargetConditionals.h>
#endif
#include "renderer.h"
#include "game_state.h"
#include "start_menu.h"
#include "hud.h"
#include "anm_decoder.h"
#include "pl5_decoder.h"
#include "combat.h"
#include "map_gen.h"
#include "save_load.h"
#include "save_thumbnail.h"
#include "save_paths.h"
#include "texture_atlas.h"
#include "captive_data.h"
#include "captive_dos_map_load.h"
#include "captive_navigation.h"
#include "captive_scene_assets.h"
#include "holamap.h"
#include "music.h"
#include "cdda_player.h"
#include "speech.h"
#include "puzzle.h"
#include "sound.h"
#include "adlib_data.h"
#include "shop.h"
#include "inventory.h"
#include "xp_level.h"
#include "droid_ui.h"
#include "droid_damage.h"
#include "terminal.h"
#include "sfx.h"
#include "data_vfs.h"
#include "captive_amiga_data.h"
#include "sha256.h"
#include "png_loader.h"
#include "liberation_data.h"
#include "liberation_citygen.h"
#include "liberation_citygen_grid.h"
#include "liberation_city_nav.h"
#include "liberation_building_interact.h"
#include "liberation_descriptions.h"
#include "liberation_city_text.h"
#include "liberation_bar.h"
#include "liberation_viewport_3d.h"
#include "liberation_save.h"
#include "liberation_combat.h"
#include "liberation_plotgen.h"
#include "amos_sprite.h"
#include "dos_vga_reference.h"
#include "captive_space_nav.h"
#include "captive_keyboard.h"
#include "captive_iris.h"
#include "captive_landing_event.h"
#include "captive_direction.h"
#include "captive_cappo_descriptors.h"
#include "captive_dos_runtime.h"
#include "captive_cappo_navigation_data.h"
#include "captive_dungeon_bridge.h"
#include "captive_password_dialog.h"
#include "captive_emulator.h"
#include "viewport.h"
#include "frame_compare.h"
#include "custom_features.h"
#include "i18n.h"
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <stdlib.h>
#include <math.h>
#include <sys/stat.h>
#include <time.h>
#if !defined(_WIN32) && !defined(__ANDROID__) && !(defined(__APPLE__) && TARGET_OS_IPHONE)
#include <sys/types.h>
#include <sys/wait.h>
#endif


/* A negative slot denotes the unnumbered save. */
static int quicksave_slot = -1;
/* A dialog selection becomes the quick slot only after successful I/O. */
static int captive_dialog_previous_slot = -2;

static void captive_finish_dialog_io(bool success) {
    if (captive_dialog_previous_slot == -2) return;
    if (!success) quicksave_slot = captive_dialog_previous_slot;
    captive_dialog_previous_slot = -2;
}
static char app_save_directory[SAVE_DIRECTORY_MAX];
static bool pause_settings_active;
static int cmd_difficulty = 1;
static int fade_alpha = 0;
static int fade_direction = 0;
static GameStateMode fade_target = STATE_GAME;
static uint32_t menu_idle_ticks;
static int loading_frames;
static GameStateMode post_story_mode = STATE_DROID_CONFIG;
/* Captive can open the same shop from active gameplay or from the mission
 * Holomap.  Keep the caller state so Escape never drops the player into the
 * previous mission after shopping from the Holomap. */
static GameStateMode shop_return_mode = STATE_GAME;
static Holamap captive_holamap;
static CaptiveNavigationPointSets captive_navigation_points;
static bool captive_navigation_points_valid;
static uint16_t captive_initial_navigation_seed;
static CaptiveNavigationPoint captive_navigation_displacements[
    CAPTIVE_NAVIGATION_POINT_B_VARIANT_COUNT];
static CaptiveDosNavigationRelativePoint captive_navigation_eight_pattern[8];
static bool captive_navigation_eight_pattern_valid;
static CaptiveCappoScale5Label captive_scale5_label;
static CaptiveCappoFixedLabel captive_scale4_label;
static CaptiveCappoNavigationLabels captive_navigation_labels;
static uint16_t captive_navigation_six_pattern[
    CAPTIVE_DOS_NAV_SIX_POINT_PATTERN_COUNT];
static bool captive_navigation_six_pattern_valid;
static uint16_t captive_navigation_symmetric_patterns[
    CAPTIVE_DOS_NAV_SYMMETRIC_PATTERN_SET_COUNT]
    [CAPTIVE_DOS_NAV_SYMMETRIC_PATTERN_MAX_COUNT];
static bool captive_navigation_symmetric_patterns_valid;
static CaptiveDosNavigationCallbacks captive_navigation_set_a_callbacks;
static CaptiveDosNavigationCallbacks captive_navigation_set_b_callbacks;
static CaptiveCappoTransitTables captive_transit_tables;
static bool captive_transit_tables_valid;
static CaptiveCappoStartingEnergy captive_starting_energy[4];
static bool captive_starting_energy_valid;
static bool captive_audio_tables_ready;
static int captive_probe_droid = -1;
static int captive_probe_slot = -1;
static bool captive_probe_dungeon_overlay = false;
static bool captive_probe_dragging;

static void captive_apply_starting_energy(GameState *gs) {
    if (!gs || !captive_starting_energy_valid) return;
    for (size_t i = 0; i < 4u; ++i) {
        gs->droids[i].energy = (int16_t)(captive_starting_energy[i].current_8_8 >> 8);
        gs->droids[i].energy_max = (int16_t)(captive_starting_energy[i].maximum_8_8 >> 8);
    }
}

static void captive_init_native_state(GameState *gs) {
    game_state_init(gs, GAME_CAPTIVE, 1);
    /* The native Captive save's seed stores the raw CAPPO navigation seed. */
    gs->mission_seed = captive_initial_navigation_seed;
    captive_apply_starting_energy(gs);
}
static CaptiveNavigationFlight captive_native_flight;
static bool captive_native_flight_active;
static uint64_t captive_input_reset_generation;
static uint64_t captive_native_flight_update_ms;
static CaptiveNavigationReveal captive_native_reveal;
static CaptiveCappoRevealStyle captive_reveal_style;
static CaptiveCappoFlightStyle captive_flight_style;
static Holamap captive_reveal_destination;
static uint64_t captive_reveal_update_ms;
static unsigned char *captive_holamap_reference;
static int captive_holamap_reference_width;
static int captive_holamap_reference_height;
static unsigned char *captive_orbit_reference;
static int captive_orbit_reference_width;
static int captive_orbit_reference_height;
static unsigned char *captive_landing_reference;
static int captive_landing_reference_width;
static int captive_landing_reference_height;
static unsigned char *captive_landed_dungeon_reference;
static int captive_landed_dungeon_reference_width;
static int captive_landed_dungeon_reference_height;
static bool captive_landed_reference_active;
static CaptiveEmulatorSession captive_live_session;
static bool captive_live_session_active;
static bool captive_external_runtime_launched;
/* CAPPO's manual assigns the cursor keys to the holomap pointer. SDL mouse
 * motion is translated to those same original scans; no local map position
 * is maintained. */
static float captive_live_mouse_dx;
static float captive_live_mouse_dy;
/* CAPPO's holomap pointer moves in discrete keyboard steps. Keep fractional
 * host motion until one complete step is available; this preserves the
 * original control model without injecting a guessed INT 33 position. */
#define CAPTIVE_MOUSE_STEP_PIXELS 12.0f
/* CAPPO keeps the holomap visible after ORBIT while it records the route.
 * This flag is only an input-phase marker; it contains no generated
 * destination or movement data. */
static bool captive_flight_path_set;
/* Set only after CAPPO has returned the authenticated in-orbit VGA frame.
 * Selecting ORBIT or waiting locally is not enough to enable LAND. */
static bool captive_orbit_arrived;
/* LAND is a request; CAPPO must publish the real transition frame before
 * OpenCaptive changes phase. */
static bool captive_landing_requested;
static uint64_t captive_landing_failure_until_ms;
static const char *captive_landing_failure_label;
static bool captive_native_flight_checkpoint_valid(const CaptiveNavigationFlight *flight) {
    return captive_transit_tables_valid &&
        captive_navigation_flight_matches_target(flight, captive_transit_tables.orbit_table) &&
        captive_navigation_flight_matches_direction(flight, captive_transit_tables.direction_thresholds);
}

/* CAPPO's pyramid control centers on the live 98C6:98C8 / 98CA:98CC
 * position words used by the transit routine. Keep the map view in sync. */
static void captive_native_publish_flight_position(GameState *gs) {
    captive_holamap.ship_world_x_16_16 = captive_native_flight.ship_x_16_16;
    captive_holamap.ship_world_y_16_16 = captive_native_flight.ship_y_16_16;
    captive_holamap.ship_heading = captive_native_flight.heading;
    if (gs) {
        gs->captive_ship_x_16_16 = captive_native_flight.ship_x_16_16;
        gs->captive_ship_y_16_16 = captive_native_flight.ship_y_16_16;
        gs->captive_ship_heading = captive_native_flight.heading;
    }
}

/* Drop every native arrival token when returning to the map. A new ORBIT
 * command must establish a new route before LAND can be used again. */
static void captive_native_clear_flight(void) {
    captive_native_flight_active = false;
    captive_native_flight_update_ms = 0u;
    captive_orbit_arrived = false;
    captive_flight_path_set = false;
    captive_landing_requested = false;
    captive_landing_failure_until_ms = 0u;
    captive_holamap.flight_target_index = UINT16_MAX;
    memset(&captive_native_flight, 0, sizeof(captive_native_flight));
}

/* Both transit and orbit use the flight model. Drop its token if either
 * surface can no longer advance, keeping the last published ship position. */
static void captive_native_abort_navigation(GameState *gs) {
    captive_native_clear_flight();
    gs->mode = STATE_HOLAMAP;
    /* Held flight controls must be released before acting on the map. */
    ++captive_input_reset_generation;
}

static bool captive_native_cancel_flight(GameState *gs) {
    if (!gs || gs->game_type != GAME_CAPTIVE || gs->mode != STATE_SPACE_FLIGHT ||
        captive_live_session_active || !captive_native_flight_active) return false;
    captive_native_abort_navigation(gs);
    return true;
}

/* The native Captive dungeon deliberately skips the old compatibility game
 * tick, but its movement throttle still needs a real 60 Hz clock. */
static GameMoveCooldownClock captive_native_move_clock;
static GameNativeTickClock captive_native_tick_clock;
/* A modal may open and close between simulation frames, including after a
 * host suspension. Discard its elapsed wall time at the close boundary. */
static void captive_reanchor_modal_clocks(uint64_t now) {
    captive_native_tick_clock.initialized = false;
    captive_native_tick_clock.last_update_ms = now;
    captive_native_move_clock.initialized = false;
    captive_native_move_clock.last_update_ms = now;
    captive_native_move_clock.tick_millis = 0u;
    captive_native_flight_update_ms = now;
    captive_reveal_update_ms = now;
}
static GameStateMode help_return_mode = STATE_GAME;
/* Help consumes its closing input. A held key must not also move the
 * party or pan the map on the first frame back in play. */
static void captive_close_help(GameState *gs) {
    gs->mode = help_return_mode;
    if (gs->game_type == GAME_CAPTIVE && !captive_live_session_active) {
        ++captive_input_reset_generation;
        captive_reanchor_modal_clocks(SDL_GetTicks());
    }
}
/* Authenticated local CAPPO module and transient dungeon workspace. */
static uint8_t *captive_runtime_module;
static size_t captive_runtime_module_size;
static CaptivePasswordDialog captive_password_dialog;
static CaptiveDungeonBridge *captive_dungeon_bridge;
/* Reused by the single-threaded SDL simulation between idle ticks. */
static CaptiveDungeonBridge *captive_idle_bridge_checkpoint;
/* Keep the original CAPPO timer moving after ORBIT has been requested.  The
 * timer belongs to DOSBox-X; this timestamp only throttles WAIT commands so
 * the host UI does not flood the live FIFO. */
static uint32_t captive_last_transit_wait_ms;
/* Optional caller-owned CAPPO memory image.  This is a diagnostic/runtime
 * bridge only: when present, Captive's viewport is decoded from the exact
 * DOSBox-X memory image and never falls back to map_gen or a generated scene. */
static uint8_t *captive_dos_memory;
static bool captive_dos_memory_active;
static bool captive_dos_runtime_reported;

static uint8_t *load_captive_dos_dump(const char *dump_path);
static bool captive_find_navigation_runtime_segment(
    const uint8_t *memory, size_t memory_size, uint16_t *ds_segment);

static void msg_push(const char *text, uint32_t color);

/* Analysis dumps default to CAPPO's documented 0x0E3F layout. A managed live
 * session replaces this only after its complete point and callback tables
 * uniquely identify the relocated runtime data segment. */
static uint16_t captive_dos_ds_segment = 0x0E3F;
static uint16_t captive_dos_source_bank_segment = 0x0824;
static uint64_t captive_dos_dump_mtime_ns;

static bool captive_native_land(GameState *gs, Automap *automap_state,
                                CreatureList *creatures,
                                PuzzleList *puzzles, const char **failure);
static bool captive_request_holamap_orbit(GameState *gs);
static bool captive_native_request_land(GameState *gs, Automap *automap_state,
                                        CreatureList *creatures, PuzzleList *puzzles);
static void game_handle_input(GameState *gs, const SDL_Event *event,
                              Automap *automap_state);
static bool captive_route_check_save_roundtrip(
    const GameState *gs, const CreatureList *creatures, const PuzzleList *puzzles,
    uint16_t index);
static bool captive_flight_save_check(const GameState *gs,
    const CaptiveNavigationFlight *flight, const CreatureList *actors,
    const PuzzleList *puzzles, uint16_t index, const char *directory);

static bool captive_native_flight_sweep(const GameState *gs,
    const CreatureList *actors, const PuzzleList *puzzles) {
    if (!captive_navigation_points_valid || !captive_transit_tables_valid) return false;
    const char *save_directory = getenv("OPEN_CAPTIVE_FLIGHT_SWEEP_SAVE_DIR");
    unsigned checkpoints = 0u;
    uint32_t ship_x = 0x00008000u, ship_y = 0x00008000u;
    uint16_t heading = 0x0040u;
    unsigned routes = 0u, updates = 0u;
    for (unsigned visit = 0u; visit < 2u * (CAPTIVE_NAVIGATION_ROUTE_POINT_COUNT + 1u); ++visit) {
        uint16_t route = (uint16_t)(visit <= CAPTIVE_NAVIGATION_ROUTE_POINT_COUNT
            ? visit : 2u * CAPTIVE_NAVIGATION_ROUTE_POINT_COUNT + 1u - visit);
        if (!route && !captive_holamap.navigation_points.reserved_valid) continue;
        CaptiveNavigationFlight flight;
        if (!captive_navigation_flight_start_from(&flight, route,
                &captive_holamap.navigation_points, captive_transit_tables.direction_thresholds,
                ship_x, ship_y, heading)) return false;
        unsigned tick = 0u;
        unsigned saved_phases = 0u;
        for (; flight.phase != 6u && tick < 10000u; ++tick) {
            if (save_directory && *save_directory && !(saved_phases & (1u << flight.phase))) {
                if (!captive_flight_save_check(gs, &flight, actors, puzzles, route, save_directory))
                    return false;
                saved_phases |= 1u << flight.phase;
                ++checkpoints;
            }
            if (!captive_navigation_flight_matches_points(&flight, &captive_holamap.navigation_points) ||
                !captive_native_flight_checkpoint_valid(&flight) ||
                !captive_navigation_flight_update(&flight, captive_transit_tables.direction_thresholds,
                    captive_transit_tables.step_thresholds, captive_transit_tables.orbit_table)) {
                fprintf(stderr, "Flight sweep failed at route %u tick %u\n", route, tick);
                return false;
            }
        }
        if (flight.phase != 6u) {
            fprintf(stderr, "Flight sweep timed out at route %u\n", route);
            return false;
        }
        if (save_directory && *save_directory) {
            if (!captive_flight_save_check(gs, &flight, actors, puzzles, route, save_directory))
                return false;
            ++checkpoints;
        }
        /* Verify a complete orbit before using the ship as the next origin. */
        unsigned orbit_tick = 0u;
        bool wrapped = false;
        bool saved_orbit_leg = false, saved_orbit_midpoint = false;
        for (; orbit_tick < 10000u && !wrapped; ++orbit_tick) {
            uint16_t previous_angle = flight.orbit_angle;
            if (!captive_navigation_flight_update(&flight, captive_transit_tables.direction_thresholds,
                    captive_transit_tables.step_thresholds, captive_transit_tables.orbit_table) ||
                !captive_native_flight_checkpoint_valid(&flight)) {
                fprintf(stderr, "Flight sweep orbit failed at route %u\n", route);
                return false;
            }
            if (save_directory && *save_directory && flight.orbit_leg_active) {
                bool *saved = flight.orbit_angle >= 0x80u ? &saved_orbit_midpoint : &saved_orbit_leg;
                if (!*saved) {
                    if (!captive_flight_save_check(gs, &flight, actors, puzzles, route, save_directory))
                        return false;
                    *saved = true;
                    ++checkpoints;
                }
            }
            wrapped = flight.orbit_angle < previous_angle;
        }
        if (!wrapped) {
            fprintf(stderr, "Flight sweep orbit timed out at route %u\n", route);
            return false;
        }
        if (save_directory && *save_directory && (!saved_orbit_leg || !saved_orbit_midpoint)) {
            fprintf(stderr, "Flight sweep missed orbit checkpoints at route %u\n", route);
            return false;
        }
        ship_x = flight.ship_x_16_16;
        ship_y = flight.ship_y_16_16;
        heading = flight.heading;
        ++routes;
        updates += tick + orbit_tick;
    }
    printf("Native flight sweep passed: %u route visits, %u updates, %u save checkpoints\n",
           routes, updates, checkpoints);
    return routes == 2u * (CAPTIVE_NAVIGATION_ROUTE_POINT_COUNT +
        (captive_holamap.navigation_points.reserved_valid ? 1u : 0u));
}

/* Route diagnostics exercise walking after the same chip/name connection
 * used by the native panel. These names exist only in the check process. */
static bool captive_check_connect_party(GameState *gs) {
    static const char *const names[4] = {"CHECK 1", "CHECK 2", "CHECK 3", "CHECK 4"};
    if (!gs) return false;
    for (unsigned i = 0u; i < 4u; ++i)
        if (!captive_droid_connect_chip(&gs->droids[i], 0u, names[i])) return false;
    return true;
}

static bool captive_native_route_check(GameState *gs,
                                       Automap *automap_state,
                                       CreatureList *creatures,
                                       PuzzleList *puzzles);
/* Keep the final help instruction inside the original 200-pixel canvas. */
static int captive_help_line_y(size_t index, size_t count, int height) {
    int step = 14;
    if (count > 1u && step * (count - 1u) > (size_t)(height - 42))
        step = (height - 42) / (int)(count - 1u);
    return 30 + (int)index * step;
}

static bool captive_flow_help_pixels(const uint32_t *pixels) {
    unsigned title = 0u, body = 0u;
    for (int y = 5; y < 25; ++y)
        for (int x = 0; x < CAPTIVE_ORIGINAL_WIDTH; ++x)
            if (pixels[y * CAPTIVE_ORIGINAL_WIDTH + x] == 0xFFFFFF44u) ++title;
    for (int y = 30; y < 165; ++y)
        for (int x = 0; x < CAPTIVE_ORIGINAL_WIDTH; ++x)
            if (pixels[y * CAPTIVE_ORIGINAL_WIDTH + x] == 0xFFCCCCCCu) ++body;
    return title > 10u && body > 20u;
}

static bool captive_flow_help_footer_pixels(const uint32_t *pixels) {
    unsigned body = 0u;
    for (int y = 180; y < 197; ++y)
        for (int x = 0; x < CAPTIVE_ORIGINAL_WIDTH; ++x)
            if (pixels[y * CAPTIVE_ORIGINAL_WIDTH + x] == 0xFFCCCCCCu) ++body;
    return body > 20u;
}

static bool captive_flow_push_keys(const SDL_Keycode *keys, size_t count) {
    for (size_t i = 0; i < count; ++i) {
        SDL_Event event = {0};
        event.type = SDL_EVENT_KEY_DOWN;
        event.key.key = keys[i];
        if (!SDL_PushEvent(&event)) return false;
    }
    return true;
}

static bool captive_flow_push_key_repeat(SDL_Keycode key) {
    SDL_Event event = {0};
    event.type = SDL_EVENT_KEY_DOWN;
    event.key.key = key;
    event.key.repeat = true;
    return SDL_PushEvent(&event);
}

/* The text must remain valid until SDL has dispatched the event. */
static bool captive_flow_push_text(const char *text) {
    SDL_Event event = {0};
    event.type = SDL_EVENT_TEXT_INPUT;
    event.text.text = text;
    return SDL_PushEvent(&event);
}

/* Push a canvas click through the same window scaling as real input. */
static bool captive_flow_canvas_button_event(const OpenCaptiveRenderer *renderer,
                                             float canvas_x, float canvas_y,
                                             uint8_t button, SDL_Event *out) {
    if (!out || !renderer || !renderer->window || !renderer->renderer) return false;
    int window_w = 0, window_h = 0, output_w = 0, output_h = 0;
    if (!SDL_GetWindowSize(renderer->window, &window_w, &window_h) ||
        !SDL_GetRenderOutputSize(renderer->renderer, &output_w, &output_h) ||
        window_w <= 0 || window_h <= 0 || output_w <= 0 || output_h <= 0 ||
        renderer->texture_width <= 0 || renderer->texture_height <= 0 ||
        renderer->canvas_width <= 0 || renderer->canvas_height <= 0)
        return false;

    float scale_x = (float)output_w / (float)renderer->texture_width;
    float scale_y = (float)output_h / (float)renderer->texture_height;
    float scale = scale_x < scale_y ? scale_x : scale_y;
    if (renderer->integer_scaling && scale >= 1.0f &&
        renderer->canvas_width <= 640 && renderer->canvas_height <= 400)
        scale = (float)(int)scale;
    if (!(scale > 0.0f)) return false;

    /* Match renderer_present's stretched widescreen upload, including HD
     * textures, before converting output pixels to window points. */
    float texture_x = canvas_x * (float)renderer->texture_width / renderer->canvas_width;
    float texture_y = canvas_y * (float)renderer->texture_height / renderer->canvas_height;
    if (renderer->crt_curvature && renderer->texture_width > 1 &&
        renderer->texture_height > 1) {
        /* Invert the CRT sampling transform to inject a click on the visible
         * control. The renderer maps output pixels to source pixels. */
        float target_x = 2.0f * texture_x / (renderer->texture_width - 1) - 1.0f;
        float target_y = 2.0f * texture_y / (renderer->texture_height - 1) - 1.0f;
        float nx = target_x, ny = target_y;
        for (unsigned i = 0; i < 16u; ++i) {
            nx = target_x / (1.0f + 0.12f * ny * ny);
            ny = target_y / (1.0f + 0.12f * nx * nx);
        }
        texture_x = (nx + 1.0f) * (renderer->texture_width - 1) / 2.0f;
        texture_y = (ny + 1.0f) * (renderer->texture_height - 1) / 2.0f;
    }
    float output_x = (output_w - renderer->texture_width * scale) / 2.0f +
                     texture_x * scale;
    float output_y = (output_h - renderer->texture_height * scale) / 2.0f +
                     texture_y * scale;

    SDL_Event event = {0};
    event.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    event.button.windowID = SDL_GetWindowID(renderer->window);
    event.button.button = button;
    event.button.down = true;
    event.button.clicks = 1;
    event.button.x = output_x * (float)window_w / (float)output_w;
    event.button.y = output_y * (float)window_h / (float)output_h;
    *out = event;
    return true;
}

static bool captive_flow_push_canvas_button(const OpenCaptiveRenderer *renderer,
                                             float canvas_x, float canvas_y,
                                             uint8_t button) {
    SDL_Event event;
    if (!captive_flow_canvas_button_event(renderer, canvas_x, canvas_y, button, &event) ||
        !SDL_PushEvent(&event)) return false;
    event.type = SDL_EVENT_MOUSE_BUTTON_UP;
    event.button.down = false;
    return SDL_PushEvent(&event);
}

static bool captive_flow_push_canvas_wheel(const OpenCaptiveRenderer *renderer,
                                           float x, float y, float delta) {
    SDL_Event position, event = {0};
    if (!captive_flow_canvas_button_event(renderer, x, y, SDL_BUTTON_LEFT, &position))
        return false;
    event.type = SDL_EVENT_MOUSE_WHEEL;
    event.wheel.windowID = position.button.windowID;
    event.wheel.mouse_x = position.button.x;
    event.wheel.mouse_y = position.button.y;
    event.wheel.y = delta;
    event.wheel.direction = SDL_MOUSEWHEEL_NORMAL;
    return SDL_PushEvent(&event);
}

/* Exercise marker picking over the actual mission table without changing play. */
static bool captive_flow_check_marker_picks(const Holamap *map) {
    if (!map || !map->navigation_points_valid) return false;
    unsigned checked = 0u;
    for (unsigned index = 1u; index <= CAPTIVE_NAVIGATION_ROUTE_POINT_COUNT; ++index) {
        Holamap view = *map;
        if (!holamap_focus_landing_route(&view, (uint16_t)index)) continue;
        bool a = index <= CAPTIVE_NAVIGATION_POINT_A_COUNT;
        size_t i = a ? index - 1u : index - CAPTIVE_NAVIGATION_POINT_A_COUNT - 1u;
        CaptiveNavigationPoint p = a ? view.navigation_points.set_a[i]
                                     : view.navigation_points.set_b[i];
        CaptiveDosNavigationMapPoint point = {.world_x = p.x, .world_y = p.y};
        CaptiveDosNavigationScreenPoint projected;
        if (!captive_dos_navigation_points_project(&point, 1u, &view.navigation,
                &projected, 1u)) return false;
        if (!projected.visible) continue;
        uint16_t picked;
        if (!holamap_pick_landing_route(&view,
                CAPTIVE_NAVIGATION_FRAME_LEFT + projected.x,
                CAPTIVE_NAVIGATION_FRAME_TOP + projected.y, &picked) || !holamap_focus_landing_route(&view, picked) ||
            !holamap_landing_point_under_cursor(&view, picked)) return false;
        ++checked;
    }
    if (checked) printf("Native marker picking checked %u visible routes\n", checked);
    return checked != 0u;
}

static bool captive_flow_push_canvas_drag(const OpenCaptiveRenderer *renderer,
                                          float x0, float y0, float x1, float y1) {
    SDL_Event start, end, motion = {0};
    if (!captive_flow_canvas_button_event(renderer, x0, y0, SDL_BUTTON_LEFT, &start) ||
        !captive_flow_canvas_button_event(renderer, x1, y1, SDL_BUTTON_LEFT, &end))
        return false;
    motion.type = SDL_EVENT_MOUSE_MOTION;
    motion.motion.windowID = end.button.windowID;
    motion.motion.state = SDL_BUTTON_LMASK;
    motion.motion.x = end.button.x;
    motion.motion.y = end.button.y;
    end.type = SDL_EVENT_MOUSE_BUTTON_UP;
    end.button.down = false;
    return SDL_PushEvent(&start) && SDL_PushEvent(&motion) && SDL_PushEvent(&end);
}

static bool captive_flow_push_canvas_click(const OpenCaptiveRenderer *renderer,
                                            float canvas_x, float canvas_y) {
    return captive_flow_push_canvas_button(renderer, canvas_x, canvas_y,
                                            SDL_BUTTON_LEFT);
}

/* Find a pixel inside the requested native iris corner, then map its canvas
 * center back through the same letterbox/HiDPI transform used for real mouse
 * input.  The flow verifier therefore exercises the SDL event path rather
 * than calling the iris state machine directly. */
static bool captive_iris_canvas_point(const GameState *gs, int target_x, int target_y,
                                      unsigned target_corner, int *canvas_x, int *canvas_y) {
    if (!gs || !canvas_x || !canvas_y || target_corner >= 4u) return false;
    for (int y = 0; y < CAPTIVE_ORIGINAL_HEIGHT; ++y) {
        for (int x = 0; x < CAPTIVE_ORIGINAL_WIDTH; ++x) {
            int map_x, map_y;
            unsigned corner;
            if (!captive_iris_corner_at(x, y, &corner) || corner != target_corner) continue;
            if (viewport_iris_button_at(gs, x, y, &map_x, &map_y, &corner) &&
                map_x == target_x && map_y == target_y &&
                corner == target_corner) {
                *canvas_x = x;
                *canvas_y = y;
                return true;
            }
        }
    }
    return false;
}

static bool captive_flow_push_iris_click(const OpenCaptiveRenderer *renderer,
                                         const GameState *gs,
                                         int target_x, int target_y,
                                         unsigned target_corner) {
    int x, y;
    if (!renderer || !renderer->window || !renderer->renderer ||
        !captive_iris_canvas_point(gs, target_x, target_y, target_corner, &x, &y))
        return false;
    return captive_flow_push_canvas_click(renderer, (float)x + 0.5f, (float)y + 0.5f);
}

static uint64_t captive_dos_dump_stamp(const struct stat *st) {
    if (!st) return 0;
#if defined(__APPLE__)
    return (uint64_t)st->st_mtimespec.tv_sec * 1000000000ULL +
           (uint64_t)st->st_mtimespec.tv_nsec;
#elif defined(_WIN32)
    /* MSVC's struct _stat exposes second-resolution st_mtime only.  The
     * scanner still invalidates correctly on Windows; the nanosecond scale
     * keeps the stamp comparable with POSIX builds without reading a
     * non-existent st_mtim member. */
    return (uint64_t)st->st_mtime * 1000000000ULL;
#else
    return (uint64_t)st->st_mtim.tv_sec * 1000000000ULL +
           (uint64_t)st->st_mtim.tv_nsec;
#endif
}

/* A live CAPPO handoff is accepted only when the reloaded DOS VGA surface is
 * an authenticated checkpoint captured from the original runtime. This is
 * deliberately a complete 320x200 pixel comparison: a timer, a guessed
 * memory offset, or a compatibility state must never advance navigation. */
static bool captive_dos_memory_matches_frame(const uint8_t *memory,
                                             const uint8_t *reference,
                                             int reference_width,
                                             int reference_height) {
    if (!memory || !reference || reference_width != DOS_VGA_FRAME_WIDTH ||
        reference_height != DOS_VGA_FRAME_HEIGHT) {
        return false;
    }

    uint32_t pixels[DOS_VGA_FRAME_SIZE];
    if (!dos_vga_reference_decode(memory, DOS_VGA_MEMORY_SIZE, pixels,
                                  DOS_VGA_FRAME_SIZE)) {
        return false;
    }
    for (size_t i = 0; i < DOS_VGA_FRAME_SIZE; ++i) {
        const uint8_t *pixel = reference + i * 4U;
        uint32_t expected = ((uint32_t)pixel[3] << 24) |
                            ((uint32_t)pixel[0] << 16) |
                            ((uint32_t)pixel[1] << 8) |
                            (uint32_t)pixel[2];
        if (pixels[i] != expected) return false;
    }
    return true;
}

static bool captive_dos_memory_matches_orbit_frame(const uint8_t *memory) {
    return captive_dos_memory_matches_frame(
        memory, captive_orbit_reference, captive_orbit_reference_width,
        captive_orbit_reference_height);
}

/* Orbit uses its own authenticated surface. The holomap renderer may also
 * compose navigation points, which belong only on the navigation surface. */
static bool captive_render_orbit_reference(uint32_t *pixels, int width, int height) {
    if (!pixels || !captive_orbit_reference || captive_orbit_reference_width <= 0 ||
        captive_orbit_reference_height <= 0 || width <= 0 || height <= 0)
        return false;
    holamap_render_reference_frame(captive_orbit_reference,
        captive_orbit_reference_width, captive_orbit_reference_height,
        pixels, width, height);
    return true;
}

/* Draw a native surround when the optional orbit frame is unavailable. */
static void captive_render_orbit_surround(uint32_t *pixels, int width, int height) {
    const uint32_t background = 0xff080c10u, border = 0xff405060u;
    for (int i = 0; i < width * height; ++i) pixels[i] = background;
    for (int x = 1; x < width - 1; ++x) {
        pixels[width + x] = border;
        pixels[(height - 2) * width + x] = border;
    }
    for (int y = 1; y < height - 1; ++y) {
        pixels[y * width + 1] = border;
        pixels[y * width + width - 2] = border;
    }
    for (int x = 155; x < width - 5; ++x) {
        pixels[34 * width + x] = border;
        pixels[147 * width + x] = border;
    }
    for (int y = 35; y < 147; ++y) {
        pixels[y * width + 155] = border;
        pixels[y * width + width - 6] = border;
    }
    for (int x = 2; x <= 147; ++x) {
        pixels[34 * width + x] = border;
        pixels[147 * width + x] = border;
    }
    for (int y = 35; y < 147; ++y) {
        pixels[y * width + 2] = border;
        pixels[y * width + 147] = border;
    }
}

/* Orbit accepts the same map pan and zoom controls as the holomap. Refresh
 * its interactive map panel while retaining the surrounding orbit frame. */
static bool captive_render_native_orbit(uint32_t *pixels, int width, int height) {
    static uint32_t map_pixels[CAPTIVE_ORIGINAL_WIDTH * CAPTIVE_ORIGINAL_HEIGHT];
    if (!pixels || width != CAPTIVE_ORIGINAL_WIDTH || height != CAPTIVE_ORIGINAL_HEIGHT)
        return false;
    if (!captive_render_orbit_reference(pixels, width, height))
        captive_render_orbit_surround(pixels, width, height);
    Holamap map = captive_holamap;
    /* A map without navigation points may leave the destination untouched. */
    for (int i = 0; i < width * height; ++i) map_pixels[i] = 0xff000000u;
    if (!map.reference_rgba) {
        holamap_render(&map, map_pixels, width, height);
    } else if (!holamap_render_navigation_points(&map, map_pixels, width, height))
        holamap_render(&map, map_pixels, width, height);
    for (int y = 35; y < 147; ++y)
        memcpy(pixels + y * width + 3, map_pixels + y * width + 3,
               144u * sizeof(*pixels));
    return true;
}

static bool captive_dos_memory_matches_landed_frame(const uint8_t *memory) {
    return captive_dos_memory_matches_frame(
        memory, captive_landed_dungeon_reference,
        captive_landed_dungeon_reference_width,
        captive_landed_dungeon_reference_height);
}

static bool captive_dos_memory_has_arrived_route(const uint8_t *memory) {
    CaptiveDosFlightWords flight;
    return captive_dos_flight_words_decode(
               memory, DOS_VGA_MEMORY_SIZE, captive_dos_ds_segment, &flight) &&
           captive_dos_flight_route_arrived(&flight);
}

static void captive_holamap_reset(GameState *gs);


static void captive_accept_live_frame(GameState *gs,
                                      const uint8_t *memory) {
    if (!gs || gs->game_type != GAME_CAPTIVE || !memory ||
        !captive_live_session_active)
        return;
    bool orbit_frame_matches = captive_dos_memory_matches_orbit_frame(memory);
    bool live_route_arrived = captive_flight_path_set &&
        gs->mode == STATE_SPACE_FLIGHT &&
        captive_dos_memory_has_arrived_route(memory);
    if ((gs->mode == STATE_GAME || gs->mode == STATE_SPACE_FLIGHT ||
         (gs->mode == STATE_HOLAMAP && captive_flight_path_set)) &&
        (orbit_frame_matches || live_route_arrived)) {
        captive_landed_reference_active = false;
        captive_orbit_arrived = true;
        captive_flight_path_set = false;
        gs->mode = STATE_ORBIT;
        printf("CAPPO orbit state authenticated from DOSBox-X %s\n",
               live_route_arrived ? "route phase and destination" : "VGA");
    } else if (captive_landing_requested &&
               (gs->mode == STATE_ORBIT || gs->mode == STATE_LANDING) &&
               captive_dos_memory_matches_frame(
                   memory, captive_landing_reference,
                   captive_landing_reference_width,
                   captive_landing_reference_height)) {
        captive_landing_requested = false;
        captive_orbit_arrived = true;
        gs->mode = STATE_LANDING;
        printf("CAPPO landing transition authenticated from DOSBox-X VGA\n");
    } else if ((gs->mode == STATE_GAME || gs->mode == STATE_LANDING) &&
               captive_dos_memory_matches_landed_frame(memory)) {
        captive_landed_reference_active = true;
        captive_orbit_arrived = false;
        captive_landing_requested = false;
        if (gs->mode == STATE_LANDING) gs->mode = STATE_GAME;
        printf("CAPPO landed state authenticated from DOSBox-X VGA\n");
    }
}

#if defined(_WIN32) || defined(__ANDROID__) || (defined(__APPLE__) && TARGET_OS_IPHONE)
static bool captive_start_live_session(const char *data_path, GameState *gs) {
    (void)data_path;
    (void)gs;
    return false;
}
#else
static bool captive_start_live_session(const char *data_path, GameState *gs) {
    if (!data_path || !gs || captive_live_session_active) return false;

    OpenCaptiveConfig saved_config = gs->config;
    memset(&captive_live_session, 0, sizeof(captive_live_session));
    captive_live_session.process_id = -1;
    captive_live_session.command_fd = -1;
    if (!captive_emulator_session_start(data_path, &captive_live_session))
        return false;
    captive_live_session_active = true;

    /* The expect harness runs CAPTIVE.BAT and advances CAPPO to its genuine
     * mission map before it publishes the first full DOS memory image. Give
     * it up to 60 seconds; a failed/closed emulator is cleaned up below. */
    uint32_t started = SDL_GetTicks();
    while (!captive_emulator_session_dump_ready(&captive_live_session) &&
           SDL_GetTicks() - started < 60000U) {
        int status = 0;
        pid_t child = waitpid((pid_t)captive_live_session.process_id,
                              &status, WNOHANG);
        if (child == (pid_t)captive_live_session.process_id) {
            captive_live_session.process_id = -1;
            break;
        }
        SDL_Delay(50);
    }
    uint8_t *memory = captive_emulator_session_dump_ready(
                          &captive_live_session)
                          ? load_captive_dos_dump(captive_live_session.dump_path)
                          : NULL;
    if (!memory) {
        captive_emulator_session_stop(&captive_live_session);
        captive_live_session_active = false;
        return false;
    }

    free(captive_dos_memory);
    captive_dos_memory = memory;
    captive_dos_memory_active = true;
    captive_dos_runtime_reported = false;
    captive_dos_ds_segment = CAPTIVE_DOS_DGROUP_SEGMENT;
    uint16_t runtime_ds = 0;
    if (captive_find_navigation_runtime_segment(
            memory, DOS_VGA_MEMORY_SIZE, &runtime_ds)) {
        captive_dos_ds_segment = runtime_ds;
        printf("Resolved live CAPPO navigation segment from authenticated point and callback tables: DS:%04X\n",
               runtime_ds);
    } else {
        printf("Could not uniquely resolve live CAPPO navigation segment; phase and dungeon import checks remain disabled\n");
    }
    struct stat dump_stat;
    captive_dos_dump_mtime_ns =
        stat(captive_live_session.dump_path, &dump_stat) == 0
            ? captive_dos_dump_stamp(&dump_stat) : 0;
    captive_landed_reference_active = false;
    captive_orbit_arrived = false;
    captive_flight_path_set = false;
    captive_landing_requested = false;
    captive_init_native_state(gs);
    gs->config = saved_config;
    gs->mode = STATE_HOLAMAP;
    captive_holamap_reset(gs);
    captive_accept_live_frame(gs, memory);
    printf("Started authentic Captive session in embedded DOSBox-X bridge\n");
    return true;
}
#endif


static bool captive_isolated_landing;
static bool captive_isolated_orbit_available;
static bool captive_edge_recovery;
static int captive_isolated_x, captive_isolated_y;
static uint32_t captive_isolated_seed;

/* Build the map presentation without clearing a live dungeon or flight. */
static void captive_holamap_prepare(const GameState *gs) {
    uint32_t mission_seed = gs->mission_seed;
    uint16_t discovery_mask = gs->captive_discovery_mask;
    holamap_init(&captive_holamap, mission_seed);
    if ((gs->mode == STATE_HOLAMAP || gs->mode == STATE_SPACE_FLIGHT ||
         gs->mode == STATE_ORBIT) && gs->num_levels == 0 &&
        gs->captive_view_valid && gs->captive_view_scale <= 8u) {
        holamap_restore_view(&captive_holamap, gs->captive_view_scale,
            gs->captive_view_x, gs->captive_view_y,
            gs->captive_view_symbols_valid != 0u, gs->captive_view_symbol_mode,
            gs->captive_view_symbol_limit);
    }
    captive_holamap.ship_world_x_16_16 = gs->captive_ship_x_16_16;
    captive_holamap.ship_world_y_16_16 = gs->captive_ship_y_16_16;
    captive_holamap.ship_heading = gs->captive_ship_heading;
    holamap_set_discovery_mask(&captive_holamap, discovery_mask);
    if (captive_navigation_points_valid && mission_seed <= UINT16_MAX) {
        CaptiveNavigationPointSets points;
        bool generated = gs->captive_navigation_snapshot.valid
            ? captive_navigation_points_restore(&gs->captive_navigation_snapshot,
                captive_navigation_displacements, &points)
            : captive_navigation_points_generate((uint16_t)mission_seed,
                captive_navigation_displacements, &points);
        if (generated)
            holamap_set_navigation_points(&captive_holamap, &points);
    }
    if ((gs->mode == STATE_HOLAMAP || gs->mode == STATE_SPACE_FLIGHT ||
         gs->mode == STATE_ORBIT) && gs->num_levels == 0 &&
        gs->captive_view_valid && captive_holamap.navigation_points_valid &&
        captive_navigation_marker_discovered(discovery_mask,
                                             gs->captive_view_focused_discovery))
        captive_holamap.focused_discovery = gs->captive_view_focused_discovery;
    if (captive_navigation_points_valid)
        holamap_set_reference_navigation_points(&captive_holamap,
                                                &captive_navigation_points);
    if (captive_scale5_label.valid)
        holamap_set_scale5_label(&captive_holamap, &captive_scale5_label);
    if (captive_scale4_label.valid)
        holamap_set_scale4_label(&captive_holamap, &captive_scale4_label);
    holamap_set_navigation_labels(&captive_holamap, &captive_navigation_labels);
    /* These drawing patterns are static CAPPO module data. */
    if (captive_navigation_eight_pattern_valid)
        holamap_set_eight_point_pattern(&captive_holamap,
                                        captive_navigation_eight_pattern);
    if (captive_navigation_six_pattern_valid)
        holamap_set_six_point_pattern(&captive_holamap,
                                      captive_navigation_six_pattern);
    if (captive_navigation_symmetric_patterns_valid)
        holamap_set_symmetric_patterns(
            &captive_holamap, captive_navigation_symmetric_patterns);
    if (captive_holamap_reference) {
        holamap_set_reference_frame(&captive_holamap,
                                    captive_holamap_reference,
                                    captive_holamap_reference_width,
                                    captive_holamap_reference_height);
    }
}

static void captive_holamap_reset(GameState *gs) {
    bool dungeon_reveal = gs->mode == STATE_GAME && gs->captive_runtime_active &&
                          gs->captive_saved_reveal.active;
    memset(&captive_native_reveal, 0, sizeof(captive_native_reveal));
    /* A dungeon reveal is presentation layered over a restored dungeon.
     * Keep its recovery flags and authenticated orbit token intact. */
    if (!dungeon_reveal) {
        captive_isolated_landing = false;
        captive_isolated_orbit_available = false;
        captive_edge_recovery = false;
        captive_native_clear_flight();
    }
    captive_probe_droid = captive_probe_slot = -1;
    captive_probe_dungeon_overlay = false;
    captive_holamap_prepare(gs);
    if (dungeon_reveal && captive_native_flight.active && captive_native_flight.phase == 6u)
        captive_holamap.flight_target_index = captive_native_flight.route_index;
    if (dungeon_reveal && gs->captive_view_valid) {
        holamap_restore_view(&captive_holamap, gs->captive_view_scale,
            gs->captive_view_x, gs->captive_view_y, gs->captive_view_symbols_valid != 0u,
            gs->captive_view_symbol_mode, gs->captive_view_symbol_limit);
        captive_holamap.focused_discovery = gs->captive_view_focused_discovery;
    }
    if ((dungeon_reveal || (gs->mode == STATE_HOLAMAP && gs->num_levels == 0)) &&
        gs->captive_saved_reveal.active && captive_holamap.navigation_points_valid) {
        captive_native_reveal = gs->captive_saved_reveal;
        captive_reveal_destination = captive_holamap;
        holamap_set_discovery_mask(&captive_reveal_destination, gs->captive_reveal_mask);
        holamap_restore_view(&captive_reveal_destination, gs->captive_reveal_scale,
            gs->captive_reveal_x, gs->captive_reveal_y, true,
            gs->captive_reveal_symbol_mode, gs->captive_reveal_symbol_limit);
        captive_reveal_destination.focused_discovery = gs->captive_reveal_focus;
        captive_reveal_update_ms = SDL_GetTicks();
        if (dungeon_reveal) {
            captive_probe_dungeon_overlay = true;
            gs->mode = STATE_HOLAMAP;
        }
    }
    memset(&gs->captive_saved_reveal, 0, sizeof(gs->captive_saved_reveal));
    if ((gs->mode == STATE_HOLAMAP || gs->mode == STATE_SPACE_FLIGHT ||
         gs->mode == STATE_ORBIT) && gs->num_levels == 0 &&
        gs->captive_saved_orbit_valid) {
        CaptiveNavigationFlight flight = gs->captive_saved_orbit;
        gs->captive_saved_orbit_valid = 0u;
        gs->mode = STATE_HOLAMAP; /* Fall back safely if the route cannot be restored. */
        if (captive_transit_tables_valid && captive_holamap.navigation_points_valid &&
            holamap_route_discovered(&captive_holamap, flight.route_index) &&
            captive_navigation_flight_matches_points(&flight, &captive_holamap.navigation_points) &&
            captive_native_flight_checkpoint_valid(&flight)) {
            captive_native_flight = flight;
            captive_holamap.flight_target_index = flight.route_index;
            captive_native_flight_update_ms = SDL_GetTicks();
            captive_native_publish_flight_position(gs);
            captive_orbit_arrived = flight.phase == 6u;
            captive_native_flight_active = flight.phase != 6u;
            gs->mode = flight.phase == 6u ? STATE_ORBIT : STATE_SPACE_FLIGHT;
        } else
            msg_push(_("Unable to verify the loaded route."), 0xFFFFFF44);
    }
}

static void captive_load_audio_tables(const DataVFS *vfs) {
    // Load the FM tables only from the verified local driver.
    static bool ready = false;
    if (!ready) {
        size_t driver_size = 0;
        uint8_t *driver = vfs_find_sha256(vfs,
            "d77feb1bf2a38474c77a9e5b169722439a003b78a61f442e1651525245800824",
            &driver_size);
        ready = captive_adlib_data_load(driver, driver_size);
        captive_audio_tables_ready = ready;
        if (!ready)
            fprintf(stderr, "Local Captive AdLib driver unavailable; FM audio disabled.\n");
        free(driver);
    }

}

static void captive_load_reference_frames(const char *data_path);

static void captive_load_navigation_points(const DataVFS *vfs) {
    free(captive_runtime_module);
    captive_runtime_module = NULL;
    captive_runtime_module_size = 0u;
    memset(&captive_reveal_style, 0, sizeof(captive_reveal_style));
    memset(&captive_flight_style, 0, sizeof(captive_flight_style));
    if (vfs) captive_load_reference_frames(vfs->data_path);
    captive_load_audio_tables(vfs);
    captive_starting_energy_valid = false;
    captive_navigation_points_valid = false;
    captive_initial_navigation_seed = 0u;
    memset(captive_navigation_displacements, 0,
           sizeof(captive_navigation_displacements));
    captive_navigation_eight_pattern_valid = false;
    memset(&captive_scale5_label, 0, sizeof(captive_scale5_label));
    memset(&captive_scale4_label, 0, sizeof(captive_scale4_label));
    memset(&captive_navigation_labels, 0, sizeof(captive_navigation_labels));
    captive_navigation_six_pattern_valid = false;
    captive_navigation_symmetric_patterns_valid = false;
    captive_transit_tables_valid = false;
    memset(&captive_navigation_set_a_callbacks, 0,
           sizeof(captive_navigation_set_a_callbacks));
    memset(&captive_navigation_set_b_callbacks, 0,
           sizeof(captive_navigation_set_b_callbacks));
    memset(&captive_navigation_points, 0, sizeof(captive_navigation_points));
    memset(captive_navigation_eight_pattern, 0,
           sizeof(captive_navigation_eight_pattern));
    memset(captive_navigation_six_pattern, 0,
           sizeof(captive_navigation_six_pattern));
    memset(captive_navigation_symmetric_patterns, 0,
           sizeof(captive_navigation_symmetric_patterns));
    memset(&captive_transit_tables, 0, sizeof(captive_transit_tables));
    size_t exe_size = 0;
    /* The menu accepts authenticated content regardless of archive names.
     * Use the same identity for the native navigation loader. */
    uint8_t *exe = vfs_find_sha256(vfs, captive_boot_source_hashes[0],
                                   &exe_size);
    if (!exe) {
        (void)captive_cappo_descriptors_load(NULL, 0u);
        return;
    }
    uint8_t *module = NULL;
    size_t module_size = 0u;
    if (captive_cappo_load_module_from_exe(exe, exe_size, &module, &module_size)) {
        (void)captive_cappo_descriptors_load(module, module_size);
        captive_runtime_module = module;
        captive_runtime_module_size = module_size;
        (void)captive_cappo_reveal_style_from_module(module, module_size,
                                                     &captive_reveal_style);
        (void)captive_cappo_flight_style_from_module(module, module_size,
                                                     &captive_flight_style);
    } else {
        (void)captive_cappo_descriptors_load(NULL, 0u);
    }
    captive_starting_energy_valid = captive_cappo_starting_energy_from_exe(
        exe, exe_size, captive_starting_energy);
    uint16_t seed = 0;
    CaptiveNavigationPoint displacements[
        CAPTIVE_NAVIGATION_POINT_B_VARIANT_COUNT];
    uint8_t pixel_masks[8];
    if (captive_cappo_navigation_data_from_exe(
            exe, exe_size, &seed, displacements) && seed == 0u &&
        captive_navigation_points_generate(seed, displacements,
                                            &captive_navigation_points) &&
        captive_cappo_navigation_render_data_from_exe(
            exe, exe_size, &captive_navigation_set_a_callbacks,
            &captive_navigation_set_b_callbacks, pixel_masks,
            captive_navigation_eight_pattern,
            captive_navigation_six_pattern,
            captive_navigation_symmetric_patterns) &&
        captive_cappo_navigation_transit_tables_from_exe(
            exe, exe_size, &captive_transit_tables)) {
        captive_initial_navigation_seed = seed;
        memcpy(captive_navigation_displacements, displacements,
               sizeof(captive_navigation_displacements));
        captive_navigation_points_valid = true;
        captive_navigation_eight_pattern_valid = true;
        captive_navigation_six_pattern_valid = true;
        captive_navigation_symmetric_patterns_valid = true;
        captive_transit_tables_valid = true;
        (void)captive_cappo_scale5_label_from_exe(exe, exe_size,
                                                 &captive_scale5_label);
        (void)captive_cappo_scale4_label_from_exe(exe, exe_size,
                                                 &captive_scale4_label);
        (void)captive_cappo_navigation_labels_from_exe(
            exe, exe_size, &captive_navigation_labels);
        printf("Loaded Mission 0001 navigation points and transit tables "
               "from local CAPPO.EXE\n");
    }
    free(exe);
}

static bool captive_navigation_runtime_matches(
    const uint8_t *memory, size_t memory_size, uint16_t ds_segment) {
    CaptiveDosNavigationState state;
    CaptiveDosNavigationCallbacks set_a_callbacks, set_b_callbacks;
    CaptiveDosNavigationMapPoint set_a[CAPTIVE_DOS_NAV_POINT_SET_A_COUNT];
    CaptiveDosNavigationMapPoint set_b[CAPTIVE_DOS_NAV_POINT_SET_B_COUNT];
    size_t set_a_count = 0, set_b_count = 0;
    if (!captive_dos_navigation_decode(memory, memory_size, ds_segment,
                                       &state) ||
        state.scale >= CAPTIVE_DOS_NAV_CALLBACK_SCALE_COUNT ||
        !captive_dos_navigation_callbacks_decode(
            memory, memory_size, ds_segment, CAPTIVE_DOS_NAV_POINTS_A,
            &set_a_callbacks) ||
        !captive_dos_navigation_callbacks_decode(
            memory, memory_size, ds_segment, CAPTIVE_DOS_NAV_POINTS_B,
            &set_b_callbacks) ||
        memcmp(&set_a_callbacks, &captive_navigation_set_a_callbacks,
               sizeof(set_a_callbacks)) != 0 ||
        memcmp(&set_b_callbacks, &captive_navigation_set_b_callbacks,
               sizeof(set_b_callbacks)) != 0 ||
        !captive_dos_navigation_point_set_decode(
            memory, memory_size, ds_segment, CAPTIVE_DOS_NAV_POINTS_A,
            set_a, CAPTIVE_DOS_NAV_POINT_SET_A_COUNT, &set_a_count) ||
        !captive_dos_navigation_point_set_decode(
            memory, memory_size, ds_segment, CAPTIVE_DOS_NAV_POINTS_B,
            set_b, CAPTIVE_DOS_NAV_POINT_SET_B_COUNT, &set_b_count) ||
        set_a_count != CAPTIVE_NAVIGATION_POINT_A_COUNT ||
        set_b_count != CAPTIVE_NAVIGATION_POINT_B_COUNT)
        return false;

    for (size_t i = 0; i < set_a_count; ++i)
        if (set_a[i].world_x != captive_navigation_points.set_a[i].x ||
            set_a[i].world_y != captive_navigation_points.set_a[i].y)
            return false;
    for (size_t i = 0; i < set_b_count; ++i)
        if (set_b[i].world_x != captive_navigation_points.set_b[i].x ||
            set_b[i].world_y != captive_navigation_points.set_b[i].y)
            return false;
    return true;
}

static bool captive_find_navigation_runtime_segment(
    const uint8_t *memory, size_t memory_size, uint16_t *ds_segment) {
    if (!memory || !ds_segment || memory_size != DOS_VGA_MEMORY_SIZE ||
        !captive_navigation_points_valid)
        return false;

    uint16_t candidate = 0;
    unsigned matches = 0;
    for (uint32_t segment = 0; segment <= UINT16_MAX; ++segment) {
        if (captive_navigation_runtime_matches(
                memory, memory_size, (uint16_t)segment)) {
            candidate = (uint16_t)segment;
            if (++matches > 1u) return false;
        }
    }
    if (matches != 1u) return false;
    *ds_segment = candidate;
    return true;
}

#include <errno.h>
#include <math.h>
#include <sys/stat.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#endif
#if defined(__APPLE__) && TARGET_OS_OSX
#include "macos_menu.h"
#endif

static uint32_t framebuffer[MENU_WIDTH * MENU_HEIGHT];
/* The frame shown when pause opens remains fixed while the menu is drawn. */
static uint32_t pause_background[MENU_WIDTH * MENU_HEIGHT];

/* Map a window-relative mouse position to a canvas pixel.  Delegates to the
 * renderer so the letterbox math, integer scaling, and HiDPI points->pixels
 * ratio match exactly what was drawn — the old standalone copy computed its
 * scale from logical window points with no integer flooring, so it agreed with
 * the renderer only for exact integer-multiple windows and broke hit-testing
 * on external monitors, odd resolutions, and resized windows. */
static bool window_to_canvas(const OpenCaptiveRenderer *r,
                             float window_x, float window_y,
                             float *canvas_x, float *canvas_y) {
    return renderer_window_to_canvas(r, window_x, window_y, canvas_x, canvas_y);
}

/* Captive's original GAME SCRN puts the navigation arrows in the right-hand
 * control bank.  OpenCaptive keeps the original 320x200 hit boxes and maps a
 * mouse click to the same cursor action as the source keyboard arrows.  The
 * function deliberately has no rendering fallback: the cursor is only
 * committed to the decoded holomap once the original surface compositor is
 * available. */
static bool captive_navigation_mouse_key(const OpenCaptiveRenderer *r,
                                         const SDL_MouseButtonEvent *button,
                                         SDL_Keycode *key) {
    if (!r || !button || !key || button->button != SDL_BUTTON_LEFT)
        return false;
    float x, y;
    if (!window_to_canvas(r, button->x, button->y, &x, &y))
        return false;

    /* Native coordinates from the original 320x200 control bank. */
    int ix = (int)x;
    int iy = (int)y;
    CaptiveNavigationDirection direction =
        captive_navigation_direction_at(ix, iy);
    if (direction == CAPTIVE_NAV_UP) {
        *key = SDLK_UP;
        return true;
    }
    if (direction == CAPTIVE_NAV_LEFT) {
        *key = SDLK_LEFT;
        return true;
    }
    if (direction == CAPTIVE_NAV_RIGHT) {
        *key = SDLK_RIGHT;
        return true;
    }
    if (direction == CAPTIVE_NAV_DOWN) {
        *key = SDLK_DOWN;
        return true;
    }
    return false;
}

static bool captive_navigation_mouse_action(const OpenCaptiveRenderer *r,
                                            const SDL_MouseButtonEvent *button,
                                            CaptiveNavigationAction *action) {
    if (!r || !button || !action || button->button != SDL_BUTTON_LEFT)
        return false;
    float x, y;
    if (!window_to_canvas(r, button->x, button->y, &x, &y)) return false;
    *action = captive_navigation_action_at((int)x, (int)y);
    return *action != CAPTIVE_NAV_ACTION_NONE;
}

/* The native disk icon uses the current OpenCaptive save slot. The original
 * reference card assigns right-click to save and left-click to load. */
static SDL_Keycode captive_disk_mouse_shortcut(const OpenCaptiveRenderer *r,
                                               const SDL_MouseButtonEvent *button) {
    if (!r || !button ||
        (button->button != SDL_BUTTON_LEFT && button->button != SDL_BUTTON_RIGHT))
        return 0;
    float x, y;
    if (!window_to_canvas(r, button->x, button->y, &x, &y) ||
        x < 264.0f || x >= 288.0f || y < 104.0f || y >= 124.0f)
        return 0;
    return button->button == SDL_BUTTON_RIGHT ? SDLK_F5 : SDLK_F9;
}

static bool captive_live_send_scan(uint8_t scan);

/* CAPPO's own HELP screen documents DEL as the left mouse button.  In the
 * relocated keyboard queue DOSBox-X exposes that original XT make code as
 * 53.  Keep the startup continuation on the real input path; do not replace
 * it with a locally authored navigation frame. */
static bool captive_live_send_action(CaptiveNavigationAction action) {
    uint8_t scan = captive_navigation_scan_for_action(action);
    return captive_live_session_active && scan != 0 &&
           captive_emulator_session_send_scan(&captive_live_session, scan);
}

static bool captive_live_send_scan(uint8_t scan) {
    return captive_live_session_active &&
           captive_emulator_session_send_scan(&captive_live_session, scan);
}

static bool captive_live_send_key(SDL_Keycode key) {
    switch (key) {
        case SDLK_UP: return captive_live_send_action(CAPTIVE_NAV_ACTION_UP);
        case SDLK_KP_1: return captive_live_send_action(CAPTIVE_NAV_ACTION_ZOOM_OUT);
        case SDLK_KP_2: return captive_live_send_scan(0x50); /* original backward */
        case SDLK_DOWN: return captive_live_send_action(CAPTIVE_NAV_ACTION_DOWN);
        case SDLK_KP_3: return captive_live_send_action(CAPTIVE_NAV_ACTION_ZOOM_IN);
        case SDLK_LEFT: return captive_live_send_action(CAPTIVE_NAV_ACTION_LEFT);
        case SDLK_KP_4: return captive_live_send_scan(0x4B); /* original keypad 4 */
        case SDLK_KP_5: return captive_live_send_scan(0x4C); /* original no-op */
        case SDLK_RIGHT: return captive_live_send_action(CAPTIVE_NAV_ACTION_RIGHT);
        case SDLK_KP_6: return captive_live_send_scan(0x4D); /* original keypad 6 */
        case SDLK_KP_7: return captive_live_send_action(CAPTIVE_NAV_ACTION_ORBIT);
        case SDLK_KP_8: return captive_live_send_scan(0x48); /* original forward */
        case SDLK_KP_9: return captive_live_send_action(CAPTIVE_NAV_ACTION_LAND);
        default: return false;
    }
}

/* In a landed CAPPO game the keypad is movement, not the space-navigation
 * command bank. Send XT scan codes directly so key meaning stays with the
 * original game context. */
static bool captive_live_send_game_key(SDL_Keycode key) {
    uint8_t scan = 0;
    switch (key) {
        case SDLK_KP_1: scan = 0x4F; break;
        case SDLK_KP_2: case SDLK_DOWN: scan = 0x50; break;
        case SDLK_KP_3: scan = 0x51; break;
        case SDLK_KP_4: case SDLK_LEFT: scan = 0x4B; break;
        case SDLK_KP_6: case SDLK_RIGHT: scan = 0x4D; break;
        case SDLK_KP_7: scan = 0x47; break;
        case SDLK_KP_8: case SDLK_UP: scan = 0x48; break;
        case SDLK_KP_9: scan = 0x49; break;
        case SDLK_KP_5: scan = 0x4C; break;
        case SDLK_KP_0: scan = 0x52; break;
        case SDLK_SPACE: scan = 0x39; break;
        case SDLK_RETURN: scan = 0x1C; break;
        case SDLK_TAB: scan = 0x0F; break;
        case SDLK_ESCAPE: scan = 0x01; break;
        default: break;
    }
    return captive_live_send_scan(scan);
}

static void captive_live_send_mouse_motion(float dx, float dy) {
    if (!captive_live_session_active) return;
    /* DOSBox-X's debugger is paused while the live dump is taken. Its
     * integration-device Mouse_CursorMoved() path deliberately ignores
     * motion in that state, so forwarding host deltas there cannot control
     * CAPPO. The original game documents the cursor keys as its holomap
     * pointer controls; use those original scans once a real mouse movement
     * accumulates to one discrete step. No map coordinate is fabricated. */
    CaptiveNavigationAction actions[32];
    int count = captive_navigation_quantize_motion(
        &captive_live_mouse_dx, dx, CAPTIVE_MOUSE_STEP_PIXELS,
        CAPTIVE_NAV_ACTION_LEFT, CAPTIVE_NAV_ACTION_RIGHT,
        actions, (int)(sizeof(actions) / sizeof(actions[0])));
    for (int i = 0; i < count; ++i)
        (void)captive_live_send_action(actions[i]);
    count = captive_navigation_quantize_motion(
        &captive_live_mouse_dy, dy, CAPTIVE_MOUSE_STEP_PIXELS,
        CAPTIVE_NAV_ACTION_UP, CAPTIVE_NAV_ACTION_DOWN,
        actions, (int)(sizeof(actions) / sizeof(actions[0])));
    for (int i = 0; i < count; ++i)
        (void)captive_live_send_action(actions[i]);
}

/* In emulator mode CAPPO owns navigation and decides when transit arrives.
 * Native mode uses the recovered point, movement and orbit tables below; it
 * does not claim that its reference-frame rendering is original VGA output. */
static bool captive_holamap_orbit(GameState *gs) {
    if (!gs) return false;
    /* Native flight starts only from a route point resolved against Mission
     * 0001's authentic CAPPO tables. Its tick model is the separately
     * verified port of the original heading, transit and orbit routines. */
    if (!captive_live_session_active) {
        if (!captive_transit_tables_valid ||
            !captive_holamap.navigation_points_valid ||
            !holamap_set_flight_target(&captive_holamap) ||
            !captive_navigation_flight_start_from(
                &captive_native_flight,
                captive_holamap.flight_target_index,
                &captive_holamap.navigation_points,
                captive_transit_tables.direction_thresholds,
                captive_holamap.ship_world_x_16_16,
                captive_holamap.ship_world_y_16_16,
                captive_holamap.ship_heading))
            return false;
        /* A pending probe selection belongs to the holomap. Leaving it
         * active would disable map dragging after the flight. */
        captive_probe_droid = captive_probe_slot = -1;
        captive_native_flight_active = true;
        captive_native_publish_flight_position(gs);
        captive_native_flight_update_ms = SDL_GetTicks();
        captive_orbit_arrived = false;
        gs->mode = STATE_SPACE_FLIGHT;
        return true;
    }
    /* In the live path CAPPO decides whether the current mission cursor is
     * over a valid destination.  The local reference image is a verification
     * fixture, not an input gate; using it here rejected real CAPPO states
     * after the original runtime had moved or blinked its marker. */
    if (!captive_live_send_action(CAPTIVE_NAV_ACTION_ORBIT)) return false;
    /* This is only an observation gate.  CAPPO remains on the current
     * surface until its own VGA state proves that the route was accepted;
     * setting the marker must never enter a locally rendered flight scene. */
    captive_flight_path_set = true;
    /* Keep the original CAPPO surface visible, but enter a distinct host
     * phase so the live timer bridge advances transit and can observe the
     * later authentic orbit frame. */
    gs->mode = STATE_SPACE_FLIGHT;
    return true;
}

static bool captive_native_retarget_orbit(GameState *gs);

static bool captive_holamap_center_click(const OpenCaptiveRenderer *r,
                                        const SDL_MouseButtonEvent *button) {
    float x, y;
    return !captive_live_session_active && r && button &&
        window_to_canvas(r, button->x, button->y, &x, &y) &&
        holamap_center_map_pixel(&captive_holamap, (int)x, (int)y);
}

static bool captive_holamap_mouse_move(const OpenCaptiveRenderer *r,
                                       const SDL_MouseButtonEvent *button,
                                       Holamap *holamap, GameState *gs) {
    CaptiveNavigationAction action;
    if (!holamap || !gs ||
        !captive_navigation_mouse_action(r, button, &action))
        return false;
    switch (action) {
        case CAPTIVE_NAV_ACTION_UP:
        case CAPTIVE_NAV_ACTION_DOWN:
        case CAPTIVE_NAV_ACTION_LEFT:
        case CAPTIVE_NAV_ACTION_RIGHT:
            if (captive_live_session_active)
                return captive_live_send_action(action);
            holamap_apply_navigation_action(holamap, action);
            return true;
        case CAPTIVE_NAV_ACTION_ZOOM_IN:
            if (captive_live_session_active)
                return captive_live_send_action(action);
            holamap_apply_navigation_action(holamap, action);
            break;
        case CAPTIVE_NAV_ACTION_ZOOM_OUT:
            if (captive_live_session_active)
                return captive_live_send_action(action);
            holamap_apply_navigation_action(holamap, action);
            break;
        case CAPTIVE_NAV_ACTION_PYRAMID:
            if (captive_live_session_active) return false;
            holamap_center_cursor(holamap);
            return true;
        case CAPTIVE_NAV_ACTION_ORBIT:
            /* A flight command needs CAPPO's real destination and current
             * route state. A local cursor near a marker in a separate
             * checkpoint does not establish either. */
            return captive_request_holamap_orbit(gs);
        case CAPTIVE_NAV_ACTION_LAND:
        case CAPTIVE_NAV_ACTION_NONE:
        default: return false;
    }
    return true;
}

static bool captive_orbit_mouse_move(const OpenCaptiveRenderer *r,
                                     const SDL_MouseButtonEvent *button,
                                     GameState *gs, Automap *automap_state,
                                     CreatureList *creatures,
                                     PuzzleList *puzzles) {
    CaptiveNavigationAction action;
    if (!gs || !captive_navigation_mouse_action(r, button, &action))
        return false;
    if (action == CAPTIVE_NAV_ACTION_UP || action == CAPTIVE_NAV_ACTION_DOWN ||
        action == CAPTIVE_NAV_ACTION_LEFT || action == CAPTIVE_NAV_ACTION_RIGHT ||
        action == CAPTIVE_NAV_ACTION_ZOOM_IN || action == CAPTIVE_NAV_ACTION_ZOOM_OUT) {
        if (captive_live_session_active) return captive_live_send_action(action);
        holamap_apply_navigation_action(&captive_holamap, action);
        return true;
    }
    if (action == CAPTIVE_NAV_ACTION_PYRAMID && !captive_live_session_active) {
        holamap_center_cursor(&captive_holamap);
        return true;
    }
    if (action == CAPTIVE_NAV_ACTION_ORBIT && !captive_live_session_active)
        return captive_native_retarget_orbit(gs);
    if (action == CAPTIVE_NAV_ACTION_LAND && captive_orbit_arrived &&
        captive_live_session_active) {
        /* The white point is the original landing target.  CAPPO changes
         * phase only after LAND is pressed in this view. */
        /* A rejected CAPPO LAND command must leave the original
         * holomap/orbit surface untouched. */
        if (!captive_live_send_action(CAPTIVE_NAV_ACTION_LAND)) return false;
        captive_landing_requested = true;
        return true;
    }
    if (action == CAPTIVE_NAV_ACTION_LAND)
        return captive_native_request_land(gs, automap_state, creatures, puzzles);
    return false;
}

static bool write_frame_ppm(const char *path, const uint32_t *pixels,
                            int width, int height) {
    FILE *file = fopen(path, "wb");
    if (!file) return false;
    bool ok = fprintf(file, "P6\n%d %d\n255\n", width, height) > 0;
    for (int y = 0; ok && y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            uint32_t pixel = pixels[y * width + x];
            uint8_t rgb[3] = {(uint8_t)(pixel >> 16),
                              (uint8_t)(pixel >> 8), (uint8_t)pixel};
            if (fwrite(rgb, 1, sizeof(rgb), file) != sizeof(rgb)) {
                ok = false;
                break;
            }
        }
    }
    if (fclose(file) != 0) ok = false;
    return ok;
}

/* Hash the same P6 byte stream produced by the independent presentation
 * capture tool.  This makes --verify-data test decoded source pixels, not
 * merely the outer CD32 track and container boundaries. */
static bool liberation_frame_matches_ppm_sha256(const LiberationAnimFrame *frame,
                                                uint16_t expected_width,
                                                uint16_t expected_height,
                                                const char expected_sha256[65]) {
    if (!frame || !frame->bitplanes || frame->width != expected_width ||
        frame->height != expected_height || !expected_sha256) {
        return false;
    }
    const size_t count = (size_t)frame->width * frame->height;
    uint32_t *pixels = calloc(count, sizeof(*pixels));
    if (!pixels) return false;
    liberation_anim_blit(frame, pixels, frame->width, frame->height, 0, 0);

    char header[32];
    int header_size = snprintf(header, sizeof(header), "P6\n%u %u\n255\n",
                               frame->width, frame->height);
    SHA256Context hash;
    uint8_t digest[32];
    sha256_init(&hash);
    if (header_size <= 0 || (size_t)header_size >= sizeof(header)) {
        free(pixels);
        return false;
    }
    sha256_update(&hash, (const uint8_t *)header, (size_t)header_size);
    for (size_t i = 0; i < count; ++i) {
        uint8_t rgb[3] = {(uint8_t)(pixels[i] >> 16),
                          (uint8_t)(pixels[i] >> 8), (uint8_t)pixels[i]};
        sha256_update(&hash, rgb, sizeof(rgb));
    }
    sha256_final(&hash, digest);
    free(pixels);
    return sha256_matches_hex(digest, expected_sha256);
}

static bool write_dos_vga_reference(const char *dump_path, const char *output_path) {
    FILE *file = fopen(dump_path, "rb");
    if (!file) {
        fprintf(stderr, "Unable to open DOS VGA reference input\n");
        return false;
    }
    uint8_t *memory = malloc(DOS_VGA_MEMORY_SIZE);
    if (!memory) {
        fclose(file);
        return false;
    }
    size_t read = fread(memory, 1, DOS_VGA_MEMORY_SIZE, file);
    int trailing = EOF;
    /* Do not query the stream after a short read: a failed read may leave the
     * file position indeterminate.  A complete reference must still have no
     * trailing byte. */
    if (read == DOS_VGA_MEMORY_SIZE)
        trailing = fgetc(file);
    bool ok = read == DOS_VGA_MEMORY_SIZE && trailing == EOF;
    if (fclose(file) != 0) ok = false;
    if (!ok) {
        fprintf(stderr, "DOS VGA reference must be exactly 1048576 bytes\n");
        free(memory);
        return false;
    }

    uint32_t pixels[DOS_VGA_FRAME_SIZE];
    uint8_t digest[32];
    char digest_text[65];
    sha256_digest(memory, DOS_VGA_MEMORY_SIZE, digest);
    for (size_t i = 0; i < sizeof(digest); ++i)
        snprintf(digest_text + i * 2, 3, "%02x", digest[i]);
    ok = dos_vga_reference_decode(memory, DOS_VGA_MEMORY_SIZE, pixels,
                                  DOS_VGA_FRAME_SIZE) &&
         write_frame_ppm(output_path, pixels, DOS_VGA_FRAME_WIDTH,
                         DOS_VGA_FRAME_HEIGHT);
    free(memory);
    if (ok)
        printf("DOS VGA reference SHA-256: %s\n", digest_text);
    return ok;
}

static uint8_t *load_captive_dos_dump(const char *dump_path) {
    if (!dump_path) return NULL;
    FILE *file = fopen(dump_path, "rb");
    if (!file) {
        fprintf(stderr, "Unable to open CAPPO DOSBox-X memory dump: %s\n",
                dump_path);
        return NULL;
    }
    uint8_t *memory = malloc(DOS_VGA_MEMORY_SIZE);
    if (!memory) {
        fclose(file);
        return NULL;
    }
    size_t read = fread(memory, 1, DOS_VGA_MEMORY_SIZE, file);
    int trailing = read == DOS_VGA_MEMORY_SIZE ? fgetc(file) : 0;
    bool ok = read == DOS_VGA_MEMORY_SIZE && trailing == EOF;
    if (fclose(file) != 0) ok = false;
    if (!ok) {
        fprintf(stderr, "CAPPO DOSBox-X dump must be exactly %u bytes\n",
                (unsigned)DOS_VGA_MEMORY_SIZE);
        free(memory);
        return NULL;
    }
    return memory;
}

static uint32_t *read_ppm_frame(const char *path, int *out_width, int *out_height) {
    FILE *file = fopen(path, "rb");
    if (!file) return NULL;
    char magic[3] = {0};
    int width = 0, height = 0, maximum = 0;
    if (fscanf(file, "%2s%d%d%d", magic, &width, &height, &maximum) != 4 ||
        strcmp(magic, "P6") != 0 || width <= 0 || height <= 0 || maximum != 255) {
        fclose(file);
        return NULL;
    }
    int separator = fgetc(file);
    if (separator == EOF) {
        fclose(file);
        return NULL;
    }
    if (separator == '\r') {
        int next = fgetc(file);
        if (next == EOF) {
            fclose(file);
            return NULL;
        }
        if (next != '\n') ungetc(next, file);
    }
    size_t count = (size_t)width * (size_t)height;
    if (count > SIZE_MAX / sizeof(uint32_t) || count > SIZE_MAX / 3) {
        fclose(file);
        return NULL;
    }
    uint32_t *pixels = malloc(count * sizeof(*pixels));
    if (!pixels) { fclose(file); return NULL; }
    for (size_t i = 0; i < count; ++i) {
        uint8_t rgb[3];
        if (fread(rgb, 1, sizeof(rgb), file) != sizeof(rgb)) {
            free(pixels); fclose(file); return NULL;
        }
        pixels[i] = 0xFF000000u | ((uint32_t)rgb[0] << 16) |
            ((uint32_t)rgb[1] << 8) | rgb[2];
    }
    int trailing = fgetc(file);
    bool read_ok = trailing == EOF && !ferror(file);
    int close_result = fclose(file);
    if (!read_ok || close_result != 0) {
        free(pixels); return NULL;
    }
    *out_width = width;
    *out_height = height;
    return pixels;
}

static int compare_ppm_frames(const char *expected_path, const char *actual_path,
                              const int *expected_rect, const int *actual_rect) {
    int expected_width = 0, expected_height = 0, actual_width = 0, actual_height = 0;
    uint32_t *expected = read_ppm_frame(expected_path, &expected_width, &expected_height);
    uint32_t *actual = read_ppm_frame(actual_path, &actual_width, &actual_height);
    if (!expected || !actual ||
        (!expected_rect && !actual_rect &&
         (expected_width != actual_width || expected_height != actual_height))) {
        fprintf(stderr, "PPM frames must be complete P6 images; full-frame comparisons require equal dimensions\n");
        free(expected); free(actual);
        return 2;
    }
    int expected_x = 0, expected_y = 0;
    int actual_x = 0, actual_y = 0;
    int width = expected_width, height = expected_height;
    if (expected_rect || actual_rect) {
        if (!expected_rect || !actual_rect) {
            fprintf(stderr, "Both comparison regions are required\n");
            free(expected); free(actual);
            return 2;
        }
        expected_x = expected_rect[0]; expected_y = expected_rect[1];
        actual_x = actual_rect[0]; actual_y = actual_rect[1];
        width = expected_rect[2]; height = expected_rect[3];
        if (width != actual_rect[2] || height != actual_rect[3] ||
            expected_x < 0 || expected_y < 0 || actual_x < 0 || actual_y < 0 ||
            width <= 0 || height <= 0 ||
            width > expected_width - expected_x || height > expected_height - expected_y ||
            width > actual_width - actual_x || height > actual_height - actual_y) {
            fprintf(stderr, "Comparison region is outside a frame or has mismatched dimensions\n");
            free(expected); free(actual);
            return 2;
        }
    }
    FrameComparison result = {0};
    for (int row = 0; row < height; ++row) {
        FrameComparison line = frame_compare_argb(
            expected + (size_t)(expected_y + row) * expected_width + expected_x,
            actual + (size_t)(actual_y + row) * actual_width + actual_x,
            (size_t)width);
        result.pixel_count += line.pixel_count;
        result.different_pixels += line.different_pixels;
        result.total_channel_difference += line.total_channel_difference;
        if (line.maximum_channel_difference > result.maximum_channel_difference)
            result.maximum_channel_difference = line.maximum_channel_difference;
    }
    printf("Frame comparison%s: %zu/%zu pixels differ; channel difference=%llu; max=%u\n",
           expected_rect ? " (region)" : "",
           result.different_pixels, result.pixel_count,
           (unsigned long long)result.total_channel_difference,
           result.maximum_channel_difference);
    free(expected); free(actual);
    return result.different_pixels == 0 ? 0 : 1;
}

static bool parse_int_option(const char *text, int minimum, int maximum, int *value) {
    if (!text || !value) return false;
    char *end = NULL;
    errno = 0;
    long parsed = strtol(text, &end, 10);
    if (errno != 0 || end == text || *end != '\0' ||
        parsed < minimum || parsed > maximum || parsed > INT_MAX)
        return false;
    *value = (int)parsed;
    return true;
}

static bool parse_float_option(const char *text, float *value) {
    if (!text || !value) return false;
    char *end = NULL;
    errno = 0;
    float parsed = strtof(text, &end);
    if (errno == ERANGE || end == text || *end != '\0' || !isfinite(parsed) || parsed <= 0.0f)
        return false;
    *value = parsed;
    return true;
}

static bool parse_resolution_option(const char *text, int *width, int *height) {
    if (!text || !width || !height) return false;
    const char *separator = strchr(text, 'x');
    if (!separator || separator == text || !separator[1] || strchr(separator + 1, 'x')) return false;
    size_t left_len = (size_t)(separator - text);
    if (left_len >= 32 || strlen(separator + 1) >= 32) return false;
    char left[32], right[32];
    memcpy(left, text, left_len);
    left[left_len] = '\0';
    snprintf(right, sizeof(right), "%s", separator + 1);
    return parse_int_option(left, 320, INT_MAX, width) &&
           parse_int_option(right, 200, INT_MAX, height);
}

static void get_default_data_path(char *buf, size_t bufsize) {
#ifdef _WIN32
    // Windows: <exe_dir>\data
    char exe_path[512] = {0};
    GetModuleFileNameA(NULL, exe_path, sizeof(exe_path));
    char *last_sep = strrchr(exe_path, '\\');
    if (last_sep) *last_sep = '\0';
    snprintf(buf, bufsize, "%s\\data", exe_path);
#elif defined(__ANDROID__)
    // Android: /sdcard/OpenCaptive (external storage, accessible to user)
    const char *ext = getenv("EXTERNAL_STORAGE");
    if (ext) {
        snprintf(buf, bufsize, "%s/OpenCaptive", ext);
    } else {
        snprintf(buf, bufsize, "/sdcard/OpenCaptive");
    }
#elif defined(__IPHONEOS__) || (defined(__APPLE__) && defined(TARGET_OS_IOS) && TARGET_OS_IOS)
    // iOS: <app>/Documents/OpenCaptive (iTunes File Sharing / Files app)
    const char *home = getenv("HOME");
    if (home) {
        snprintf(buf, bufsize, "%s/Documents/OpenCaptive", home);
    } else {
        snprintf(buf, bufsize, "Documents/OpenCaptive");
    }
#else
    // Linux/macOS: ~/.opencaptive
    const char *home = getenv("HOME");
    if (home) {
        snprintf(buf, bufsize, "%s/.opencaptive", home);
    } else {
        snprintf(buf, bufsize, ".opencaptive");
    }
#endif
}

static bool validate_data_path(const DataVFS *vfs) {
    return captive_data_available(vfs);
}

static void show_missing_liberation_data_dialog(const char *data_path) {
    char msg[768];
    snprintf(msg, sizeof(msg),
        "Verified Liberation: Captive II CD32 data was not found in:\n  %s\n\n"
        "OpenCaptive only accepts a known original data track and verifies it with SHA-256.",
        data_path);
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR,
        "OpenCaptive - Liberation data not found", msg, NULL);
}

static void show_missing_data_dialog_diag(const char *data_path, int num_zips) {
    char msg[1200];
    /* Distinguish the two very different failure causes so users can act:
     * an empty/unreadable folder (files not placed, or the app cannot read the
     * folder) vs. archives present that do not contain the verified content. */
    char diag[256];
    if (num_zips <= 0) {
        snprintf(diag, sizeof(diag),
            "No game archives were found in that folder.\n"
            "Make sure your Captive/Liberation ZIP files are placed there and\n"
            "the app is allowed to read it (macOS may block folder access).\n\n");
    } else {
        snprintf(diag, sizeof(diag),
            "Found %d archive(s) there, but none contained the verified content.\n"
            "The files may be incomplete (still copying?) or a different edition.\n\n",
            num_zips);
    }
    snprintf(msg, sizeof(msg),
        "Game data files not found!\n\n"
        "OpenCaptive requires the original Captive game data to run.\n\n"
        "Expected location:\n  %s\n\n"
        "%s"
        "Required content is identified by SHA-256 manifests, not filenames.\n"
        "You can set a different folder with --data <path> or in Settings.",
        data_path, diag);
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR,
        "OpenCaptive - Missing Game Data", msg, NULL);
}

static void show_missing_data_dialog(const char *data_path) {
    show_missing_data_dialog_diag(data_path, -1);
}

/* A valid archive inventory alone does not guarantee that the native
 * runtime tables were decoded. Keep the launcher open if initialization
 * would leave navigation or player energy unavailable. */
static bool captive_native_data_available(void) {
    return captive_starting_energy_valid && captive_navigation_points_valid &&
        captive_transit_tables_valid && captive_runtime_module &&
        captive_cappo_descriptors_ready();
}

static bool captive_native_data_ready(SDL_Window *window) {
    if (captive_native_data_available()) return true;
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Captive native data unavailable",
        "The native navigation, dungeon or starting-state data could not be decoded. "
        "Check the configured local Captive game data and try again.", window);
    return false;
}

static bool load_intro_anm(const DataVFS *vfs, ANMAnimation *anim) {
    size_t size;
    uint8_t *data = vfs_find_sha256(vfs,
        "1ec1f90adbcfcb3b99b64a56cf1c669b409b7d3a76bc09cedb056f503bfb1959", &size);
    if (!data) return false;
    bool ok = anm_decode(data, size, anim);
    free(data);
    return ok;
}

static bool reload_captive_assets(TextureAtlas *atlas, const DataVFS *vfs,
                                  uint32_t **hud_bg, uint32_t **shop_bg) {
    texture_atlas_free(atlas);
    *hud_bg = NULL;
    *shop_bg = NULL;
    if (!texture_atlas_load(atlas, vfs)) return false;

    const Texture *screen = gfx_get(&atlas->gfx, atlas->gamescrn_sheet);
    if (screen) *hud_bg = screen->pixels;
    const Texture *shop1 = gfx_get(&atlas->gfx, atlas->shop1_sheet);
    if (shop1) *shop_bg = shop1->pixels;
    printf("Loaded texture atlas\n");
    return true;
}

static char captive_reference_data_path[512];

/* Reference captures belong to the local game-data directory. They are never
 * bundled with the executable or loaded from the source checkout. */
static unsigned char *load_verified_captive_frame(const char *relative,
                                                  int *width, int *height) {
    if (width) *width = 0;
    if (height) *height = 0;
    if (!relative || !captive_reference_data_path[0]) return NULL;
    const char *name = strrchr(relative, '/');
    name = name ? name + 1 : relative;
    static const struct { const char *name; const char *sha256; } frames[] = {
        {"holamap-initial.png", "7ba17570145bbdb186330f5a3aeb7152e7966a7c41a279fc49d8f1ec4bf1272b"},
        {"orbit-reference.png", "4f483a01a6cca9f9aafa2e740294ec160c0b42a2d68f27086c4eb4e9a6495caa"},
        {"landing-transition-reference.png", "2b837877f712ad70b195c0b3c45a0925eb28354e074e4d7a4ffb840e92b78205"},
        {"landed-dungeon-reference.png", "df8f1e669072e84edfbc85af26a698c8bb34eb690900ef6083cbf07eca087939"}
    };
    const char *digest = NULL;
    for (size_t i = 0; i < sizeof(frames) / sizeof(frames[0]); ++i) {
        if (strcmp(name, frames[i].name) == 0) {
            digest = frames[i].sha256;
            break;
        }
    }
    if (!digest) return NULL;
    char path[1024];
    int written = snprintf(path, sizeof(path), "%s/reference-frames/%s",
                           captive_reference_data_path, name);
    if (written < 0 || (size_t)written >= sizeof(path)) return NULL;
    /* Captures are optional for native rendering. Report damaged files when
     * present, and leave absent captures to the aggregate status message. */
    struct stat info;
    if (stat(path, &info) != 0 && errno == ENOENT) return NULL;
    unsigned char *pixels = load_verified_reference_png(path, digest, width, height);
    if (!pixels) fprintf(stderr, "Captive reference missing or invalid: %s\n", name);
    return pixels;
}

static unsigned char *load_verified_captive_holamap(int *width, int *height) {
    return load_verified_captive_frame("assets/captive/holamap-initial.png",
                                       width, height);
}

static void captive_load_reference_frames(const char *data_path) {
    if (!data_path) data_path = "";
    if (strcmp(captive_reference_data_path, data_path) == 0) return;
    holamap_set_reference_frame(&captive_holamap, NULL, 0, 0);
    free(captive_holamap_reference);
    free(captive_orbit_reference);
    free(captive_landing_reference);
    free(captive_landed_dungeon_reference);
    captive_holamap_reference = NULL;
    captive_orbit_reference = NULL;
    captive_landing_reference = NULL;
    captive_landed_dungeon_reference = NULL;
    captive_reference_data_path[0] = 0;
    if (strlen(data_path) >= sizeof(captive_reference_data_path)) return;
    snprintf(captive_reference_data_path, sizeof(captive_reference_data_path),
             "%s", data_path);
    captive_holamap_reference = load_verified_captive_holamap(
        &captive_holamap_reference_width, &captive_holamap_reference_height);
    if (captive_holamap_reference) {
        holamap_set_reference_frame(&captive_holamap,
                                    captive_holamap_reference,
                                    captive_holamap_reference_width,
                                    captive_holamap_reference_height);
        printf("Loaded verified original Captive holomap frame (%dx%d)\n",
               captive_holamap_reference_width,
               captive_holamap_reference_height);
    }
    /* Keep the verified target checkpoint available for the decoded mission
     * flow, but do not replace Mission 0001's opening frame with it.  The
     * original CAPPO opens on holamap-initial.png; replacing it here made the
     * startup state disagree with the DOSBox-X reference. */
    captive_orbit_reference = load_verified_captive_frame(
        "assets/captive/orbit-reference.png", &captive_orbit_reference_width,
        &captive_orbit_reference_height);
    captive_landing_reference = load_verified_captive_frame(
        "assets/captive/landing-transition-reference.png",
        &captive_landing_reference_width, &captive_landing_reference_height);
    captive_landed_dungeon_reference = load_verified_captive_frame(
        "assets/captive/landed-dungeon-reference.png",
        &captive_landed_dungeon_reference_width,
        &captive_landed_dungeon_reference_height);
    printf("Loaded real Captive navigation references: map=%s orbit=%s "
           "landing=%s landed=%s\n",
           captive_holamap_reference ? "yes" : "no",
           captive_orbit_reference ? "yes" : "no",
           captive_landing_reference ? "yes" : "no",
           captive_landed_dungeon_reference ? "yes" : "no");
}

static void apply_menu_config(OpenCaptiveConfig *config, const StartMenu *menu,
                              CustomFeatures *feat) {
    static const int window_widths[] = {960, 1280, 1600, 1920};
    static const int window_heights[] = {600, 800, 1000, 1200};
    config->data_path = menu->data_path;
    config->platform = menu->platform;
    config->render_mode = menu->enhanced_mode
        ? CAPTIVE_RENDER_ENHANCED : CAPTIVE_RENDER_ORIGINAL;
    config->renderer_backend = menu->renderer_backend;
    config->scale_factor = menu->scale_factor;
    int window_size = menu->window_size;
    if (window_size < 0 || window_size >= 4) window_size = 1;
    if (menu->scale_custom && menu->scale_factor >= 1 &&
        menu->scale_factor <= 5) {
        /* The menu's default scale is intentionally neutral: WINDOW SIZE
         * controls the normal presets.  A deliberately changed SCALE value
         * is a custom native-size request and must not be overwritten by the
         * preset assignment above. */
        config->window_width = CAPTIVE_ORIGINAL_WIDTH * menu->scale_factor;
        config->window_height = CAPTIVE_ORIGINAL_HEIGHT * menu->scale_factor;
        if (config->window_width < 640) config->window_width = 640;
        if (config->window_height < 400) config->window_height = 400;
    } else {
        config->window_width = window_widths[window_size];
        config->window_height = window_heights[window_size];
    }
    config->fullscreen = menu->fullscreen;
    config->vsync = menu->vsync;
    config->scanlines = menu->scanlines;
    config->crt_curvature = menu->crt_curvature;
    config->bilinear = menu->bilinear;
    config->integer_scaling = menu->integer_scaling;
    config->fps_limit = menu->fps_limit;
    config->brightness = menu->brightness;
    config->contrast = menu->contrast;
    config->gamma = menu->gamma;
    config->master_volume = menu->master_volume;
    if (feat) {
        static const int sample_rates[] = {22050, 44100, 48000};
        int sr_idx = menu->audio_sample_rate;
        if (sr_idx < 0 || sr_idx >= 3) sr_idx = 1;
        feat->audio_sample_rate = sample_rates[sr_idx];
        feat->audio_reverb = menu->audio_reverb;
        static const float speeds[] = {0.5f, 1.0f, 2.0f};
        int sp_idx = menu->game_speed;
        if (sp_idx < 0 || sp_idx >= 3) sp_idx = 1;
        feat->game_speed = speeds[sp_idx];
        feat->speed_control = (menu->game_speed != 1);
        feat->mouse_sensitivity = (float)menu->mouse_sensitivity;
    }
}

static void release_liberation_session_assets(void);

static void sync_menu_from_config(StartMenu *menu, const OpenCaptiveConfig *config,
                                  const CustomFeatures *feat,
                                  bool music_enabled, bool sfx_enabled) {
    /* Returning from pause must retain the menu's loaded artwork and fonts.
     * start_menu_init() clears those pointers without freeing them; the
     * resource-preserving reinit also remains safe for the zeroed menu used
     * during the first startup. */
    /* The configured path may already point into menu. Preserve it before
     * reinitializing the menu or copying it back. */
    char data_path[sizeof(menu->data_path)] = {0};
    snprintf(data_path, sizeof(data_path), "%s",
             config->data_path ? config->data_path : "");
    if (!pause_settings_active) release_liberation_session_assets();
    start_menu_reinit(menu);
    memcpy(menu->save_directory, app_save_directory,
           sizeof(menu->save_directory));
    memcpy(menu->data_path, data_path, sizeof(menu->data_path));
    menu->data_path_cursor = (int)strlen(menu->data_path);
    menu->enhanced_mode = config->render_mode == CAPTIVE_RENDER_ENHANCED;
    menu->renderer_backend = config->renderer_backend;
    if (menu->renderer_backend < 0 || menu->renderer_backend > 2)
        menu->renderer_backend = 0;
    menu->music_enabled = music_enabled;
    menu->sfx_enabled = sfx_enabled;
    menu->fullscreen = config->fullscreen;
    menu->vsync = config->vsync;
    menu->scanlines = config->scanlines;
    menu->crt_curvature = config->crt_curvature;
    menu->bilinear = config->bilinear;
    menu->integer_scaling = config->integer_scaling;
    menu->fps_limit = config->fps_limit;
    menu->brightness = config->brightness;
    menu->contrast = config->contrast;
    menu->scale_factor = config->scale_factor;
    menu->scale_custom = false;
    if (config->scale_factor >= 1 && config->scale_factor <= 5 &&
        config->scale_factor != 3) {
        int scaled_width = CAPTIVE_ORIGINAL_WIDTH * config->scale_factor;
        int scaled_height = CAPTIVE_ORIGINAL_HEIGHT * config->scale_factor;
        if (scaled_width < 640) scaled_width = 640;
        if (scaled_height < 400) scaled_height = 400;
        menu->scale_custom = config->window_width == scaled_width &&
                             config->window_height == scaled_height;
    }
    menu->gamma = config->gamma;
    menu->master_volume = config->master_volume;
    {
        static const int window_widths[] = {960, 1280, 1600, 1920};
        static const int window_heights[] = {600, 800, 1000, 1200};
        menu->window_size = 1;
        for (int i = 0; i < 4; ++i) {
            if (config->window_width == window_widths[i] &&
                config->window_height == window_heights[i]) {
                menu->window_size = i;
                break;
            }
        }
    }
    if (feat) {
        if (feat->audio_sample_rate == 22050) menu->audio_sample_rate = 0;
        else if (feat->audio_sample_rate == 48000) menu->audio_sample_rate = 2;
        else menu->audio_sample_rate = 1;
        menu->audio_reverb = feat->audio_reverb;
        if (feat->game_speed <= 0.6f) menu->game_speed = 0;
        else if (feat->game_speed >= 1.5f) menu->game_speed = 2;
        else menu->game_speed = 1;
        menu->mouse_sensitivity = (int)feat->mouse_sensitivity;
        if (menu->mouse_sensitivity < 1) menu->mouse_sensitivity = 1;
        if (menu->mouse_sensitivity > 10) menu->mouse_sensitivity = 10;
    }
    /* Keep the first launcher frame responsive: the same incremental scanner
     * used by D runs in the background and refreshes the card badges as it
     * completes.  Game start still performs a final synchronous validation. */
    start_menu_start_scan(menu, menu->data_path, false);
    start_menu_check_saves(menu);
}

static CreatureList creatures;
static PuzzleList puzzles;

#define MSG_LOG_SIZE 4
#define MSG_LOG_TTL  180
#define MSG_HISTORY_SIZE 64
static struct {
    char text[64];
    uint32_t color;
    int ttl;
} msg_log[MSG_LOG_SIZE];
static struct {
    char text[64];
    uint32_t color;
} msg_history[MSG_HISTORY_SIZE];
static int msg_history_count;
static int msg_scroll_offset;

static char captive_save_notice[64];
static uint32_t captive_save_notice_color;
static uint64_t captive_save_notice_until;
static bool captive_loaded_route_unverified;
static bool captive_event_pause;
static uint16_t captive_event_pause_position;
static size_t captive_pause_placement_offset;
static CaptivePlacementDeferredReason captive_pause_placement_reason;
static int pause_cursor;
enum { CAPTIVE_PAUSE_PLACEMENT = UINT16_MAX, CAPTIVE_PAUSE_RUNTIME_FAILURE = UINT16_MAX - 1u };

/* A failed runtime transition cannot safely be resumed by dismissing pause. */
static void captive_stop_runtime_at(uint16_t position) {
    captive_event_pause = true;
    captive_event_pause_position = position;
    captive_pause_placement_offset = 0u;
    captive_pause_placement_reason = CAPTIVE_PLACEMENT_REASON_NONE;
}

static struct {
    bool open, saving, has_thumbnail, has_save, slot_exists, confirm_overwrite;
    int slot;
    uint32_t thumbnail[SAVE_THUMB_PIXELS];
    uint32_t background[CAPTIVE_ORIGINAL_WIDTH * CAPTIVE_ORIGINAL_HEIGHT];
} captive_disk_dialog;

static void captive_show_notice(const char *text, uint32_t color) {
    snprintf(captive_save_notice, sizeof(captive_save_notice), "%s", text);
    captive_save_notice_color = color;
    captive_save_notice_until = SDL_GetTicks() + 1800u;
}

/* User-facing orbit requests explain a rejected selection. Live CAPPO
 * retains its own response and input handling. */
static bool captive_request_holamap_orbit(GameState *gs) {
    if (captive_holamap_orbit(gs)) return true;
    if (!gs || captive_live_session_active) return false;
    uint16_t route;
    const char *message = !captive_transit_tables_valid ||
        !captive_holamap.navigation_points_valid
        ? _("Navigation data unavailable")
        : !holamap_route_point_under_cursor(&captive_holamap, &route)
            ? _("Select a discovered point with Tab")
            : _("Could not start flight");
    captive_show_notice(message, 0xFFFFFF44u);
    return false;
}

/* Keep the movement prerequisite visible until the party can walk. This is
 * native UI guidance and does not change the connected droid state. */
static const char *captive_movement_hint(const GameState *gs) {
    if (!gs || gs->game_type != GAME_CAPTIVE || !gs->captive_runtime_active ||
        gs->mode != STATE_GAME || gs->paused || game_state_captive_party_has_power(gs))
        return NULL;
    bool active = false, registered = false;
    for (unsigned i = 0u; i < 4u; ++i) {
        const Droid *droid = &gs->droids[i];
        active |= game_state_captive_droid_active(droid);
        registered |= droid->chip_installed || droid->hp_max > 0;
    }
    if (active) return _("F1-F4: open droid panels to use a battery");
    if (registered) return _("No active droids");
    return _("F1-F4: open droid panels to connect chips");
}


static void msg_push(const char *text, uint32_t color) {
    for (int i = MSG_LOG_SIZE - 1; i > 0; i--) msg_log[i] = msg_log[i-1];
    snprintf(msg_log[0].text, sizeof(msg_log[0].text), "%s", text);
    msg_log[0].color = color;
    msg_log[0].ttl = MSG_LOG_TTL;
    if (msg_history_count < MSG_HISTORY_SIZE) {
        snprintf(msg_history[msg_history_count].text, 64, "%s", text);
        msg_history[msg_history_count].color = color;
        msg_history_count++;
    } else {
        for (int i = 0; i < MSG_HISTORY_SIZE - 1; i++) msg_history[i] = msg_history[i+1];
        snprintf(msg_history[MSG_HISTORY_SIZE-1].text, 64, "%s", text);
        msg_history[MSG_HISTORY_SIZE-1].color = color;
    }
    msg_scroll_offset = 0;
}

static int damage_flash_ttl;
static int levelup_flash_ttl;
static int generator_flash_ttl;
static int recharge_flash_ttl;
static int stair_flash_ttl;
static int door_flash_ttl;
static int fire_flash_ttl;
static int creature_death_flash_ttl;
static SoundSystem sound_sys;
static MusicSystem music_sys;
static CDDAPlayer cdda_player;
static SpeechSystem speech_sys;
static ItemDatabase item_db;
static ShopState shop;
static DroidUIState droid_ui;
static TerminalState terminal;
static SfxSystem sfx;
static LiberationData liberation_data;
static Starfield starfield;
static Holamap space_holamap;
static bool liberation_intro_active;
static bool liberation_mission_menu_active;
static bool skip_liberation_intro_requested;

/* Captive's audio engine is not driven by the native compatibility state.
 * Until a live CAPPO session supplies its own AdLib/CDDA events, silence is
 * the only source-faithful result.  The old music call here produced the
 * continuous synthetic tone reported on macOS. */
static void music_play_for_game(const GameState *gs, MusicTrack track) {
    if (gs && gs->game_type == GAME_CAPTIVE) return;
    music_play(&music_sys, track);
}

static bool captive_is_first_base_fixture(const GameState *gs) {
    return gs && gs->game_type == GAME_CAPTIVE && gs->mission == 1 &&
           gs->mission_seed == 0u && gs->captive_route_index == 1u &&
           gs->captive_gm_ax == 0u && gs->captive_gm_bx == 0u &&
           gs->captive_gm_cx == 2u && gs->captive_gm_dx == 0u;
}

typedef enum {
    CAPTIVE_LAND_READY,
    CAPTIVE_LAND_UNAVAILABLE,
    CAPTIVE_LAND_SELECT_POINT,
    CAPTIVE_LAND_OTHER_ROUTE,
    CAPTIVE_LAND_RESERVED_LOCKED
} CaptiveLandingStatus;

static CaptiveLandingStatus captive_native_landing_status(
    const GameState *gs, uint16_t *landing_index,
    CaptiveNavigationGmHandoff *handoff) {
    CaptiveNavigationSurfaceSelection selection;
    if (!gs || !landing_index || !handoff ||
        gs->mode != STATE_ORBIT || captive_live_session_active || !captive_orbit_arrived ||
        !captive_cappo_descriptors_ready() ||
        gs->mission < 1 || gs->mission > 10 ||
        captive_holamap.seed != gs->mission_seed ||
        !captive_holamap.navigation_points_valid)
        return CAPTIVE_LAND_UNAVAILABLE;
    if (captive_holamap.navigation.scale == 0u &&
        holamap_route_point_under_cursor(&captive_holamap, landing_index) &&
        *landing_index == 0u && captive_native_flight.route_index == 0u) {
        return captive_navigation_reserved_handoff((uint16_t)gs->mission_seed,
            gs->captive_marked_count, gs->captive_gm_bx, handoff)
            ? CAPTIVE_LAND_READY : CAPTIVE_LAND_RESERVED_LOCKED;
    }
    if (captive_holamap.navigation.scale != 0u ||
        !holamap_landing_handoff_under_cursor(&captive_holamap, landing_index,
                                              &selection, handoff))
        return CAPTIVE_LAND_SELECT_POINT;
    if (*landing_index != captive_native_flight.route_index)
        return CAPTIVE_LAND_OTHER_ROUTE;
    /* E240/C9D9 derive the child parameters for every accepted surface.
     * The generated landing marker and entity records are validated while
     * staging the map below. A missing iris must not prevent a valid landing. */
    return CAPTIVE_LAND_READY;
}

static bool captive_native_setup_route_valid(const GameState *gs);
static bool captive_can_abandon_dungeon(const GameState *gs);

static bool captive_can_recover_landing(const GameState *gs) {
    return captive_isolated_landing && gs && gs->game_type == GAME_CAPTIVE &&
        !captive_live_session_active && gs->num_levels == 1 &&
        gs->current_level == 0 && gs->mission_seed == captive_isolated_seed &&
        gs->party_x == captive_isolated_x && gs->party_y == captive_isolated_y &&
        (captive_edge_recovery
            ? gs->party_y == 0 && gs->party_dir == DIR_NORTH &&
              gs->party_x == gs->captive_return_target
            : game_state_captive_near_landing(gs)) &&
        captive_native_setup_route_valid(gs);
}

/* Route zero is the reserved destination when the GM selector is one. */
static bool captive_native_landing_orbit_available(const GameState *gs) {
    return gs && captive_native_flight.active && captive_native_flight.phase == 6u &&
        captive_native_flight.route_index == gs->captive_route_index &&
        (gs->captive_route_index || gs->captive_gm_cx == 1u);
}

/* Translate the left-click in CAPPO's command area into its 1B command.
 * The selected map cell is the cell directly ahead of the party. */
static bool captive_native_start_carving(GameState *gs, int canvas_x, int canvas_y) {
    static const int dx[4] = {0, 1, 0, -1}, dy[4] = {-1, 0, 1, 0};
    if (!gs || captive_live_session_active || gs->game_type != GAME_CAPTIVE ||
        gs->mode != STATE_GAME || gs->paused || !gs->captive_runtime_active ||
        gs->num_levels != 1 || gs->current_level != 0 || gs->captive_gm_cx != 0u ||
        gs->party_dir < DIR_NORTH || gs->party_dir > DIR_WEST)
        return false;
    int x = gs->party_x + dx[gs->party_dir], y = gs->party_y + dy[gs->party_dir];
    if (x < 0 || x >= MAP_WIDTH || y < 0 || y >= MAP_HEIGHT) return false;
    const MapCell *cell = &gs->levels[0].cells[y][x];
    if (!captive_navigation_return_start(&gs->captive_runtime.return_clock, 3u, 0x1bu,
                                         canvas_x, canvas_y, cell->captive_code)) return false;
    /* A new animation supersedes the camera frame from the previous return.
     * Keeping it would make the phase-1 runtime invalid for saving. */
    gs->captive_runtime.camera_preview = false;
    gs->captive_runtime.return_position = (uint16_t)((y << 8) | x);
    return true;
}

/* The timed entry uses the same tables as the subsequent map steps. Check
 * the entire path before accepting a click when the bridge is available. */
static bool captive_native_carving_path_valid(const GameState *gs,
                                               const CaptiveDungeonBridge *bridge) {
    size_t base = 0x0e3fu * 16u + 0x5e18u;
    size_t tail = 0x0e3fu * 16u + 0x8cb3u;
    if (!gs || !bridge || !bridge->initialized || !captive_runtime_module ||
        base + 24u > captive_runtime_module_size || tail + 32u > captive_runtime_module_size)
        return false;
    uint16_t directions[12], special[8];
    for (unsigned i = 0u; i < 12u; ++i)
        directions[i] = (uint16_t)(captive_runtime_module[base + 2u*i] |
            ((uint16_t)captive_runtime_module[base + 2u*i + 1u] << 8));
    for (unsigned i = 0u; i < 8u; ++i)
        special[i] = (uint16_t)(bridge->work.b[16u + 2u*i] |
            ((uint16_t)bridge->work.b[17u + 2u*i] << 8));
    return game_state_captive_return_path_valid(gs, gs->captive_runtime.return_position,
        captive_runtime_module + tail, directions, bridge->work.b, special);
}

static bool captive_native_start_checked_carving(GameState *gs, int x, int y,
                                                  CaptiveDungeonBridge **bridge_ptr) {
    if (!gs || !bridge_ptr) return false;
    CaptiveNavigationReturnClock clock = gs->captive_runtime.return_clock;
    uint16_t position = gs->captive_runtime.return_position;
    bool camera = gs->captive_runtime.camera_preview;
    if (!captive_native_start_carving(gs, x, y)) return false;
    if (!*bridge_ptr) *bridge_ptr = calloc(1u, sizeof(**bridge_ptr));
    CaptiveDungeonBridge *bridge = *bridge_ptr;
    uint16_t params[] = {gs->captive_gm_ax, gs->captive_gm_bx,
                         gs->captive_gm_cx, gs->captive_gm_dx};
    if (bridge && (!bridge->initialized || memcmp(params, bridge->params, sizeof(params)))) {
        captive_gm_generate(&bridge->work, params[0], params[1], params[2], params[3]);
        memcpy(bridge->params, params, sizeof(params));
        bridge->initialized = true;
    }
    if (!captive_native_carving_path_valid(gs, bridge)) {
        gs->captive_runtime.return_clock = clock;
        gs->captive_runtime.return_position = position;
        gs->captive_runtime.camera_preview = camera;
        captive_show_notice(_("This dungeon path cannot be opened."), 0xFFFFFF44);
    }
    return true;
}

static bool captive_native_carving_tick(GameState *gs, const CaptiveDungeonBridge *bridge,
                                         uint16_t *view_frame) {
    if (view_frame) *view_frame = 0u;
    CaptiveDungeonRuntime *runtime = &gs->captive_runtime;
    CaptiveNavigationReturnClock previous = runtime->return_clock;
    uint16_t frame;
    CaptiveNavigationReturnTick tick = captive_navigation_return_tick(&runtime->return_clock, &frame);
    if (tick == CAPTIVE_RETURN_TICK_ENTRY || tick == CAPTIVE_RETURN_TICK_STEP) {
        size_t base = 0x0e3fu * 16u + 0x5e18u;
        /* CAPPO's auxiliary map is followed by 32 bytes in DGROUP.
         * Use the authenticated module's adjacent bytes for boundary reads.
         * Live changes to this adjacent region remain to be verified. */
        size_t tail = 0x0e3fu * 16u + 0x8cb3u;
        if (bridge && bridge->initialized &&
            captive_runtime_module && base + 24u <= captive_runtime_module_size &&
            tail + 32u <= captive_runtime_module_size) {
            uint16_t directions[12], special[8];
            for (unsigned i = 0u; i < 12u; ++i)
                directions[i] = (uint16_t)(captive_runtime_module[base + 2u*i] |
                    ((uint16_t)captive_runtime_module[base + 2u*i + 1u] << 8u));
            const uint8_t *header = bridge->work.b;
            for (unsigned i = 0u; i < 8u; ++i)
                special[i] = (uint16_t)(header[16u + 2u*i] |
                    ((uint16_t)header[17u + 2u*i] << 8u));
            if (tick == CAPTIVE_RETURN_TICK_ENTRY) {
                /* Validate the deterministic path before changing the map.
                 * A cycle or invalid table entry cannot finish the animation. */
                if (captive_native_carving_path_valid(gs, bridge) &&
                    game_state_captive_return_entry_map(gs, runtime->return_position)) return true;
            } else {
                CaptiveNavigationReturnStep step = game_state_captive_return_map_step(gs,
                    captive_runtime_module + tail, directions, header, special,
                    &runtime->return_position);
                if (step == CAPTIVE_RETURN_STEP_MOVED) return true;
                if (step == CAPTIVE_RETURN_STEP_FINISHED) {
                    runtime->return_clock.phase = 3u;
                    return true;
                }
            }
        }
    } else if (tick == CAPTIVE_RETURN_TICK_FRAME) {
        bool opened;
        if (game_state_captive_return_view_open(gs, runtime->return_position, &opened)) {
            if (view_frame) *view_frame = frame;
            return true;
        }
    } else if (tick == CAPTIVE_RETURN_TICK_IDLE) return true;
    /* Keep the last safe clock if the next original table entry is unavailable. */
    runtime->return_clock = previous;
    return false;
}

/* A scan and its map transition form one simulation tick. */
static CaptiveDungeonBridgeResult captive_native_transition_tick(GameState *gs,
    CaptiveDungeonBridge *bridge, CreatureList *actors, CaptiveDungeonRuntimeStep *step,
    uint8_t source_high, uint16_t *view_frame, bool *transition_failed) {
    typedef struct {
        GameState game;
        CreatureList actors;
        CaptiveDungeonBridge bridge;
    } Checkpoint;
    if (!gs || !bridge || !actors || !step || !view_frame || !transition_failed)
        return CAPTIVE_BRIDGE_INVALID;
    *transition_failed = false;
    /* The scan leaves the return clock unchanged. Idle clock ticks only
     * advance its counter and cannot fail or modify the map, so they do not
     * need a copy of the complete game state. */
    CaptiveNavigationReturnClock preview = gs->captive_runtime.return_clock;
    uint16_t preview_frame;
    CaptiveNavigationReturnTick next_tick = captive_navigation_return_tick(&preview, &preview_frame);
    Checkpoint *checkpoint = NULL;
    CaptiveDungeonBridge *idle_bridge = NULL;
    if (next_tick != CAPTIVE_RETURN_TICK_IDLE) {
        checkpoint = malloc(sizeof(*checkpoint));
        if (!checkpoint) {
            *transition_failed = true;
            return CAPTIVE_BRIDGE_INVALID;
        }
        checkpoint->game = *gs;
        checkpoint->actors = *actors;
        checkpoint->bridge = *bridge;
    } else {
        /* A failed scan rolls back game state and actors, but can change the
         * bridge scratch space. Reuse its checkpoint across idle ticks. */
        if (!captive_idle_bridge_checkpoint)
            captive_idle_bridge_checkpoint = malloc(sizeof(*captive_idle_bridge_checkpoint));
        idle_bridge = captive_idle_bridge_checkpoint;
        if (!idle_bridge) {
            *transition_failed = true;
            return CAPTIVE_BRIDGE_INVALID;
        }
        *idle_bridge = *bridge;
    }
    CaptiveDungeonBridgeResult result = game_state_captive_runtime_advance_tick(gs, bridge,
        captive_runtime_module, captive_runtime_module_size, source_high, step, actors);
    if (result == CAPTIVE_BRIDGE_DONE && !captive_native_carving_tick(gs, bridge, view_frame)) {
        *transition_failed = true;
        result = CAPTIVE_BRIDGE_INVALID;
    }
    if (result != CAPTIVE_BRIDGE_DONE && checkpoint) {
        *gs = checkpoint->game;
        *actors = checkpoint->actors;
        *bridge = checkpoint->bridge;
    } else if (result != CAPTIVE_BRIDGE_DONE && idle_bridge) *bridge = *idle_bridge;
    free(checkpoint);
    return result;
}

static void captive_native_update_camera(GameState *gs, uint16_t view_frame) {
    if (!view_frame) return;
    uint16_t player = (uint16_t)((gs->party_y << 8u) | gs->party_x), camera;
    gs->captive_runtime.camera_preview = captive_navigation_camera_step(player,
        gs->captive_runtime.return_position, &camera);
    gs->captive_runtime.camera_preview_direction = (uint8_t)gs->party_dir;
}

/* A click on the cell ahead can request the same north-edge recovery as Enter.
 * Hit testing must leave the runtime untouched. */
static bool captive_front_interaction_at(const GameState *gs, int x, int y) {
    int camera_x, camera_y;
    captive_view_display_origin(gs, &camera_x, &camera_y);
    if (!gs || camera_x != gs->party_x || camera_y != gs->party_y) return false;
    if (viewport_front_door_at(gs, x, y) || viewport_front_shop_at(gs, x, y))
        return true;
    return gs && !captive_live_session_active && gs->mode == STATE_GAME &&
        !gs->paused && gs->captive_route_index && gs->party_y == 0 &&
        gs->party_dir == DIR_NORTH && gs->party_x == gs->captive_return_target &&
        game_state_captive_return_ready(gs) && viewport_front_cell_at(x, y);
}

/* CAPPO's north-edge interaction sets a dirty flag at the GM return
 * coordinate. Keep the recovery option available until reentry succeeds. */
static bool captive_request_edge_recovery(GameState *gs) {
    if (!gs || gs->game_type != GAME_CAPTIVE || gs->mode != STATE_GAME ||
        gs->num_levels != 1 || gs->current_level != 0 ||
        !gs->captive_route_index || captive_live_session_active)
        return false;
    if (!game_state_captive_mark_return_edge(gs)) return false;
    captive_edge_recovery = true;
    captive_isolated_landing = true;
    captive_isolated_orbit_available = captive_native_flight.active &&
        captive_native_flight.phase == 6u &&
        captive_native_flight.route_index == gs->captive_route_index;
    captive_isolated_x = gs->party_x;
    captive_isolated_y = gs->party_y;
    captive_isolated_seed = gs->mission_seed;
    return true;
}

/* Navigation owns the ship and roster. Dungeon state is replaced on LAND. */
static void captive_clear_dungeon_for_navigation(GameState *gs) {
    gs->num_levels = 0;
    gs->current_level = 0;
    gs->party_x = gs->party_y = 0;
    gs->captive_runtime_active = 0u;
    memset(&gs->captive_runtime, 0, sizeof(gs->captive_runtime));
    gs->captive_route_index = 0u;
    /* CAPPO retains 92EC across navigation and reserved selections. */
    gs->captive_gm_ax = 0u;
    gs->captive_gm_cx = gs->captive_gm_dx = 0u;
}

/* Leaving orbit abandons the current dungeon. Keep the navigation flags
 * before discarding its runtime, including when recovery returned from a
 * stranded landing. The live cursor remains in place. */
static bool captive_leave_native_orbit(GameState *gs) {
    if (!gs || gs->game_type != GAME_CAPTIVE || gs->mode != STATE_ORBIT ||
        captive_live_session_active) return false;
    if (captive_holamap.navigation_points_valid) {
        if (gs->mission_seed > UINT16_MAX) return false;
        uint16_t map_seed = gs->captive_navigation_snapshot.valid
            ? gs->captive_navigation_snapshot.map_seed : (uint16_t)gs->mission_seed;
        if (!captive_navigation_points_capture(&gs->captive_navigation_snapshot,
                map_seed, &captive_holamap.navigation_points)) return false;
    }
    captive_clear_dungeon_for_navigation(gs);
    gs->captive_saved_orbit_valid = 0u;
    memset(&gs->captive_saved_orbit, 0, sizeof(gs->captive_saved_orbit));
    captive_native_clear_flight();
    captive_isolated_landing = false;
    captive_isolated_orbit_available = false;
    captive_edge_recovery = false;
    gs->mode = STATE_HOLAMAP;
    ++captive_input_reset_generation;
    return true;
}

/* A reveal consumes a probe before the animation finishes. Verify its
 * endpoint against the restored point table before accepting a save. */
static bool captive_saved_reveal_valid(const GameState *gs) {
    if (!gs || !gs->captive_saved_reveal.active) return gs != NULL;
    if (!captive_navigation_points_valid || gs->mission_seed > UINT16_MAX) return false;
    CaptiveNavigationPointSets points;
    bool generated = gs->captive_navigation_snapshot.valid
        ? captive_navigation_points_restore(&gs->captive_navigation_snapshot,
            captive_navigation_displacements, &points)
        : captive_navigation_points_generate((uint16_t)gs->mission_seed,
            captive_navigation_displacements, &points);
    uint8_t type;
    uint16_t index, encoded;
    if (!generated || !captive_navigation_reveal_target(&points,
            gs->captive_discovery_mask, &type, &index, &encoded) || index != encoded)
        return false;
    CaptiveNavigationPoint target = points.reserved;
    if (index && index <= CAPTIVE_NAVIGATION_POINT_A_COUNT)
        target = points.set_a[index - 1u];
    else if (index)
        target = points.set_b[index - CAPTIVE_NAVIGATION_POINT_A_COUNT - 1u];
    return captive_navigation_reveal_reachable(&gs->captive_saved_reveal,
        (uint16_t)target.x, (uint16_t)target.y);
}

/* Keep the current session intact when a structurally valid save contains
 * an inconsistent reveal trajectory. */
static void captive_restore_route_index(GameState *gs);

static bool captive_load_game(GameState *gs, CreatureList *actors,
    PuzzleList *level_puzzles, const char *path) {
    GameState *loaded = malloc(sizeof(*loaded));
    CreatureList *loaded_actors = malloc(sizeof(*loaded_actors));
    PuzzleList *loaded_puzzles = malloc(sizeof(*loaded_puzzles));
    if (loaded) loaded->config = gs->config;
    bool ok = loaded && loaded_actors && loaded_puzzles &&
        load_game(loaded, loaded_actors, loaded_puzzles, path) &&
        captive_saved_reveal_valid(loaded);
    if (ok && loaded->mode == STATE_GAME && loaded->captive_runtime_active) {
        /* Resolve legacy route indices on the staged state. A bad route must
         * leave the current game and its presentation available. */
        uint16_t saved_route = loaded->captive_route_index;
        captive_restore_route_index(loaded);
        ok = (!saved_route || loaded->captive_route_index == saved_route) &&
             captive_native_setup_route_valid(loaded);
    }
    if (ok) {
        *gs = *loaded;
        *actors = *loaded_actors;
        *level_puzzles = *loaded_puzzles;
    }
    free(loaded);
    free(loaded_actors);
    free(loaded_puzzles);
    return ok;
}

/* A returned holomap may still have the last generated level in memory.
 * A navigation save contains only the ship and roster, as on a fresh map. */
static bool captive_save_holomap(const GameState *gs, const char *path) {
    if (!gs || (gs->mode != STATE_HOLAMAP && gs->mode != STATE_ORBIT &&
                gs->mode != STATE_SPACE_FLIGHT)) return false;
    GameState *snapshot = malloc(sizeof(*snapshot));
    if (!snapshot) return false;
    *snapshot = *gs;
    /* Preserve live route flags, including changes made since map creation. */
    if (captive_holamap.navigation_points_valid) {
        uint16_t map_seed = snapshot->captive_navigation_snapshot.valid
            ? snapshot->captive_navigation_snapshot.map_seed
            : (uint16_t)snapshot->mission_seed;
        if (snapshot->mission_seed > UINT16_MAX ||
            !captive_navigation_points_capture(&snapshot->captive_navigation_snapshot,
                map_seed, &captive_holamap.navigation_points)) {
            free(snapshot);
            return false;
        }
    }
    snapshot->captive_saved_orbit_valid = 0u;
    memset(&snapshot->captive_saved_orbit, 0, sizeof(snapshot->captive_saved_orbit));
    if (gs->mode == STATE_ORBIT) {
        if (captive_live_session_active || !captive_orbit_arrived ||
            !captive_native_flight.active || captive_native_flight.phase != 6u) {
            free(snapshot);
            return false;
        }
        snapshot->captive_saved_orbit_valid = 1u;
        snapshot->captive_saved_orbit = captive_native_flight;
    } else if (gs->mode == STATE_SPACE_FLIGHT) {
        if (captive_live_session_active || !captive_native_flight_active ||
            !captive_native_flight.active || captive_native_flight.phase < 1u ||
            captive_native_flight.phase > 5u) {
            free(snapshot);
            return false;
        }
        snapshot->captive_saved_orbit_valid = 1u;
        snapshot->captive_saved_orbit = captive_native_flight;
    }
    snapshot->mode = STATE_HOLAMAP;
    /* Navigation saves omit the dungeon and its runtime schedule. */
    captive_clear_dungeon_for_navigation(snapshot);
    const Holamap *saved_map = &captive_holamap;
    memset(&snapshot->captive_saved_reveal, 0, sizeof(snapshot->captive_saved_reveal));
    if (captive_native_reveal.active) {
        const Holamap *destination = &captive_reveal_destination;
        snapshot->captive_saved_reveal = captive_native_reveal;
        snapshot->captive_reveal_mask = destination->discovery_mask;
        snapshot->captive_reveal_scale = destination->navigation.scale;
        snapshot->captive_reveal_x = destination->navigation.x;
        snapshot->captive_reveal_y = destination->navigation.y;
        snapshot->captive_reveal_symbol_mode = destination->navigation_symbol_mode;
        snapshot->captive_reveal_symbol_limit = destination->navigation_symbol_limit;
        snapshot->captive_reveal_focus = destination->focused_discovery;
    }
    snapshot->captive_view_valid = 1u;
    snapshot->captive_view_scale = saved_map->navigation.scale;
    snapshot->captive_view_x = saved_map->navigation.x;
    snapshot->captive_view_y = saved_map->navigation.y;
    snapshot->captive_view_symbols_valid = 1u;
    snapshot->captive_view_symbol_mode = saved_map->navigation_symbol_mode;
    snapshot->captive_view_symbol_limit = saved_map->navigation_symbol_limit;
    snapshot->captive_view_focused_discovery = saved_map->focused_discovery;
    CreatureList no_creatures = {0};
    PuzzleList no_puzzles = {0};
    bool saved = captive_saved_reveal_valid(snapshot) && save_game_with_thumbnail(snapshot, &no_creatures, &no_puzzles, path,
        framebuffer, CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
    free(snapshot);
    return saved;
}

/* A dungeon probe reveal needs both the dungeon and the map animation.
 * The ordinary navigation save intentionally discards the dungeon. */
static bool captive_save_dungeon_reveal(const GameState *gs, const CreatureList *actors,
    const PuzzleList *level_puzzles, const char *path) {
    if (!gs || !gs->captive_runtime_active || !captive_native_reveal.active ||
        !captive_holamap.navigation_points_valid) return false;
    GameState *snapshot = malloc(sizeof(*snapshot));
    if (!snapshot) return false;
    *snapshot = *gs;
    snapshot->mode = STATE_GAME;
    uint16_t seed = snapshot->captive_navigation_snapshot.valid
        ? snapshot->captive_navigation_snapshot.map_seed : (uint16_t)snapshot->mission_seed;
    bool ok = snapshot->mission_seed <= UINT16_MAX &&
        captive_navigation_points_capture(&snapshot->captive_navigation_snapshot,
            seed, &captive_holamap.navigation_points);
    const Holamap *view = &captive_holamap;
    const Holamap *destination = &captive_reveal_destination;
    snapshot->captive_saved_reveal = captive_native_reveal;
    snapshot->captive_reveal_mask = destination->discovery_mask;
    snapshot->captive_reveal_scale = destination->navigation.scale;
    snapshot->captive_reveal_x = destination->navigation.x;
    snapshot->captive_reveal_y = destination->navigation.y;
    snapshot->captive_reveal_symbol_mode = destination->navigation_symbol_mode;
    snapshot->captive_reveal_symbol_limit = destination->navigation_symbol_limit;
    snapshot->captive_reveal_focus = destination->focused_discovery;
    snapshot->captive_view_valid = snapshot->captive_view_symbols_valid = 1u;
    snapshot->captive_view_scale = view->navigation.scale;
    snapshot->captive_view_x = view->navigation.x;
    snapshot->captive_view_y = view->navigation.y;
    snapshot->captive_view_symbol_mode = view->navigation_symbol_mode;
    snapshot->captive_view_symbol_limit = view->navigation_symbol_limit;
    snapshot->captive_view_focused_discovery = view->focused_discovery;
    bool captured = ok;
    bool target_valid = captured && captive_saved_reveal_valid(snapshot);
    ok = target_valid && save_game_with_thumbnail(snapshot, actors, level_puzzles, path, framebuffer,
        CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
    if (!ok) fprintf(stderr, "Dungeon reveal save failed: capture=%u target=%u levels=%d\n",
        (unsigned)captured, (unsigned)target_valid, snapshot->num_levels);
    free(snapshot);
    return ok;
}

static bool captive_recover_isolated_landing(GameState *gs) {
    if (!captive_can_recover_landing(gs)) return false;
    bool orbit_available = captive_isolated_orbit_available && captive_can_abandon_dungeon(gs);
    if (!orbit_available && captive_holamap.navigation_points_valid) {
        uint16_t map_seed = gs->captive_navigation_snapshot.valid
            ? gs->captive_navigation_snapshot.map_seed : (uint16_t)gs->mission_seed;
        if (!captive_navigation_points_capture(&gs->captive_navigation_snapshot, map_seed,
                &captive_holamap.navigation_points)) return false;
    }
    captive_isolated_landing = false;
    captive_isolated_orbit_available = false;
    captive_edge_recovery = false;
    captive_event_pause = false;
    gs->paused = false;
    if (orbit_available) {
        captive_native_flight = gs->captive_saved_orbit;
        captive_native_flight_active = false;
        captive_orbit_arrived = true;
        captive_holamap.flight_target_index = captive_native_flight.route_index;
        captive_native_publish_flight_position(gs);
        /* Time spent in the dungeon must not advance the resumed orbit. */
        captive_native_flight_update_ms = SDL_GetTicks();
        gs->mode = STATE_ORBIT;
    } else {
        /* Saves retain ship position and discovery, but not the live orbit
         * selection. Require a new route selection after returning. */
        captive_clear_dungeon_for_navigation(gs);
        gs->captive_saved_orbit_valid = 0u;
        memset(&gs->captive_saved_orbit, 0, sizeof(gs->captive_saved_orbit));
        gs->mode = STATE_HOLAMAP;
        captive_holamap_reset(gs);
    }
    ++captive_input_reset_generation;
    music_play_for_game(gs, MUSIC_HOLOMAP);
    return true;
}

/* Prepare the generated group schedule before committing a setup handoff.
 * A previously active runtime carries its clocks through the level change. */
static bool captive_native_prepare_dungeon_runtime(GameState *next,
    const GameState *previous) {
    if (!next || !captive_runtime_module) return false;
    CaptiveGmWork *work = malloc(sizeof(*work));
    if (!work) return false;
    captive_gm_generate(work, next->captive_gm_ax, next->captive_gm_bx,
                        next->captive_gm_cx, next->captive_gm_dx);
    bool ready;
    if (previous && previous->captive_runtime_active) {
        next->captive_runtime = previous->captive_runtime;
        ready = captive_dungeon_runtime_enter_level(&next->captive_runtime, work);
    } else {
        ready = captive_dungeon_runtime_cold_start(&next->captive_runtime, work,
            captive_runtime_module, captive_runtime_module_size);
    }
    free(work);
    next->captive_runtime_active = ready ? 1u : 0u;
    if (ready) {
        const MapCell *entry = &next->levels[next->current_level]
            .cells[next->party_y][next->party_x];
        next->captive_runtime.party_marker_underlay = (entry->captive_code & 0x80u) != 0u;
    }
    return ready;
}

/* Authenticate the original surface handoff before generating another map. */
static bool captive_native_setup_route_valid(const GameState *gs) {
    if (!gs || !captive_navigation_points_valid || gs->mission_seed > UINT16_MAX)
        return false;
    if (!gs->captive_route_index && gs->captive_gm_cx == 1u) {
        /* The generated base retains its original seed even when the
         * navigation seed advances during a special return. */
        CaptiveNavigationPointSets points;
        bool have_points = gs->captive_navigation_snapshot.valid
            ? captive_navigation_points_restore(&gs->captive_navigation_snapshot,
                captive_navigation_displacements, &points)
            : captive_navigation_points_generate((uint16_t)gs->mission_seed,
                captive_navigation_displacements, &points);
        return have_points && points.reserved_valid &&
            gs->captive_gm_ax == (uint16_t)(gs->captive_gm_dx * 11u + 10u);
    }
    CaptiveNavigationPointSets points;
    CaptiveNavigationGmHandoff handoff = {gs->captive_gm_ax, gs->captive_gm_bx,
        gs->captive_gm_cx, gs->captive_gm_dx};
    bool have_points = gs->captive_navigation_snapshot.valid
        ? captive_navigation_points_restore(&gs->captive_navigation_snapshot,
            captive_navigation_displacements, &points)
        : captive_navigation_points_generate((uint16_t)gs->mission_seed,
            captive_navigation_displacements, &points);
    return have_points && captive_navigation_handoff_matches_route(
        &points, &handoff, gs->captive_route_index);
}

/* Abandoning a dungeon requires its authenticated orbit token. The player
 * explicitly discards dungeon progress on the next LAND. */
static bool captive_can_abandon_dungeon(const GameState *gs) {
    if (!gs || gs->game_type != GAME_CAPTIVE || captive_live_session_active ||
        gs->num_levels != 1 || gs->current_level != 0 ||
        (gs->captive_gm_cx != 0u && gs->captive_gm_cx != 1u &&
         gs->captive_gm_cx != 2u && gs->captive_gm_cx != 6u) ||
        !gs->captive_saved_orbit_valid || !captive_holamap.navigation_points_valid)
        return false;
    const CaptiveNavigationFlight *flight = &gs->captive_saved_orbit;
    if (flight->phase != 6u || flight->route_index != gs->captive_route_index ||
        !captive_transit_tables_valid ||
        !holamap_route_discovered(&captive_holamap, flight->route_index) ||
        !captive_navigation_flight_matches_points(flight, &captive_holamap.navigation_points) ||
        !captive_native_flight_checkpoint_valid(flight))
        return false;
    return (flight->route_index != 0u || gs->captive_gm_cx == 1u) &&
        captive_native_setup_route_valid(gs);
}

/* A dungeon can have a verified route even when its orbit token is absent
 * or no longer matches the route. Restore the map without inventing an orbit. */
static bool captive_can_abandon_to_map(const GameState *gs) {
    return gs && gs->game_type == GAME_CAPTIVE && !captive_live_session_active &&
        gs->num_levels == 1 && gs->current_level == 0 &&
        !captive_can_abandon_dungeon(gs) &&
        ((gs->captive_route_index == 0u && gs->captive_gm_cx == 1u) ||
         (gs->captive_route_index != 0u &&
          (gs->captive_gm_cx == 0u || gs->captive_gm_cx == 2u || gs->captive_gm_cx == 6u))) &&
        captive_native_setup_route_valid(gs);
}

static bool captive_abandon_dungeon_to_map(GameState *gs, CreatureList *actors,
                                            PuzzleList *level_puzzles, Automap *map) {
    if (!gs || !actors || !level_puzzles || !map || gs->mode != STATE_PAUSE ||
        !captive_can_abandon_to_map(gs)) return false;
    CaptiveNavigationPointSets points;
    uint16_t map_seed = gs->captive_navigation_snapshot.valid
        ? gs->captive_navigation_snapshot.map_seed : (uint16_t)gs->mission_seed;
    bool restored = gs->captive_navigation_snapshot.valid
        ? captive_navigation_points_restore(&gs->captive_navigation_snapshot,
            captive_navigation_displacements, &points)
        : captive_navigation_points_generate(map_seed, captive_navigation_displacements, &points);
    CaptiveNavigationPointSnapshot snapshot;
    if (!restored || !captive_navigation_points_capture(&snapshot, map_seed, &points))
        return false;
    captive_clear_dungeon_for_navigation(gs);
    gs->captive_navigation_snapshot = snapshot;
    gs->captive_saved_orbit_valid = 0u;
    memset(&gs->captive_saved_orbit, 0, sizeof(gs->captive_saved_orbit));
    gs->paused = false;
    gs->mode = STATE_HOLAMAP;
    captive_event_pause = false;
    captive_event_pause_position = 0u;
    captive_holamap_reset(gs);
    combat_init(actors);
    puzzle_init(level_puzzles);
    automap_init(map);
    ++captive_input_reset_generation;
    music_play_for_game(gs, MUSIC_HOLOMAP);
    return true;
}

static bool captive_pause_can_leave_dungeon(const GameState *gs) {
    return captive_can_recover_landing(gs) || captive_can_abandon_dungeon(gs) ||
        captive_can_abandon_to_map(gs);
}

/* Keep the visible pause rows and their mouse hit areas in sync. */
static bool captive_native_dungeon_present(const GameState *gs) {
    return gs && gs->game_type == GAME_CAPTIVE && gs->num_levels > 0 &&
        (gs->captive_runtime_active ||
         (!gs->captive_route_index && gs->captive_gm_cx == 1u) ||
         (gs->captive_route_index != 0u &&
          (gs->captive_gm_cx == 2u || gs->captive_gm_cx == 6u)));
}

static int captive_pause_option_count(const GameState *gs) {
    if (captive_native_dungeon_present(gs))
        return (captive_pause_can_leave_dungeon(gs) ? 4 : 3) + 2;
    return captive_pause_can_leave_dungeon(gs) ? 4 : 3;
}

static int captive_pause_disk_first(const GameState *gs) {
    if (!captive_native_dungeon_present(gs)) return -1;
    return captive_pause_can_leave_dungeon(gs) ? 4 : 3;
}

static SDL_Keycode captive_pause_disk_key(const GameState *gs, int row) {
    int first = captive_pause_disk_first(gs);
    if (first < 0) return 0;
    return row == first ? SDLK_F5 : row == first + 1 ? SDLK_F9 : 0;
}

static int captive_pause_row_y(const GameState *gs, int row) {
    return captive_pause_disk_first(gs) >= 0 ? 65 + row * 16 : 90 + row * 20;
}

static const char *pause_option_label(const GameState *gs, int row) {
    SDL_Keycode disk = captive_pause_disk_key(gs, row);
    if (disk) return disk == SDLK_F5 ? _("SAVE GAME") : _("LOAD GAME");
    switch (row) {
        case 0: return captive_event_pause ? _("RESUME UNAVAILABLE") : _("RESUME");
        case 1: return _("SETTINGS");
        case 2: return _("QUIT");
        case 3:
            if (captive_can_recover_landing(gs))
                return captive_isolated_orbit_available && captive_can_abandon_dungeon(gs)
                    ? _("RETURN TO ORBIT") : _("RETURN TO HOLOMAP");
            if (captive_can_abandon_to_map(gs)) return _("ABANDON TO HOLOMAP");
            return gs && gs->captive_gm_cx != 0u ? _("ABANDON LANDING") : _("ABANDON DUNGEON");
        default: return "";
    }
}

/* Match draw_centered's six-pixel character advance, including the cursor
 * prefix. A small margin makes the text comfortable to click. */
static int pause_option_at_point(const GameState *gs, float x, float y, int width) {
    int row = -1;
    for (int i = 0; i < captive_pause_option_count(gs); ++i) {
        int top = captive_pause_row_y(gs, i);
        if (y >= top - 4 && y < top + (captive_pause_disk_first(gs) >= 0 ? 12 : 14)) {
            row = i;
            break;
        }
    }
    if (row < 0 || width <= 0) return -1;
    const unsigned char *label = (const unsigned char *)pause_option_label(gs, row);
    int chars = 2;
    for (; *label; ++label)
        if ((*label & 0xC0u) != 0x80u) ++chars;
    int left = (width - chars * 6) / 2;
    int right = left + chars * 6;
    return x >= left - 8 && x < right + 8 ? row : -1;
}

/* A ship in orbit can select another destination after leaving a dungeon. */
static bool captive_native_retarget_orbit(GameState *gs) {
    uint16_t route;
    if (!gs || gs->mode != STATE_ORBIT || captive_live_session_active ||
        !captive_orbit_arrived ||
        !holamap_route_point_under_cursor(&captive_holamap, &route) ||
        route == captive_native_flight.route_index)
        return false;
    /* Returning from a dungeon retains its map until a new flight starts.
     * Preserve the navigation snapshot before discarding that map. */
    CaptiveNavigationPointSnapshot snapshot = {0};
    bool discard_dungeon = gs->num_levels != 0;
    if (discard_dungeon) {
        if (!captive_can_abandon_dungeon(gs) || gs->mission_seed > UINT16_MAX)
            return false;
        snapshot = gs->captive_navigation_snapshot;
        uint16_t map_seed = snapshot.valid ? snapshot.map_seed : (uint16_t)gs->mission_seed;
        if (!captive_navigation_points_capture(&snapshot, map_seed,
                                               &captive_holamap.navigation_points))
            return false;
    }
    if (!captive_holamap_orbit(gs)) return false;
    if (discard_dungeon) {
        captive_clear_dungeon_for_navigation(gs);
        gs->captive_navigation_snapshot = snapshot;
        gs->captive_saved_orbit_valid = 0u;
        memset(&gs->captive_saved_orbit, 0, sizeof(gs->captive_saved_orbit));
        captive_isolated_landing = false;
        captive_isolated_orbit_available = false;
        captive_edge_recovery = false;
        ++captive_input_reset_generation;
    }
    return true;
}

static bool captive_abandon_dungeon_to_orbit(GameState *gs) {
    if (!captive_can_abandon_dungeon(gs) || gs->mode != STATE_PAUSE) return false;
    captive_native_flight = gs->captive_saved_orbit;
    captive_native_flight_active = false;
    captive_orbit_arrived = true;
    captive_holamap.flight_target_index = captive_native_flight.route_index;
    captive_native_publish_flight_position(gs);
    captive_native_flight_update_ms = SDL_GetTicks();
    captive_isolated_landing = false;
    captive_isolated_orbit_available = false;
    captive_edge_recovery = false;
    captive_event_pause = false;
    gs->paused = false;
    gs->mode = STATE_ORBIT;
    /* A held dungeon control must not become an orbit navigation input. */
    ++captive_input_reset_generation;
    music_play_for_game(gs, MUSIC_HOLOMAP);
    return true;
}

/* Stage the new map and its runtime before replacing any live state.
 * This also permits retrying a failed handoff while standing on the target. */
static bool captive_native_landing_has_exit(GameState *gs, const CreatureList *creatures);
static bool captive_native_advance_setup(GameState *gs, CreatureList *actors,
                                        PuzzleList *level_puzzles, Automap *map) {
    if (!gs || !actors || !level_puzzles || captive_live_session_active ||
        !game_state_captive_setup_pending(gs) || !captive_native_setup_route_valid(gs))
        return false;
    GameState *next = malloc(sizeof(*next));
    if (!next) return false;
    *next = *gs;
    CreatureList next_actors = {0};
    size_t skipped = 0u;
    bool ready = game_state_captive_advance_setup(next);
    if (ready && next->captive_gm_cx == 0u)
        ready = captive_native_prepare_dungeon_runtime(next, gs);
    if (ready)
        ready = combat_import_captive_native_groups(next, &next_actors, &skipped) ==
            CAPTIVE_IMPORT_OK;
    if (ready) {
        *gs = *next;
        *actors = next_actors;
        /* Held movement belongs to the old map, even across a setup handoff. */
        ++captive_input_reset_generation;
        puzzle_init(level_puzzles);
        if (map) automap_restore_captive(map, gs);
        if (gs->captive_gm_cx == 0u && !captive_native_landing_has_exit(gs, actors) &&
            captive_can_abandon_dungeon(gs))
            captive_show_notice(_("Passage blocked. Pause to return to orbit."), 0xFFFFFF44);
    }
    free(next);
    return ready;
}

/* Publish the 6500 continuation only after the generated map is ready. */
static bool captive_native_commit_reentry(GameState *gs, CreatureList *actors,
    PuzzleList *level_puzzles, Automap *map, const CaptiveNavigationPointSets *points,
    const CaptiveNavigationReturnState *state) {
    if (!gs || !actors || !level_puzzles || !points || !state ||
        !captive_native_setup_route_valid(gs)) return false;
    uint16_t phase, selector;
    if (!captive_navigation_gm_mode(state->phase, state->point_index, &phase, &selector) ||
        phase != 1u || selector != 2u) return false;
    GameState *next = malloc(sizeof(*next));
    if (!next) return false;
    *next = *gs;
    CreatureList next_actors = {0};
    size_t skipped = 0u;
    bool ready = game_state_new_captive_mission_with_gm_params(next, gs->mission,
        gs->captive_gm_ax, gs->captive_gm_bx, selector, gs->captive_gm_dx);
    if (ready) {
        next->captive_route_index = gs->captive_route_index;
        ready = next->captive_setup_x >= 0 && next->captive_setup_y >= 0 &&
            captive_native_prepare_dungeon_runtime(next, gs);
    }
    if (ready) {
        CaptiveNavigationReentryState continuation = {0};
        captive_navigation_finish_reentry(&continuation, (uint16_t)next->captive_setup_x,
                                          (uint16_t)next->captive_setup_y);
        ready = game_state_relocate_party(next, continuation.player_x, continuation.player_y);
        /* CAPPO 6500 calls 54FD, whose GM return resets facing at 0DBC. */
        next->party_dir = DIR_SOUTH;
        next->captive_runtime.return_clock = (CaptiveNavigationReturnClock){
            continuation.return_phase, continuation.countdown};
        next->captive_runtime.return_position =
            (uint16_t)((continuation.player_y << 8u) | continuation.player_x);
        next->captive_runtime.navigation_dirty = state->dirty;
        next->captive_runtime.special_counter = state->special_counter;
        next->captive_runtime.return_context = state->context;
        next->captive_runtime.return_result = state->result;
        next->captive_runtime.route_aux = state->route_aux;
        next->captive_marked_count = state->marked_count;
    }
    if (ready)
        ready = captive_navigation_points_capture(&next->captive_navigation_snapshot,
            gs->captive_navigation_snapshot.valid ? gs->captive_navigation_snapshot.map_seed :
                (uint16_t)gs->mission_seed, points) &&
            combat_import_captive_native_groups(next, &next_actors, &skipped) == CAPTIVE_IMPORT_OK;
    if (ready) {
        *gs = *next;
        *actors = next_actors;
        ++captive_input_reset_generation;
        puzzle_init(level_puzzles);
        if (map) automap_restore_captive(map, gs);
        captive_holamap.navigation_points = *points;
        captive_isolated_landing = false;
        captive_isolated_orbit_available = false;
        captive_edge_recovery = false;
    }
    free(next);
    return ready;
}

/* Resume CAPPO 6500 after the completed carve and a dirty return edge. */
static bool captive_native_reenter(GameState *gs, CreatureList *actors,
    PuzzleList *level_puzzles, Automap *map) {
    if (!gs || !actors || !level_puzzles || !gs->captive_runtime_active ||
        gs->captive_runtime.return_clock.phase < 2u ||
        gs->captive_runtime.return_clock.phase > 4u ||
        !gs->captive_runtime.navigation_dirty ||
        gs->captive_gm_cx != 0u || !captive_holamap.navigation_points_valid ||
        !captive_native_setup_route_valid(gs)) return false;
    CaptiveNavigationPointSets points = captive_holamap.navigation_points;
    CaptiveNavigationReturnState state = {
        .dirty = gs->captive_runtime.navigation_dirty,
        .phase = 3u, .return_phase = gs->captive_runtime.return_clock.phase, .selector = 0u,
        .context = gs->captive_runtime.return_context,
        .result = gs->captive_runtime.return_result,
        .route_aux = gs->captive_runtime.route_aux,
        .special_counter = gs->captive_runtime.special_counter,
        .marked_count = gs->captive_marked_count,
        .point_index = gs->captive_route_index,
        .seed = (uint16_t)gs->mission_seed
    };
    return captive_navigation_return_dispatch(&points, &state) == CAPTIVE_RETURN_REENTER &&
        captive_native_commit_reentry(gs, actors, level_puzzles, map, &points, &state);
}

/* CAPPO calls 6440 during the dungeon loop. A special group can set dirty
 * without an edge interaction. Advance its counter through the same dispatcher. */
static bool captive_native_dispatch_special(GameState *gs, CreatureList *actors,
    PuzzleList *level_puzzles, Automap *map, bool *reentered) {
    if (!reentered) return false;
    *reentered = false;
    if (!gs || !gs->captive_runtime_active ||
        !gs->captive_runtime.navigation_dirty)
        return true;
    uint16_t phase;
    switch (gs->captive_gm_cx) {
        case 0u: phase = 3u; break;
        case 1u: phase = 3u; break;
        case 2u: phase = 1u; break;
        case 6u: phase = 2u; break;
    /* A dirty counter must advance or stop the runtime. Returning success
     * here would leave it pending on every subsequent tick. */
    default: return false;
    }
    if (!captive_holamap.navigation_points_valid || gs->mission_seed > UINT16_MAX)
        return false;
    CaptiveNavigationPointSets points = captive_holamap.navigation_points;
    CaptiveNavigationReturnState state = {
        .dirty = gs->captive_runtime.navigation_dirty, .phase = phase,
        .return_phase = gs->captive_runtime.return_clock.phase,
        .context = gs->captive_runtime.return_context,
        .result = gs->captive_runtime.return_result,
        .route_aux = gs->captive_runtime.route_aux,
        .selector = gs->captive_gm_cx,
        .special_counter = gs->captive_runtime.special_counter,
        .marked_count = gs->captive_marked_count,
        .point_index = gs->captive_route_index, .seed = (uint16_t)gs->mission_seed
    };
    CaptiveNavigationReturnBoundary boundary = captive_navigation_return_dispatch(&points, &state);
    if (boundary == CAPTIVE_RETURN_SELECT || boundary == CAPTIVE_RETURN_REFRESH ||
        boundary == CAPTIVE_RETURN_CLEAR_CONTEXT) {
        /* Retain the dispatcher words across redraws and subsequent ticks. */
        gs->captive_runtime.return_context = state.context;
        gs->captive_runtime.return_result = state.result;
        gs->captive_runtime.route_aux = state.route_aux;
        gs->captive_runtime.navigation_dirty = state.dirty;
        gs->captive_runtime.special_counter = state.special_counter;
        return true;
    }
    /* WAIT is also a committed dispatcher result. A wrapped counter can
     * reach it without advancing the seed or entering a new map. */
    if (boundary == CAPTIVE_RETURN_RESET || boundary == CAPTIVE_RETURN_WAIT) {
        uint16_t map_seed = gs->captive_navigation_snapshot.valid
            ? gs->captive_navigation_snapshot.map_seed : (uint16_t)gs->mission_seed;
        CaptiveNavigationPointSnapshot snapshot;
        if (!captive_navigation_points_capture(&snapshot, map_seed, &points)) return false;
        gs->captive_navigation_snapshot = snapshot;
        gs->captive_runtime.return_context = state.context;
        gs->captive_runtime.return_result = state.result;
        gs->captive_runtime.route_aux = state.route_aux;
        gs->mission_seed = state.seed;
        gs->captive_marked_count = state.marked_count;
        gs->captive_runtime.navigation_dirty = state.dirty;
        gs->captive_runtime.special_counter = state.special_counter;
        gs->captive_runtime.return_clock.phase = state.return_phase;
        if (boundary == CAPTIVE_RETURN_RESET) {
            /* This dispatcher is entered with the native dungeon state.
             * 64F1 sets the gate before 5500 reads the same segment. */
            gs->captive_runtime.placement_gate = true;
            captive_dungeon_runtime_reset_continuation(&gs->captive_runtime);
        }
        gs->captive_runtime.camera_preview = false;
        captive_holamap.navigation_points = points;
        captive_holamap.seed = state.seed;
        return true;
    }
    if (boundary != CAPTIVE_RETURN_REENTER ||
        !captive_native_commit_reentry(gs, actors, level_puzzles, map, &points, &state))
        return false;
    *reentered = true;
    return true;
}

/* A return interaction can arrive while the map transition is still running.
 * Resume it once the return clock passes phase one and the party remains at the edge. */
static bool captive_native_finish_pending_edge(GameState *gs, CreatureList *actors,
    PuzzleList *level_puzzles, Automap *map) {
    return gs && captive_edge_recovery && captive_can_recover_landing(gs) &&
        gs->captive_runtime_active && gs->captive_runtime.navigation_dirty &&
        gs->captive_runtime.return_clock.phase >= 2u &&
        gs->captive_runtime.return_clock.phase <= 4u &&
        captive_native_reenter(gs, actors, level_puzzles, map);
}

/* Probe the indexed iris on a temporary cell, then restore it exactly.
 * The movement gate still decides whether the opened cell is traversable. */
static bool puzzle_destination_occupied(const void *context, int level, int x, int y) {
    return combat_cell_occupied((const CreatureList *)context, level, x, y);
}

static bool captive_native_iris_click(GameState *gs, int canvas_x, int canvas_y,
                                      int expected_x, int expected_y, unsigned expected_corner,
                                      bool *accepted) {
    int x, y;
    unsigned corner;
    if (!gs || !accepted || gs->current_level < 0 || gs->current_level >= gs->num_levels ||
        gs->num_levels > MAX_LEVELS ||
        !viewport_iris_button_at(gs, canvas_x, canvas_y, &x, &y, &corner) ||
        x < 0 || x >= MAP_WIDTH || y < 0 || y >= MAP_HEIGHT ||
        x != expected_x || y != expected_y || corner != expected_corner ||
        !gs->levels[gs->current_level].cells[y][x].captive_iris_index) return false;
    *accepted = captive_iris_press_at(gs, x, y, corner);
    return true;
}

/* A puzzle can relocate the party without passing through the movement
 * handler. Apply the same setup handoff at its destination. */
static bool captive_puzzle_interact(GameState *gs, Automap *map, PuzzleList *level_puzzles,
    CreatureList *actors, int x, int y, int face) {
    if (!gs || !level_puzzles || !actors) return false;
    int previous_x = gs->party_x, previous_y = gs->party_y;
    bool handled = puzzle_interact_guarded(level_puzzles, gs, x, y, face,
                                           puzzle_destination_occupied, actors);
    if (handled && gs->game_type == GAME_CAPTIVE &&
        (gs->party_x != previous_x || gs->party_y != previous_y)) {
        if (!captive_live_session_active && gs->mode == STATE_GAME &&
            game_state_captive_setup_pending(gs) &&
            !captive_native_advance_setup(gs, actors, level_puzzles, map))
            captive_show_notice(_("Unable to load the next dungeon phase. Press Enter to retry."),
                                0xFFFFFF44);
        if (map) automap_restore_captive(map, gs);
    }
    return handled;
}

/* Replay the same viewport hit test as a real click in the current state. */
static void captive_replay_apply(GameState *gs, Automap *map, PuzzleList *level_puzzles,
                                 CreatureList *actors, const ReplayInput *input) {
    int x, y, map_x, map_y;
    unsigned corner;
    int face;
    if (captive_replay_decode_viewport(input->action, input->param, &x, &y)) {
        bool accepted;
        if (viewport_iris_button_at(gs, x, y, &map_x, &map_y, &corner)) {
            (void)captive_native_iris_click(gs, x, y, map_x, map_y, corner, &accepted);
        } else if (level_puzzles && actors &&
                   viewport_wall_control_at(gs, x, y, &map_x, &map_y, &face)) {
            (void)captive_puzzle_interact(gs, map, level_puzzles, actors, map_x, map_y, face);
        } else if (captive_front_interaction_at(gs, x, y)) {
            SDL_Event interaction = {0};
            interaction.type = SDL_EVENT_KEY_DOWN;
            interaction.key.key = SDLK_RETURN;
            game_handle_input(gs, &interaction, map);
        }
        return;
    }
    SDL_Event control = {0};
    control.type = SDL_EVENT_KEY_DOWN;
    control.key.key = captive_replay_decode_key(input->action);
    if (control.key.key != SDLK_UNKNOWN) game_handle_input(gs, &control, map);
}

/* Compare the recorded viewport path with a direct wall-button interaction. */
static bool captive_check_wall_replay(void) {
    GameState *direct = calloc(1u, sizeof(*direct));
    GameState *played = calloc(1u, sizeof(*played));
    if (!direct || !played) {
        free(direct);
        free(played);
        return false;
    }
    static CreatureList actors;
    PuzzleList expected = {0}, actual = {0};
    direct->game_type = GAME_CAPTIVE;
    direct->num_levels = 1;
    direct->party_x = direct->party_y = 10;
    direct->party_dir = DIR_NORTH;
    direct->levels[0].cells[9][10].type = CELL_WALL;
    direct->levels[0].cells[10][10].ornament[DIR_NORTH] = ORNAMENT_BUTTON;
    direct->levels[0].cells[8][10].type = CELL_DOOR_LOCKED;
    expected.num_puzzles = 1;
    expected.puzzles[0] = (Puzzle){.type = PUZZLE_BUTTON, .x = 10, .y = 10,
        .face = DIR_NORTH, .target_x = 10, .target_y = 8};
    *played = *direct;
    actual = expected;
    ReplayInput input = {0};
    int x = CAPTIVE_VIEWPORT_X + 72, y = CAPTIVE_VIEWPORT_Y + 50;
    int mx, my, face;
    bool ok = viewport_wall_control_at(direct, x, y, &mx, &my, &face) &&
        captive_replay_encode_viewport(x, y, &input.action, &input.param) &&
        puzzle_interact_guarded(&expected, direct, mx, my, face,
                                puzzle_destination_occupied, &actors);
    if (ok) {
        captive_replay_apply(played, NULL, &actual, &actors, &input);
        ok = actual.puzzles[0].state == expected.puzzles[0].state &&
            actual.puzzles[0].solved == expected.puzzles[0].solved &&
            played->levels[0].cells[8][10].type == CELL_DOOR &&
            played->levels[0].cells[8][10].type == direct->levels[0].cells[8][10].type;
    }
    if (ok) {
        Automap map;
        played->levels[0].cells[12][20].type = CELL_FLOOR;
        played->levels[0].cells[12][20].captive_code = 0u;
        played->levels[0].cells[12][20].captive_aux = 0u;
        actual.puzzles[0] = (Puzzle){.type = PUZZLE_TELEPORTER_TRAP, .x = mx, .y = my,
            .face = face, .target_x = 20, .target_y = 12};
        automap_restore_captive(&map, played);
        captive_replay_apply(played, &map, &actual, &actors, &input);
        ok = played->party_x == 20 && played->party_y == 12 && automap_is_visited(&map, 0, 20, 12);
    }
    free(played);
    free(direct);
    return ok;
}

static bool captive_native_can_pass_iris(GameState *gs, int dx, int dy) {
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
    unsigned index = cell->captive_iris_index - 1u;
    uint16_t record = (uint16_t)(((index & 15u) << 12u) | (index >> 4u));
    uint8_t sequence[4];
    bool opened = captive_iris_sequence_from_record(record, sequence);
    cell->type = CELL_IRIS_LOCKED_0;
    for (unsigned i = 0u; opened && i < 4u; ++i)
        opened = captive_iris_press(cell, sequence[i]);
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

static bool captive_native_landing_has_exit(GameState *gs, const CreatureList *creatures) {
    static const int dx[4] = {0, 1, 0, -1}, dy[4] = {-1, 0, 1, 0};
    /* Recovery describes terrain connectivity. Exhausted power can be restored
     * and must not turn an ordinary passage into a stranded landing. */
    GameState *powered = NULL;
    if (!game_state_captive_party_has_power(gs)) {
        powered = malloc(sizeof(*powered));
        if (!powered) return false;
        *powered = *gs;
        bool active = false;
        for (int i = 0; i < 4; ++i)
            if (game_state_captive_droid_active(&powered->droids[i])) {
                active = true;
                powered->droids[i].energy = 1;
            }
        /* This is a terrain-only probe before the player may have
         * connected a droid. Never change the live roster. */
        if (!active) {
            powered->droids[0].hp_max = 0;
            powered->droids[0].chip_installed = true;
            powered->droids[0].energy = 1;
        }
        gs = powered;
    }
    int x = gs->party_x, y = gs->party_y;
    for (unsigned i = 0; i < 4u; ++i) {
        int nx = x + dx[i], ny = y + dy[i];
        if (nx < 0 || nx >= MAP_WIDTH || ny < 0 || ny >= MAP_HEIGHT ||
            combat_cell_occupied(creatures, gs->current_level, nx, ny)) continue;
        if (game_state_can_move_party(gs, dx[i], dy[i]) ||
            game_state_can_enter_after_opening_door(gs, dx[i], dy[i]) ||
            captive_native_can_pass_iris(gs, dx[i], dy[i])) {
            /* A linked passage can lead to a different cell. The movement
             * guard checks both cells, so recovery must check both too. */
            int end_x, end_y;
            game_state_captive_step_endpoint(gs, nx, ny, &end_x, &end_y);
            if ((end_x != nx || end_y != ny) &&
                combat_cell_occupied(creatures, gs->current_level, end_x, end_y)) continue;
            free(powered);
            return true;
        }
    }
    free(powered);
    return false;
}

/* A linked exit is usable only if its destination is unoccupied. */
static bool captive_check_linked_landing_exit(const GameState *source) {
    GameState *probe = malloc(sizeof(*probe));
    CreatureList *actors = calloc(1u, sizeof(*actors));
    if (!probe || !actors) { free(probe); free(actors); return false; }
    *probe = *source;
    probe->party_x = 10;
    probe->party_y = 10;
    probe->captive_gm_cx = 0u;
    probe->captive_step_records.valid = 0u;
    static const int dx[4] = {0, 1, 0, -1}, dy[4] = {-1, 0, 1, 0};
    for (unsigned i = 0u; i < 4u; ++i) {
        MapCell *cell = &probe->levels[0].cells[10 + dy[i]][10 + dx[i]];
        cell->type = CELL_WALL;
        cell->flags = 0u;
    }
    MapCell *link = &probe->levels[0].cells[10][11];
    link->type = CELL_FLOOR;
    link->captive_code = 0x36u;
    link->gm_source_type = UINT16_MAX;
    memset(probe->captive_runtime.links, 0xff, sizeof(probe->captive_runtime.links));
    const uint8_t record[6] = {11u, 10u, 20u, 12u, 0u, 0u};
    memcpy(probe->captive_runtime.links, record, sizeof(record));
    bool ok = captive_native_landing_has_exit(probe, actors);
    actors->num_creatures = 1;
    actors->creatures[0].active = true;
    actors->creatures[0].level = 0;
    actors->creatures[0].x = 20;
    actors->creatures[0].y = 12;
    ok = ok && !captive_native_landing_has_exit(probe, actors);
    free(actors);
    free(probe);
    return ok;
}

/* A landing marker blocks ordinary re-entry. A single step can therefore
 * leave the party stranded next to it even when the landing itself had an
 * exit. Offer the existing explicit recovery option only at that boundary. */
static void captive_update_landing_recovery(GameState *gs,
    const CreatureList *actors, bool orbit_available) {
    captive_isolated_landing = false;
    captive_isolated_orbit_available = false;
    captive_edge_recovery = false;
    if (!gs || !actors || gs->game_type != GAME_CAPTIVE || gs->num_levels != 1 ||
        gs->current_level != 0 || !game_state_captive_near_landing(gs) ||
        captive_native_landing_has_exit(gs, actors)) return;
    captive_isolated_landing = true;
    captive_isolated_orbit_available = orbit_available;
    captive_isolated_x = gs->party_x;
    captive_isolated_y = gs->party_y;
    captive_isolated_seed = gs->mission_seed;
}

/* A saved point table can outlive a navigation seed advance. The GM
 * handoff retains its own seed, while the snapshot identifies the table. */
static void captive_restore_route_index(GameState *gs) {
    if (!gs || gs->game_type != GAME_CAPTIVE || gs->num_levels != 1 ||
        !captive_navigation_points_valid) return;
    if (gs->mission_seed > UINT16_MAX ||
        (!gs->captive_navigation_snapshot.valid &&
         gs->captive_gm_dx != (uint16_t)gs->mission_seed)) {
        gs->captive_route_index = 0u;
        return;
    }
    CaptiveNavigationPointSets points;
    CaptiveNavigationGmHandoff handoff = {
        gs->captive_gm_ax, gs->captive_gm_bx, gs->captive_gm_cx, gs->captive_gm_dx
    };
    bool generated = gs->captive_navigation_snapshot.valid
        ? captive_navigation_points_restore(&gs->captive_navigation_snapshot,
            captive_navigation_displacements, &points)
        : captive_navigation_points_generate((uint16_t)gs->mission_seed,
            captive_navigation_displacements, &points);
    if (!generated) {
        gs->captive_route_index = 0u;
    } else if (gs->captive_route_index) {
        if (!captive_navigation_handoff_matches_route(&points, &handoff, gs->captive_route_index))
            gs->captive_route_index = 0u;
    } else {
        (void)captive_navigation_handoff_route(&points, &handoff, &gs->captive_route_index);
    }
}

/* Reconstruct recovery availability after loading a save. Only a genuine
 * GM landing marker with no usable adjacent passage qualifies. */
static void captive_restore_landing_recovery(GameState *gs, const CreatureList *actors) {
    captive_isolated_landing = false;
    captive_isolated_orbit_available = false;
    captive_edge_recovery = false;
    /* A save restores gameplay state, but host clocks and flight tokens belong
     * to the session that was active before loading. */
    captive_native_clear_flight();
    memset(&captive_native_move_clock, 0, sizeof(captive_native_move_clock));
    memset(&captive_native_tick_clock, 0, sizeof(captive_native_tick_clock));
    if (gs && gs->game_type == GAME_CAPTIVE && gs->num_levels == 1 &&
        (gs->captive_saved_orbit_valid || gs->captive_navigation_snapshot.valid)) {
        /* Presentation resumes a saved reveal after route validation. */
        if (gs->captive_saved_reveal.active) captive_holamap_prepare(gs);
        else captive_holamap_reset(gs);
    }
    captive_restore_route_index(gs);
    bool orbit_available = false;
    if (gs && gs->captive_saved_orbit_valid && captive_navigation_points_valid &&
        captive_holamap.navigation_points_valid &&
        gs->captive_route_index == gs->captive_saved_orbit.route_index &&
        gs->captive_route_index <= CAPTIVE_NAVIGATION_ROUTE_POINT_COUNT) {
        CaptiveNavigationFlight flight = gs->captive_saved_orbit;
        if (flight.active && flight.phase == 6u &&
            (gs->captive_route_index || gs->captive_gm_cx == 1u) &&
            captive_transit_tables_valid &&
            holamap_route_discovered(&captive_holamap, flight.route_index) &&
            captive_navigation_flight_matches_points(&flight, &captive_holamap.navigation_points) &&
            captive_native_flight_checkpoint_valid(&flight)) {
            captive_native_flight = flight;
            orbit_available = true;
        }
    }
    captive_update_landing_recovery(gs, actors, orbit_available);
    /* Restore the recovery UI only for an interaction already recorded in
     * the save. Standing at the edge alone must not set the dirty byte. */
    if (!captive_isolated_landing && gs && gs->captive_runtime_active &&
        gs->captive_runtime.navigation_dirty)
        (void)captive_request_edge_recovery(gs);
}

/* Host input and timing belong to the previous session when starting or
 * loading a game. The map and any saved flight are restored separately. */
static void captive_reset_session_presentation(void) {
    memset(&captive_password_dialog, 0, sizeof(captive_password_dialog));
    /* Input repeats and pause diagnostics belong to the previous session. */
    ++captive_input_reset_generation;
    captive_probe_droid = captive_probe_slot = -1;
    captive_probe_dungeon_overlay = false;
    memset(&captive_native_reveal, 0, sizeof(captive_native_reveal));
    captive_event_pause = false;
    captive_event_pause_position = 0u;
    memset(&captive_native_move_clock, 0, sizeof(captive_native_move_clock));
    memset(&captive_native_tick_clock, 0, sizeof(captive_native_tick_clock));
}

/* Loading can cross between navigation and dungeon views. Restore the
 * presentation for the loaded state regardless of the originating view. */
static void restore_loaded_game_presentation(GameState *gs,
    CreatureList *actors, PuzzleList *level_puzzles, Automap *automap_state) {
    if (!gs || !actors || !level_puzzles) return;
    captive_loaded_route_unverified = false;
    captive_reset_session_presentation();
    uint16_t loaded_route_index = gs->captive_route_index;
    /* Restore and validate the route before using it for a setup handoff.
     * A stale route index must not advance a loaded dungeon. */
    captive_restore_landing_recovery(gs, actors);
    if (gs->game_type == GAME_CAPTIVE && gs->mode == STATE_GAME &&
        gs->captive_runtime_active &&
        !captive_native_setup_route_valid(gs)) {
        /* An unverified route must not be resumed as an ordinary dungeon.
         * Keep the loaded state available for loading an earlier checkpoint. */
        if (loaded_route_index) gs->captive_route_index = loaded_route_index;
        captive_isolated_landing = false;
        captive_isolated_orbit_available = false;
        captive_edge_recovery = false;
        captive_stop_runtime_at(CAPTIVE_PAUSE_RUNTIME_FAILURE);
        memcpy(pause_background, framebuffer, sizeof(pause_background));
        pause_cursor = 0;
        gs->mode = STATE_PAUSE;
        gs->paused = true;
        if (automap_state) automap_restore_captive(automap_state, gs);
        msg_push(_("Loaded route could not be verified. Load an earlier save."), 0xFFFFFF44);
        return;
    }
    /* A checkpoint can be saved on the setup target before the handoff.
     * Resume the same staged transition that movement normally triggers. */
    if (gs && gs->mode == STATE_GAME && !captive_live_session_active &&
        game_state_captive_setup_pending(gs)) {
        if (!captive_native_setup_route_valid(gs)) {
            gs->captive_route_index = 0u;
            msg_push(_("Unable to verify the loaded route."), 0xFFFFFF44);
        } else if (captive_native_advance_setup(gs, actors, level_puzzles, automap_state))
            captive_restore_landing_recovery(gs, actors);
        else
            msg_push(_("Unable to load the next dungeon phase. Press Enter to retry."),
                     0xFFFFFF44);
    }
    if (gs->mode == STATE_HOLAMAP || gs->mode == STATE_SPACE_FLIGHT ||
        gs->mode == STATE_ORBIT ||
        (gs->mode == STATE_GAME && gs->captive_runtime_active &&
         gs->captive_saved_reveal.active)) {
        bool restoring_route = gs->captive_saved_orbit_valid != 0u;
        captive_holamap_reset(gs);
        captive_loaded_route_unverified = restoring_route && gs->mode == STATE_HOLAMAP &&
                                          !captive_probe_dungeon_overlay;
        music_play_for_game(gs, MUSIC_HOLOMAP);
    } else {
        if (automap_state) automap_restore_captive(automap_state, gs);
        if (gs->game_type == GAME_CAPTIVE) music_play_for_game(gs, MUSIC_BASE);
    }
}

static void captive_show_loaded_notice(const GameState *gs) {
    bool stopped = gs && gs->mode == STATE_PAUSE && captive_event_pause &&
        captive_event_pause_position == CAPTIVE_PAUSE_RUNTIME_FAILURE;
    bool unverified = stopped || captive_loaded_route_unverified;
    captive_show_notice(unverified ? _("Loaded route could not be verified.") : _("Game loaded"),
                        unverified ? 0xFFFF4444 : 0xFFFFFF44);
    captive_loaded_route_unverified = false;
}

/* Continue can load a valid file whose navigation token cannot be verified.
 * Give that warning priority over the alternate-slot notice. */
static void captive_show_continue_notice(const GameState *gs, bool used_fallback) {
    if (captive_loaded_route_unverified ||
        (gs && gs->mode == STATE_PAUSE && captive_event_pause &&
         captive_event_pause_position == CAPTIVE_PAUSE_RUNTIME_FAILURE))
        captive_show_loaded_notice(gs);
    else if (used_fallback)
        captive_show_notice(_("Another valid save loaded"), 0xFFFFFF44);
}

static void captive_navigation_quick_io(GameState *gs, CreatureList *creatures,
    PuzzleList *puzzles, Automap *automap, bool saving) {
    char leaf[64], path[SAVE_DIRECTORY_MAX + 64];
    if (quicksave_slot >= 0)
        snprintf(leaf, sizeof(leaf), "opencaptive_slot%d.sav", quicksave_slot);
    else
        snprintf(leaf, sizeof(leaf), "opencaptive.sav");
    bool ok = saving
        ? save_path_for_write(app_save_directory, leaf, path, sizeof(path)) &&
          captive_save_holomap(gs, path)
        : save_path_for_read(app_save_directory, leaf, path, sizeof(path)) &&
          captive_load_game(gs, creatures, puzzles, path);
    captive_finish_dialog_io(ok);
    if (ok && !saving)
        restore_loaded_game_presentation(gs, creatures, puzzles, automap);
    if (ok && !saving) captive_show_loaded_notice(gs);
    else captive_show_notice(ok
        ? (saving ? _("Game saved") : _("Game loaded"))
        : (saving ? _("Could not save game") : _("Could not load game")),
        ok ? 0xFFFFFF44 : 0xFFFF4444);
}

static void captive_probe_overlay_disk_io(GameState *gs, CreatureList *actors,
    PuzzleList *level_puzzles, Automap *automap, bool saving) {
    if (!gs || gs->mode != STATE_HOLAMAP || !captive_probe_dungeon_overlay) {
        captive_finish_dialog_io(false);
        return;
    }
    if (saving && !captive_native_reveal.active) {
        SDL_Event key = {0};
        key.type = SDL_EVENT_KEY_DOWN;
        key.key.key = SDLK_F5;
        gs->mode = STATE_GAME;
        game_handle_input(gs, &key, automap);
        gs->mode = STATE_HOLAMAP;
        return;
    }
    char leaf[64], path[SAVE_DIRECTORY_MAX + 64];
    if (quicksave_slot >= 0)
        snprintf(leaf, sizeof(leaf), "opencaptive_slot%d.sav", quicksave_slot);
    else
        snprintf(leaf, sizeof(leaf), "opencaptive.sav");
    bool ok = saving
        ? save_path_for_write(app_save_directory, leaf, path, sizeof(path)) &&
          captive_save_dungeon_reveal(gs, actors, level_puzzles, path)
        : save_path_for_read(app_save_directory, leaf, path, sizeof(path)) &&
          captive_load_game(gs, actors, level_puzzles, path);
    captive_finish_dialog_io(ok);
    if (ok && !saving) {
        captive_probe_dungeon_overlay = false;
        captive_probe_droid = captive_probe_slot = -1;
        captive_probe_dragging = false;
        ++captive_input_reset_generation;
        restore_loaded_game_presentation(gs, actors, level_puzzles, automap);
        captive_show_loaded_notice(gs);
    } else {
        captive_show_notice(ok
            ? (saving ? _("Game saved") : _("Game loaded"))
            : (saving ? _("Could not save game") : _("Could not load game")),
            ok ? 0xFFFFFF44 : 0xFFFF4444);
    }
}

/* A missing map must leave both the inventory and discovery mask untouched. */
static bool captive_native_drop_probe(GameState *gs, Holamap *map,
                                      unsigned droid, unsigned slot,
                                      int canvas_x, int canvas_y) {
    uint8_t type, dropped;
    uint16_t point_index, encoded_index;
    if (!gs || !map || !holamap_contains_map_pixel(canvas_x, canvas_y) ||
        captive_native_reveal.active ||
        captive_reveal_style.point_count < 2u || !map->navigation_points_valid ||
        map->navigation.scale > 8u ||
        !captive_navigation_reveal_target(&map->navigation_points,
            gs->captive_discovery_mask, &type, &point_index, &encoded_index) ||
        type > 11u || point_index != encoded_index ||
        (type == 11u ? (point_index != 0u || !map->navigation_points.reserved_valid)
                     : point_index == 0u)) return false;
    Holamap candidate = *map;
    holamap_set_discovery_mask(&candidate,
        (uint16_t)(gs->captive_discovery_mask | (1u << (type - 1u))));
    candidate.focused_discovery = 0u;
    uint16_t previous_mask = gs->captive_discovery_mask;
    if (!game_state_drop_planet_probe(gs, droid, slot, &dropped)) return false;
    /* CAPPO sets the discovery bit at E3D8 when the flight ends. */
    gs->captive_discovery_mask = previous_mask;
    CaptiveNavigationPoint target = map->navigation_points.reserved;
    if (point_index) {
        bool a = point_index <= CAPTIVE_NAVIGATION_POINT_A_COUNT;
        size_t index = a ? point_index - 1u : point_index - CAPTIVE_NAVIGATION_POINT_A_COUNT - 1u;
        target = a ? map->navigation_points.set_a[index] : map->navigation_points.set_b[index];
    }
    uint32_t scale = 1u << map->navigation.scale;
    uint16_t start_x = (uint16_t)((uint32_t)(canvas_x - CAPTIVE_NAVIGATION_FRAME_LEFT - map->navigation.x) * scale);
    uint16_t start_y = (uint16_t)((uint32_t)(canvas_y - CAPTIVE_NAVIGATION_FRAME_TOP - map->navigation.y) * scale);
    captive_navigation_reveal_start(&captive_native_reveal, start_x, start_y,
                                    (uint16_t)target.x, (uint16_t)target.y);
    captive_reveal_destination = candidate;
    captive_reveal_update_ms = SDL_GetTicks();
    return true;
}

/* The selected probe can be dragged from its native hint to the map. */
static bool captive_probe_handle_at(float x, float y) {
    return x >= 12.0f && x < 308.0f && y >= 174.0f && y < 197.0f;
}

static void captive_drop_selected_probe(GameState *gs, int x, int y) {
    if (captive_probe_droid < 0 || captive_probe_slot < 0) return;
    if (captive_native_drop_probe(gs, &captive_holamap, (unsigned)captive_probe_droid,
                                 (unsigned)captive_probe_slot, x, y)) {
        captive_show_notice(_("Probe launched"), 0xFFFFFF44);
        captive_probe_droid = captive_probe_slot = -1;
    } else
        captive_show_notice(_("Cannot reveal a base here. Probe retained."), 0xFFFFAA44);
}

static void captive_native_reveal_update(GameState *gs) {
    if (!captive_native_reveal.active) return;
    unsigned ticks = captive_navigation_flight_ticks_due(&captive_reveal_update_ms,
                                                          SDL_GetTicks());
    while (ticks-- && captive_native_reveal.active) {
        if (captive_navigation_reveal_tick(&captive_native_reveal)) {
            captive_holamap = captive_reveal_destination;
            gs->captive_discovery_mask = captive_reveal_destination.discovery_mask;
            captive_show_notice(_("Probe reveals a base"), 0xFFFFFF44);
        }
    }
}

/* Exercise the real save format while the reveal is still in flight. */
static bool captive_check_probe_flight_save(const GameState *gs) {
    if (!gs || !captive_native_reveal.active) return false;
    char leaf[80], path[SAVE_DIRECTORY_MAX + 64];
    bool reserved = false;
    for (unsigned attempt = 0u; attempt < 128u; ++attempt) {
        snprintf(leaf, sizeof(leaf), "probe-flight-check-%u.sav", attempt);
        if (!save_path_for_write(app_save_directory, leaf, path, sizeof(path))) return false;
        FILE *file = fopen(path, "wbx");
        if (file) {
            if (fclose(file) != 0) { remove(path); return false; }
            reserved = true;
            break;
        }
        if (errno != EEXIST) return false;
    }
    if (!reserved) return false;
    GameState *restored = calloc(1u, sizeof(*restored));
    CreatureList *actors = calloc(1u, sizeof(*actors));
    PuzzleList *puzzles = calloc(1u, sizeof(*puzzles));
    bool ok = restored && actors && puzzles && captive_save_holomap(gs, path) &&
        load_game(restored, actors, puzzles, path) &&
        restored->captive_discovery_mask == gs->captive_discovery_mask &&
        restored->captive_marked_count == gs->captive_marked_count &&
        restored->captive_reveal_mask == captive_reveal_destination.discovery_mask &&
        restored->captive_saved_reveal.active &&
        restored->captive_saved_reveal.x == captive_native_reveal.x &&
        restored->captive_saved_reveal.y == captive_native_reveal.y &&
        restored->captive_saved_reveal.remaining == captive_native_reveal.remaining &&
        restored->captive_saved_reveal.step_x == captive_native_reveal.step_x &&
        restored->captive_saved_reveal.step_y == captive_native_reveal.step_y &&
        restored->captive_view_x == captive_holamap.navigation.x &&
        restored->captive_view_y == captive_holamap.navigation.y &&
        restored->captive_view_scale == captive_holamap.navigation.scale &&
        memcmp(restored->droids[2].items, gs->droids[2].items,
               sizeof(gs->droids[2].items)) == 0;
    if (ok) {
        /* A checksummed save with a displaced reveal must be rejected before
         * it can replace the current session. */
        GameState *damaged = malloc(sizeof(*damaged));
        GameState *untouched = malloc(sizeof(*untouched));
        ok = damaged && untouched;
        if (ok) {
            *damaged = *restored;
            damaged->captive_saved_reveal.x ^= 0x10000u;
            *untouched = *gs;
            ok = !captive_saved_reveal_valid(damaged) &&
                save_game(damaged, actors, puzzles, path) &&
                !captive_load_game(untouched, actors, puzzles, path) &&
                memcmp(untouched, gs, sizeof(*gs)) == 0;
        }
        free(damaged);
        free(untouched);
    }
    if (ok) {
        Holamap original_map = captive_holamap;
        Holamap original_destination = captive_reveal_destination;
        CaptiveNavigationReveal original_reveal = captive_native_reveal;
        uint64_t original_clock = captive_reveal_update_ms;
        CaptiveNavigationReveal expected = original_reveal;
        captive_holamap_reset(restored);
        ok = captive_native_reveal.active &&
            captive_reveal_destination.discovery_mask == original_destination.discovery_mask;
        bool done = captive_navigation_reveal_tick(&expected);
        if (!done) {
            (void)captive_navigation_reveal_tick(&captive_native_reveal);
            ok = ok && captive_native_reveal.x == expected.x &&
                captive_native_reveal.y == expected.y &&
                captive_native_reveal.remaining == expected.remaining;
        }
        while (captive_native_reveal.active)
            if (captive_navigation_reveal_tick(&captive_native_reveal)) {
                captive_holamap = captive_reveal_destination;
                restored->captive_discovery_mask = captive_reveal_destination.discovery_mask;
            }
        ok = ok && restored->captive_discovery_mask == original_destination.discovery_mask;
        captive_holamap = original_map;
        captive_reveal_destination = original_destination;
        captive_native_reveal = original_reveal;
        captive_reveal_update_ms = original_clock;
    }
    free(puzzles);
    free(actors);
    free(restored);
    remove(path);
    return ok;
}

static bool captive_native_land(GameState *gs, Automap *automap_state,
                                CreatureList *creatures,
                                PuzzleList *puzzles, const char **failure) {
    uint16_t landing_index;
    CaptiveNavigationGmHandoff handoff;
    if (failure) *failure = "landing selection rejected";
    if (!automap_state || !creatures || !puzzles ||
        captive_native_landing_status(gs, &landing_index, &handoff) !=
            CAPTIVE_LAND_READY)
        return false;

    /* Stage the complete map and entities before committing either. */
    GameState *candidate = malloc(sizeof(*candidate));
    if (!candidate) {
        if (failure) *failure = "map staging allocation failed";
        return false;
    }
    *candidate = *gs;
    if (getenv("OPEN_CAPTIVE_LANDING_PARAMETERS"))
        fprintf(stderr, "Landing parameters ax=%04x bx=%04x cx=%04x dx=%04x\n",
                handoff.ax, handoff.bx, handoff.cx, handoff.dx);
    CreatureList candidate_creatures;
    combat_init(&candidate_creatures);
    /* Selector one enters the generated boundary directly. It has no
     * surface landing marker or selector-two setup waypoint. */
    bool prepared = landing_index == 0u
        ? game_state_new_captive_mission_with_gm_params(candidate, gs->mission,
            handoff.ax, handoff.bx, handoff.cx, handoff.dx)
        : game_state_new_captive_mission_at_landing(candidate, gs->mission,
            handoff.ax, handoff.bx, handoff.cx, handoff.dx);
    if (prepared) {
        candidate->captive_route_index = landing_index;
        uint16_t map_seed = candidate->captive_navigation_snapshot.valid
            ? candidate->captive_navigation_snapshot.map_seed
            : (uint16_t)candidate->mission_seed;
        prepared = candidate->mission_seed <= UINT16_MAX &&
            captive_navigation_points_capture(&candidate->captive_navigation_snapshot,
                map_seed, &captive_holamap.navigation_points);
        candidate->captive_saved_orbit_valid = 1u;
        candidate->captive_saved_orbit = captive_native_flight;
        candidate->captive_view_focused_discovery = 0u;
    }
    if (!prepared && failure) *failure = "GM map or landing marker rejected";
    if (prepared) {
        /* Setup groups have variable instance counts. Retain the complete
         * generated schedule and run it in the corresponding CAPPO mode. */
        prepared = captive_native_prepare_dungeon_runtime(candidate, NULL);
        if (!prepared && failure) *failure = "native dungeon runtime initialization failed";
        /* Import individually representable groups even on mixed levels.
         * The runtime retains the complete schedule for the remaining groups. */
        if (prepared) {
            size_t unrepresented_groups = 0u;
            CaptiveImportResult imported = combat_import_captive_native_groups(
                candidate, &candidate_creatures, &unrepresented_groups);
            if (imported != CAPTIVE_IMPORT_OK) {
                prepared = false;
                if (failure) *failure = "native entity import failed";
                fprintf(stderr, "Captive actor import rejected (%d)\n", (int)imported);
            } else if (unrepresented_groups && getenv("OPEN_CAPTIVE_LANDING_PARAMETERS"))
                fprintf(stderr, "Captive: %zu groups await presentation\n",
                        unrepresented_groups);
        }
    }
    if (prepared) {
        DungeonLevel *level = &candidate->levels[0];
        MapCell *player_cell = &level->cells[candidate->party_y][candidate->party_x];
        prepared = landing_index == 0u
            ? candidate->party_y == 0 && candidate->party_x == candidate->captive_return_target &&
              player_cell->type == CELL_FLOOR
            : (player_cell->captive_code & 0x7Fu) == 0x2Eu;
        unsigned iris_count = prepared ? captive_iris_mark_level(level) : 0u;
        if (landing_index == 1u && captive_is_first_base_fixture(candidate))
            prepared = prepared && iris_count == 1u &&
                level->cells[21][22].type == CELL_IRIS_LOCKED_0 &&
                level->cells[21][22].captive_iris_index == 9u;
        if (!prepared && failure) *failure = "iris or landing cell validation failed";
    }
    if (!prepared) {
        free(candidate);
        return false;
    }
    /* GM can generate a landing with no immediately traversable neighbor.
     * Preserve the original map and allow the player to inspect the site. */
    bool has_exit = captive_native_landing_has_exit(candidate, &candidate_creatures);
    *gs = *candidate;
    *creatures = candidate_creatures;
    free(candidate);
    if (failure) *failure = NULL;

    captive_native_flight_active = false;
    captive_orbit_arrived = false;
    captive_event_pause = false;
    /* Stop held map controls at the LAND boundary. The player can press
     * movement again after releasing the navigation keys. */
    ++captive_input_reset_generation;
    automap_restore_captive(automap_state, gs);
    puzzle_init(puzzles);
    music_play_for_game(gs, MUSIC_BASE);
    captive_update_landing_recovery(gs, creatures, true);
    if (!has_exit)
        captive_show_notice(captive_can_recover_landing(gs)
            ? _("No passage available. Pause to recover.")
            : _("No adjacent passage available."), 0xFFFFFF44);
    printf("Native LAND entered point %u at (%d,%d), facing south; %d GM entities loaded\n",
           (unsigned)landing_index, gs->party_x, gs->party_y, creatures->num_creatures);
    return true;
}

static bool captive_native_request_land(GameState *gs, Automap *automap_state,
                                        CreatureList *creatures, PuzzleList *puzzles) {
    uint16_t index;
    CaptiveNavigationGmHandoff handoff;
    if (captive_native_landing_status(gs, &index, &handoff) != CAPTIVE_LAND_READY)
        return false;
    const char *failure = NULL;
    bool landed = captive_native_land(gs, automap_state, creatures, puzzles, &failure);
    captive_landing_failure_until_ms = landed ? 0u : SDL_GetTicks() + 3000u;
    captive_landing_failure_label = NULL;
    if (!landed && failure) {
        fprintf(stderr, "Native LAND failed: %s\n", failure);
        if (strcmp(failure, "map staging allocation failed") == 0)
            captive_landing_failure_label = _("Insufficient memory for landing");
        else if (strcmp(failure, "GM map or landing marker rejected") == 0)
            captive_landing_failure_label = _("Landing map validation failed");
        else if (strcmp(failure, "iris or landing cell validation failed") == 0)
            captive_landing_failure_label = _("Landing entry validation failed");
        else
            captive_landing_failure_label = _("Landing runtime unavailable");
    }
    return landed;
}

/* The native orbit status line is also a mouse control. It performs the
 * same focus or LAND action as the corresponding keyboard shortcut. */
static bool captive_native_orbit_status_click(const OpenCaptiveRenderer *renderer,
    const SDL_MouseButtonEvent *button, GameState *gs, Automap *automap_state,
    CreatureList *creatures, PuzzleList *puzzles) {
    float x, y;
    if (!button || button->button != SDL_BUTTON_LEFT || captive_live_session_active ||
        !window_to_canvas(renderer, button->x, button->y, &x, &y) ||
        x < 32.0f || x >= 176.0f || y < 188.0f || y >= CAPTIVE_ORIGINAL_HEIGHT)
        return false;
    uint16_t index;
    CaptiveNavigationGmHandoff handoff;
    CaptiveLandingStatus status = captive_native_landing_status(gs, &index, &handoff);
    if (status == CAPTIVE_LAND_READY)
        return captive_native_request_land(gs, automap_state, creatures, puzzles);
    if (status == CAPTIVE_LAND_SELECT_POINT || status == CAPTIVE_LAND_OTHER_ROUTE) {
        if (!holamap_focus_landing_route(&captive_holamap, captive_native_flight.route_index))
            captive_show_notice(_("Landing point cannot be focused"), 0xFFFFAA44);
        return true;
    }
    return false;
}

/* Explore static terrain using the same movement and door-side gates as
 * play. Actors are transient, so this measures terrain connectivity only. */
typedef struct {
    unsigned record_dependent, door, iris, marked, wall, other;
} CaptiveTerrainBoundary;

static bool captive_native_terrain_reachable(const GameState *gs,
                                             unsigned *reachable_count,
                                             bool *iris_reachable,
                                             CaptiveTerrainBoundary *boundary,
                                             bool *setup_reachable,
                                             bool open_indexed_irises) {
    if (!gs || !reachable_count || !iris_reachable || gs->current_level < 0 ||
        gs->current_level >= gs->num_levels || gs->current_level >= MAX_LEVELS ||
        gs->party_x < 0 || gs->party_x >= MAP_WIDTH ||
        gs->party_y < 0 || gs->party_y >= MAP_HEIGHT) return false;
    GameState *probe = malloc(sizeof(*probe));
    if (!probe) return false;
    *probe = *gs;
    bool seen[MAP_HEIGHT][MAP_WIDTH] = {{false}};
    int queue[MAP_WIDTH * MAP_HEIGHT];
    unsigned head = 0u, tail = 0u;
    static const int dx[4] = {0, 1, 0, -1}, dy[4] = {-1, 0, 1, 0};
    seen[gs->party_y][gs->party_x] = true;
    queue[tail++] = gs->party_y * MAP_WIDTH + gs->party_x;
    *iris_reachable = false;
    if (setup_reachable) *setup_reachable = false;
    while (head < tail) {
        int position = queue[head++];
        probe->party_x = position % MAP_WIDTH;
        probe->party_y = position / MAP_WIDTH;
        if (setup_reachable && probe->party_x == gs->captive_setup_x &&
            probe->party_y == gs->captive_setup_y) *setup_reachable = true;
        for (unsigned d = 0; d < 4u; ++d) {
            int x = probe->party_x + dx[d], y = probe->party_y + dy[d];
            if (x < 0 || x >= MAP_WIDTH || y < 0 || y >= MAP_HEIGHT) continue;
            MapCell *cell = &probe->levels[probe->current_level].cells[y][x];
            if (captive_iris_is_locked(cell->type)) *iris_reachable = true;
            if ((!game_state_can_move_party(probe, dx[d], dy[d]) &&
                 !game_state_can_enter_after_opening_door(probe, dx[d], dy[d]) &&
                 !(open_indexed_irises && captive_native_can_pass_iris(probe, dx[d], dy[d]))))
                continue;
            int ex, ey;
            game_state_captive_step_endpoint(probe, x, y, &ex, &ey);
            if (seen[ey][ex]) continue;
            seen[ey][ex] = true;
            queue[tail++] = ey * MAP_WIDTH + ex;
        }
    }
    *reachable_count = tail;
    if (boundary) {
        memset(boundary, 0, sizeof(*boundary));
        bool counted[MAP_HEIGHT][MAP_WIDTH] = {{false}};
        for (unsigned i = 0; i < tail; ++i) {
            int px = queue[i] % MAP_WIDTH, py = queue[i] / MAP_WIDTH;
            for (unsigned d = 0; d < 4u; ++d) {
                int x = px + dx[d], y = py + dy[d];
                if (x < 0 || x >= MAP_WIDTH || y < 0 || y >= MAP_HEIGHT ||
                    seen[y][x] || counted[y][x]) continue;
                counted[y][x] = true;
                const MapCell *cell = &gs->levels[gs->current_level].cells[y][x];
                unsigned code = cell->captive_code & 0x7Fu;
                if (captive_iris_is_locked(cell->type)) ++boundary->iris;
                else if (cell->type == CELL_DOOR || cell->type == CELL_DOOR_LOCKED)
                    ++boundary->door;
                else if (code == 0x1Bu || (code >= 0x50u && code <= 0x5Fu))
                    ++boundary->record_dependent;
                else if (cell->captive_code & 0x80u) ++boundary->marked;
                else if (cell->type == CELL_WALL) ++boundary->wall;
                else ++boundary->other;
            }
        }
    }
    free(probe);
    return true;
}

/* Replay a static setup route with the normal movement and panel operations.
 * This search keeps actors at their initial positions and does not tick time. */
static bool captive_check_replan(const GameState *walk, const CreatureList *actors,
    int goal, int path[MAP_WIDTH * MAP_HEIGHT], unsigned *length, bool allow_openings);

/* A live actor may vacate its marked cell before the party reaches it.
 * Plan through that cell, then wait or replan using the committed map. */
static bool captive_check_setup_step(GameState *walk, const CreatureList *actors,
                                      int dx, int dy, bool live) {
    int x = walk->party_x + dx, y = walk->party_y + dy;
    MapCell *cell = &walk->levels[walk->current_level].cells[y][x];
    uint8_t flags = cell->flags;
    if (live && combat_cell_occupied(actors, walk->current_level, x, y))
        cell->flags &= 0x7fu;
    bool pass = game_state_can_move_party(walk, dx, dy) ||
        game_state_can_enter_after_opening_door(walk, dx, dy) ||
        captive_native_can_pass_iris(walk, dx, dy);
    cell->flags = flags;
    return pass;
}

/* A sealed boundary can still be inspected and exited through the pause menu.
 * Exercise the actual input and landing paths on a copy of the session. */
static bool captive_check_boundary_recovery(const GameState *gs) {
    if (!gs || gs->party_y != 0 || gs->party_x != gs->captive_return_target ||
        gs->captive_runtime.return_clock.phase == 3u) return false;
    GameState *probe = malloc(sizeof(*probe));
    CreatureList *actors = calloc(1u, sizeof(*actors));
    PuzzleList *level_puzzles = calloc(1u, sizeof(*level_puzzles));
    Automap *map = calloc(1u, sizeof(*map));
    if (!probe || !actors || !level_puzzles || !map) {
        free(probe); free(actors); free(level_puzzles); free(map);
        return false;
    }
    Holamap saved_map = captive_holamap;
    CaptiveNavigationFlight saved_flight = captive_native_flight;
    bool saved_active = captive_native_flight_active, saved_arrived = captive_orbit_arrived;
    bool saved_landing = captive_isolated_landing, saved_orbit = captive_isolated_orbit_available;
    bool saved_edge = captive_edge_recovery, saved_path = captive_flight_path_set;
    bool saved_request = captive_landing_requested;
    uint64_t saved_time = captive_native_flight_update_ms;
    uint64_t saved_failure = captive_landing_failure_until_ms;
    int saved_x = captive_isolated_x, saved_y = captive_isolated_y;
    uint32_t saved_seed = captive_isolated_seed;
    *probe = *gs;
    SDL_Event input = {0};
    input.type = SDL_EVENT_KEY_DOWN;
    input.key.key = SDLK_D;
    for (unsigned i = 0u; probe->party_dir != DIR_NORTH && i < 4u; ++i)
        game_handle_input(probe, &input, NULL);
    input.key.key = SDLK_RETURN;
    if (probe->party_dir == DIR_NORTH) game_handle_input(probe, &input, NULL);
    bool ok = captive_can_recover_landing(probe) && captive_edge_recovery &&
        probe->captive_runtime.navigation_dirty == 0xffu;
    if (ok) {
        probe->captive_gm_ax ^= 1u;
        ok = !captive_can_recover_landing(probe) &&
            !captive_can_abandon_dungeon(probe) && !captive_can_abandon_to_map(probe);
        probe->captive_gm_ax ^= 1u;
    }
    if (ok) {
        GameState *fallback = malloc(sizeof(*fallback));
        ok = fallback != NULL;
        if (fallback) {
            *fallback = *probe;
            fallback->mode = STATE_PAUSE;
            fallback->paused = true;
            fallback->captive_saved_orbit_valid = 0u;
            Holamap map_before = captive_holamap;
            fallback->captive_view_valid = 1u;
            fallback->captive_view_scale = map_before.navigation.scale;
            fallback->captive_view_x = map_before.navigation.x;
            fallback->captive_view_y = map_before.navigation.y;
            fallback->captive_view_symbols_valid = 0u;
            CaptiveNavigationFlight flight_before = captive_native_flight;
            bool active_before = captive_native_flight_active;
            bool arrived_before = captive_orbit_arrived;
            bool isolated_before = captive_isolated_landing;
            bool orbit_before = captive_isolated_orbit_available;
            bool edge_before = captive_edge_recovery;
            uint64_t generation_before = captive_input_reset_generation;
            CaptiveNavigationPointSnapshot expected;
            bool captured = captive_navigation_points_capture(&expected,
                fallback->captive_navigation_snapshot.valid
                    ? fallback->captive_navigation_snapshot.map_seed : (uint16_t)fallback->mission_seed,
                &map_before.navigation_points);
            captive_isolated_orbit_available = true;
            ok = captured && captive_recover_isolated_landing(fallback) &&
                fallback->mode == STATE_HOLAMAP && !fallback->num_levels &&
                fallback->captive_navigation_snapshot.valid &&
                fallback->captive_navigation_snapshot.map_seed == expected.map_seed &&
                memcmp(fallback->captive_navigation_snapshot.flags, expected.flags,
                    sizeof(expected.flags)) == 0 &&
                captive_holamap.navigation_points_valid &&
                captive_holamap.navigation.scale == map_before.navigation.scale &&
                captive_holamap.navigation.x == map_before.navigation.x &&
                captive_holamap.navigation.y == map_before.navigation.y &&
                captive_holamap.seed == fallback->mission_seed;
            captive_holamap = map_before;
            captive_native_flight = flight_before;
            captive_native_flight_active = active_before;
            captive_orbit_arrived = arrived_before;
            captive_isolated_landing = isolated_before;
            captive_isolated_orbit_available = orbit_before;
            captive_edge_recovery = edge_before;
            captive_input_reset_generation = generation_before;
            free(fallback);
        }
    }
    if (ok) {
        probe->mode = STATE_PAUSE;
        probe->paused = true;
        ok = captive_recover_isolated_landing(probe) && probe->mode == STATE_ORBIT &&
            captive_orbit_arrived && captive_native_flight.route_index == gs->captive_route_index;
    }
    if (ok) {
        const char *failure = NULL;
        ok = captive_native_land(probe, map, actors, level_puzzles, &failure) &&
            probe->mode == STATE_GAME && probe->captive_route_index == gs->captive_route_index &&
            probe->captive_gm_cx == 2u && probe->captive_runtime_active;
    }
    captive_holamap = saved_map;
    captive_native_flight = saved_flight;
    captive_native_flight_active = saved_active; captive_orbit_arrived = saved_arrived;
    captive_isolated_landing = saved_landing; captive_isolated_orbit_available = saved_orbit;
    captive_edge_recovery = saved_edge; captive_flight_path_set = saved_path;
    captive_landing_requested = saved_request;
    captive_native_flight_update_ms = saved_time; captive_landing_failure_until_ms = saved_failure;
    captive_isolated_x = saved_x; captive_isolated_y = saved_y; captive_isolated_seed = saved_seed;
    free(probe); free(actors); free(level_puzzles); free(map);
    return ok;
}

static bool captive_check_phase_three_edge(const GameState *gs,
    const CreatureList *actors, const PuzzleList *puzzles);
static bool captive_check_interior_walk(const GameState *gs, const CreatureList *actors);

/* Report potential selector matches without assuming the live status of
 * individual droid records. This is diagnostic information only. */
static void captive_trace_placement_selection(const GameState *gs,
    const CaptivePlacementFailureSnapshot *snapshot, CaptivePlacementDeferredReason reason) {
    if (!gs || !snapshot || !snapshot->valid || !captive_runtime_module ||
        !getenv("OPEN_CAPTIVE_TRACE_SETUP_WAIT")) return;
    const uint8_t *slot = snapshot->record;
    size_t table = 0x0e3fu * 16u + 0x9c0cu;
    unsigned index = 9u * (slot[5] >> 6u) + (slot[5] & 15u);
    if (table >= captive_runtime_module_size || index >= captive_runtime_module_size - table)
        return;
    /* A moved slot reaches 4E76 with the low selector bits cleared.
     * An unmoved slot already contains the table's new selector. */
    unsigned selector = reason == CAPTIVE_PLACEMENT_REASON_DESTINATION_MARKER
        ? 0u : captive_runtime_module[table + index] & 15u;
    uint8_t slots[4], matches;
    unsigned facing = captive_raw_direction(gs->party_dir);
    if (!captive_cappo_party_selection(captive_runtime_module, captive_runtime_module_size,
            facing, gs->captive_party_order, (uint8_t)selector, 0u, slots, &matches))
        return;
    uint8_t inactive = 0u, active_matches = 0u, matching_directions = 0u;
    for (unsigned i = 0u; i < 4u; ++i) {
        const Droid *droid = &gs->droids[i];
        if (!(droid->hp_max > 0 ? droid->hp > 0 : droid->chip_installed))
            inactive |= (uint8_t)(1u << i);
    }
    for (unsigned direction = facing; direction < 4u; ++direction) {
        uint8_t direction_matches;
        if (!captive_cappo_party_selection(captive_runtime_module, captive_runtime_module_size,
                direction, gs->captive_party_order, (uint8_t)selector, inactive,
                slots, &direction_matches)) return;
        active_matches |= direction_matches;
        if (direction_matches) matching_directions |= (uint8_t)(1u << direction);
    }
    static const int dx[4] = {0, -1, 0, 1}, dy[4] = {-1, 0, 1, 0};
    unsigned direction = slot[5] >> 6u;
    bool at_target = gs->party_x == (int)slot[0] + dx[direction] &&
                     gs->party_y == (int)slot[1] + dy[direction];
    fprintf(stderr, "Placement party selection: facing=%u selector=%u potential_mask=%u "
            "at_source=%u at_target=%u inactive_mask=%u active_match_mask=%u direction_mask=%u\n",
            facing, selector, (unsigned)matches,
            (unsigned)(gs->party_x == slot[0] && gs->party_y == slot[1]), (unsigned)at_target,
            (unsigned)inactive, (unsigned)active_matches, (unsigned)matching_directions);
}

static bool captive_replay_setup_wait(GameState *walk, CaptiveDungeonBridge *bridge,
                                      CreatureList *actors, unsigned ticks) {
    size_t scratch = 0x0e3fu * 16u + 0xa16cu;
    if (!walk || !bridge || !actors || !captive_runtime_module ||
        scratch >= captive_runtime_module_size || ticks > 256u) return false;
    for (unsigned i = 0u; i < ticks; ++i) {
        CaptiveDungeonRuntimeStep event;
        uint16_t frame;
        bool failed;
        CaptiveDungeonBridgeResult result = captive_native_transition_tick(walk, bridge, actors,
            &event, captive_runtime_module[scratch], &frame, &failed);
        if (result != CAPTIVE_BRIDGE_DONE) {
            if (result == CAPTIVE_BRIDGE_EVENT && event.placement_deferred)
                fprintf(stderr, "Pending placement pass at ring offset %zu (reason=%s)\n",
                        event.deferred_placement_offset,
                        captive_cappo_placement_reason_name(event.deferred_placement_reason));
            if (getenv("OPEN_CAPTIVE_TRACE_SETUP_WAIT") && event.placement_snapshot.valid) {
                const uint8_t *slot = event.placement_snapshot.record;
                fprintf(stderr, "Waiting placement context: position=(%u,%u) source=%u "
                        "state=%u flags=%u timer=%u cell=%u target=%u party=(%d,%d)\n",
                        slot[0], slot[1], slot[2], slot[3], slot[5], slot[6],
                        event.placement_snapshot.map_cell, event.placement_snapshot.target_cell,
                        walk->party_x, walk->party_y);
                captive_trace_placement_selection(walk, &event.placement_snapshot,
                                                  event.deferred_placement_reason);
            }
            return false;
        }
        captive_native_update_camera(walk, frame);
        game_state_tick_move_cooldown(walk);
    }
    return true;
}

/* Check the same wait used by the setup planner against individual native
 * ticks on a separate copy of the first-base fixture. */
static bool captive_check_setup_wait_replay(const GameState *gs, const CreatureList *actors) {
    GameState *replayed = malloc(sizeof(*replayed)), *direct = malloc(sizeof(*direct));
    CreatureList *a = malloc(sizeof(*a)), *b = malloc(sizeof(*b));
    CaptiveDungeonBridge *ab = calloc(1u, sizeof(*ab)), *bb = calloc(1u, sizeof(*bb));
    bool ok = replayed && direct && a && b && ab && bb;
    size_t scratch = 0x0e3fu * 16u + 0xa16cu;
    if (ok) {
        *replayed = *direct = *gs;
        *a = *b = *actors;
        ok = captive_replay_setup_wait(replayed, ab, a, 2u);
        for (unsigned i = 0u; ok && i < 2u; ++i) {
            CaptiveDungeonRuntimeStep event;
            uint16_t frame;
            bool failed;
            ok = captive_native_transition_tick(direct, bb, b, &event,
                captive_runtime_module[scratch], &frame, &failed) == CAPTIVE_BRIDGE_DONE;
            if (ok) {
                captive_native_update_camera(direct, frame);
                game_state_tick_move_cooldown(direct);
            }
        }
        if (ok) ok = !memcmp(replayed, direct, sizeof(*direct)) &&
            !memcmp(a, b, sizeof(*a)) && !memcmp(ab, bb, sizeof(*ab));
    }
    free(replayed); free(direct); free(a); free(b); free(ab); free(bb);
    return ok;
}

static bool captive_check_setup_walk(const GameState *gs, const CreatureList *actors,
                                     const PuzzleList *level_puzzles) {
    if (!gs || !actors || level_puzzles != &puzzles || gs->captive_gm_cx != 2u ||
        gs->num_levels != 1 || gs->current_level != 0 ||
        actors != &creatures ||
        gs->party_x < 0 || gs->party_x >= MAP_WIDTH ||
        gs->party_y < 0 || gs->party_y >= MAP_HEIGHT ||
        gs->captive_setup_x < 0 || gs->captive_setup_x >= MAP_WIDTH ||
        gs->captive_setup_y < 0 || gs->captive_setup_y >= MAP_HEIGHT) return false;
    bool starts_at_handoff = game_state_captive_setup_pending(gs);
    if (!starts_at_handoff && getenv("OPEN_CAPTIVE_VERIFY_LIVE_WALK") &&
        getenv("OPEN_CAPTIVE_VERIFY_INTERIOR_WALK") &&
        !captive_check_interior_walk(gs, actors)) {
        fprintf(stderr, "Native point %u interior walk failed\n", gs->captive_route_index);
        return false;
    }
    GameState *walk = malloc(sizeof(*walk));
    if (!walk) return false;
    *walk = *gs;
    int parent[MAP_WIDTH * MAP_HEIGHT], queue[MAP_WIDTH * MAP_HEIGHT];
    int via[MAP_WIDTH * MAP_HEIGHT];
    int path[MAP_WIDTH * MAP_HEIGHT];
    bool live_walk = getenv("OPEN_CAPTIVE_VERIFY_LIVE_WALK") != NULL;
    for (unsigned i = 0; i < MAP_WIDTH * MAP_HEIGHT; ++i) parent[i] = -1;
    static const int dx[] = {0, 1, 0, -1}, dy[] = {-1, 0, 1, 0};
    int start = gs->party_y * MAP_WIDTH + gs->party_x;
    int goal = gs->captive_setup_y * MAP_WIDTH + gs->captive_setup_x;
    unsigned head = 0u, tail = 0u, length = 0u;
    unsigned setup_wait_ticks = 0u;
    queue[tail++] = start;
    parent[start] = start;
    while (head < tail && parent[goal] < 0) {
        int pos = queue[head++];
        walk->party_x = pos % MAP_WIDTH;
        walk->party_y = pos / MAP_WIDTH;
        for (unsigned d = 0; d < 4u; ++d) {
            int x = walk->party_x + dx[d], y = walk->party_y + dy[d];
            if (x < 0 || x >= MAP_WIDTH || y < 0 || y >= MAP_HEIGHT) continue;
            int entered = y * MAP_WIDTH + x;
            /* In a live walk an actor can leave its initial cell before arrival. */
            if (!live_walk && combat_cell_occupied(actors, 0, x, y)) continue;
            if (!captive_check_setup_step(walk, actors, dx[d], dy[d], live_walk)) continue;
            int ex, ey;
            game_state_captive_step_endpoint(walk, x, y, &ex, &ey);
            int next = ey * MAP_WIDTH + ex;
            if (parent[next] >= 0 || (!live_walk && combat_cell_occupied(actors, 0, ex, ey))) continue;
            parent[next] = pos;
            via[next] = entered;
            queue[tail++] = next;
        }
    }
    if (parent[goal] < 0) {
        if (live_walk || getenv("OPEN_CAPTIVE_TRACE_SETUP_PATH") || getenv("OPEN_CAPTIVE_TRACE_SETUP_WAIT")) {
            const MapCell *target = &gs->levels[0].cells[gs->captive_setup_y][gs->captive_setup_x];
            printf("Setup target: type=%u code=%02x flags=%02x source=%04x occupied=%u\n",
                   (unsigned)target->type, target->captive_code, target->flags,
                   target->gm_source_type, combat_cell_occupied(actors, 0,
                       gs->captive_setup_x, gs->captive_setup_y) ? 1u : 0u);
            GameState *timed = malloc(sizeof(*timed));
            CreatureList *moving = malloc(sizeof(*moving));
            CaptiveDungeonBridge *bridge = calloc(1u, sizeof(*bridge));
            size_t scratch = 0x0e3fu * 16u + 0xa16cu;
            if (timed && moving && bridge && captive_runtime_module &&
                scratch < captive_runtime_module_size) {
                *timed = *gs;
                *moving = *actors;
                unsigned tick = 0u;
                unsigned path_length = 0u;
                int timed_path[MAP_WIDTH * MAP_HEIGHT];
                bool path_available = captive_check_replan(timed, moving, goal,
                    timed_path, &path_length, true);
                CaptiveDungeonBridgeResult result = CAPTIVE_BRIDGE_DONE;
                for (; tick < 256u && !path_available; ++tick) {
                    CaptiveDungeonRuntimeStep event = {0};
                    uint16_t frame = 0u;
                    bool failed;
                    result = captive_native_transition_tick(timed, bridge, moving, &event,
                            captive_runtime_module[scratch], &frame, &failed);
                    if (result != CAPTIVE_BRIDGE_DONE)
                        break;
                    captive_native_update_camera(timed, frame);
                    game_state_tick_move_cooldown(timed);
                    path_available = captive_check_replan(timed, moving, goal,
                        timed_path, &path_length, true);
                }
                if (getenv("OPEN_CAPTIVE_TRACE_SETUP_WAIT") || getenv("OPEN_CAPTIVE_TRACE_SETUP_PATH"))
                    printf("Setup path after wait: ticks=%u available=%u length=%u result=%d\n",
                           tick, path_available ? 1u : 0u, path_length, result);
                if (live_walk && path_available && tick) setup_wait_ticks = tick;
            }
            free(bridge); free(moving); free(timed);
        }
        if (!setup_wait_ticks) {
            printf("Native point %u setup walk: no static path (%u cells)\n",
                   gs->captive_route_index, tail);
            /* Count distinct cells bordering the reachable region. This is a
             * diagnostic, not a claim that every boundary cell is traversable. */
            bool seen[MAP_WIDTH * MAP_HEIGHT] = {false};
            unsigned codes[256] = {0u}, occupied = 0u;
            for (unsigned i = 0; i < tail; ++i) {
                int x = queue[i] % MAP_WIDTH, y = queue[i] / MAP_WIDTH;
                for (unsigned d = 0; d < 4u; ++d) {
                    int nx = x + dx[d], ny = y + dy[d];
                    if (nx < 0 || nx >= MAP_WIDTH || ny < 0 || ny >= MAP_HEIGHT) continue;
                    int at = ny * MAP_WIDTH + nx;
                    if (parent[at] >= 0 || seen[at]) continue;
                    seen[at] = true;
                    ++codes[gs->levels[0].cells[ny][nx].captive_code];
                    if (!live_walk && combat_cell_occupied(actors, 0, nx, ny)) ++occupied;
                }
            }
            printf("Native point %u setup boundary: occupied=%u", gs->captive_route_index, occupied);
            for (unsigned code = 0; code < 256u; ++code)
                if (codes[code]) printf(" %02X=%u", code, codes[code]);
            putchar('\n');
            free(walk);
            /* A requested setup walk must reach its waypoint on every route. */
            return false;
        }
    }
    for (int pos = goal; !setup_wait_ticks && pos != start && length < MAP_WIDTH * MAP_HEIGHT;
         pos = parent[pos]) path[length++] = via[pos];
    /* Input handling uses the live actor and puzzle lists. Restore both after
     * the diagnostic handoff so the enclosing route check remains unchanged. */
    CreatureList *saved_actors = malloc(sizeof(*saved_actors));
    PuzzleList *saved_puzzles = malloc(sizeof(*saved_puzzles));
    if (!saved_actors || !saved_puzzles) {
        free(saved_actors); free(saved_puzzles); free(walk);
        return false;
    }
    *saved_actors = creatures;
    *saved_puzzles = puzzles;
    *walk = *gs;
    unsigned steps = 0u, opened = 0u, replans = 0u, goal_wait_ticks = 0u;
    unsigned step_saves = 0u, iris_openings = 0u, iris_corner_saves = 0u;
    bool every_step_save = live_walk && getenv("OPEN_CAPTIVE_VERIFY_EVERY_STEP_SAVE") != NULL;
    const char *step_save_dir = getenv("OPEN_CAPTIVE_ROUTE_CHECK_SAVE_DIR");
    if (every_step_save && (!step_save_dir || !*step_save_dir)) {
        free(saved_actors); free(saved_puzzles); free(walk);
        return false;
    }
    int goal_wait_actor = -1;
    unsigned goal_wait_actor_changes = 0u;
    unsigned goal_wait_timer_changes = 0u;
    int goal_wait_timer = -1;
    bool trace_goal_wait = getenv("OPEN_CAPTIVE_TRACE_SETUP_WAIT") != NULL;
    unsigned checkpoint_step = length > 2u ? length / 2u : 1u;
    bool walking_checkpoint_checked = false;
    bool ok = true;
    unsigned live_ticks = 0u;
    CaptiveDungeonBridge *walk_bridge = live_walk ? calloc(1u, sizeof(*walk_bridge)) : NULL;
    size_t scratch = 0x0e3fu * 16u + 0xa16cu;
    if (live_walk && (!walk_bridge || !captive_runtime_module ||
                      scratch >= captive_runtime_module_size)) ok = false;
    if (ok && setup_wait_ticks) {
        /* Replay the same wait on the actual input-test state before walking.
         * Keep the bridge across the wait and subsequent movement ticks. */
        ok = captive_replay_setup_wait(walk, walk_bridge, &creatures, setup_wait_ticks);
        if (ok) ok = captive_check_replan(walk, &creatures, goal, path, &length, true);
        if (ok) printf("Native point %u setup wait replayed (%u ticks)\n",
                       gs->captive_route_index, setup_wait_ticks);
    }
    if (live_walk && ok && captive_is_first_base_fixture(gs) && length) {
        ok = captive_check_setup_wait_replay(gs, actors);
        /* Verify that a temporary blocker is excluded from a newly planned path,
         * then verify the route is restored when the blocker is removed. */
        CreatureList blocked = creatures;
        if (blocked.num_creatures < 0 || blocked.num_creatures >= MAX_CREATURES) {
            ok = false;
        } else {
            int blocked_pos = path[length - 1u];
            Creature *actor = &blocked.creatures[blocked.num_creatures++];
            *actor = (Creature){.x = blocked_pos % MAP_WIDTH,
                                .y = blocked_pos / MAP_WIDTH, .level = 0, .active = true};
            int alternate[MAP_WIDTH * MAP_HEIGHT];
            unsigned alternate_length = 0u;
            bool detour = captive_check_replan(walk, &blocked, goal, alternate,
                                                &alternate_length, true);
            for (unsigned i = 0u; detour && i < alternate_length; ++i)
                if (alternate[i] == blocked_pos) ok = false;
            actor->active = false;
            if (!captive_check_replan(walk, &blocked, goal, alternate,
                                      &alternate_length, true) || !alternate_length)
                ok = false;
            if (ok) printf("First-base blocked-cell replan verified (%s)\n",
                           detour ? "detour" : "wait required");
        }
    }
    if (!length) {
        SDL_Event enter = {0};
        enter.type = SDL_EVENT_KEY_DOWN;
        enter.key.key = SDLK_RETURN;
        game_handle_input(walk, &enter, NULL);
    }
    while (ok && length) {
        if (live_walk) {
            /* Run the same native scan between inputs, including the movement
             * cooldown. Actors may move while the party waits. */
            do {
                CaptiveDungeonRuntimeStep event;
                uint16_t view_frame;
                bool transition_failed;
                CaptiveDungeonBridgeResult result = captive_native_transition_tick(
                    walk, walk_bridge, &creatures, &event, captive_runtime_module[scratch],
                    &view_frame, &transition_failed);
                ++live_ticks;
                if (result != CAPTIVE_BRIDGE_DONE) {
                    fprintf(stderr, "Native live walk stopped at (%d,%d), tick %u, result %d\n",
                            walk->party_x, walk->party_y, (unsigned)walk->tick, result);
                    if (result == CAPTIVE_BRIDGE_EVENT && event.placement_deferred) {
                        size_t at = event.deferred_placement_offset;
                        fprintf(stderr, "Pending placement pass at ring offset %zu (reason=%s)", at,
                            captive_cappo_placement_reason_name(event.deferred_placement_reason));
                        fputc('\n', stderr);
                        captive_trace_placement_selection(walk, &event.placement_snapshot,
                                                          event.deferred_placement_reason);
                        if (at + 8u <= sizeof(walk->captive_runtime.slots.slots)) {
                            const uint8_t *slot = walk->captive_runtime.slots.slots + at;
                            unsigned cell = 0xffu;
                            if (slot[0] < 64u && slot[1] < 32u) {
                                const MapCell *origin = &walk->levels[0].cells[slot[1]][slot[0]];
                                cell = (origin->captive_code & 0x7fu) | (origin->flags & 0x80u);
                            }
                            fprintf(stderr, "Placement context: x=%u y=%u source=%u flags=%u timer=%u cell=%u "
                                    "record_high=%u party_x=%d party_y=%d\n",
                                    slot[0], slot[1], slot[2], slot[5], slot[6], cell,
                                    slot[3], walk->party_x, walk->party_y);
                            static const int dx[4] = {0, -1, 0, 1}, dy[4] = {-1, 0, 1, 0};
                            unsigned dir = slot[5] >> 6u;
                            int tx = (int)slot[0] + dx[dir], ty = (int)slot[1] + dy[dir];
                            if (tx >= 0 && tx < MAP_WIDTH && ty >= 0 && ty < MAP_HEIGHT && cell != 0xffu) {
                                const MapCell *target = &walk->levels[0].cells[ty][tx];
                                unsigned raw = (target->captive_code & 0x7fu) | (target->flags & 0x80u);
                                uint8_t status = 0xffu;
                                bool known = captive_spawn_step_status_mode((uint8_t)cell, (uint8_t)raw,
                                    (uint8_t)dir, (uint16_t)((ty << 8) | tx),
                                    walk->captive_gm_cx == 2u ? 1u : walk->captive_gm_cx == 6u ? 2u : 3u,
                                    &walk->captive_step_records, &status);
                                fprintf(stderr, "Placement target: cell=%u status=%d\n", raw,
                                        known ? (int)status : -1);
                            }
                        }
                    }
                    else if (result == CAPTIVE_BRIDGE_EVENT)
                        fprintf(stderr, "Pending group offset=%u position=%04x boundary=%u "
                                "writes=%u special=%u action=%u\n",
                                (unsigned)event.group.record_offset,
                                (unsigned)event.group.packed_position,
                                (unsigned)event.dispatch.boundary,
                                (unsigned)event.writes.written, (unsigned)event.has_special,
                                event.has_special ? (unsigned)event.special.action : 0u);
                    ok = false;
                    break;
                }
                captive_native_update_camera(walk, view_frame);
                game_state_tick_move_cooldown(walk);
            } while (walk->move_cooldown);
            if (!ok) break;
        }
        int pos = path[--length], x = pos % MAP_WIDTH, y = pos / MAP_WIDTH;
        int end_x, end_y;
        game_state_captive_step_endpoint(walk, x, y, &end_x, &end_y);
        if (live_walk && (combat_cell_occupied(&creatures, 0, x, y) ||
                          combat_cell_occupied(&creatures, 0, end_x, end_y))) {
            /* An occupied goal cannot be bypassed by replanning. Advance the
             * live simulation before retrying it, with a bounded wait. */
            if (combat_cell_occupied(&creatures, 0, goal % MAP_WIDTH, goal / MAP_WIDTH)) {
                if (trace_goal_wait) {
                    int occupant = -1;
                    for (int i = 0; i < creatures.num_creatures; ++i) {
                        const Creature *actor = &creatures.creatures[i];
                        if (actor->active && actor->level == 0 &&
                            actor->x == goal % MAP_WIDTH && actor->y == goal / MAP_WIDTH) {
                            occupant = i;
                            break;
                        }
                    }
                    if (goal_wait_ticks && occupant != goal_wait_actor)
                        ++goal_wait_actor_changes;
                    goal_wait_actor = occupant;
                    if (occupant >= 0) {
                        CaptiveGmSpawnGroup group;
                        uint8_t selector;
                        const Creature *actor = &creatures.creatures[occupant];
                        if (captive_dungeon_schedule_group_at(&walk->captive_runtime.schedule,
                                actor->captive_group_offset, &group, &selector)) {
                            int timer = group.header_bytes[2];
                            if (goal_wait_timer >= 0 && timer != goal_wait_timer)
                                ++goal_wait_timer_changes;
                            goal_wait_timer = timer;
                        }
                    }
                }
                if (goal_wait_ticks >= 4096u) {
                    fprintf(stderr, "Native setup goal remains occupied after %u ticks: "
                            "goal=(%d,%d) party=(%d,%d)\n", goal_wait_ticks,
                            goal % MAP_WIDTH, goal / MAP_WIDTH, walk->party_x, walk->party_y);
                    if (trace_goal_wait) {
                        const MapCell *goal_cell = &walk->levels[0].cells[goal / MAP_WIDTH][goal % MAP_WIDTH];
                        fprintf(stderr, "Setup goal occupancy: samples=%u slot_changes=%u timer_changes=%u marker=%u\n",
                                goal_wait_ticks + 1u, goal_wait_actor_changes, goal_wait_timer_changes,
                                (unsigned)((goal_cell->flags & 0x80u) != 0u));
                        if (goal_wait_actor >= 0) {
                            const Creature *actor = &creatures.creatures[goal_wait_actor];
                            CaptiveGmSpawnGroup group;
                            uint8_t selector;
                            bool bound = captive_dungeon_schedule_group_at(
                                &walk->captive_runtime.schedule,
                                actor->captive_group_offset, &group, &selector);
                            fprintf(stderr, "Setup blocker: group=%u instance=%u bound=%u position=%u "
                                    "counter=%u threshold=%u\n",
                                    (unsigned)actor->captive_group_offset,
                                    (unsigned)actor->captive_group_instance, (unsigned)bound,
                                    bound ? (unsigned)group.packed_position : 65535u,
                                    bound ? group.header_bytes[2] : 0u,
                                    bound ? group.header_bytes[3] : 0u);
                            if (bound)
                                fprintf(stderr, "Setup blocker motion: flags=%u direction=%u "
                                        "special=%u mobile=%u\n", (unsigned)group.header_bytes[1],
                                        group.header_bytes[1] & 3u,
                                        (group.header_bytes[1] & 0x20u) != 0u,
                                        (group.header_bytes[1] & 8u) != 0u);
                            /* Report the actor's terrain exits separately from
                             * the party approach. An occupied goal can be
                             * enclosed even while its timer advances. */
                            static const int exit_dx[4] = {0, -1, 0, 1};
                            static const int exit_dy[4] = {-1, 0, 1, 0};
                            unsigned exits = 0u;
                            const MapCell *origin_cell = &walk->levels[0].cells[
                                goal / MAP_WIDTH][goal % MAP_WIDTH];
                            for (unsigned d = 0u; d < 4u; ++d) {
                                int nx = goal % MAP_WIDTH + exit_dx[d];
                                int ny = goal / MAP_WIDTH + exit_dy[d];
                                if (nx < 0 || nx >= MAP_WIDTH || ny < 0 || ny >= MAP_HEIGHT)
                                    continue;
                                const MapCell *neighbor = &walk->levels[0].cells[ny][nx];
                                uint8_t status;
                                if (!(neighbor->flags & 0x80u) &&
                                    captive_spawn_step_status_mode(origin_cell->captive_code & 0x7fu,
                                        neighbor->captive_code & 0x7fu, (uint8_t)d,
                                        (uint16_t)((ny << 8) | nx),
                                        walk->captive_gm_cx == 2u ? 1u : 3u,
                                        &walk->captive_step_records, &status) &&
                                    (status == 0u || status == 0xfau ||
                                     status == 0xfbu || status == 0xfdu))
                                    exits |= 1u << d;
                            }
                            fprintf(stderr, "Setup blocker terrain exits: mask=%u\n", exits);
                            int gx = goal % MAP_WIDTH, gy = goal / MAP_WIDTH;
                            int dx_to_party = walk->party_x - gx, dy_to_party = walk->party_y - gy;
                            if (abs(dx_to_party) + abs(dy_to_party) == 1) {
                                unsigned direction = dx_to_party < 0 ? 1u : dx_to_party > 0 ? 3u :
                                                     dy_to_party < 0 ? 0u : 2u;
                                const MapCell *origin = &walk->levels[0].cells[gy][gx];
                                const MapCell *target = &walk->levels[0].cells[walk->party_y][walk->party_x];
                                uint8_t status = 0xffu;
                                bool known = captive_spawn_step_status_mode(
                                    origin->captive_code & 0x7fu, target->captive_code & 0x7fu,
                                    (uint8_t)direction, (uint16_t)((walk->party_y << 8) | walk->party_x),
                                    walk->captive_gm_cx == 2u ? 1u : 3u,
                                    &walk->captive_step_records, &status);
                                fprintf(stderr, "Setup blocker approach: direction=%u target=%u "
                                        "iris_open=%u status=%d\n", direction,
                                        (unsigned)(target->captive_code & 0x7fu),
                                        (unsigned)captive_iris_is_open(target->type), known ? (int)status : -1);
                            }
                        }
                    }
                    ok = false;
                    break;
                }
                ++goal_wait_ticks;
                path[length++] = pos;
                continue;
            }
            if (++replans > 256u) {
                if (getenv("OPEN_CAPTIVE_TRACE_SETUP_PATH") ||
                    getenv("OPEN_CAPTIVE_TRACE_SETUP_WAIT")) {
                    const MapCell *cell = &walk->levels[0].cells[y][x];
                    fprintf(stderr, "Setup actor wait exhausted: x=%d y=%d goal_x=%d goal_y=%d "
                            "code=%u flags=%u replans=%u tick=%u goal_wait=%u\n",
                            x, y, gs->captive_setup_x, gs->captive_setup_y,
                            cell->captive_code, cell->flags, replans, walk->tick, goal_wait_ticks);
                    for (int i = 0; i < creatures.num_creatures; ++i) {
                        const Creature *actor = &creatures.creatures[i];
                        if (!actor->active || actor->level != 0 ||
                            actor->x != gs->captive_setup_x || actor->y != gs->captive_setup_y)
                            continue;
                        CaptiveGmSpawnGroup group;
                        uint8_t selector;
                        bool bound = captive_dungeon_schedule_group_at(&walk->captive_runtime.schedule,
                            actor->captive_group_offset, &group, &selector);
                        fprintf(stderr, "Setup blocker: group=%u instance=%u bound=%u position=%u "
                            "counter=%u threshold=%u\n",
                            (unsigned)actor->captive_group_offset, (unsigned)actor->captive_group_instance,
                            (unsigned)bound, bound ? (unsigned)group.packed_position : 65535u,
                            bound ? group.header_bytes[2] : 0u, bound ? group.header_bytes[3] : 0u);
                    }
                }
                ok = false;
                break;
            }
            unsigned pending_length = length;
            if (!captive_check_replan(walk, &creatures, goal, path, &length, true)) {
                /* The actor may move on a later tick. Keep the pending step. */
                length = pending_length;
                path[length++] = pos;
            }
            continue;
        }
        int sx = x - walk->party_x, sy = y - walk->party_y;
        unsigned d = 0u;
        while (d < 4u && (dx[d] != sx || dy[d] != sy)) ++d;
        if (d == 4u) {
            fprintf(stderr, "Native setup path disconnected: (%d,%d) -> (%d,%d)\n",
                    walk->party_x, walk->party_y, x, y);
            ok = false;
            break;
        }
        if (live_walk && !game_state_can_move_party(walk, sx, sy) &&
            !game_state_can_enter_after_opening_door(walk, sx, sy) &&
            !captive_native_can_pass_iris(walk, sx, sy)) {
            /* The initial plan may have crossed a cell occupied at that
             * time. Its live marker can remain after the actor moves.
             * Replan using the committed map before attempting an input. */
            if (++replans > 256u) {
                fprintf(stderr, "Native setup path unavailable after movement: "
                        "(%d,%d) -> (%d,%d), replans=%u\n",
                        walk->party_x, walk->party_y, x, y, replans);
                ok = false;
                break;
            }
            unsigned pending_length = length;
            if (!captive_check_replan(walk, &creatures, goal, path, &length, true)) {
                /* A live marker can outlast the actor's current position.
                 * Retain the step and advance the native scan before retrying. */
                length = pending_length;
                path[length++] = pos;
            }
            continue;
        }
        if (getenv("OPEN_CAPTIVE_TRACE_SETUP_PATH"))
            printf("Native setup path: (%d,%d) -> (%d,%d), direction=%u, facing=%u, opening=%u\n",
                   walk->party_x, walk->party_y, x, y, d, (unsigned)walk->party_dir,
                   !game_state_can_move_party(walk, sx, sy));
        SDL_Event input = {0};
        input.type = SDL_EVENT_KEY_DOWN;
        Direction facing = walk->party_dir;
        if (!game_state_can_move_party(walk, sx, sy)) {
            /* Door and iris interaction requires facing the target. Restore
             * the walking orientation before issuing the movement input. */
            input.key.key = SDLK_D;
            for (unsigned turns = 0u; walk->party_dir != (Direction)d && turns < 4u; ++turns)
                game_handle_input(walk, &input, NULL);
            if (walk->party_dir != (Direction)d) { ok = false; break; }
            MapCell *cell = &walk->levels[0].cells[y][x];
            if (captive_iris_is_locked(cell->type) && cell->captive_iris_index &&
                cell->captive_iris_index <= 24u) {
                unsigned index = cell->captive_iris_index - 1u;
                uint16_t record = (uint16_t)(((index & 15u) << 12u) | (index >> 4u));
                uint8_t sequence[4];
                ok = captive_iris_sequence_from_record(record, sequence);
                for (unsigned i = 0u; ok && i < 4u; ++i) {
                    int canvas_x, canvas_y;
                    bool accepted = false;
                    ok = captive_iris_canvas_point(walk, x, y, sequence[i], &canvas_x, &canvas_y) &&
                        captive_native_iris_click(walk, canvas_x, canvas_y, x, y, sequence[i],
                                                  &accepted) && accepted;
                    if (ok && every_step_save) {
                        ok = captive_route_check_save_roundtrip(walk, &creatures, &puzzles,
                                                                gs->captive_route_index);
                        if (ok) ++iris_corner_saves;
                    }
                }
                if (ok) ++iris_openings;
                if (ok && live_walk) {
                    ok = captive_replay_setup_wait(walk, walk_bridge, &creatures, 1u);
                    if (ok && getenv("OPEN_CAPTIVE_ROUTE_CHECK_SAVE_DIR")) {
                        ok = captive_route_check_save_roundtrip(walk, &creatures, &puzzles,
                                                               gs->captive_route_index);
                        if (ok) printf("Native point %u iris animation checkpoint verified\n",
                                       gs->captive_route_index);
                    }
                    if (ok) ok = captive_replay_setup_wait(walk, walk_bridge, &creatures, 1u);
                }
                if (ok) ++opened;
            } else if (game_state_captive_open_door(walk)) ++opened;
            else ok = false;
            for (unsigned turns = 0u; walk->party_dir != facing && turns < 4u; ++turns)
                game_handle_input(walk, &input, NULL);
            if (walk->party_dir != facing) ok = false;
        }
        if (ok) {
            /* Use the normal strafe and backward inputs so walking around a
             * corner leaves the party facing unchanged, as in CAPPO. */
            static const SDL_Keycode movement_keys[4] = {SDLK_W, SDLK_E, SDLK_S, SDLK_Q};
            input.key.key = movement_keys[(d + 4u - (unsigned)facing) % 4u];
            walk->move_cooldown = 0u; /* Advance the input repeat clock. */
            game_handle_input(walk, &input, NULL);
            if (walk->captive_gm_cx != 0u)
                ok = walk->party_x == end_x && walk->party_y == end_y && walk->party_dir == facing;
            else
                ok = length == 0u && end_y * MAP_WIDTH + end_x == goal;
            if (!ok)
                fprintf(stderr, "Native setup movement mismatch: expected=(%d,%d) "
                        "actual=(%d,%d) phase=%u remaining=%u facing=%u/%u\n",
                        end_x, end_y, walk->party_x, walk->party_y,
                        (unsigned)walk->captive_gm_cx, length,
                        (unsigned)facing, (unsigned)walk->party_dir);
            if (ok) {
                ++steps;
                if (every_step_save) {
                    ok = captive_route_check_save_roundtrip(walk, &creatures, &puzzles,
                                                            gs->captive_route_index);
                    if (ok) ++step_saves;
                    else fprintf(stderr, "Native point %u step %u save failed\n",
                                 gs->captive_route_index, steps);
                }
                if (live_walk && walk->captive_gm_cx == 2u &&
                    captive_iris_is_open(walk->levels[0].cells[walk->party_y][walk->party_x].type) &&
                    getenv("OPEN_CAPTIVE_ROUTE_CHECK_SAVE_DIR")) {
                    ok = captive_route_check_save_roundtrip(walk, &creatures, &puzzles,
                                                            gs->captive_route_index);
                    if (ok) printf("Native point %u occupied iris checkpoint verified\n",
                                   gs->captive_route_index);
                }
                /* Check an actual intermediate walking state, before the
                 * setup handoff replaces the generated map. */
                if (live_walk && !walking_checkpoint_checked &&
                    steps >= checkpoint_step && walk->captive_gm_cx == 2u &&
                    getenv("OPEN_CAPTIVE_ROUTE_CHECK_SAVE_DIR")) {
                    walking_checkpoint_checked = true;
                    ok = captive_route_check_save_roundtrip(walk, &creatures, &puzzles,
                                                            gs->captive_route_index);
                    if (ok) printf("Native point %u walking checkpoint verified\n",
                                   gs->captive_route_index);
                }
            }
        }
    }
    if (ok) {
        ok = walk->captive_gm_cx == 0u && walk->captive_runtime_active;
        if (!ok)
            fprintf(stderr, "Native setup ended without handoff: position=(%d,%d) "
                    "goal=(%d,%d) phase=%u pending=%u clock=%u\n",
                    walk->party_x, walk->party_y, walk->captive_setup_x, walk->captive_setup_y,
                    (unsigned)walk->captive_gm_cx, game_state_captive_setup_pending(walk) ? 1u : 0u,
                    (unsigned)walk->captive_runtime.return_clock.phase);
    }
    /* Verify the generated interior and its checkpoint for every live route.
     * The walk above already performs the normal setup handoff on arrival. */
    if (ok && live_walk) {
        ok = walk->captive_route_index == gs->captive_route_index &&
            walk->mission == gs->mission && walk->captive_gm_ax == gs->captive_gm_ax &&
            walk->captive_gm_bx == gs->captive_gm_bx &&
            walk->captive_gm_dx == gs->captive_gm_dx &&
            captive_native_setup_route_valid(walk) &&
            captive_route_check_save_roundtrip(walk, &creatures, &puzzles,
                                               gs->captive_route_index);
        if (ok) printf("Native point %u interior handoff verified\n", gs->captive_route_index);
        else fprintf(stderr, "Native point %u interior handoff or save failed\n",
                     gs->captive_route_index);
        if (ok && starts_at_handoff && getenv("OPEN_CAPTIVE_VERIFY_INTERIOR_WALK"))
            ok = captive_check_interior_walk(walk, &creatures);
    }
    /* Check the dungeon before the abandonment check changes its mode. */
    bool return_ok = true;
    if (ok && live_walk && getenv("OPEN_CAPTIVE_VERIFY_RETURN_WALK")) {
        bool recovered = captive_check_boundary_recovery(walk);
        printf("Native point %u boundary recovery: %s\n", gs->captive_route_index,
               recovered ? "passed" : "failed");
        return_ok = captive_check_phase_three_edge(walk, &creatures, &puzzles);
        return_ok = return_ok && recovered;
        if (!return_ok) fprintf(stderr, "Native point %u return walk failed\n", gs->captive_route_index);
    }
    if (ok && live_walk && captive_is_first_base_fixture(gs)) {
        CaptiveNavigationFlight flight = captive_native_flight;
        uint16_t target = captive_holamap.flight_target_index;
        uint64_t update = captive_native_flight_update_ms;
        bool active = captive_native_flight_active, arrived = captive_orbit_arrived;
        bool isolated = captive_isolated_landing, orbit = captive_isolated_orbit_available;
        bool edge = captive_edge_recovery;
        walk->mode = STATE_PAUSE;
        walk->paused = true;
        ok = captive_abandon_dungeon_to_orbit(walk) &&
            walk->mode == STATE_ORBIT && !walk->paused && captive_orbit_arrived &&
            captive_native_flight.route_index == gs->captive_route_index;
        captive_native_flight = flight;
        captive_holamap.flight_target_index = target;
        captive_native_flight_update_ms = update;
        captive_native_flight_active = active;
        captive_orbit_arrived = arrived;
        captive_isolated_landing = isolated;
        captive_isolated_orbit_available = orbit;
        captive_edge_recovery = edge;
        if (ok) printf("First-base dungeon abandonment verified\n");
    }
    printf("Native point %u setup walk: %s (%u steps, %u openings)\n",
           gs->captive_route_index, ok ? "handoff passed" : "replay failed", steps, opened);
    if (live_walk && ok)
        printf("Native point %u live setup walk verified (%u ticks, %u replans)\n",
               gs->captive_route_index, live_ticks, replans);
    if (every_step_save && ok && step_saves == steps)
        printf("Native point %u step saves verified (%u steps)\n",
               gs->captive_route_index, step_saves);
    if (every_step_save && ok && iris_corner_saves == iris_openings * 4u)
        printf("Native point %u iris corner saves verified (%u openings, %u saves)\n",
               gs->captive_route_index, iris_openings, iris_corner_saves);
    creatures = *saved_actors;
    puzzles = *saved_puzzles;
    free(walk_bridge);
    free(saved_actors);
    free(saved_puzzles);
    free(walk);
    return ok && return_ok;
}

/* Exercise the same native descriptor compositor used by the game with the
 * locally loaded panels. No frame or source media is written to disk. */
static bool captive_native_view_check(const GameState *gs, const TextureAtlas *atlas,
                                      bool require_rotation) {
    static uint32_t first[CAPTIVE_ORIGINAL_WIDTH * CAPTIVE_ORIGINAL_HEIGHT];
    static uint32_t second[CAPTIVE_ORIGINAL_WIDTH * CAPTIVE_ORIGINAL_HEIGHT];
    const uint32_t sentinel = 0x12345678u;
    if (!gs || !atlas || !atlas->loaded || !captive_cappo_descriptors_ready())
        return false;
    CaptiveViewWindow window;
    captive_view_window_build(gs, &window);
    for (size_t i = 0; i < CAPTIVE_ORIGINAL_WIDTH * CAPTIVE_ORIGINAL_HEIGHT; ++i)
        first[i] = second[i] = sentinel;
    viewport_render_original_descriptors(&window, atlas, first,
                                         CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
    viewport_render_original_descriptors(&window, atlas, second,
                                         CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
    if (memcmp(first, second, sizeof(first)) != 0) return false;
    bool varied = false;
    uint32_t initial = first[CAPTIVE_VIEWPORT_Y * CAPTIVE_ORIGINAL_WIDTH + CAPTIVE_VIEWPORT_X];
    for (int y = 0; y < CAPTIVE_ORIGINAL_HEIGHT; ++y) {
        for (int x = 0; x < CAPTIVE_ORIGINAL_WIDTH; ++x) {
            uint32_t pixel = first[y * CAPTIVE_ORIGINAL_WIDTH + x];
            bool inside = x >= CAPTIVE_VIEWPORT_X && x < CAPTIVE_VIEWPORT_X + CAPTIVE_VIEWPORT_WIDTH &&
                          y >= CAPTIVE_VIEWPORT_Y && y < CAPTIVE_VIEWPORT_Y + CAPTIVE_VIEWPORT_HEIGHT;
            if (!inside && pixel != sentinel) return false;
            if (inside && pixel != initial) varied = true;
        }
    }
    if (!varied) return false;
    /* A symmetric enclosure can legitimately look identical in every
     * direction. Only the known first-base fixture requires a change. */
    if (!require_rotation) return true;
    GameState rotated = *gs;
    for (unsigned turn = 1; turn < 4; ++turn) {
        rotated.party_dir = (Direction)((gs->party_dir + turn) % 4);
        captive_view_window_build(&rotated, &window);
        viewport_render_original_descriptors(&window, atlas, second,
                                             CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
        if (memcmp(first, second, sizeof(first)) != 0) return true;
    }
    return false;
}

static bool captive_route_check_abandoned_orbit_save(const GameState *gs, uint16_t index);

/* Resume navigation after a seed advance using the actual save format. */
static bool captive_check_navigation_save(GameState *gs) {
    if (!gs || gs->mode != STATE_HOLAMAP || gs->num_levels) return false;
    char leaf[64], path[SAVE_DIRECTORY_MAX + 64];
    bool reserved = false;
    for (unsigned attempt = 0u; attempt < 128u; ++attempt) {
        snprintf(leaf, sizeof(leaf), "navigation-seed-check-%u.sav", attempt);
        if (!save_path_for_write(app_save_directory, leaf, path, sizeof(path))) return false;
        FILE *file = fopen(path, "wbx");
        if (file) { fclose(file); reserved = true; break; }
        if (errno != EEXIST) return false;
    }
    if (!reserved) return false;
    GameState *loaded = calloc(1u, sizeof(*loaded));
    CreatureList *actors = calloc(1u, sizeof(*actors));
    PuzzleList *puzzles = calloc(1u, sizeof(*puzzles));
    if (loaded) loaded->config = gs->config;
    bool ok = loaded && actors && puzzles && captive_save_holomap(gs, path) &&
        load_game(loaded, actors, puzzles, path) &&
        loaded->mode == STATE_HOLAMAP && !loaded->num_levels &&
        loaded->mission_seed == gs->mission_seed &&
        loaded->captive_gm_bx == gs->captive_gm_bx &&
        loaded->captive_marked_count == gs->captive_marked_count &&
        loaded->captive_discovery_mask == gs->captive_discovery_mask &&
        loaded->captive_ship_x_16_16 == gs->captive_ship_x_16_16 &&
        loaded->captive_ship_y_16_16 == gs->captive_ship_y_16_16 &&
        loaded->captive_ship_heading == gs->captive_ship_heading &&
        loaded->captive_navigation_snapshot.valid;
    if (ok) {
        CaptiveNavigationPointSets expected = captive_holamap.navigation_points;
        uint16_t scale = captive_holamap.navigation.scale;
        uint16_t x = captive_holamap.navigation.x, y = captive_holamap.navigation.y;
        captive_holamap_reset(loaded);
        ok = captive_holamap.navigation_points_valid &&
            captive_holamap.seed == loaded->mission_seed &&
            captive_holamap.navigation.scale == scale &&
            captive_holamap.navigation.x == x && captive_holamap.navigation.y == y &&
            captive_holamap.ship_world_x_16_16 == loaded->captive_ship_x_16_16 &&
            captive_holamap.ship_world_y_16_16 == loaded->captive_ship_y_16_16 &&
            captive_holamap.ship_heading == loaded->captive_ship_heading &&
            memcmp(&captive_holamap.navigation_points, &expected, sizeof(expected)) == 0;
        if (ok) *gs = *loaded;
    }
    free(puzzles); free(actors); free(loaded);
    if (remove(path) != 0) ok = false;
    return ok;
}

/* End-to-end native Mission 0001 check. This diagnostic deliberately drives
 * the same recovered transform, route resolver, flight update and LAND gate
 * used by the interactive event loop. Every map move below is a normal
 * CAPPO navigation action; destination eligibility is checked by the live
 * point metadata and DDEF residual calculation before entering the GM map. */
static bool captive_native_route_check(GameState *gs,
                                       Automap *automap_state,
                                       CreatureList *creatures,
                                       PuzzleList *puzzles) {
    if (!gs || gs->game_type != GAME_CAPTIVE || gs->mission != 1u ||
        gs->mode != STATE_HOLAMAP || !captive_navigation_points_valid ||
        !captive_transit_tables_valid ||
        captive_holamap.navigation.scale != 8u ||
        captive_holamap.navigation.x != 72u ||
        captive_holamap.navigation.y != 56u || !captive_check_connect_party(gs))
        return false;

    holamap_apply_navigation_action(&captive_holamap,
                                    CAPTIVE_NAV_ACTION_ZOOM_IN);
    holamap_apply_navigation_action(&captive_holamap,
                                    CAPTIVE_NAV_ACTION_LEFT);
    for (unsigned i = 0; i < 9u; ++i)
        holamap_apply_navigation_action(&captive_holamap,
                                        CAPTIVE_NAV_ACTION_UP);
    uint16_t route_index = 0;
    if (captive_holamap.navigation.scale != 7u ||
        captive_holamap.navigation.x != 76u ||
        captive_holamap.navigation.y != 92u ||
        !holamap_route_point_under_cursor(&captive_holamap, &route_index) ||
        route_index != 1u || !captive_holamap_orbit(gs) ||
        gs->mode != STATE_SPACE_FLIGHT)
        return false;

    unsigned flight_updates = 0;
    while (captive_native_flight.phase != 6u && flight_updates < 10000u) {
        if (!captive_navigation_flight_update(
                &captive_native_flight,
                captive_transit_tables.direction_thresholds,
                captive_transit_tables.step_thresholds,
                captive_transit_tables.orbit_table))
            return false;
        ++flight_updates;
    }
    if (captive_native_flight.phase != 6u ||
        captive_native_flight.route_index != 1u)
        return false;

    /* This is the same phase-6 transition made by the regular 74 ms update
     * loop, with CAPPO's real Mission 0001 transit tables loaded from VFS. */
    captive_native_flight_active = false;
    captive_native_publish_flight_position(gs);
    captive_orbit_arrived = true;
    gs->mode = STATE_ORBIT;

    for (unsigned i = 0; i < 7u; ++i)
        holamap_apply_navigation_action(&captive_holamap,
                                        CAPTIVE_NAV_ACTION_ZOOM_IN);
    for (unsigned i = 0; i < 2u; ++i)
        holamap_apply_navigation_action(&captive_holamap,
                                        CAPTIVE_NAV_ACTION_LEFT);
    for (unsigned i = 0; i < 5u; ++i)
        holamap_apply_navigation_action(&captive_holamap,
                                        CAPTIVE_NAV_ACTION_UP);
    if (captive_holamap.navigation.scale != 0u ||
        captive_holamap.navigation.x != 592u ||
        captive_holamap.navigation.y != 4684u ||
        !holamap_landing_point_under_cursor(&captive_holamap, 1u))
        return false;

    uint16_t selected_index;
    CaptiveNavigationGmHandoff selected_handoff;
    if (captive_native_landing_status(gs, &selected_index, &selected_handoff) !=
        CAPTIVE_LAND_READY) return false;
    /* Exercise the reserved destination with the real generated point and
     * transit tables, keeping the ordinary route's state intact. */
    {
        struct ReservedCheck {
            GameState game;
            Automap map;
            CreatureList actors;
            PuzzleList puzzles;
        } *check = calloc(1u, sizeof(*check));
        if (!check) return false;
        Holamap saved_map = captive_holamap;
        CaptiveNavigationFlight saved_flight = captive_native_flight;
        bool saved_active = captive_native_flight_active, saved_arrived = captive_orbit_arrived;
        uint64_t saved_time = captive_native_flight_update_ms;
        check->game = *gs;
        check->game.mode = STATE_HOLAMAP;
        check->game.captive_marked_count = 10u;
        check->game.captive_gm_bx = selected_handoff.bx;
        /* Discover the reserved destination through the same probe path
         * used for ordinary destinations. */
        for (unsigned probe = 0u; probe < 10u &&
             !captive_navigation_marker_discovered(check->game.captive_discovery_mask, 11u); ++probe) {
            uint8_t type;
            check->game.droids[0].items[1] = ITEM_ID_PLANET_PROBE;
            if (!game_state_drop_planet_probe(&check->game, 0, 1, &type)) break;
        }
        holamap_set_discovery_mask(&captive_holamap, check->game.captive_discovery_mask);
        bool reserved_ok = captive_check_navigation_save(&check->game) &&
            check->game.captive_gm_bx == selected_handoff.bx &&
            holamap_focus_landing_route(&captive_holamap, 0u) &&
            captive_holamap_orbit(&check->game);
        for (unsigned tick = 0u; reserved_ok && captive_native_flight.phase != 6u && tick < 10000u; ++tick)
            reserved_ok = captive_navigation_flight_update(&captive_native_flight,
                captive_transit_tables.direction_thresholds, captive_transit_tables.step_thresholds,
                captive_transit_tables.orbit_table);
        reserved_ok = reserved_ok && captive_native_flight.phase == 6u &&
            captive_native_flight.route_index == 0u;
        if (!reserved_ok)
            fprintf(stderr, "Reserved route flight rejected: seed=%u phase=%u route=%u\n",
                check->game.mission_seed, captive_native_flight.phase, captive_native_flight.route_index);
        if (reserved_ok) {
            captive_native_flight_active = false;
            captive_orbit_arrived = true;
            check->game.mode = STATE_ORBIT;
            captive_native_publish_flight_position(&check->game);
            uint16_t index;
            CaptiveNavigationGmHandoff handoff;
            check->game.captive_marked_count = 9u;
            reserved_ok = captive_native_landing_status(&check->game, &index, &handoff) ==
                CAPTIVE_LAND_RESERVED_LOCKED;
            check->game.captive_marked_count = 10u;
            const char *failure = NULL;
            reserved_ok = reserved_ok && captive_native_land(&check->game, &check->map,
                &check->actors, &check->puzzles, &failure) && check->game.captive_gm_cx == 1u &&
                check->game.captive_gm_bx == selected_handoff.bx &&
                captive_native_dungeon_present(&check->game) &&
                captive_pause_disk_key(&check->game, captive_pause_disk_first(&check->game)) == SDLK_F5 &&
                captive_pause_disk_key(&check->game, captive_pause_disk_first(&check->game) + 1) == SDLK_F9 &&
                captive_route_check_save_roundtrip(&check->game, &check->actors, &check->puzzles, 0u);
            if (reserved_ok) {
                captive_restore_landing_recovery(&check->game, &check->actors);
                reserved_ok = captive_can_abandon_dungeon(&check->game) &&
                    captive_native_setup_route_valid(&check->game) &&
                    captive_native_flight.active && captive_native_flight.route_index == 0u;
                /* A valid orbit token alone cannot authorize abandoning a
                 * dungeon whose generator handoff fails validation. */
                check->game.captive_gm_ax ^= 1u;
                reserved_ok = reserved_ok && !captive_can_abandon_dungeon(&check->game) &&
                    !captive_can_abandon_to_map(&check->game);
                check->game.captive_gm_ax ^= 1u;
                static const int dx[] = {0, 1, 0, -1}, dy[] = {1, 0, -1, 0};
                bool moved = false;
                for (unsigned d = 0u; reserved_ok && !moved && d < 4u; ++d)
                    moved = game_state_move_party(&check->game, dx[d], dy[d]);
                if (reserved_ok && moved) {
                    /* Moving within a reserved landing must retain its orbit
                     * recovery token, even though its route index is zero. */
                    reserved_ok = captive_native_landing_orbit_available(&check->game);
                    uint16_t old_seed = (uint16_t)check->game.mission_seed;
                    check->game.captive_runtime.navigation_dirty = 0xffu;
                    check->game.captive_runtime.special_counter = 40u;
                    bool reentered = false;
                    reserved_ok = reserved_ok && captive_native_dispatch_special(&check->game, &check->actors,
                        &check->puzzles, &check->map, &reentered) && !reentered &&
                        check->game.mission_seed == (uint16_t)(old_seed + 1u) &&
                        !check->game.captive_marked_count &&
                        check->game.captive_gm_dx == old_seed &&
                        captive_native_setup_route_valid(&check->game) &&
                        captive_route_check_save_roundtrip(&check->game, &check->actors,
                            &check->puzzles, 0u);
                }
                check->game.mode = STATE_PAUSE;
                check->game.paused = true;
                reserved_ok = reserved_ok && moved && captive_abandon_dungeon_to_orbit(&check->game) &&
                    check->game.mode == STATE_ORBIT && !check->game.paused &&
                    captive_route_check_abandoned_orbit_save(&check->game, 0u);
                if (reserved_ok) {
                    check->game.mode = STATE_PAUSE;
                    check->game.paused = true;
                    check->game.captive_saved_orbit_valid = 0u;
                    reserved_ok = captive_can_abandon_to_map(&check->game) &&
                        captive_abandon_dungeon_to_map(&check->game, &check->actors,
                            &check->puzzles, &check->map) &&
                        check->game.mode == STATE_HOLAMAP && !check->game.num_levels;
                }
                if (reserved_ok) {
                    /* The special return advances the seed without replacing
                     * the point table. Travel and land using both values. */
                    uint16_t seed = (uint16_t)check->game.mission_seed;
                    reserved_ok = captive_holamap.seed == seed &&
                        holamap_focus_landing_route(&captive_holamap, 1u) &&
                        captive_holamap_orbit(&check->game);
                    unsigned ticks = 0u;
                    while (reserved_ok && captive_native_flight.phase != 6u && ticks++ < 10000u)
                        reserved_ok = captive_navigation_flight_update(&captive_native_flight,
                            captive_transit_tables.direction_thresholds,
                            captive_transit_tables.step_thresholds,
                            captive_transit_tables.orbit_table);
                    if (reserved_ok && captive_native_flight.phase == 6u) {
                        captive_native_publish_flight_position(&check->game);
                        captive_native_flight_active = false;
                        captive_orbit_arrived = true;
                        check->game.mode = STATE_ORBIT;
                        const char *landing_failure = NULL;
                        reserved_ok = holamap_focus_landing_route(&captive_holamap, 1u) &&
                            captive_native_land(&check->game, &check->map, &check->actors,
                                &check->puzzles, &landing_failure) &&
                            check->game.captive_route_index == 1u &&
                            check->game.captive_gm_dx == seed &&
                            captive_native_setup_route_valid(&check->game) &&
                            captive_route_check_save_roundtrip(&check->game, &check->actors,
                                &check->puzzles, 1u);
                        if (!reserved_ok && landing_failure) failure = landing_failure;
                        if (reserved_ok) {
                            /* Complete another special return on an ordinary
                             * route, then revisit the now-marked destination. */
                            uint16_t next_seed = (uint16_t)(seed + 1u);
                            bool reentered = false;
                            check->game.captive_runtime.navigation_dirty = 0xffu;
                            check->game.captive_runtime.special_counter = 40u;
                            reserved_ok = check->game.captive_gm_cx == 2u &&
                                captive_native_dispatch_special(&check->game, &check->actors,
                                    &check->puzzles, &check->map, &reentered) && !reentered &&
                                check->game.mission_seed == next_seed &&
                                captive_holamap.seed == next_seed &&
                                (captive_holamap.navigation_points.metadata_a[0].flags & 2u);
                            check->game.mode = STATE_PAUSE;
                            check->game.paused = true;
                            reserved_ok = reserved_ok && captive_abandon_dungeon_to_orbit(&check->game) &&
                                captive_leave_native_orbit(&check->game) &&
                                captive_check_navigation_save(&check->game) &&
                                holamap_focus_landing_route(&captive_holamap, 1u) &&
                                captive_holamap_orbit(&check->game);
                            ticks = 0u;
                            while (reserved_ok && captive_native_flight.phase != 6u && ticks++ < 10000u)
                                reserved_ok = captive_navigation_flight_update(&captive_native_flight,
                                    captive_transit_tables.direction_thresholds,
                                    captive_transit_tables.step_thresholds,
                                    captive_transit_tables.orbit_table);
                            if (reserved_ok && captive_native_flight.phase == 6u) {
                                captive_native_publish_flight_position(&check->game);
                                captive_native_flight_active = false;
                                captive_orbit_arrived = true;
                                check->game.mode = STATE_ORBIT;
                                reserved_ok = holamap_focus_landing_route(&captive_holamap, 1u) &&
                                    captive_native_land(&check->game, &check->map, &check->actors,
                                        &check->puzzles, &landing_failure) &&
                                    check->game.captive_gm_cx == 6u &&
                                    captive_native_dungeon_present(&check->game) &&
                                    check->game.captive_gm_dx == next_seed &&
                                    captive_native_setup_route_valid(&check->game) &&
                                    captive_route_check_save_roundtrip(&check->game, &check->actors,
                                        &check->puzzles, 1u);
                                if (!reserved_ok && landing_failure) failure = landing_failure;
                            } else reserved_ok = false;
                        }
                    } else reserved_ok = false;
                }
            }
            if (!reserved_ok) fprintf(stderr, "Reserved landing check failed: %s\n",
                failure ? failure : "state or save validation");
        }
        captive_holamap = saved_map;
        captive_native_flight = saved_flight;
        captive_native_flight_active = saved_active;
        captive_orbit_arrived = saved_arrived;
        captive_native_flight_update_ms = saved_time;
        free(check);
        if (!reserved_ok) return false;
        printf("Reserved landing, seed advance, saved orbit and next landing verified\n");
    }
    captive_native_flight.route_index = 43u;
    CaptiveLandingStatus status = captive_native_landing_status(
        gs, &selected_index, &selected_handoff);
    captive_native_flight.route_index = 1u;
    if (status != CAPTIVE_LAND_OTHER_ROUTE) return false;
    uint8_t flags = captive_holamap.navigation_points.metadata_a[0].flags;
    captive_holamap.navigation_points.metadata_a[0].flags |= 2u;
    status = captive_native_landing_status(gs, &selected_index, &selected_handoff);
    if (status != CAPTIVE_LAND_READY || selected_handoff.cx != 6u) {
        captive_holamap.navigation_points.metadata_a[0].flags = flags;
        return false;
    }
    /* Exercise the full alternate landing without changing the first route. */
    struct AlternateLandingCheck {
        GameState game;
        Automap map;
        CreatureList actors;
        PuzzleList puzzles;
    } *alternate = calloc(1, sizeof(*alternate));
    if (!alternate) {
        captive_holamap.navigation_points.metadata_a[0].flags = flags;
        return false;
    }
    alternate->game = *gs;
    bool saved_flight_active = captive_native_flight_active;
    bool saved_orbit_arrived = captive_orbit_arrived;
    const char *alternate_failure = NULL;
    bool alternate_ok = captive_native_land(&alternate->game, &alternate->map,
        &alternate->actors, &alternate->puzzles, &alternate_failure);
    if (alternate_ok) {
        GameState *game = &alternate->game;
        alternate_ok = game->mode == STATE_GAME && game->captive_gm_cx == 6u &&
            game->captive_route_index == selected_index &&
            game->captive_runtime_active && game->captive_runtime.schedule.valid &&
            (game->levels[0].cells[game->party_y][game->party_x].captive_code & 0x7Fu) == 0x2Eu;
        if (alternate_ok)
            alternate_ok = captive_route_check_save_roundtrip(game, &alternate->actors,
                &alternate->puzzles, selected_index);
    }
    if (!alternate_ok)
        fprintf(stderr, "Alternate native landing failed: %s\n",
                alternate_failure ? alternate_failure : "state validation");
    free(alternate);
    captive_native_flight_active = saved_flight_active;
    captive_orbit_arrived = saved_orbit_arrived;
    captive_holamap.navigation_points.metadata_a[0].flags = flags;
    if (!alternate_ok) return false;
    printf("Alternate native landing transaction verified with visited flag\n");

    /* Exercise the same authenticated native landing used by ordinary play. */
    if (!captive_native_request_land(gs, automap_state, creatures, puzzles))
        return false;

    bool entered_mission = gs->mode == STATE_GAME && gs->mission == 1u &&
                           gs->num_levels == 1 && gs->party_x == 23 &&
                           gs->party_y == 18 && gs->party_dir == DIR_SOUTH &&
                           gs->captive_gm_ax == 0u &&
                           gs->captive_gm_bx == 0u &&
                           gs->captive_gm_cx == 2u &&
                           gs->captive_gm_dx == 0u &&
                           gs->captive_runtime_active &&
                           gs->captive_runtime.schedule.valid;
    if (entered_mission) {
        unsigned reachable = 0u;
        bool iris_reachable = false;
        entered_mission = captive_native_terrain_reachable(gs, &reachable, &iris_reachable, NULL, NULL, false) &&
            reachable > 1u && iris_reachable;
    }
    if (entered_mission) {
        bool moved = game_state_move_party(gs, 0, 1);
        entered_mission = moved && gs->party_x == 23 && gs->party_y == 19;
    }
    if (entered_mission)
        printf("Native route check passed: route %u, %u CAPPO flight updates, "
               "LAND-LEV0 DDEF accepted, authenticated first-base map and "
               "entry checkpoint loaded, first native move reached (23,19), "
               "%d supported GM entities\n",
               route_index, flight_updates, creatures->num_creatures);
    return entered_mission;
}

static bool captive_check_pan_to(Holamap *map, int x, int y) {
    int current_x = (int16_t)map->navigation.x;
    int current_y = (int16_t)map->navigation.y;
    if ((x - current_x) % 4 || (y - current_y) % 4) return false;
    while (current_x != x) {
        holamap_apply_navigation_action(map, x > current_x
            ? CAPTIVE_NAV_ACTION_LEFT : CAPTIVE_NAV_ACTION_RIGHT);
        current_x += x > current_x ? 4 : -4;
    }
    while (current_y != y) {
        holamap_apply_navigation_action(map, y > current_y
            ? CAPTIVE_NAV_ACTION_UP : CAPTIVE_NAV_ACTION_DOWN);
        current_y += y > current_y ? 4 : -4;
    }
    return true;
}

static bool captive_route_check_failure(uint16_t index, const char *reason) {
    fprintf(stderr, "Native point %u route audit: %s\n", index, reason);
    return false;
}

static bool captive_flight_states_equal(const CaptiveNavigationFlight *a,
                                        const CaptiveNavigationFlight *b) {
    return a->active == b->active && a->orbit_leg_active == b->orbit_leg_active &&
        a->phase == b->phase && a->route_index == b->route_index &&
        a->orbit_angle == b->orbit_angle && a->heading == b->heading &&
        a->target_heading == b->target_heading && a->point_x == b->point_x &&
        a->point_y == b->point_y && a->target_x == b->target_x && a->target_y == b->target_y &&
        a->ship_x_16_16 == b->ship_x_16_16 && a->ship_y_16_16 == b->ship_y_16_16 &&
        a->vector.x == b->vector.x && a->vector.y == b->vector.y &&
        a->vector.magnitude == b->vector.magnitude &&
        a->schedule.remaining == b->schedule.remaining &&
        a->schedule.step_count == b->schedule.step_count &&
        a->schedule.step_delay == b->schedule.step_delay;
}

/* Exercise the real navigation save after abandoning a landing. */
static bool captive_route_check_abandoned_orbit_save(const GameState *gs,
                                                      uint16_t index) {
    const char *directory = getenv("OPEN_CAPTIVE_ROUTE_CHECK_SAVE_DIR");
    if (!directory || !*directory) return true;
    char leaf[64], path[SAVE_DIRECTORY_MAX + 64];
    snprintf(leaf, sizeof(leaf), "abandoned-orbit-%u.sav", (unsigned)index);
    if (!save_path_for_write(directory, leaf, path, sizeof(path))) return false;
    FILE *reservation = fopen(path, "wbx");
    if (!reservation) return false;
    if (fclose(reservation) != 0) { remove(path); return false; }
    GameState *loaded = calloc(1u, sizeof(*loaded));
    CreatureList *actors = calloc(1u, sizeof(*actors));
    PuzzleList *puzzles = calloc(1u, sizeof(*puzzles));
    bool ok = loaded && actors && puzzles && captive_save_holomap(gs, path) &&
        load_game(loaded, actors, puzzles, path) &&
        loaded->mode == STATE_ORBIT && loaded->num_levels == 0 &&
        !loaded->captive_runtime_active && !loaded->captive_route_index &&
        loaded->mission_seed == gs->mission_seed && loaded->captive_gm_bx == gs->captive_gm_bx &&
        loaded->captive_navigation_snapshot.valid && loaded->captive_saved_orbit_valid &&
        captive_flight_states_equal(&loaded->captive_saved_orbit, &captive_native_flight);
    free(puzzles); free(actors); free(loaded);
    if (remove(path) != 0) ok = false;
    return ok;
}

/* Optional local checkpoint audit. Reserve a new file in the isolated
 * directory and remove it after comparing the resumed flight. */
static bool captive_flight_save_check(const GameState *gs,
    const CaptiveNavigationFlight *flight, const CreatureList *actors,
    const PuzzleList *puzzles, uint16_t index, const char *directory) {
    if (!gs || !flight || !actors || !puzzles || !directory || !*directory) return false;
    char leaf[64], path[SAVE_DIRECTORY_MAX + 64];
    snprintf(leaf, sizeof(leaf), "flight-%u-phase-%u.sav", (unsigned)index, flight->phase);
    if (!save_path_for_write(directory, leaf, path, sizeof(path))) return false;
    FILE *reservation = fopen(path, "wbx");
    if (!reservation) return false;
    if (fclose(reservation) != 0) { remove(path); return false; }
    GameState *snapshot = malloc(sizeof(*snapshot)), *loaded = calloc(1u, sizeof(*loaded));
    CreatureList *loaded_actors = calloc(1u, sizeof(*loaded_actors));
    PuzzleList *loaded_puzzles = calloc(1u, sizeof(*loaded_puzzles));
    bool ok = snapshot && loaded && loaded_actors && loaded_puzzles;
    if (ok) {
        *snapshot = *gs;
        snapshot->mode = STATE_HOLAMAP;
        snapshot->num_levels = 0;
        snapshot->captive_route_index = 0u;
        snapshot->captive_runtime_active = 0u;
        memset(&snapshot->captive_runtime, 0, sizeof(snapshot->captive_runtime));
        snapshot->captive_saved_orbit_valid = 1u;
        snapshot->captive_saved_orbit = *flight;
        ok = save_game(snapshot, actors, puzzles, path) &&
             load_game(loaded, loaded_actors, loaded_puzzles, path);
    }
    if (ok) {
        CaptiveNavigationFlight a = *flight, b = loaded->captive_saved_orbit;
        ok = loaded->captive_saved_orbit_valid &&
            loaded->mode == (flight->phase < 6u ? STATE_SPACE_FLIGHT : STATE_ORBIT) &&
            captive_navigation_flight_matches_points(&b, &captive_holamap.navigation_points) &&
            captive_native_flight_checkpoint_valid(&b) &&
            captive_flight_states_equal(&a, &b);
        for (unsigned i = 0u; ok && i < 32u; ++i)
            ok = captive_navigation_flight_update(&a, captive_transit_tables.direction_thresholds,
                    captive_transit_tables.step_thresholds, captive_transit_tables.orbit_table) &&
                 captive_navigation_flight_update(&b, captive_transit_tables.direction_thresholds,
                    captive_transit_tables.step_thresholds, captive_transit_tables.orbit_table) &&
                 captive_flight_states_equal(&a, &b);
    }
    free(loaded_puzzles); free(loaded_actors); free(loaded); free(snapshot);
    if (remove(path) != 0) ok = false;
    return ok;
}

static bool captive_route_check_flight_checkpoint(const GameState *gs,
    const CaptiveNavigationFlight *flight, const CreatureList *actors,
    const PuzzleList *puzzles, uint16_t index) {
    const char *route = getenv("OPEN_CAPTIVE_FLIGHT_CHECKPOINT_ROUTE");
    const char *directory = getenv("OPEN_CAPTIVE_ROUTE_CHECK_SAVE_DIR");
    if (!route || strtoul(route, NULL, 10) != index || !directory || !*directory)
        return true;
    return captive_flight_save_check(gs, flight, actors, puzzles, index, directory);
}

/* Local diagnostics run on copies and report only the event category. */
static void captive_route_audit_runtime(const GameState *original,
                                        const CreatureList *actors, uint16_t index) {
    const char *selected = getenv("OPEN_CAPTIVE_RUNTIME_AUDIT_ROUTE");
    if (!selected || strtoul(selected, NULL, 10) != index) return;
    GameState *state = malloc(sizeof(*state));
    CreatureList *staged = malloc(sizeof(*staged));
    CaptiveDungeonBridge *bridge = calloc(1u, sizeof(*bridge));
    size_t scratch = 0x0E3Fu * 16u + 0xA16Cu;
    if (!state || !staged || !bridge || !captive_runtime_module ||
        scratch >= captive_runtime_module_size) {
        fprintf(stderr, "Runtime audit could not initialize\n");
        goto cleanup;
    }
    *state = *original;
    *staged = *actors;
    for (unsigned tick = 0u; tick < 600u; ++tick) {
        CaptiveDungeonRuntimeStep step = {0};
        CaptiveDungeonBridgeResult result = game_state_captive_runtime_advance_tick(
            state, bridge, captive_runtime_module, captive_runtime_module_size,
            captive_runtime_module[scratch], &step, staged);
        if (result != CAPTIVE_BRIDGE_DONE) {
            const char *category = result == CAPTIVE_BRIDGE_INVALID ? "invalid" :
                step.placement_deferred ? "placement-pass" : step.has_special ? "special" :
                step.writes.written ? "placement" : "other";
            printf("Runtime audit route %u: %u completed ticks, boundary=%s\n",
                   (unsigned)index, tick, category);
            goto cleanup;
        }
    }
    printf("Runtime audit route %u: 600 completed ticks\n", (unsigned)index);
cleanup:
    free(bridge); free(staged); free(state);
}

static bool captive_route_actor_state_equal(const Creature *a, const Creature *b) {
    return a->type == b->type && a->hp == b->hp && a->hp_max == b->hp_max &&
        a->damage_min == b->damage_min && a->damage_max == b->damage_max &&
        a->defense == b->defense && a->speed == b->speed && a->range == b->range &&
        a->x == b->x && a->y == b->y && a->level == b->level &&
        a->cooldown == b->cooldown && a->active == b->active && a->alerted == b->alerted &&
        a->respawn_timer == b->respawn_timer && a->status_attack == b->status_attack &&
        a->is_boss == b->is_boss && a->captive_group_offset == b->captive_group_offset &&
        a->captive_group_instance == b->captive_group_instance;
}

static bool captive_route_step_records_equal(const CaptiveStepRecords *a,
                                              const CaptiveStepRecords *b) {
    if (a->valid != b->valid) return false;
    for (unsigned bank = 0u; bank < 2u; ++bank) {
        const CaptiveStepRecord *ra = bank ? a->code_50 : a->code_1b;
        const CaptiveStepRecord *rb = bank ? b->code_50 : b->code_1b;
        for (unsigned i = 0u; i < 4u; ++i)
            if (ra[i].position != rb[i].position || ra[i].state != rb[i].state ||
                ra[i].flags != rb[i].flags) return false;
    }
    return true;
}

/* Try each adjacent move on independent copies of both checkpoints. This
 * includes linked destinations and their occupancy guards. */
static bool captive_route_check_move_continuity(const GameState *original,
    const GameState *restored, const CreatureList *actors, const CreatureList *restored_actors) {
    GameState *a = malloc(sizeof(*a)), *b = malloc(sizeof(*b));
    if (!a || !b) { free(a); free(b); return false; }
    static const int dx[] = {0, 1, 0, -1}, dy[] = {-1, 0, 1, 0};
    bool ok = true;
    for (unsigned d = 0u; ok && d < 4u; ++d) {
        *a = *original;
        *b = *restored;
        bool moved_a = game_state_move_party_guarded(a, dx[d], dy[d],
                                                     puzzle_destination_occupied, actors);
        bool moved_b = game_state_move_party_guarded(b, dx[d], dy[d],
                                                     puzzle_destination_occupied, restored_actors);
        ok = moved_a == moved_b && a->party_x == b->party_x && a->party_y == b->party_y &&
            a->current_level == b->current_level &&
            a->captive_runtime.map_carved == b->captive_runtime.map_carved &&
            a->captive_runtime.party_marker_underlay == b->captive_runtime.party_marker_underlay &&
            memcmp(a->captive_runtime.links, b->captive_runtime.links,
                   sizeof(a->captive_runtime.links)) == 0;
        for (int y = 0; ok && y < MAP_HEIGHT; ++y)
            for (int x = 0; ok && x < MAP_WIDTH; ++x) {
                const MapCell *ac = &a->levels[0].cells[y][x];
                const MapCell *bc = &b->levels[0].cells[y][x];
                ok = ac->type == bc->type && ac->flags == bc->flags &&
                    ac->captive_code == bc->captive_code && ac->captive_aux == bc->captive_aux;
            }
        if (!ok) fprintf(stderr, "Restored dungeon movement diverged in direction %u\n", d);
    }
    free(b);
    free(a);
    return ok;
}

/* Compare subsequent runtime scans, including a rolled-back event boundary.
 * Work on copies so the route diagnostic retains its original state. */
static bool captive_route_check_runtime_continuity(const GameState *original,
    const GameState *restored, const CreatureList *actors,
    const CreatureList *restored_actors) {
    if (!original->captive_runtime_active) return !restored->captive_runtime_active;
    size_t scratch = 0x0E3Fu * 16u + 0xA16Cu;
    if (!restored->captive_runtime_active || !captive_runtime_module ||
        scratch >= captive_runtime_module_size) return false;
    GameState *a = malloc(sizeof(*a)), *b = malloc(sizeof(*b));
    CreatureList *ca = malloc(sizeof(*ca)), *cb = malloc(sizeof(*cb));
    CaptiveDungeonBridge *bridge = calloc(1u, sizeof(*bridge));
    CaptiveDungeonBridge *loaded_bridge = calloc(1u, sizeof(*loaded_bridge));
    bool ok = a && b && ca && cb && bridge && loaded_bridge;
    if (ok) {
        *a = *original; *b = *restored;
        *ca = *actors; *cb = *restored_actors;
        uint8_t high = captive_runtime_module[scratch];
        /* Simulate loading over an already running session with the same GM
         * parameters. The transient bridge must not leak its previous scan. */
        for (unsigned warm = 0u; warm < 8u; ++warm) {
            CaptiveDungeonRuntimeStep step = {0};
            if (game_state_captive_runtime_advance_tick(b, loaded_bridge,
                    captive_runtime_module, captive_runtime_module_size,
                    high, &step, cb) != CAPTIVE_BRIDGE_DONE) break;
        }
        *b = *restored;
        *cb = *restored_actors;
        /* Compare a sustained run as well as the first tick. Stop at the
         * same unsupported boundary that would pause interactive play. */
        for (unsigned tick = 0u; ok && tick < 64u; ++tick) {
            CaptiveDungeonRuntimeStep sa = {0}, sb = {0};
            uint16_t frame_a = 0u, frame_b = 0u;
            bool failed_a = false, failed_b = false;
            CaptiveDungeonBridgeResult ra = captive_native_transition_tick(
                a, bridge, ca, &sa, high, &frame_a, &failed_a);
            CaptiveDungeonBridgeResult rb = captive_native_transition_tick(
                b, loaded_bridge, cb, &sb, high, &frame_b, &failed_b);
            if (ra == CAPTIVE_BRIDGE_DONE && rb == CAPTIVE_BRIDGE_DONE) {
                game_state_tick_move_cooldown(a);
                game_state_tick_move_cooldown(b);
                captive_native_update_camera(a, frame_a);
                captive_native_update_camera(b, frame_b);
            }
            /* A synthetic recovery checkpoint can reach an invalid carve.
             * Both copies must stop at the same transition with the same
             * rolled-back state, just as interactive play does. */
            ok = (ra != CAPTIVE_BRIDGE_INVALID || (failed_a && failed_b)) &&
                ra == rb && a->tick == b->tick &&
                frame_a == frame_b && failed_a == failed_b &&
                (ra != CAPTIVE_BRIDGE_EVENT ||
                 (sa.placement_deferred == sb.placement_deferred &&
                  (!sa.placement_deferred || sa.deferred_placement_offset == sb.deferred_placement_offset) &&
                  sa.group.record_offset == sb.group.record_offset &&
                  sa.has_special == sb.has_special && sa.has_motion == sb.has_motion &&
                  sa.writes.written == sb.writes.written &&
                  sa.writes.rejected == sb.writes.rejected &&
                  (!sa.has_special || (sa.special.action == sb.special.action &&
                   sa.special.position == sb.special.position && sa.special.cell == sb.special.cell)))) &&
                ca->num_creatures == cb->num_creatures &&
                captive_route_step_records_equal(&a->captive_step_records,
                                                  &b->captive_step_records);
            uint8_t ea[CAPTIVE_DUNGEON_RUNTIME_MAX_BYTES], eb[CAPTIVE_DUNGEON_RUNTIME_MAX_BYTES];
            size_t na = captive_dungeon_runtime_encode(&a->captive_runtime, ea, sizeof(ea));
            size_t nb = captive_dungeon_runtime_encode(&b->captive_runtime, eb, sizeof(eb));
            ok = ok && na && na == nb && memcmp(ea, eb, na) == 0;
            for (int y = 0; ok && y < MAP_HEIGHT; ++y)
                for (int x = 0; ok && x < MAP_WIDTH; ++x) {
                    const MapCell *ac = &a->levels[0].cells[y][x];
                    const MapCell *bc = &b->levels[0].cells[y][x];
                    ok = ac->flags == bc->flags && ac->captive_code == bc->captive_code &&
                        ac->captive_aux == bc->captive_aux && ac->type == bc->type &&
                        ac->captive_iris_index == bc->captive_iris_index &&
                        ac->gm_source_type == bc->gm_source_type && ac->gm_selector == bc->gm_selector;
                }
            for (int i = 0; ok && i < ca->num_creatures; ++i)
                ok = captive_route_actor_state_equal(&ca->creatures[i], &cb->creatures[i]);
            if (!ok)
                fprintf(stderr, "Restored dungeon runtime diverged at tick %u "
                    "(results=%d/%d frames=%u/%u failures=%u/%u "
                    "clocks=%u:%u/%u:%u positions=%04x/%04x start=%u:%u@%04x runtime=%zu/%zu)\n",
                    tick, ra, rb, frame_a, frame_b, (unsigned)failed_a, (unsigned)failed_b,
                    a->captive_runtime.return_clock.phase, a->captive_runtime.return_clock.countdown,
                    b->captive_runtime.return_clock.phase, b->captive_runtime.return_clock.countdown,
                    a->captive_runtime.return_position, b->captive_runtime.return_position,
                    original->captive_runtime.return_clock.phase,
                    original->captive_runtime.return_clock.countdown,
                    original->captive_runtime.return_position, na, nb);
            if (ra != CAPTIVE_BRIDGE_DONE) break;
        }
    }
    free(loaded_bridge); free(bridge); free(cb); free(ca); free(b); free(a);
    return ok;
}

/* Optional route diagnostics use an explicitly isolated directory. Reserve
 * the destination exclusively so an existing save can never be replaced. */
static bool captive_route_check_save_roundtrip(
    const GameState *gs, const CreatureList *creatures, const PuzzleList *puzzles,
    uint16_t index) {
    const char *directory = getenv("OPEN_CAPTIVE_ROUTE_CHECK_SAVE_DIR");
    if (!directory || !directory[0]) return true;
    char leaf[64], path[SAVE_DIRECTORY_MAX + 64];
    snprintf(leaf, sizeof(leaf), "route-%u-check.sav", (unsigned)index);
    if (!save_path_for_write(directory, leaf, path, sizeof(path))) return false;
    FILE *reservation = fopen(path, "wbx");
    if (!reservation) return false;
    if (fclose(reservation) != 0) { remove(path); return false; }
    GameState *restored = calloc(1, sizeof(*restored));
    CreatureList *actors = calloc(1, sizeof(*actors));
    PuzzleList *restored_puzzles = calloc(1, sizeof(*restored_puzzles));
    bool ok = restored && actors && restored_puzzles;
    if (ok && !save_game(gs, creatures, puzzles, path)) {
        fprintf(stderr, "Native point %u save failed\n", index);
        ok = false;
    }
    if (ok && !load_game(restored, actors, restored_puzzles, path)) {
        fprintf(stderr, "Native point %u load failed\n", index);
        ok = false;
    }
    if (ok) {
        ok = restored->mode == STATE_GAME &&
            restored->game_type == gs->game_type &&
            restored->current_level == gs->current_level &&
            restored->num_levels == gs->num_levels &&
            restored->mission == gs->mission &&
            restored->mission_seed == gs->mission_seed &&
            restored->base_id == gs->base_id &&
            restored->party_x == gs->party_x && restored->party_y == gs->party_y &&
            restored->party_dir == gs->party_dir &&
            restored->captive_gm_ax == gs->captive_gm_ax &&
            restored->captive_gm_bx == gs->captive_gm_bx &&
            restored->captive_gm_cx == gs->captive_gm_cx &&
            restored->captive_gm_dx == gs->captive_gm_dx &&
            restored->captive_route_index == gs->captive_route_index &&
            restored->captive_setup_x == gs->captive_setup_x &&
            restored->captive_setup_y == gs->captive_setup_y &&
            restored->captive_return_target == gs->captive_return_target &&
            restored->captive_runtime.return_clock.phase == gs->captive_runtime.return_clock.phase &&
            restored->captive_runtime.return_clock.countdown == gs->captive_runtime.return_clock.countdown &&
            restored->captive_runtime.return_position == gs->captive_runtime.return_position &&
            restored->captive_runtime.return_context == gs->captive_runtime.return_context &&
            restored->captive_runtime.return_result == gs->captive_runtime.return_result &&
            restored->captive_runtime.route_aux == gs->captive_runtime.route_aux &&
            restored->captive_runtime.camera_preview == gs->captive_runtime.camera_preview &&
            (!gs->captive_runtime.camera_preview ||
             restored->captive_runtime.camera_preview_direction ==
                 gs->captive_runtime.camera_preview_direction) &&
            restored->captive_navigation_snapshot.valid ==
                gs->captive_navigation_snapshot.valid &&
            (!gs->captive_navigation_snapshot.valid ||
             (restored->captive_navigation_snapshot.map_seed ==
                  gs->captive_navigation_snapshot.map_seed &&
              memcmp(restored->captive_navigation_snapshot.flags,
                     gs->captive_navigation_snapshot.flags,
                     sizeof(gs->captive_navigation_snapshot.flags)) == 0)) &&
            actors->num_creatures == creatures->num_creatures &&
            restored_puzzles->num_puzzles == puzzles->num_puzzles;
        if (!ok) fprintf(stderr, "Native point %u save header mismatch\n", index);
        if (ok) {
            ok = captive_route_step_records_equal(&gs->captive_step_records,
                                                   &restored->captive_step_records);
            if (!ok) fprintf(stderr, "Native point %u position records differ after load\n", index);
        }
        for (int y = 0; ok && y < MAP_HEIGHT; ++y)
            for (int x = 0; ok && x < MAP_WIDTH; ++x) {
                const MapCell *a = &gs->levels[0].cells[y][x];
                const MapCell *b = &restored->levels[0].cells[y][x];
                ok = a->type == b->type && a->captive_code == b->captive_code &&
                    a->captive_aux == b->captive_aux &&
                    a->captive_iris_index == b->captive_iris_index &&
                    a->gm_source_type == b->gm_source_type &&
                    a->gm_selector == b->gm_selector &&
                    (a->flags & (0x80u | MAP_CELL_FLAG_VISITED)) ==
                        (b->flags & (0x80u | MAP_CELL_FLAG_VISITED));
                if (!ok) fprintf(stderr, "Native point %u map mismatch at %d,%d\n", index, x, y);
            }
        for (int i = 0; ok && i < creatures->num_creatures; ++i) {
            const Creature *a = &creatures->creatures[i], *b = &actors->creatures[i];
            ok = captive_route_actor_state_equal(a, b);
            if (!ok) fprintf(stderr, "Native point %u actor mismatch at %d\n", index, i);
        }
        if (ok && !captive_route_check_move_continuity(gs, restored, creatures, actors)) {
            fprintf(stderr, "Native point %u restored movement mismatch\n", index);
            ok = false;
        }
        if (ok && !captive_route_check_runtime_continuity(gs, restored, creatures, actors)) {
                fprintf(stderr, "Native point %u restored runtime continuity mismatch\n", index);
            ok = false;
        }
        /* A save at the setup target must still trigger the same handoff.
         * Compare staged maps without changing the live diagnostic state. */
        if (ok) {
            bool pending = game_state_captive_setup_pending(gs);
            ok = pending == game_state_captive_setup_pending(restored);
            if (ok && pending) {
                GameState *expected = malloc(sizeof(*expected));
                if (!expected) ok = false;
                if (expected) *expected = *gs;
                ok = ok && game_state_captive_advance_setup(expected) &&
                    game_state_captive_advance_setup(restored) &&
                    expected->party_x == restored->party_x &&
                    expected->party_y == restored->party_y &&
                    expected->captive_gm_ax == restored->captive_gm_ax &&
                    expected->captive_gm_bx == restored->captive_gm_bx &&
                    expected->captive_gm_cx == restored->captive_gm_cx &&
                    expected->captive_gm_dx == restored->captive_gm_dx &&
                    expected->captive_route_index == restored->captive_route_index &&
                    memcmp(&expected->levels[0], &restored->levels[0],
                           sizeof(expected->levels[0])) == 0;
                if (ok && getenv("OPEN_CAPTIVE_VERIFY_SETUP_RESUME")) {
                    CreatureList expected_actors = {0};
                    size_t skipped = 0u;
                    ok = captive_native_prepare_dungeon_runtime(expected, gs) &&
                        combat_import_captive_native_groups(expected, &expected_actors,
                            &skipped) == CAPTIVE_IMPORT_OK;
                    if (ok)
                        ok = load_game(restored, actors, restored_puzzles, path);
                    if (ok) {
                        /* Presentation restoration owns the live UI session.
                         * Preserve it while the diagnostic exercises a copy. */
                        Holamap *saved_map = malloc(sizeof(*saved_map));
                        if (!saved_map) ok = false;
                        if (saved_map) {
                            *saved_map = captive_holamap;
                            CaptiveNavigationFlight saved_flight = captive_native_flight;
                            bool flight_active = captive_native_flight_active;
                            bool arrived = captive_orbit_arrived;
                            bool path_set = captive_flight_path_set;
                            bool landing_requested = captive_landing_requested;
                            uint64_t flight_ms = captive_native_flight_update_ms;
                            uint64_t failure_ms = captive_landing_failure_until_ms;
                            bool isolated = captive_isolated_landing;
                            bool isolated_orbit = captive_isolated_orbit_available;
                            bool edge = captive_edge_recovery;
                            int isolated_x = captive_isolated_x, isolated_y = captive_isolated_y;
                            uint32_t isolated_seed = captive_isolated_seed;
                            GameMoveCooldownClock move_clock = captive_native_move_clock;
                            GameNativeTickClock tick_clock = captive_native_tick_clock;
                            uint64_t input_generation = captive_input_reset_generation;
                            bool event_pause = captive_event_pause;
                            uint16_t event_position = captive_event_pause_position;
                            int probe_droid = captive_probe_droid, probe_slot = captive_probe_slot;
                            /* A mismatched route must pause before the
                             * loaded setup target can trigger a handoff. */
                            uint16_t wrong_route = 0u;
                            CaptiveNavigationGmHandoff handoff = {
                                restored->captive_gm_ax, restored->captive_gm_bx,
                                restored->captive_gm_cx, restored->captive_gm_dx
                            };
                            for (uint16_t r = 1u; r <= CAPTIVE_NAVIGATION_ROUTE_POINT_COUNT; ++r)
                                if (!captive_navigation_handoff_matches_route(
                                        &captive_holamap.navigation_points, &handoff, r)) {
                                    wrong_route = r;
                                    break;
                                }
                            if (wrong_route) {
                                restored->captive_route_index = wrong_route;
                                restore_loaded_game_presentation(restored, actors, restored_puzzles, NULL);
                                ok = restored->mode == STATE_PAUSE && restored->paused &&
                                    restored->captive_route_index == wrong_route && captive_event_pause &&
                                    restored->captive_gm_cx == handoff.cx;
                            } else ok = false;
                            if (ok) ok = load_game(restored, actors, restored_puzzles, path);
                            if (ok) {
                                /* A dungeon save can retain navigation without
                                 * an orbit token. Simulate a different UI session. */
                                ok = restored->captive_navigation_snapshot.valid;
                                restored->captive_saved_orbit_valid = 0u;
                                captive_holamap.navigation_points_valid = false;
                                memset(&captive_holamap.navigation_points, 0,
                                       sizeof(captive_holamap.navigation_points));
                            }
                            if (ok) {
                                /* A pending holomap selection belongs to the old
                                 * session and must not survive a dungeon load. */
                                captive_probe_droid = 0;
                                captive_probe_slot = 0;
                                restore_loaded_game_presentation(restored, actors, restored_puzzles, NULL);
                                ok = captive_holamap.navigation_points_valid &&
                                    captive_native_setup_route_valid(restored) &&
                                    captive_probe_droid == -1 && captive_probe_slot == -1;
                            }
                            captive_holamap = *saved_map;
                            captive_native_flight = saved_flight;
                            captive_native_flight_active = flight_active;
                            captive_orbit_arrived = arrived;
                            captive_flight_path_set = path_set;
                            captive_landing_requested = landing_requested;
                            captive_native_flight_update_ms = flight_ms;
                            captive_landing_failure_until_ms = failure_ms;
                            captive_isolated_landing = isolated;
                            captive_isolated_orbit_available = isolated_orbit;
                            captive_edge_recovery = edge;
                            captive_isolated_x = isolated_x;
                            captive_isolated_y = isolated_y;
                            captive_isolated_seed = isolated_seed;
                            captive_native_move_clock = move_clock;
                            captive_native_tick_clock = tick_clock;
                            captive_input_reset_generation = input_generation;
                            captive_event_pause = event_pause;
                            captive_event_pause_position = event_position;
                            captive_probe_droid = probe_droid;
                            captive_probe_slot = probe_slot;
                            free(saved_map);
                        }
                        ok = ok && restored->captive_gm_cx == expected->captive_gm_cx &&
                            restored->captive_route_index == expected->captive_route_index &&
                            restored->captive_runtime_active &&
                            actors->num_creatures == expected_actors.num_creatures &&
                            !game_state_captive_setup_pending(restored) &&
                            memcmp(&expected->levels[0], &restored->levels[0],
                                   sizeof(expected->levels[0])) == 0;
                        uint8_t expected_runtime[CAPTIVE_DUNGEON_RUNTIME_MAX_BYTES];
                        uint8_t actual_runtime[CAPTIVE_DUNGEON_RUNTIME_MAX_BYTES];
                        size_t n = captive_dungeon_runtime_encode(&expected->captive_runtime,
                            expected_runtime, sizeof(expected_runtime));
                        size_t m = captive_dungeon_runtime_encode(&restored->captive_runtime,
                            actual_runtime, sizeof(actual_runtime));
                        ok = ok && n && n == m && !memcmp(expected_runtime, actual_runtime, n);
                        for (int j = 0; ok && j < actors->num_creatures; ++j) {
                            const Creature *a = &actors->creatures[j];
                            const Creature *b = &expected_actors.creatures[j];
                            ok = a->x == b->x && a->y == b->y && a->type == b->type &&
                                a->captive_group_offset == b->captive_group_offset &&
                                a->captive_group_instance == b->captive_group_instance;
                        }
                        if (ok) printf("Native point %u loaded setup presentation resumed\n", index);
                    }
                }
                free(expected);
                /* The remaining checks must use the original saved state. */
                if (ok) ok = load_game(restored, actors, restored_puzzles, path);
            }
            if (!ok) fprintf(stderr, "Native point %u restored setup mismatch\n", index);
        }
        /* A restored dungeon must retain its movement rules as well as its
         * coordinates. Exercise one available step on the restored state. */
        static const int dx[4] = {0, 1, 0, -1}, dy[4] = {-1, 0, 1, 0};
        int step_direction = -1;
        for (int d = 0; ok && d < 4; ++d) {
            int x = gs->party_x + dx[d], y = gs->party_y + dy[d];
            bool before = game_state_can_move_party(gs, dx[d], dy[d]);
            bool after = game_state_can_move_party(restored, dx[d], dy[d]);
            ok = before == after;
            if (!ok) fprintf(stderr, "Native point %u movement mismatch\n", index);
            if (x >= 0 && x < MAP_WIDTH && y >= 0 && y < MAP_HEIGHT)
                ok = ok && combat_cell_occupied(creatures, gs->current_level, x, y) ==
                    combat_cell_occupied(actors, restored->current_level, x, y);
            if (before && step_direction < 0 &&
                !combat_cell_occupied(actors, restored->current_level, x, y))
                step_direction = d;
        }
        if (ok && captive_can_recover_landing(gs) && captive_edge_recovery) {
            captive_restore_landing_recovery(restored, actors);
            ok = captive_can_recover_landing(restored) && captive_edge_recovery &&
                captive_isolated_orbit_available;
            if (ok && restored->captive_runtime.return_clock.phase >= 2u &&
                restored->captive_runtime.return_clock.phase <= 4u) {
                /* The loaded pending interaction must resume the handoff. Reload
                 * the same checkpoint afterwards to test explicit orbit recovery. */
                ok = captive_native_finish_pending_edge(restored, actors, restored_puzzles, NULL) &&
                    restored->captive_gm_cx == 2u && !captive_edge_recovery &&
                    load_game(restored, actors, restored_puzzles, path);
                if (ok) captive_restore_landing_recovery(restored, actors);
            }
            ok = ok && captive_can_recover_landing(restored) && captive_edge_recovery &&
                captive_recover_isolated_landing(restored) &&
                restored->mode == STATE_ORBIT &&
                captive_native_flight.route_index == gs->captive_route_index;
        }
        else if (ok && step_direction >= 0) {
            int d = step_direction;
            GameState *expected = malloc(sizeof(*expected));
            if (!expected) ok = false;
            if (expected) *expected = *gs;
            ok = ok && game_state_move_party(expected, dx[d], dy[d]) &&
                game_state_move_party(restored, dx[d], dy[d]) &&
                restored->party_x == gs->party_x + dx[d] &&
                restored->party_y == gs->party_y + dy[d] &&
                restored->captive_runtime.party_marker_underlay ==
                    expected->captive_runtime.party_marker_underlay;
            for (int y = 0; ok && y < MAP_HEIGHT; ++y)
                for (int x = 0; ok && x < MAP_WIDTH; ++x)
                    ok = (restored->levels[0].cells[y][x].flags & 0x80u) ==
                         (expected->levels[0].cells[y][x].flags & 0x80u);
            free(expected);
        }
        else if (ok && captive_can_recover_landing(gs)) {
            /* Recovery applies only to the original isolated landing.
             * A save made after stepping into a dead end is still valid. */
            captive_restore_landing_recovery(restored, actors);
            ok = captive_can_recover_landing(restored) &&
                captive_isolated_orbit_available &&
                captive_recover_isolated_landing(restored) &&
                restored->mode == STATE_ORBIT &&
                captive_native_flight.route_index == gs->captive_route_index &&
                captive_holamap.flight_target_index == gs->captive_route_index &&
                captive_holamap.ship_world_x_16_16 == captive_native_flight.ship_x_16_16 &&
                captive_holamap.ship_world_y_16_16 == captive_native_flight.ship_y_16_16 &&
                captive_native_flight_update_ms != 0u;
            if (ok) {
                /* Older dungeon saves have no orbit checkpoint. Verify
                 * their fallback independently of the live session. */
                *restored = *gs;
                restored->captive_saved_orbit_valid = 0u;
                captive_restore_landing_recovery(restored, actors);
                ok = captive_can_recover_landing(restored) &&
                    !captive_isolated_orbit_available &&
                    captive_recover_isolated_landing(restored) &&
                    restored->mode == STATE_HOLAMAP &&
                    restored->num_levels == 0 && !restored->captive_runtime_active &&
                    !restored->captive_route_index && !restored->captive_saved_orbit_valid &&
                    captive_holamap.ship_world_x_16_16 == gs->captive_ship_x_16_16 &&
                    captive_holamap.ship_world_y_16_16 == gs->captive_ship_y_16_16 &&
                    captive_holamap.ship_heading == gs->captive_ship_heading;
            }
        }
        if (!ok) fprintf(stderr, "Native point %u restored movement or recovery mismatch\n", index);
    }
    if (ok && index == 0u) {
        /* Verify that a loaded reserved base restores its orbit token. */
        captive_restore_landing_recovery(restored, actors);
        ok = captive_can_abandon_dungeon(restored) && captive_native_setup_route_valid(restored);
    }
    free(restored_puzzles);
    free(actors);
    free(restored);
    if (remove(path) != 0) ok = false;
    return ok;
}

/* Exercise the navigation save path after returning from a dungeon.
 * The caller restores the live diagnostic session after this check. */
/* A structurally valid save can still contain an inconsistent route token.
 * Loading it must not replace the game currently in memory. */
static bool captive_check_invalid_route_load(const GameState *source) {
    const char *directory = getenv("OPEN_CAPTIVE_ROUTE_CHECK_SAVE_DIR");
    if (!directory || !*directory) return true;
    char path[SAVE_DIRECTORY_MAX + 64];
    if (!save_path_for_write(directory, "route-invalid-load-check.sav", path, sizeof(path)))
        return false;
    FILE *reservation = fopen(path, "wbx");
    if (!reservation) return false;
    if (fclose(reservation) != 0) { remove(path); return false; }
    GameState *invalid = malloc(sizeof(*invalid));
    GameState *current = malloc(sizeof(*current));
    CreatureList *actors = calloc(1u, sizeof(*actors));
    PuzzleList *level_puzzles = calloc(1u, sizeof(*level_puzzles));
    bool ok = invalid && current && actors && level_puzzles;
    if (ok) {
        *invalid = *source;
        *current = *source;
        invalid->captive_route_index = source->captive_route_index == 2u ? 3u : 2u;
        invalid->captive_saved_orbit_valid = 0u;
        ok = !captive_native_setup_route_valid(invalid) &&
            save_game(invalid, &creatures, &puzzles, path) &&
            load_game(invalid, actors, level_puzzles, path) &&
            !captive_native_setup_route_valid(invalid);
        memset(actors, 0, sizeof(*actors));
        memset(level_puzzles, 0, sizeof(*level_puzzles));
        ok = ok && !captive_load_game(current, actors, level_puzzles, path) &&
             memcmp(current, source, sizeof(*current)) == 0 &&
             actors->num_creatures == 0 && level_puzzles->num_puzzles == 0;
    }
    free(level_puzzles); free(actors); free(current); free(invalid);
    if (remove(path) != 0) ok = false;
    return ok;
}

static bool captive_route_check_orbit_roundtrip(GameState *orbit) {
    const char *directory = getenv("OPEN_CAPTIVE_ROUTE_CHECK_SAVE_DIR");
    if (!directory || !directory[0]) return true;
    char path[SAVE_DIRECTORY_MAX + 64];
    if (!save_path_for_write(directory, "route-orbit-check.sav", path, sizeof(path)))
        return false;
    FILE *reservation = fopen(path, "wbx");
    if (!reservation) return false;
    if (fclose(reservation) != 0) { remove(path); return false; }
    GameState *restored = calloc(1, sizeof(*restored));
    CreatureList *actors = calloc(1, sizeof(*actors));
    PuzzleList *puzzles = calloc(1, sizeof(*puzzles));
    Automap *map = calloc(1, sizeof(*map));
    uint16_t route = orbit->captive_route_index;
    /* Exercise a live flag change that is not present in the initial map. */
    captive_holamap.navigation_points.metadata_b[
        CAPTIVE_NAVIGATION_POINT_B_COUNT - 1u].flags ^= 0x40u;
    CaptiveNavigationPointSnapshot expected;
    bool captured = captive_navigation_points_capture(&expected,
        (uint16_t)orbit->mission_seed, &captive_holamap.navigation_points);
    bool ok = captured && restored && actors && puzzles && map &&
        captive_save_holomap(orbit, path) && load_game(restored, actors, puzzles, path);
    if (ok) {
        captive_holamap_reset(restored);
        CaptiveNavigationPointSnapshot actual;
        ok = captive_navigation_points_capture(&actual, expected.map_seed,
            &captive_holamap.navigation_points) &&
            memcmp(actual.flags, expected.flags, sizeof(expected.flags)) == 0;
        uint16_t selected = 0u;
        CaptiveNavigationGmHandoff handoff;
        ok = ok && restored->mode == STATE_ORBIT && captive_orbit_arrived &&
            captive_native_flight.route_index == route &&
            captive_native_landing_status(restored, &selected, &handoff) ==
                CAPTIVE_LAND_READY && selected == route;
        const char *failure = NULL;
        if (ok) ok = captive_native_land(restored, map, actors, puzzles, &failure) &&
            restored->mode == STATE_GAME && restored->captive_route_index == route;
        if (ok) {
            /* A retained orbit token must not bypass a reduced discovery mask. */
            Holamap saved_map = captive_holamap;
            holamap_set_discovery_mask(&captive_holamap, 0u);
            ok = !captive_can_abandon_dungeon(restored) && captive_can_abandon_to_map(restored);
            captive_holamap = saved_map;
        }
        if (!ok) fprintf(stderr, "Orbit reload or re-landing failed: %s\n",
                         failure ? failure : "restored orbit mismatch");
        else printf("First-base orbit save, reload and re-landing verified\n");
    }
    free(map);
    free(puzzles);
    free(actors);
    free(restored);
    if (remove(path) != 0) ok = false;
    return ok;
}

/* Walk the first base using ordinary movement, then open and enter its iris.
 * The diagnostic uses a copy so it cannot change the route's saved state. */
/* Exercise carving on a copy of the generated map, including save/resume. */
static bool captive_check_native_carving(const GameState *gs,
    const CreatureList *actors, const PuzzleList *level_puzzles) {
    static const int dx[] = {0, 1, 0, -1}, dy[] = {-1, 0, 1, 0};
    GameState *probe = malloc(sizeof(*probe));
    if (!probe) return false;
    bool ok = false;
    for (int y = 0; y < MAP_HEIGHT && !ok; ++y) {
        for (int x = 0; x < MAP_WIDTH && !ok; ++x) {
            if ((gs->levels[0].cells[y][x].captive_code & 0x7eu) != 0x28u) continue;
            for (unsigned d = 0; d < 4u && !ok; ++d) {
                int px = x - dx[d], py = y - dy[d];
                if (px < 0 || px >= MAP_WIDTH || py < 0 || py >= MAP_HEIGHT ||
                    gs->levels[0].cells[py][px].type != CELL_FLOOR ||
                    combat_cell_occupied(actors, 0, px, py)) continue;
                *probe = *gs;
                if (!game_state_relocate_party(probe, px, py)) continue;
                probe->party_dir = (Direction)d;
                /* CAPPO 711E gates on setup phase and command, independently
                 * of the previous return animation phase. Exercise reentry. */
                probe->captive_runtime.return_clock = (CaptiveNavigationReturnClock){4u, 196u};
                probe->captive_runtime.camera_preview = true;
                probe->captive_runtime.camera_preview_direction = (uint8_t)d;
                if (!captive_native_start_carving(probe, 0x52, 0x5d) ||
                    probe->captive_runtime.camera_preview ||
                    probe->captive_runtime.return_clock.phase != 1u ||
                    probe->captive_runtime.return_clock.countdown != 100u) continue;
                if (!captive_route_check_save_roundtrip(probe, actors, level_puzzles, 1u))
                    continue;
                uint8_t expected[MAP_WIDTH * MAP_HEIGHT];
                for (int cy = 0; cy < MAP_HEIGHT; ++cy)
                    for (int cx = 0; cx < MAP_WIDTH; ++cx) {
                        const MapCell *cell = &probe->levels[0].cells[cy][cx];
                        expected[cy * MAP_WIDTH + cx] =
                            (uint8_t)((cell->captive_code & 0x7fu) | (cell->flags & 0x80u));
                    }
                if (!captive_navigation_return_entry_map(expected, sizeof(expected),
                        probe->captive_runtime.return_position)) continue;
                ok = true;
                CaptiveDungeonBridge *entry_bridge = calloc(1u, sizeof(*entry_bridge));
                if (!entry_bridge) ok = false;
                else {
                    captive_gm_generate(&entry_bridge->work, probe->captive_gm_ax,
                        probe->captive_gm_bx, probe->captive_gm_cx, probe->captive_gm_dx);
                    entry_bridge->initialized = true;
                    entry_bridge->params[0] = probe->captive_gm_ax;
                    entry_bridge->params[1] = probe->captive_gm_bx;
                    entry_bridge->params[2] = probe->captive_gm_cx;
                    entry_bridge->params[3] = probe->captive_gm_dx;
                    ok = captive_native_carving_path_valid(probe, entry_bridge);
                    uint16_t position = probe->captive_runtime.return_position;
                    probe->captive_runtime.return_position = UINT16_MAX;
                    if (captive_native_carving_path_valid(probe, entry_bridge)) ok = false;
                    probe->captive_runtime.return_position = position;
                    unsigned aux_at = (position >> 8u) * 64u + (position & 255u) + 32u;
                    if (aux_at >= 2048u) ok = false;
                    if (ok && aux_at < 2048u) {
                        MapCell *aux = &probe->levels[0].cells[aux_at / 64u][aux_at % 64u];
                        uint8_t saved_aux = aux->captive_aux, quadrant[16];
                        memcpy(quadrant, entry_bridge->work.b, sizeof(quadrant));
                        aux->captive_aux = (uint8_t)((saved_aux & 0xf8u) | 4u);
                        memset(entry_bridge->work.b, 0, sizeof(quadrant));
                        CaptiveNavigationReturnClock clock = probe->captive_runtime.return_clock;
                        bool camera = probe->captive_runtime.camera_preview;
                        ok = !captive_native_carving_path_valid(probe, entry_bridge) &&
                            captive_native_start_checked_carving(probe, 0x52, 0x5d, &entry_bridge) &&
                            probe->captive_runtime.return_clock.phase == clock.phase &&
                            probe->captive_runtime.return_clock.countdown == clock.countdown &&
                            probe->captive_runtime.return_position == position &&
                            probe->captive_runtime.camera_preview == camera;
                        aux->captive_aux = saved_aux;
                        memcpy(entry_bridge->work.b, quadrant, sizeof(quadrant));
                    }
                }
                for (unsigned tick = 0u; tick < 100u && ok; ++tick)
                    ok = captive_native_carving_tick(probe, entry_bridge, NULL);
                free(entry_bridge);
                ok = ok && probe->captive_runtime.return_clock.phase == 2u &&
                    probe->captive_runtime.return_clock.countdown == 0u;
                for (int cy = 0; cy < MAP_HEIGHT && ok; ++cy)
                    for (int cx = 0; cx < MAP_WIDTH && ok; ++cx) {
                        const MapCell *cell = &probe->levels[0].cells[cy][cx];
                        ok = expected[cy * MAP_WIDTH + cx] ==
                            (uint8_t)((cell->captive_code & 0x7fu) | (cell->flags & 0x80u));
                    }
                if (ok) {
                    ok = captive_route_check_save_roundtrip(probe, actors, level_puzzles, 1u);
                    if (!ok) {
                        const MapCell *at = &probe->levels[0].cells[probe->party_y][probe->party_x];
                        fprintf(stderr, "Carving entry save failed at party %d,%d type=%d code=%02x source=%04x\n",
                            probe->party_x, probe->party_y, at->type, at->captive_code, at->gm_source_type);
                    }
                }
                if (ok) {
                    CaptiveDungeonBridge *local = calloc(1u, sizeof(*local));
                    if (!local) ok = false;
                    else {
                        captive_gm_generate(&local->work, probe->captive_gm_ax,
                            probe->captive_gm_bx, probe->captive_gm_cx, probe->captive_gm_dx);
                        local->initialized = true;
                        /* Force an invalid entry target after a normal scan.
                         * The live tick must restore all three state objects. */
                        GameState *before = malloc(sizeof(*before));
                        CaptiveDungeonBridge *bridge_before = malloc(sizeof(*bridge_before));
                        if (!before || !bridge_before || !captive_runtime_module ||
                            0x0e3fu * 16u + 0xa16cu >= captive_runtime_module_size) ok = false;
                        else {
                            GameState *carve = malloc(sizeof(*carve));
                            if (!carve) ok = false;
                            else {
                                *carve = *probe;
                                probe->captive_runtime.return_clock = (CaptiveNavigationReturnClock){1u, 1u};
                                probe->captive_runtime.return_position = 0xffffu;
                                *before = *probe;
                                *bridge_before = *local;
                                CreatureList test_actors = *actors;
                                uint16_t frame = 0u;
                                bool failed = false;
                                CaptiveDungeonRuntimeStep step;
                                CaptiveDungeonBridgeResult result = captive_native_transition_tick(
                                    probe, local, &test_actors, &step,
                                    captive_runtime_module[0x0e3fu * 16u + 0xa16cu], &frame, &failed);
                                ok = failed && result == CAPTIVE_BRIDGE_INVALID &&
                                    !memcmp(probe, before, sizeof(*probe)) &&
                                    !memcmp(local, bridge_before, sizeof(*local)) &&
                                    !memcmp(&test_actors, actors, sizeof(test_actors));
                                if (ok) puts("Native transition failure rollback verified");
                                /* Even when the return clock is idle, a failed
                                 * scan can overwrite bridge scratch space. */
                                for (unsigned phase = 0u; phase <= 4u && ok; ++phase) {
                                    *probe = *carve;
                                    probe->captive_runtime.return_clock =
                                        (CaptiveNavigationReturnClock){(uint16_t)phase, 0u};
                                    if (phase == 1u) probe->captive_runtime.return_clock.countdown = 2u;
                                    probe->captive_runtime.schedule.valid = false;
                                    probe->captive_runtime.schedule.scanning = false;
                                    /* The scan rebuilds this byte before it discovers
                                     * the invalid schedule. */
                                    uint8_t saved_map_byte = local->map[0];
                                    const MapCell *first = &probe->levels[0].cells[0][0];
                                    local->map[0] = (uint8_t)(((first->captive_code & 0x7fu) |
                                        (first->flags & 0x80u)) ^ 0x7fu);
                                    *before = *probe;
                                    *bridge_before = *local;
                                    failed = false;
                                    result = captive_native_transition_tick(probe, local, &test_actors, &step,
                                        captive_runtime_module[0x0e3fu * 16u + 0xa16cu], &frame, &failed);
                                    ok = result == CAPTIVE_BRIDGE_INVALID && !failed &&
                                        !memcmp(probe, before, sizeof(*probe)) &&
                                        !memcmp(local, bridge_before, sizeof(*local)) &&
                                        !memcmp(&test_actors, actors, sizeof(test_actors));
                                    local->map[0] = saved_map_byte;
                                }
                                *probe = *carve;
                                free(carve);
                            }
                        }
                        free(before);
                        free(bridge_before);
                        for (unsigned tick = 0u; tick < 14u && ok; ++tick)
                            ok = captive_native_carving_tick(probe, local, NULL);
                        ok = ok && (probe->captive_runtime.return_clock.phase == 2u ||
                                    probe->captive_runtime.return_clock.phase == 3u) &&
                            probe->captive_runtime.return_clock.countdown == 0u &&
                            captive_route_check_save_roundtrip(probe, actors, level_puzzles, 1u);
                        if (ok) {
                            bool visited[MAP_WIDTH * MAP_HEIGHT] = {false};
                            unsigned steps = 1u;
                            while (ok && probe->captive_runtime.return_clock.phase == 2u) {
                                uint16_t pos = probe->captive_runtime.return_position;
                                unsigned at = (pos >> 8u) * MAP_WIDTH + (pos & 255u);
                                if (at >= MAP_WIDTH * MAP_HEIGHT || visited[at]) {
                                    fprintf(stderr, "Native carving sequence repeated or left the map at step %u\n", steps);
                                    ok = false;
                                    break;
                                }
                                visited[at] = true;
                                for (unsigned tick = 0u; tick < 14u && ok; ++tick)
                                    ok = captive_native_carving_tick(probe, local, NULL);
                                if (!ok) fprintf(stderr, "Native carving sequence stopped at step %u, position %04x\n", steps, pos);
                                ++steps;
                            }
                            if (ok) {
                                ok = probe->captive_runtime.return_clock.phase == 3u &&
                                    captive_route_check_save_roundtrip(probe, actors, level_puzzles, 1u);
                                if (ok) printf("Native carving sequence completed in %u steps\n", steps);
                                if (ok) {
                                    CaptiveNavigationPointSets saved_points =
                                        captive_holamap.navigation_points;
                                    bool saved_landing = captive_isolated_landing;
                                    bool saved_orbit = captive_isolated_orbit_available;
                                    bool saved_edge = captive_edge_recovery;
                                    int saved_x = captive_isolated_x, saved_y = captive_isolated_y;
                                    uint32_t saved_seed = captive_isolated_seed;
                                    CreatureList saved_actors = creatures, reentered_actors = *actors;
                                    PuzzleList saved_puzzles = puzzles, reentered_puzzles = *level_puzzles;
                                    ok = game_state_relocate_party(probe, probe->captive_return_target, 0);
                                    probe->party_dir = DIR_NORTH;
                                    if (ok) {
                                        /* The return dispatcher also permits
                                         * reentry with a live special counter. */
                                        GameState *special = malloc(sizeof(*special));
                                        ok = special != NULL;
                                        if (special) {
                                            static const uint16_t counters[] = {1u, 40u};
                                            for (unsigned i = 0u; ok && i < 2u; ++i) {
                                                *special = *probe;
                                                special->captive_runtime.navigation_dirty = 0xffu;
                                                special->captive_runtime.special_counter = counters[i];
                                                special->captive_marked_count = 9u;
                                                CaptiveNavigationPointSets expected_points = saved_points;
                                                uint16_t expected_count = 9u, expected_seed = (uint16_t)special->mission_seed;
                                                captive_navigation_apply_return(&expected_points,
                                                    special->captive_route_index, 0u, counters[i],
                                                    &expected_count, &expected_seed);
                                                CreatureList special_actors = reentered_actors;
                                                PuzzleList special_puzzles = reentered_puzzles;
                                                uint64_t generation = captive_input_reset_generation;
                                                ok = captive_native_reenter(special, &special_actors,
                                                    &special_puzzles, NULL) &&
                                                    captive_input_reset_generation == generation + 1u &&
                                                    special->captive_gm_cx == 2u &&
                                                    special->captive_marked_count == expected_count &&
                                                    special->captive_runtime.special_counter == counters[i] + 1u &&
                                                    special->captive_runtime.navigation_dirty ==
                                                        (i ? 0u : 0xffu) &&
                                                    special->mission_seed == probe->mission_seed &&
                                                    captive_route_check_save_roundtrip(special,
                                                        &special_actors, &special_puzzles, 1u);
                                                captive_holamap.navigation_points = saved_points;
                                            }
                                            if (ok) {
                                                *special = *probe;
                                                special->captive_runtime.return_clock =
                                                    (CaptiveNavigationReturnClock){0u, 0u};
                                                special->captive_runtime.navigation_dirty = 0xffu;
                                                special->captive_runtime.special_counter = 1u;
                                                ok = captive_request_edge_recovery(special) &&
                                                    captive_edge_recovery;
                                                CreatureList auto_actors = reentered_actors;
                                                PuzzleList auto_puzzles = reentered_puzzles;
                                                bool entered = false;
                                                for (unsigned tick = 0u; tick < 39u && ok; ++tick) {
                                                    ok = captive_native_dispatch_special(special,
                                                        &auto_actors, &auto_puzzles, NULL, &entered) &&
                                                        !entered && special->captive_runtime.special_counter == tick + 2u &&
                                                        special->captive_runtime.navigation_dirty == 0xffu;
                                                }
                                                if (ok)
                                                    ok = captive_native_dispatch_special(special,
                                                        &auto_actors, &auto_puzzles, NULL, &entered) &&
                                                        entered && special->captive_gm_cx == 2u &&
                                                        special->captive_runtime.special_counter == 41u &&
                                                        special->captive_runtime.navigation_dirty == 0u &&
                                                        !captive_edge_recovery;
                                                captive_holamap.navigation_points = saved_points;
                                            }
                                            if (ok) {
                                                /* A wrapped counter produces WAIT without a
                                                 * seed advance. Commit its dispatcher state. */
                                                Holamap saved_map = captive_holamap;
                                                *special = *probe;
                                                special->captive_gm_cx = 1u;
                                                special->captive_runtime.navigation_dirty = 0xffu;
                                                special->captive_runtime.special_counter = UINT16_MAX;
                                                special->captive_runtime.return_clock.phase = 2u;
                                                special->captive_marked_count = 9u;
                                                CaptiveNavigationPointSets expected_points = saved_map.navigation_points;
                                                CaptiveNavigationReturnState expected = {
                                                    .dirty = 0xffu, .phase = 3u, .return_phase = 2u,
                                                    .selector = 1u, .special_counter = UINT16_MAX,
                                                    .point_index = special->captive_route_index,
                                                    .marked_count = 9u, .seed = (uint16_t)special->mission_seed
                                                };
                                                bool entered = false;
                                                ok = captive_navigation_return_dispatch(&expected_points, &expected) ==
                                                    CAPTIVE_RETURN_WAIT &&
                                                    captive_native_dispatch_special(special, &reentered_actors,
                                                        &reentered_puzzles, NULL, &entered) && !entered &&
                                                    special->mission_seed == expected.seed &&
                                                    special->captive_marked_count == expected.marked_count &&
                                                    special->captive_runtime.special_counter == expected.special_counter &&
                                                    special->captive_runtime.navigation_dirty == expected.dirty &&
                                                    special->captive_runtime.return_result == expected.result &&
                                                    memcmp(&captive_holamap.navigation_points, &expected_points,
                                                        sizeof(expected_points)) == 0;
                                                /* The next tick must consume the dirty word even
                                                 * though the counter wrapped to zero. */
                                                if (ok) {
                                                    CaptiveNavigationReturnBoundary next =
                                                        captive_navigation_return_dispatch(&expected_points, &expected);
                                                    ok = next == CAPTIVE_RETURN_WAIT &&
                                                        captive_native_dispatch_special(special, &reentered_actors,
                                                            &reentered_puzzles, NULL, &entered) && !entered &&
                                                        special->captive_runtime.navigation_dirty == expected.dirty &&
                                                        special->captive_runtime.special_counter == expected.special_counter &&
                                                        special->captive_marked_count == expected.marked_count &&
                                                        special->captive_runtime.return_result == expected.result &&
                                                        memcmp(&captive_holamap.navigation_points, &expected_points,
                                                            sizeof(expected_points)) == 0;
                                                }
                                                captive_holamap = saved_map;
                                            }
                                            if (ok) {
                                                /* Unknown selectors must stop without changing
                                                 * the pending state or reporting a reentry. */
                                                *special = *probe;
                                                special->captive_gm_cx = UINT16_MAX;
                                                special->captive_runtime.navigation_dirty = 0xffu;
                                                special->captive_runtime.special_counter = 1u;
                                                CreatureList unknown_actors = reentered_actors;
                                                PuzzleList unknown_puzzles = reentered_puzzles;
                                                bool entered = true;
                                                ok = !captive_native_dispatch_special(special,
                                                    &unknown_actors, &unknown_puzzles, NULL, &entered) &&
                                                    !entered && special->captive_runtime.navigation_dirty == 0xffu &&
                                                    special->captive_runtime.special_counter == 1u;
                                            }
                                            if (ok) {
                                                /* A nonzero selector advances the seed at the
                                                 * counter boundary while retaining the point table. */
                                                uint32_t old_seed = captive_holamap.seed;
                                                *special = *probe;
                                                CreatureList seed_actors = reentered_actors;
                                                PuzzleList seed_puzzles = reentered_puzzles;
                                                special->captive_runtime.navigation_dirty = 0xffu;
                                                ok = captive_native_reenter(special, &seed_actors,
                                                    &seed_puzzles, NULL);
                                                if (ok) {
                                                    special->captive_runtime.navigation_dirty = 0xffu;
                                                    special->captive_runtime.special_counter = 40u;
                                                    special->captive_marked_count = 9u;
                                                    bool entered = false;
                                                    uint16_t expected_seed = (uint16_t)(special->mission_seed + 1u);
                                                    ok = captive_native_dispatch_special(special,
                                                        &seed_actors, &seed_puzzles, NULL, &entered) &&
                                                        !entered && special->mission_seed == expected_seed &&
                                                        special->captive_marked_count == 0u &&
                                                        captive_holamap.seed == expected_seed &&
                                                        special->captive_runtime.return_clock.phase == 0u &&
                                                        special->captive_navigation_snapshot.valid &&
                                                        captive_route_check_save_roundtrip(special,
                                                            &seed_actors, &seed_puzzles, 1u);
                                                    if (ok) {
                                                        uint16_t route = special->captive_route_index;
                                                        captive_restore_route_index(special);
                                                        ok = special->captive_route_index == route;
                                                        special->captive_route_index = route == 1u ? 2u : 1u;
                                                        captive_restore_route_index(special);
                                                        ok = ok && special->captive_route_index == 0u;
                                                    }
                                                    if (ok) {
                                                        /* Exercise the active dungeon reset through
                                                         * the dispatcher and a real save/load. */
                                                        special->captive_route_index = probe->captive_route_index;
                                                        special->captive_runtime.placement_gate = true;
                                                        special->captive_runtime.navigation_dirty = 0xffu;
                                                        special->captive_runtime.special_counter = 40u;
                                                        special->captive_runtime.route_aux = 7u;
                                                        uint16_t next_seed = (uint16_t)(special->mission_seed + 1u);
                                                        ok = captive_native_dispatch_special(special,
                                                            &seed_actors, &seed_puzzles, NULL, &entered) &&
                                                            !entered && special->mission_seed == next_seed &&
                                                            !special->captive_runtime.navigation_dirty &&
                                                            !special->captive_runtime.special_counter &&
                                                            special->captive_runtime.route_aux == UINT16_MAX &&
                                                            special->captive_runtime.placement_gate &&
                                                            captive_route_check_save_roundtrip(special,
                                                                &seed_actors, &seed_puzzles, 1u);
                                                    }
                                                }
                                                captive_holamap.seed = old_seed;
                                                captive_holamap.navigation_points = saved_points;
                                            }
                                            if (ok) {
                                                *special = *probe;
                                                CreatureList edge_actors = reentered_actors;
                                                PuzzleList edge_puzzles = reentered_puzzles;
                                                ok = captive_request_edge_recovery(special);
                                                if (ok) {
                                                    special->captive_runtime.return_clock.phase = 1u;
                                                    ok = !captive_native_finish_pending_edge(special,
                                                        &edge_actors, &edge_puzzles, NULL);
                                                    special->captive_runtime.return_clock.phase = 2u;
                                                }
                                                if (ok)
                                                    ok = captive_native_finish_pending_edge(special,
                                                        &edge_actors, &edge_puzzles, NULL) &&
                                                        special->captive_gm_cx == 2u &&
                                                        special->captive_runtime.return_clock.phase == 4u;
                                                captive_holamap.navigation_points = saved_points;
                                            }
                                            free(special);
                                        }
                                    }
                                    if (ok) {
                                        creatures = reentered_actors;
                                        puzzles = reentered_puzzles;
                                        SDL_Event enter = {0};
                                        enter.type = SDL_EVENT_KEY_DOWN;
                                        enter.key.key = SDLK_RETURN;
                                        game_handle_input(probe, &enter, NULL);
                                        reentered_actors = creatures;
                                        reentered_puzzles = puzzles;
                                        creatures = saved_actors;
                                        puzzles = saved_puzzles;
                                    }
                                    ok = ok &&
                                        probe->captive_gm_cx == 2u &&
                                        probe->party_dir == DIR_SOUTH &&
                                        probe->captive_runtime.return_clock.phase == 4u &&
                                        probe->party_x == probe->captive_setup_x &&
                                        probe->party_y == probe->captive_setup_y &&
                                        captive_route_check_save_roundtrip(probe,
                                            &reentered_actors, &reentered_puzzles, 1u);
                                    if (ok) {
                                        uint16_t frame = 0u;
                                        probe->captive_runtime.return_clock.countdown = 195u;
                                        ok = captive_native_carving_tick(probe, local, &frame) &&
                                            frame == 1u &&
                                            probe->captive_runtime.return_clock.countdown == 196u;
                                        if (ok) {
                                            /* Exercise the saved preview state after a camera frame. */
                                            probe->captive_runtime.camera_preview = true;
                                            probe->captive_runtime.camera_preview_direction = (uint8_t)probe->party_dir;
                                            ok = captive_route_check_save_roundtrip(probe,
                                                &reentered_actors, &reentered_puzzles, 1u);
                                        }
                                    }
                                    if (ok && getenv("OPEN_CAPTIVE_VERIFY_REENTRY_TICKS")) {
                                        GameState *continuation = malloc(sizeof(*continuation));
                                        size_t scratch = 0x0e3fu * 16u + 0xa16cu;
                                        ok = continuation && captive_runtime_module &&
                                            scratch < captive_runtime_module_size;
                                        if (ok) {
                                            *continuation = *probe;
                                            continuation->captive_runtime.return_clock.countdown = 0u;
                                            continuation->captive_runtime.camera_preview = false;
                                            CreatureList moving = reentered_actors;
                                            unsigned frames = 0u;
                                            uint16_t last_frame = 0u;
                                            for (unsigned tick = 0u; tick < 452u && ok; ++tick) {
                                                CaptiveDungeonRuntimeStep event;
                                                uint16_t frame;
                                                bool failed;
                                                CaptiveDungeonBridgeResult result = captive_native_transition_tick(
                                                    continuation, local, &moving, &event,
                                                    captive_runtime_module[scratch], &frame, &failed);
                                                if (result != CAPTIVE_BRIDGE_DONE) {
                                                    fprintf(stderr, "Native reentry stopped at tick %u, result %d\n",
                                                            tick, result);
                                                    ok = false;
                                                }
                                                if (ok && frame) {
                                                    uint16_t player = (uint16_t)((continuation->party_y << 8u) |
                                                                                continuation->party_x), camera;
                                                    continuation->captive_runtime.camera_preview =
                                                        captive_navigation_camera_step(player,
                                                            continuation->captive_runtime.return_position, &camera);
                                                    continuation->captive_runtime.camera_preview_direction =
                                                        (uint8_t)continuation->party_dir;
                                                    ++frames;
                                                    last_frame = frame;
                                                }
                                                if (ok && tick == 223u)
                                                    ok = captive_route_check_save_roundtrip(continuation,
                                                        &moving, &reentered_puzzles, 1u);
                                            }
                                            ok = ok && frames == 33u && last_frame == 17u;
                                            if (ok) puts("Native reentry simulation verified for 452 ticks");
                                        }
                                        free(continuation);
                                    }
                                    captive_holamap.navigation_points = saved_points;
                                    captive_isolated_landing = saved_landing;
                                    captive_isolated_orbit_available = saved_orbit;
                                    captive_edge_recovery = saved_edge;
                                    captive_isolated_x = saved_x; captive_isolated_y = saved_y;
                                    captive_isolated_seed = saved_seed;
                                    if (ok) puts("Native carving reentry and save verified");
                                }
                            }
                        }
                        free(local);
                    }
                }
                if (!ok) {
                    fprintf(stderr, "Native carving probe failed at %d,%d\n", x, y);
                    free(probe);
                    return false;
                }
            }
        }
    }
    free(probe);
    if (ok) puts("Native carving entry, first step and save clock verified");
    else fprintf(stderr, "Native carving entry could not be verified on this map\n");
    return ok;
}

/* Walk the generated second map to the return edge. */
static bool captive_check_native_step(GameState *walk, int dx, int dy,
    CaptiveDungeonBridge *bridge, CreatureList *actors) {
    if (!bridge) return game_state_move_party(walk, dx, dy);
    size_t scratch = 0x0e3fu * 16u + 0xa16cu;
    if (!captive_runtime_module || scratch >= captive_runtime_module_size) return false;
    do {
        CaptiveDungeonRuntimeStep event;
        uint16_t frame;
        bool transition_failed;
        CaptiveDungeonBridgeResult result = captive_native_transition_tick(walk, bridge,
            actors, &event, captive_runtime_module[scratch], &frame, &transition_failed);
        if (result != CAPTIVE_BRIDGE_DONE) {
            fprintf(stderr, "Native live walk stopped at (%d,%d), tick %u, result=%d "
                    "transition_failed=%u\n", walk->party_x, walk->party_y,
                    (unsigned)walk->tick, result, (unsigned)transition_failed);
            if (result == CAPTIVE_BRIDGE_EVENT)
                fprintf(stderr, "Native live event: placement=%u offset=%zu reason=%s "
                        "group=%u boundary=%u\n", (unsigned)event.placement_deferred,
                        event.deferred_placement_offset,
                        captive_cappo_placement_reason_name(event.deferred_placement_reason),
                        (unsigned)event.group.record_offset, (unsigned)event.dispatch.boundary);
            if (result == CAPTIVE_BRIDGE_EVENT && event.placement_deferred &&
                event.placement_snapshot.valid) {
                const uint8_t *slot = event.placement_snapshot.record;
                fprintf(stderr, "Native live placement snapshot: position=(%u,%u) source=%u "
                        "state=%u flags=%u timer=%u raw=%u party=(%d,%d) record_high=%u target=%u\n", slot[0], slot[1],
                        (unsigned)slot[2], (unsigned)slot[3], (unsigned)slot[5],
                        (unsigned)slot[6], (unsigned)event.placement_snapshot.map_cell,
                        walk->party_x, walk->party_y, (unsigned)slot[3],
                        (unsigned)event.placement_snapshot.target_cell);
                captive_trace_placement_selection(walk, &event.placement_snapshot,
                                                  event.deferred_placement_reason);
            }
            return false;
        }
        game_state_tick_move_cooldown(walk);
    } while (walk->move_cooldown);
    Direction facing = dx == 1 ? DIR_EAST : dx == -1 ? DIR_WEST :
                       dy == 1 ? DIR_SOUTH : DIR_NORTH;
    int x, y;
    game_state_captive_step_endpoint(walk, walk->party_x + dx, walk->party_y + dy, &x, &y);
    CreatureList saved = creatures;
    creatures = *actors;
    SDL_Event input = {0};
    input.type = SDL_EVENT_KEY_DOWN;
    input.key.key = SDLK_D;
    for (unsigned i = 0u; walk->party_dir != facing && i < 4u; ++i)
        game_handle_input(walk, &input, NULL);
    input.key.key = SDLK_W;
    game_handle_input(walk, &input, NULL);
    creatures = saved;
    return walk->party_x == x && walk->party_y == y;
}

/* Replan a diagnostic walk when a moving actor occupies the next cell. */
static bool captive_check_replan(const GameState *walk, const CreatureList *actors,
    int goal, int path[MAP_WIDTH * MAP_HEIGHT], unsigned *length, bool allow_openings) {
    GameState *probe = malloc(sizeof(*probe));
    if (!probe) return false;
    *probe = *walk;
    int parent[MAP_WIDTH * MAP_HEIGHT], queue[MAP_WIDTH * MAP_HEIGHT];
    int via[MAP_WIDTH * MAP_HEIGHT];
    for (unsigned i = 0u; i < MAP_WIDTH * MAP_HEIGHT; ++i) parent[i] = -1;
    static const int dx[] = {0, 1, 0, -1}, dy[] = {-1, 0, 1, 0};
    int start = walk->party_y * MAP_WIDTH + walk->party_x;
    unsigned head = 0u, tail = 0u;
    queue[tail++] = start;
    parent[start] = start;
    while (head < tail && parent[goal] < 0) {
        int pos = queue[head++];
        probe->party_x = pos % MAP_WIDTH;
        probe->party_y = pos / MAP_WIDTH;
        for (unsigned d = 0u; d < 4u; ++d) {
            int x = probe->party_x + dx[d], y = probe->party_y + dy[d];
            if (x < 0 || x >= MAP_WIDTH || y < 0 || y >= MAP_HEIGHT) continue;
            if (combat_cell_occupied(actors, 0, x, y)) continue;
            if (!game_state_can_move_party(probe, dx[d], dy[d]) &&
                !(allow_openings &&
                  (game_state_can_enter_after_opening_door(probe, dx[d], dy[d]) ||
                   captive_native_can_pass_iris(probe, dx[d], dy[d])))) continue;
            int ex, ey;
            game_state_captive_step_endpoint(probe, x, y, &ex, &ey);
            int next = ey * MAP_WIDTH + ex;
            if (parent[next] >= 0 || combat_cell_occupied(actors, 0, ex, ey)) continue;
            parent[next] = pos;
            via[next] = y * MAP_WIDTH + x;
            queue[tail++] = next;
        }
    }
    bool found = parent[goal] >= 0;
    *length = 0u;
    if (found)
        for (int pos = goal; pos != start; pos = parent[pos]) path[(*length)++] = via[pos];
    free(probe);
    return found;
}

/* Exercise a sustained walk in the generated interior with the live tick
 * bridge. Select a reachable waypoint without changing the map or party. */
static bool captive_check_interior_walk(const GameState *gs, const CreatureList *actors) {
    if (!gs || !actors) return false;
    int path[MAP_WIDTH * MAP_HEIGHT];
    unsigned length, best_length = 0u, max_reachable = 0u;
    int goal = -1;
    for (int candidate = 0; candidate < MAP_WIDTH * MAP_HEIGHT; ++candidate) {
        bool reachable = captive_check_replan(gs, actors, candidate, path, &length, false);
        for (unsigned j = 0u; reachable && j < length; ++j)
            if (path[j] == gs->captive_setup_y * MAP_WIDTH + gs->captive_setup_x)
                reachable = false;
        if (reachable && length > max_reachable) max_reachable = length;
        /* Small generated components can have fewer than eight steps.
         * Exercise their longest available path and report its length. */
        if (reachable &&
            length >= 1u && length <= 64u && length > best_length) {
            goal = candidate;
            best_length = length;
        }
        if (best_length == 64u) break;
    }
    if (goal < 0) {
        fprintf(stderr, "Native interior walk has no suitable waypoint from (%d,%d), "
                "max distance=%u power=%u\n", gs->party_x, gs->party_y, max_reachable,
                game_state_captive_party_has_power(gs) ? 1u : 0u);
        return false;
    }
    GameState *walk = malloc(sizeof(*walk));
    CreatureList *moving = malloc(sizeof(*moving));
    CaptiveDungeonBridge *bridge = calloc(1u, sizeof(*bridge));
    if (!walk || !moving || !bridge) {
        free(walk); free(moving); free(bridge);
        return false;
    }
    *walk = *gs;
    *moving = *actors;
    unsigned steps = 0u, attempts = 0u, wait_ticks = 0u;
    bool ok = captive_check_replan(walk, moving, goal, path, &length, false);
    while (walk->party_y * MAP_WIDTH + walk->party_x != goal && attempts++ < 128u) {
        if (!ok) break;
        int next = length ? path[length - 1u] : -1;
        int nx = next % MAP_WIDTH, ny = next / MAP_WIDTH;
        if (next < 0 || !game_state_can_move_party(walk, nx - walk->party_x, ny - walk->party_y) ||
            combat_cell_occupied(moving, 0, nx, ny)) {
            bool available = captive_check_replan(walk, moving, goal, path, &length, false) && length;
            /* A moving occupant can temporarily seal the only approach. */
            while (!available && wait_ticks < 256u) {
                if (!captive_replay_setup_wait(walk, bridge, moving, 1u)) break;
                ++wait_ticks;
                available = captive_check_replan(walk, moving, goal, path, &length, false) && length;
            }
            if (!available) {
                ok = false;
                break;
            }
        }
        if (!length) {
            ok = false;
            break;
        }
        for (unsigned j = 0u; j < length; ++j)
            if (path[j] == walk->captive_setup_y * MAP_WIDTH + walk->captive_setup_x)
                ok = false;
        if (!ok) break;
        next = path[length - 1u];
        int old_x = walk->party_x, old_y = walk->party_y;
        uint32_t old_tick = walk->tick;
        if (!captive_check_native_step(walk, next % MAP_WIDTH - old_x,
                next / MAP_WIDTH - old_y, bridge, moving)) {
            if (attempts <= 4u || attempts == 128u)
                fprintf(stderr, "Native interior step blocked: from=(%d,%d) via=(%d,%d) "
                        "mode=%d cooldown=%u power=%u tick=%u\n", old_x, old_y,
                        next % MAP_WIDTH, next / MAP_WIDTH, (int)walk->mode,
                        (unsigned)walk->move_cooldown,
                        game_state_captive_party_has_power(walk) ? 1u : 0u,
                        (unsigned)walk->tick);
            if (walk->party_x != old_x || walk->party_y != old_y || walk->tick == old_tick) {
                fprintf(stderr, "Native interior step interrupted: from=(%d,%d) actual=(%d,%d) "
                        "via=(%d,%d) tick=%u/%u phase=%u\n", old_x, old_y,
                        walk->party_x, walk->party_y, next % MAP_WIDTH, next / MAP_WIDTH,
                        (unsigned)old_tick, (unsigned)walk->tick, (unsigned)walk->captive_gm_cx);
                ok = false;
                break;
            }
            length = 0u; /* The live actor moved during the cooldown. */
            continue;
        }
        --length;
        ++steps;
    }
    ok = ok && walk->party_y * MAP_WIDTH + walk->party_x == goal;
    if (ok) printf("Native point %u interior walk verified (%u steps, %u attempts)\n",
                   gs->captive_route_index, steps, attempts);
    else fprintf(stderr, "Native interior walk stopped at (%d,%d), goal=(%d,%d), "
                 "steps=%u attempts=%u\n", walk->party_x, walk->party_y,
                 goal % MAP_WIDTH, goal / MAP_WIDTH, steps, attempts);
    if (wait_ticks) printf("Native interior walk waited %u ticks\n", wait_ticks);
    free(walk); free(moving); free(bridge);
    return ok;
}

static bool captive_check_phase_three_edge(const GameState *gs,
    const CreatureList *actors, const PuzzleList *puzzles) {
    if (!gs || !actors || !puzzles || gs->captive_gm_cx != 0u ||
        gs->captive_return_target >= MAP_WIDTH) {
        if (gs) fprintf(stderr, "Phase-three state invalid: cx=%u target=%u\n",
                        gs->captive_gm_cx, gs->captive_return_target);
        return false;
    }
    if (gs->mission_seed == 0u && gs->captive_route_index == 1u && !captive_check_native_carving(gs, actors, puzzles)) {
        fprintf(stderr, "Phase-three carving check failed\n");
        return false;
    }
    const MapCell *entry = &gs->levels[0].cells[gs->party_y][gs->party_x];
    if (!(entry->flags & 0x80u) ||
        gs->captive_runtime.party_marker_underlay != ((entry->captive_code & 0x80u) != 0u)) {
        fprintf(stderr, "Phase-three entry marker mismatch at (%d,%d), flags=%u underlay=%u\n",
                gs->party_x, gs->party_y, entry->flags, gs->captive_runtime.party_marker_underlay);
        return false;
    }
    GameState *walk = malloc(sizeof(*walk));
    if (!walk) return false;
    bool live = getenv("OPEN_CAPTIVE_VERIFY_LIVE_WALK") != NULL;
    uint32_t initial_tick = gs->tick;
    CaptiveDungeonBridge *bridge = live ? calloc(1u, sizeof(*bridge)) : NULL;
    CreatureList *moving = live ? malloc(sizeof(*moving)) : NULL;
    if (live && (!bridge || !moving)) {
        free(bridge); free(moving); free(walk);
        return false;
    }
    if (live) {
        *moving = *actors;
        actors = moving;
    }
    GameState *waited = NULL;
    *walk = *gs;
    if (live && gs->party_y == 0 && gs->party_x == gs->captive_return_target &&
        !game_state_captive_return_ready(gs) &&
        !captive_native_landing_has_exit(walk, actors)) {
        waited = malloc(sizeof(*waited));
        if (!waited) { free(bridge); free(moving); free(walk); return false; }
        *waited = *gs;
        size_t scratch = 0x0e3fu * 16u + 0xa16cu;
        unsigned ticks = 0u;
        CaptiveDungeonBridgeResult result = CAPTIVE_BRIDGE_DONE;
        while (ticks < 256u && !captive_native_landing_has_exit(waited, actors)) {
            if (!captive_runtime_module || scratch >= captive_runtime_module_size) {
                result = CAPTIVE_BRIDGE_INVALID;
                break;
            }
            CaptiveDungeonRuntimeStep event;
            uint16_t frame;
            bool transition_failed;
            result = captive_native_transition_tick(waited, bridge, moving, &event,
                captive_runtime_module[scratch], &frame, &transition_failed);
            if (result != CAPTIVE_BRIDGE_DONE) break;
            ++ticks;
            game_state_tick_move_cooldown(waited);
        }
        printf("Native point %u boundary wait: %u ticks, passage=%s, result=%d\n",
               gs->captive_route_index, ticks,
               captive_native_landing_has_exit(waited, actors) ? "available" : "blocked", result);
        gs = waited;
    }
    *walk = *gs;
    int parent[MAP_WIDTH * MAP_HEIGHT], queue[MAP_WIDTH * MAP_HEIGHT];
    int via[MAP_WIDTH * MAP_HEIGHT];
    int path[MAP_WIDTH * MAP_HEIGHT];
    for (unsigned i = 0; i < MAP_WIDTH * MAP_HEIGHT; ++i) parent[i] = -1;
    static const int dx[] = {0, 1, 0, -1}, dy[] = {-1, 0, 1, 0};
    int start = gs->party_y * MAP_WIDTH + gs->party_x;
    int goal = gs->captive_return_target;
    unsigned head = 0u, tail = 0u, length = 0u;
    queue[tail++] = start;
    parent[start] = start;
    while (head < tail && parent[goal] < 0) {
        int pos = queue[head++];
        walk->party_x = pos % MAP_WIDTH;
        walk->party_y = pos / MAP_WIDTH;
        for (unsigned d = 0; d < 4u; ++d) {
            int x = walk->party_x + dx[d], y = walk->party_y + dy[d];
            if (x < 0 || x >= MAP_WIDTH || y < 0 || y >= MAP_HEIGHT) continue;
            if (combat_cell_occupied(actors, 0, x, y) ||
                !game_state_can_move_party(walk, dx[d], dy[d])) continue;
            int ex, ey;
            game_state_captive_step_endpoint(walk, x, y, &ex, &ey);
            int next = ey * MAP_WIDTH + ex;
            if (parent[next] >= 0 || combat_cell_occupied(actors, 0, ex, ey)) continue;
            parent[next] = pos;
            via[next] = y * MAP_WIDTH + x;
            queue[tail++] = next;
        }
    }
    bool ok = parent[goal] >= 0;
    if (!ok) fprintf(stderr, "Phase-three return edge (%d,0) unreachable in %u cells\n",
                     goal, tail);
    for (int pos = goal; ok && pos != start; pos = parent[pos]) {
        if (pos < 0 || length >= MAP_WIDTH * MAP_HEIGHT) { ok = false; break; }
        path[length++] = via[pos];
    }
    *walk = *gs;
    unsigned steps = length;
    bool direct_edge = false;
    if (ok && start == goal) {
        /* The generated phase can start on the edge. Leave and return
         * through a real step so the check also covers re-entry. */
        bool returned = false;
        CaptiveDungeonBridge *saved_bridge = live ? malloc(sizeof(*saved_bridge)) : NULL;
        CreatureList *saved_actors = live ? malloc(sizeof(*saved_actors)) : NULL;
        if (live && (!saved_bridge || !saved_actors)) {
            free(saved_bridge); free(saved_actors); free(bridge); free(moving);
            free(walk); free(waited);
            return false;
        }
        if (live) { *saved_bridge = *bridge; *saved_actors = *moving; }
        for (unsigned d = 0; d < 4u && !returned; ++d) {
            int x = walk->party_x + dx[d], y = walk->party_y + dy[d];
            if (x < 0 || x >= MAP_WIDTH || y < 0 || y >= MAP_HEIGHT ||
                combat_cell_occupied(actors, 0, x, y)) continue;
            *walk = *gs;
            if (live) {
                bool reversible = game_state_move_party(walk, dx[d], dy[d]) &&
                    game_state_move_party(walk, -dx[d], -dy[d]);
                *walk = *gs;
                if (!reversible) continue;
            }
            returned = captive_check_native_step(walk, dx[d], dy[d], bridge,
                            live ? moving : NULL) &&
                captive_check_native_step(walk, -dx[d], -dy[d], bridge,
                            live ? moving : NULL);
            /* A failed live attempt may have advanced the simulation.
             * Retry the next direction from the same checkpoint. */
            if (live && !returned) { *bridge = *saved_bridge; *moving = *saved_actors; }
        }
        free(saved_bridge); free(saved_actors);
        ok = returned;
        if (ok) steps = 2u;
        else {
            *walk = *gs;
            /* The generated entry may already be on the return edge.
             * Exercise the actual edge interaction below even if no
             * reversible walking step exists from that cell. */
            direct_edge = live && walk->party_x == goal && walk->party_y == 0 &&
                game_state_captive_return_ready(walk);
            ok = direct_edge;
            if (!direct_edge)
                fprintf(stderr, "Phase-three edge round trip failed (phase=%u, dirty=%u)\n",
                        (unsigned)walk->captive_runtime.return_clock.phase,
                        (unsigned)walk->captive_runtime.navigation_dirty);
        }
    }
    while (ok && length) {
        int pos = path[--length];
        ok = captive_check_native_step(walk, pos % MAP_WIDTH - walk->party_x,
            pos / MAP_WIDTH - walk->party_y, bridge, moving);
    }
    if (ok) {
        uint8_t dirty = 0u;
        walk->party_dir = DIR_NORTH;
        captive_landing_check_return_edge((uint16_t)walk->party_x,
            (uint16_t)walk->party_y, captive_raw_direction(walk->party_dir),
            walk->captive_return_target, 3u, &dirty);
        ok = walk->party_x == goal && walk->party_y == 0 && dirty &&
            game_state_captive_return_ready(walk) &&
            captive_route_check_save_roundtrip(walk, actors, puzzles, 1u);
        if (!ok) fprintf(stderr, "Return edge state: x=%d y=%d dirty=%u ready=%d\n",
                         walk->party_x, walk->party_y, dirty, game_state_captive_return_ready(walk));
        if (ok) {
            /* Restoring an edge checkpoint must preserve whether the
             * interaction occurred. Isolate the presentation globals. */
            Holamap saved_map = captive_holamap;
            CaptiveNavigationFlight saved_flight = captive_native_flight;
            bool saved_active = captive_native_flight_active;
            bool saved_arrived = captive_orbit_arrived;
            bool saved_path = captive_flight_path_set;
            bool saved_requested = captive_landing_requested;
            uint64_t saved_time = captive_native_flight_update_ms;
            uint64_t saved_failure = captive_landing_failure_until_ms;
            GameMoveCooldownClock saved_move = captive_native_move_clock;
            GameNativeTickClock saved_tick = captive_native_tick_clock;
            bool saved_landing = captive_isolated_landing;
            bool saved_orbit = captive_isolated_orbit_available;
            bool saved_edge = captive_edge_recovery;
            int saved_x = captive_isolated_x, saved_y = captive_isolated_y;
            uint32_t saved_seed = captive_isolated_seed;
            int saved_probe_droid = captive_probe_droid, saved_probe_slot = captive_probe_slot;
            uint8_t saved_dirty = walk->captive_runtime.navigation_dirty;
            walk->captive_runtime.navigation_dirty = 0u;
            captive_restore_landing_recovery(walk, actors);
            ok = !captive_edge_recovery && !walk->captive_runtime.navigation_dirty;
            if (ok) ok = game_state_captive_mark_return_edge(walk);
            if (ok) {
                captive_restore_landing_recovery(walk, actors);
                ok = captive_edge_recovery && walk->captive_runtime.navigation_dirty == 0xFFu;
            }
            if (ok) {
                /* Pending edge interactions must survive a real save/load at
                 * each waiting or dispatchable animation phase. */
                CaptiveNavigationReturnClock clock = walk->captive_runtime.return_clock;
                for (uint16_t phase = 0u; ok && phase <= 4u; ++phase) {
                    walk->captive_runtime.return_clock.phase = phase;
                    captive_restore_landing_recovery(walk, actors);
                    ok = captive_can_recover_landing(walk) && captive_edge_recovery &&
                        captive_route_check_save_roundtrip(walk, actors, puzzles, 1u);
                }
                walk->captive_runtime.return_clock = clock;
            }
            walk->captive_runtime.navigation_dirty = saved_dirty;
            captive_holamap = saved_map;
            captive_native_flight = saved_flight;
            captive_native_flight_active = saved_active;
            captive_orbit_arrived = saved_arrived;
            captive_flight_path_set = saved_path;
            captive_landing_requested = saved_requested;
            captive_native_flight_update_ms = saved_time;
            captive_landing_failure_until_ms = saved_failure;
            captive_native_move_clock = saved_move;
            captive_native_tick_clock = saved_tick;
            captive_isolated_landing = saved_landing;
            captive_isolated_orbit_available = saved_orbit;
            captive_edge_recovery = saved_edge;
            captive_isolated_x = saved_x; captive_isolated_y = saved_y;
            captive_isolated_seed = saved_seed;
            captive_probe_droid = saved_probe_droid; captive_probe_slot = saved_probe_slot;
            if (!ok) fprintf(stderr, "Return edge checkpoint recovery failed\n");
        }
        if (ok) {
            int hit_x = -1, hit_y = -1;
            for (int y = 0; y < CAPTIVE_ORIGINAL_HEIGHT && hit_x < 0; ++y)
                for (int x = 0; x < CAPTIVE_ORIGINAL_WIDTH; ++x)
                    if (viewport_front_cell_at(x, y)) { hit_x = x; hit_y = y; break; }
            uint8_t before = walk->captive_runtime.navigation_dirty;
            ok = hit_x >= 0 && captive_front_interaction_at(walk, hit_x, hit_y) &&
                walk->captive_runtime.navigation_dirty == before;
            walk->party_dir = DIR_SOUTH;
            /* A south-facing door remains independently clickable. */
            if (ok && !viewport_front_door_at(walk, hit_x, hit_y) &&
                captive_front_interaction_at(walk, hit_x, hit_y)) ok = false;
            walk->party_dir = DIR_NORTH;
            if (!ok) fprintf(stderr, "Return edge interaction hit test failed\n");
        }
        if (ok) {
            bool old_landing = captive_isolated_landing;
            bool old_orbit = captive_isolated_orbit_available;
            bool old_edge = captive_edge_recovery;
            int old_x = captive_isolated_x, old_y = captive_isolated_y;
            uint32_t old_seed = captive_isolated_seed;
            SDL_Event interaction = {0};
            interaction.type = SDL_EVENT_KEY_DOWN;
            interaction.key.key = SDLK_RETURN;
            game_handle_input(walk, &interaction, NULL);
            ok = captive_can_recover_landing(walk) && captive_edge_recovery;
            if (ok) {
                /* Check the actual GM reentry from the walked edge, while
                 * retaining the original checkpoint for the orbit check. */
                GameState *reentered = malloc(sizeof(*reentered));
                CreatureList *reentered_actors = malloc(sizeof(*reentered_actors));
                Holamap saved_map = captive_holamap;
                bool saved_landing = captive_isolated_landing;
                bool saved_orbit = captive_isolated_orbit_available;
                bool saved_edge = captive_edge_recovery;
                uint64_t saved_generation = captive_input_reset_generation;
                PuzzleList reentered_puzzles = *puzzles;
                bool simulated_clock = walk->captive_runtime.return_clock.phase < 2u;
                ok = reentered && reentered_actors;
                if (ok) {
                    *reentered = *walk;
                    *reentered_actors = *actors;
                    /* A walk can reach the edge before a carve has advanced
                     * the independent return clock. The live input then offers
                     * pause recovery. Test reentry separately at a dispatchable
                     * clock phase using this same walked checkpoint. */
                    if (simulated_clock)
                        reentered->captive_runtime.return_clock.phase = 3u;
                    ok = captive_native_finish_pending_edge(reentered, reentered_actors,
                        &reentered_puzzles, NULL) &&
                        reentered->mode == STATE_GAME &&
                        reentered->captive_gm_cx == 2u &&
                        reentered->captive_route_index == walk->captive_route_index &&
                        reentered->captive_runtime_active &&
                        !reentered->captive_runtime.navigation_dirty &&
                        captive_route_check_save_roundtrip(reentered, reentered_actors,
                            &reentered_puzzles, reentered->captive_route_index);
                    if (ok) printf("Native point %u walked reentry verified (clock=%s)\n",
                        walk->captive_route_index, simulated_clock ? "simulated" : "live");
                }
                captive_holamap = saved_map;
                captive_isolated_landing = saved_landing;
                captive_isolated_orbit_available = saved_orbit;
                captive_edge_recovery = saved_edge;
                captive_input_reset_generation = saved_generation;
                free(reentered_actors);
                free(reentered);
                if (!ok) fprintf(stderr, "Walked-edge GM reentry failed\n");
            }
            if (ok) {
                Holamap saved_map = captive_holamap;
                CaptiveNavigationFlight saved_flight = captive_native_flight;
                bool saved_active = captive_native_flight_active;
                bool saved_arrived = captive_orbit_arrived;
                uint64_t saved_time = captive_native_flight_update_ms;
                ok = captive_recover_isolated_landing(walk) &&
                    walk->mode == STATE_ORBIT &&
                    captive_native_flight.route_index == walk->captive_route_index;
                if (ok) ok = captive_route_check_orbit_roundtrip(walk);
                captive_holamap = saved_map;
                captive_native_flight = saved_flight;
                captive_native_flight_active = saved_active;
                captive_orbit_arrived = saved_arrived;
                captive_native_flight_update_ms = saved_time;
            }
            captive_isolated_landing = old_landing;
            captive_isolated_orbit_available = old_orbit;
            captive_edge_recovery = old_edge;
            captive_isolated_x = old_x; captive_isolated_y = old_y;
            captive_isolated_seed = old_seed;
        }
    }
    if (!ok) fprintf(stderr, "Phase-three return check failed at (%d,%d), goal=%d, steps=%u, remaining=%u\n",
                     walk->party_x, walk->party_y, goal, steps, length);
    if (ok) printf("Phase-three return edge reached in %u steps and saved\n", steps);
    if (ok && live && direct_edge)
        puts("Phase-three direct edge return verified");
    else if (ok && live)
        printf("Phase-three live return walk verified (%u ticks)\n",
               (unsigned)(walk->tick - initial_tick));
    free(bridge);
    free(moving);
    free(walk);
    free(waited);
    return ok;
}

static bool captive_check_first_base_walk(const GameState *gs,
                                          const CreatureList *actors,
                                          const PuzzleList *puzzles) {
    if (!gs || !actors || !puzzles || !captive_is_first_base_fixture(gs))
        return false;
    if (!captive_check_invalid_route_load(gs)) return false;
    GameState *walk = malloc(sizeof(*walk));
    if (!walk) return false;
    /* A blocked native step must leave the party in place and explain why. */
    CreatureList *saved_actors = malloc(sizeof(*saved_actors));
    if (!saved_actors) { free(walk); return false; }
    *saved_actors = creatures;
    char saved_notice[sizeof(captive_save_notice)];
    memcpy(saved_notice, captive_save_notice, sizeof(saved_notice));
    uint32_t saved_color = captive_save_notice_color;
    uint64_t saved_until = captive_save_notice_until;
    memset(&creatures, 0, sizeof(creatures));
    creatures.num_creatures = 1;
    creatures.creatures[0].active = true;
    creatures.creatures[0].level = 0;
    creatures.creatures[0].x = gs->party_x;
    creatures.creatures[0].y = gs->party_y + 1;
    *walk = *gs;
    walk->move_cooldown = 0u;
    SDL_Event blocked = {0};
    blocked.type = SDL_EVENT_KEY_DOWN;
    blocked.key.key = SDLK_W;
    game_handle_input(walk, &blocked, NULL);
    bool blocked_ok = walk->party_x == gs->party_x && walk->party_y == gs->party_y &&
        strcmp(captive_save_notice, _("Passage occupied.")) == 0;
    creatures = *saved_actors;
    free(saved_actors);
    memcpy(captive_save_notice, saved_notice, sizeof(saved_notice));
    captive_save_notice_color = saved_color;
    captive_save_notice_until = saved_until;
    if (!blocked_ok) {
        fprintf(stderr, "Native occupied passage feedback failed\n");
        free(walk);
        return false;
    }
    /* Local CAPPO point-1 checkpoints after scans 4D,48,48,48,48.
     * The last two attempts remain against the closed iris. */
    *walk = *gs;
    static const SDL_Keycode keys[5] = {
        SDLK_RIGHT, SDLK_UP, SDLK_UP, SDLK_UP, SDLK_UP
    };
    static const int expected_x[5] = {22, 22, 22, 22, 22};
    static const int expected_y[5] = {18, 19, 20, 20, 20};
    bool matches_original = walk->party_x == 23 && walk->party_y == 18 &&
        walk->party_dir == DIR_SOUTH;
    for (unsigned i = 0u; matches_original && i < 5u; ++i) {
        while (walk->move_cooldown > 0u)
            game_state_tick_move_cooldown(walk);
        SDL_Event input = {0};
        input.type = SDL_EVENT_KEY_DOWN;
        input.key.key = keys[i];
        game_handle_input(walk, &input, NULL);
        matches_original = walk->party_x == expected_x[i] &&
            walk->party_y == expected_y[i] && walk->party_dir == DIR_SOUTH;
    }
    if (!matches_original) {
        fprintf(stderr, "First-base movement differs from local CAPPO checkpoints\n");
        free(walk);
        return false;
    }
    *walk = *gs;
    walk->captive_route_index = 43u;
    if (captive_is_first_base_fixture(walk)) {
        free(walk);
        return false;
    }
    *walk = *gs;
    walk->mission = 2;
    if (captive_is_first_base_fixture(walk)) {
        free(walk);
        return false;
    }
    *walk = *gs;
    int parent[MAP_WIDTH * MAP_HEIGHT];
    int queue[MAP_WIDTH * MAP_HEIGHT], path[MAP_WIDTH * MAP_HEIGHT];
    int via[MAP_WIDTH * MAP_HEIGHT];
    for (unsigned i = 0; i < MAP_WIDTH * MAP_HEIGHT; ++i) parent[i] = -1;
    static const int dx[4] = {0, 1, 0, -1}, dy[4] = {-1, 0, 1, 0};
    int start = gs->party_y * MAP_WIDTH + gs->party_x;
    unsigned head = 0u, tail = 0u;
    queue[tail++] = start;
    parent[start] = start;
    int approach = -1, iris_x = 0, iris_y = 0;
    while (head < tail && approach < 0) {
        int pos = queue[head++];
        walk->party_x = pos % MAP_WIDTH;
        walk->party_y = pos / MAP_WIDTH;
        for (unsigned d = 0; d < 4u; ++d) {
            int x = walk->party_x + dx[d], y = walk->party_y + dy[d];
            if (x < 0 || x >= MAP_WIDTH || y < 0 || y >= MAP_HEIGHT) continue;
            const MapCell *cell = &walk->levels[walk->current_level].cells[y][x];
            if (captive_iris_is_locked(cell->type) &&
                !combat_cell_occupied(actors, walk->current_level, x, y)) {
                approach = pos;
                iris_x = x;
                iris_y = y;
                break;
            }
            if (combat_cell_occupied(actors, walk->current_level, x, y) ||
                !game_state_can_move_party(walk, dx[d], dy[d])) continue;
            int ex, ey;
            game_state_captive_step_endpoint(walk, x, y, &ex, &ey);
            int next = ey * MAP_WIDTH + ex;
            if (parent[next] >= 0 ||
                combat_cell_occupied(actors, walk->current_level, ex, ey)) continue;
            parent[next] = pos;
            via[next] = y * MAP_WIDTH + x;
            queue[tail++] = next;
        }
    }
    bool ok = approach >= 0 && captive_check_wall_replay();
    unsigned length = 0u;
    for (int pos = approach; ok && pos != start; pos = parent[pos]) {
        if (pos < 0 || length >= MAP_WIDTH * MAP_HEIGHT) { ok = false; break; }
        path[length++] = via[pos];
    }
    *walk = *gs;
    if (ok) {
        walk->party_x = walk->captive_return_target;
        walk->party_y = 0;
        walk->party_dir = DIR_NORTH;
        ok = !captive_request_edge_recovery(walk);
        *walk = *gs;
    }
    unsigned steps = length;
    while (ok && length) {
        int next = path[--length];
        int x = next % MAP_WIDTH, y = next / MAP_WIDTH;
        int ex, ey;
        game_state_captive_step_endpoint(walk, x, y, &ex, &ey);
        ok = game_state_move_party(walk, x - walk->party_x, y - walk->party_y) &&
            walk->party_x == ex && walk->party_y == ey;
    }
    int iris_dx = iris_x - walk->party_x, iris_dy = iris_y - walk->party_y;
    Direction facing = iris_dx == 1 ? DIR_EAST : iris_dx == -1 ? DIR_WEST :
                       iris_dy == 1 ? DIR_SOUTH : DIR_NORTH;
    SDL_Event turn = {0};
    turn.type = SDL_EVENT_KEY_DOWN;
    turn.key.key = SDLK_D;
    for (unsigned i = 0u; walk->party_dir != facing && i < 4u; ++i)
        game_handle_input(walk, &turn, NULL);
    ok = ok && walk->party_dir == facing;
    MapCell before_probe = walk->levels[0].cells[iris_y][iris_x];
    ok = ok && captive_native_can_pass_iris(walk, iris_dx, iris_dy) &&
        memcmp(&before_probe, &walk->levels[0].cells[iris_y][iris_x],
               sizeof(before_probe)) == 0;
    unsigned index = walk->levels[0].cells[iris_y][iris_x].captive_iris_index;
    uint8_t code[4];
    uint16_t record = index ? (uint16_t)((((index - 1u) & 15u) << 12u) |
                                         ((index - 1u) >> 4u)) : 0u;
    ok = ok && index && captive_iris_sequence_from_record(record, code);
    GameState *replayed = ok ? malloc(sizeof(*replayed)) : NULL;
    if (!replayed) ok = false;
    if (replayed) *replayed = *walk;
    for (unsigned i = 0; ok && i < 4u; ++i) {
        int canvas_x, canvas_y;
        bool accepted = false;
        ok = captive_iris_canvas_point(walk, iris_x, iris_y, code[i], &canvas_x, &canvas_y) &&
            captive_native_iris_click(walk, canvas_x, canvas_y, iris_x, iris_y, code[i],
                                      &accepted) && accepted;
        ReplayInput input = {0};
        if (ok) {
            ok = captive_replay_encode_viewport(canvas_x, canvas_y, &input.action, &input.param);
            if (ok) {
                captive_replay_apply(replayed, NULL, NULL, NULL, &input);
                ok = memcmp(&walk->levels[0].cells[iris_y][iris_x],
                            &replayed->levels[0].cells[iris_y][iris_x], sizeof(MapCell)) == 0;
            }
        }
    }
    if (ok) {
        /* This static walkthrough advances the panel animation without
         * advancing unrelated actors. The live walk uses full ticks. */
        for (unsigned tick = 0u; tick < 2u; ++tick)
            for (unsigned i = 0u; i < 4u; ++i) {
                captive_step_record_50_idle_tick(&walk->captive_step_records.code_50[i]);
                captive_step_record_50_idle_tick(&replayed->captive_step_records.code_50[i]);
            }
    }
    free(replayed);
    int entry_dx = iris_x - walk->party_x, entry_dy = iris_y - walk->party_y;
    if (ok)
        ok = game_state_move_party(walk, entry_dx, entry_dy) &&
            walk->party_x == iris_x && walk->party_y == iris_y;
    if (ok) printf("First-base walk verified: %u steps and iris entry at (%d,%d)\n",
                   steps, iris_x, iris_y);
    if (ok) {
        int beyond_x = iris_x + entry_dx, beyond_y = iris_y + entry_dy;
        ok = beyond_x >= 0 && beyond_x < MAP_WIDTH &&
            beyond_y >= 0 && beyond_y < MAP_HEIGHT &&
            !combat_cell_occupied(actors, walk->current_level, beyond_x, beyond_y) &&
            game_state_move_party(walk, entry_dx, entry_dy);
    }
    if (ok) {
        /* Find the farthest reachable cell beyond the open iris, then
         * actually walk the route rather than only testing adjacency. */
        for (unsigned i = 0; i < MAP_WIDTH * MAP_HEIGHT; ++i) parent[i] = -1;
        start = walk->party_y * MAP_WIDTH + walk->party_x;
        head = tail = 0u;
        queue[tail++] = start;
        parent[start] = start;
        int farthest = start;
        while (head < tail) {
            int pos = queue[head++];
            farthest = pos;
            walk->party_x = pos % MAP_WIDTH;
            walk->party_y = pos / MAP_WIDTH;
            for (unsigned d = 0; d < 4u; ++d) {
                int x = walk->party_x + dx[d], y = walk->party_y + dy[d];
                if (x < 0 || x >= MAP_WIDTH || y < 0 || y >= MAP_HEIGHT ||
                    combat_cell_occupied(actors, walk->current_level, x, y))
                    continue;
                if (!game_state_can_move_party(walk, dx[d], dy[d])) continue;
                int ex, ey;
                game_state_captive_step_endpoint(walk, x, y, &ex, &ey);
                int next = ey * MAP_WIDTH + ex;
                if (parent[next] >= 0 ||
                    combat_cell_occupied(actors, walk->current_level, ex, ey)) continue;
                parent[next] = pos;
                via[next] = y * MAP_WIDTH + x;
                queue[tail++] = next;
            }
        }
        walk->party_x = start % MAP_WIDTH;
        walk->party_y = start / MAP_WIDTH;
        CaptiveDosGmParams gm_params = {walk->captive_gm_ax, walk->captive_gm_bx,
                                       walk->captive_gm_cx, walk->captive_gm_dx};
        int waypoint_x, waypoint_y;
        if (!captive_gm_dungeon_waypoint(&gm_params, &waypoint_x, &waypoint_y)) {
            fprintf(stderr, "First-base waypoint unavailable for GM parameters\n");
            ok = false;
        } else {
            int waypoint = waypoint_y * MAP_WIDTH + waypoint_x;
            if (parent[waypoint] < 0)
                fprintf(stderr, "First-base waypoint (%d,%d) unavailable from iris (%d,%d), cell=%d occupied=%d\n",
                        waypoint_x, waypoint_y, walk->party_x, walk->party_y,
                        walk->levels[0].cells[waypoint_y][waypoint_x].type,
                        combat_cell_occupied(actors, 0, waypoint_x, waypoint_y));
            if (parent[waypoint] < 0) ok = false;
            length = 0u;
            for (int pos = waypoint; ok && pos != start && length < MAP_WIDTH * MAP_HEIGHT;
                 pos = parent[pos]) {
                if (pos < 0) { ok = false; break; }
                path[length++] = via[pos];
            }
            while (ok && length) {
                int next = path[--length];
                ok = game_state_move_party(walk, next % MAP_WIDTH - walk->party_x,
                                           next / MAP_WIDTH - walk->party_y);
                if (!ok) fprintf(stderr, "First-base waypoint walk blocked at (%d,%d) from (%d,%d)\n",
                                 next % MAP_WIDTH, next / MAP_WIDTH, walk->party_x, walk->party_y);
            }
            if (ok) {
                ok = game_state_captive_setup_pending(walk) &&
                    !game_state_captive_return_ready(walk) &&
                    captive_route_check_save_roundtrip(walk, actors, puzzles, 1u);
                if (!ok) fprintf(stderr, "First-base waypoint visit or save not verified\n");
            }
            if (ok) {
                /* Exercise the same staged handoff used by live movement.
                 * Keep the original walk for the return-edge checks below. */
                GameState *next = malloc(sizeof(*next));
                CreatureList next_actors = {0};
                ok = next != NULL;
                if (ok) {
                    *next = *walk;
                    PuzzleList next_puzzles = *puzzles;
                    next_actors = *actors;
                    uint64_t input_generation = captive_input_reset_generation;
                    next->captive_gm_ax ^= 1u;
                    next->move_cooldown = 0u;
                    GameState *invalid = malloc(sizeof(*invalid));
                    ok = invalid != NULL;
                    if (invalid) {
                        *invalid = *next;
                        ok = !captive_native_advance_setup(next, &next_actors,
                            &next_puzzles, NULL) && memcmp(next, invalid, sizeof(*next)) == 0 &&
                            captive_input_reset_generation == input_generation;
                        /* A failed live handoff must leave the old waypoint's
                         * contents untouched until the transition succeeds. */
                        GameState *attempt = malloc(sizeof(*attempt));
                        bool handoff_step_tested = false;
                        if (attempt) {
                            static const int sx[4] = {0, 1, 0, -1}, sy[4] = {-1, 0, 1, 0};
                            static const SDL_Keycode step_keys[4] = {SDLK_W, SDLK_E, SDLK_S, SDLK_Q};
                            for (unsigned d = 0u; d < 4u && !handoff_step_tested; ++d) {
                                *attempt = *invalid;
                                int wx = attempt->party_x, wy = attempt->party_y;
                                if (!game_state_move_party(attempt, sx[d], sy[d]) ||
                                    attempt->party_x != wx + sx[d] || attempt->party_y != wy + sy[d] ||
                                    !game_state_can_move_party(attempt, -sx[d], -sy[d])) continue;
                                attempt->levels[0].cells[wy][wx].item_id = ITEM_ID_PLANET_PROBE;
                                attempt->droids[attempt->selected_droid].items[9] = 0u;
                                attempt->move_cooldown = 0u;
                                unsigned direction = (d + 2u + 4u - (unsigned)attempt->party_dir) % 4u;
                                SDL_Event step = {0};
                                step.type = SDL_EVENT_KEY_DOWN;
                                step.key.key = step_keys[direction];
                                game_handle_input(attempt, &step, NULL);
                                handoff_step_tested = game_state_captive_setup_pending(attempt) &&
                                    attempt->levels[0].cells[wy][wx].item_id == ITEM_ID_PLANET_PROBE;
                            }
                            free(attempt);
                        }
                        ok = ok && handoff_step_tested;
                        /* A failed handoff must leave the party on the
                         * waypoint so Enter can retry it. */
                        static const int dx[4] = {0, 1, 0, -1}, dy[4] = {-1, 0, 1, 0};
                        static const SDL_Keycode keys[4] = {SDLK_W, SDLK_E, SDLK_S, SDLK_Q};
                        bool tested = false;
                        for (unsigned d = 0; d < 4u && !tested; ++d) {
                            if (!game_state_can_move_party(next, dx[d], dy[d])) continue;
                            SDL_Event step = {0};
                            step.type = SDL_EVENT_KEY_DOWN;
                            step.key.key = keys[(d + 4u - (unsigned)next->party_dir) % 4u];
                            game_handle_input(next, &step, NULL);
                            tested = true;
                        }
                        ok = ok && tested && next->party_x == invalid->party_x &&
                            next->party_y == invalid->party_y &&
                            game_state_captive_setup_pending(next);
                        free(invalid);
                    }
                    *next = *walk;
                    ok = ok && captive_native_advance_setup(next, &next_actors, &next_puzzles, NULL) &&
                        captive_input_reset_generation == input_generation + 1u &&
                        next->captive_gm_cx == 0u &&
                        next->captive_route_index == walk->captive_route_index &&
                        captive_route_check_save_roundtrip(next, &next_actors, &next_puzzles, 1u) &&
                        captive_check_phase_three_edge(next, &next_actors, &next_puzzles);
                    if (ok) {
                        /* A teleport to the same waypoint must publish the
                         * same handoff without requiring another step. */
                        GameState *teleported = malloc(sizeof(*teleported));
                        uint64_t generation = captive_input_reset_generation;
                        ok = teleported != NULL;
                        if (teleported) {
                            *teleported = *walk;
                            int tx = walk->party_x, ty = walk->party_y;
                            int px = tx ? tx - 1 : tx + 1;
                            next_actors = *actors;
                            puzzle_init(&next_puzzles);
                            next_puzzles.num_puzzles = 1;
                            next_puzzles.puzzles[0] = (Puzzle){
                                .type = PUZZLE_TELEPORTER_TRAP, .x = px, .y = ty,
                                .face = DIR_NORTH, .target_x = tx, .target_y = ty};
                            ok = game_state_relocate_party(teleported, px, ty) &&
                                captive_puzzle_interact(teleported, NULL, &next_puzzles,
                                    &next_actors, px, ty, DIR_NORTH) &&
                                teleported->captive_gm_cx == 0u &&
                                teleported->captive_route_index == walk->captive_route_index &&
                                captive_input_reset_generation == generation + 1u;
                        }
                        free(teleported);
                        captive_input_reset_generation = generation;
                    }
                }
                free(next);
                if (ok) printf("First-base setup handoff and phase-three save verified\n");
                else fprintf(stderr, "First-base setup handoff failed\n");
            }
            /* The remaining diagnostic paths share the BFS origin. */
            walk->party_x = start % MAP_WIDTH;
            walk->party_y = start / MAP_WIDTH;
        }
        length = 0u;
        for (int pos = farthest; pos != start && length < MAP_WIDTH * MAP_HEIGHT;
             pos = parent[pos]) {
            if (pos < 0) { ok = false; break; }
            path[length++] = via[pos];
        }
        unsigned onward_steps = length;
        if (!onward_steps) ok = false;
        bool live_interior = getenv("OPEN_CAPTIVE_VERIFY_INTERIOR_TICKS") != NULL;
        CaptiveDungeonBridge *interior_bridge = live_interior ? calloc(1u, sizeof(*interior_bridge)) : NULL;
        CreatureList *interior_actors = live_interior ? malloc(sizeof(*interior_actors)) : NULL;
        if (live_interior && (!interior_bridge || !interior_actors)) ok = false;
        if (interior_actors) *interior_actors = *actors;
        unsigned replans = 0u, completed = 0u;
        while (ok && length) {
            int next = path[--length];
            int x = next % MAP_WIDTH, y = next / MAP_WIDTH;
            int ex, ey;
            game_state_captive_step_endpoint(walk, x, y, &ex, &ey);
            ok = captive_check_native_step(walk, x - walk->party_x, y - walk->party_y,
                    interior_bridge, interior_actors) &&
                walk->party_x == ex && walk->party_y == ey;
            if (!ok && live_interior && replans < 256u &&
                combat_cell_occupied(interior_actors, 0, x, y)) {
                ++replans;
                ok = captive_check_replan(walk, interior_actors, farthest, path, &length, false);
                continue;
            }
            if (ok) ++completed;
            if (!ok && live_interior)
                fprintf(stderr, "Native interior walk stopped before (%d,%d), at (%d,%d), selector %u\n",
                        x, y, walk->party_x, walk->party_y, walk->captive_gm_cx);
        }
        if (ok) {
            printf("First-base interior walk: %u reachable cells, %u steps to (%d,%d)\n",
                   tail, onward_steps, walk->party_x, walk->party_y);
            if (live_interior)
                printf("First-base live interior walk verified (%u steps, %u replans, %u ticks)\n",
                       completed, replans, (unsigned)(walk->tick - gs->tick));
            /* This walk remains on the original setup map. The staged
             * handoff above checks the return edge on the phase-three map. */
            ok = !game_state_captive_return_ready(walk);
        }
        if (ok) {
            ok = captive_route_check_save_roundtrip(walk,
                live_interior ? interior_actors : actors, puzzles, 1u);
        }
        free(interior_bridge);
        free(interior_actors);
    }
    free(walk);
    return ok;
}

/* Run the real transit tables with different virtual render cadences.
 * The simulation must reach orbit on the same committed tick. */
static bool captive_check_flight_cadence(const CaptiveNavigationFlight *start) {
    if (!start || !captive_transit_tables_valid) return false;
    const unsigned rates[] = {30u, 144u};
    CaptiveNavigationFlight reference = {0};
    unsigned reference_ticks = 0u;
    for (unsigned r = 0u; r < sizeof(rates) / sizeof(rates[0]); ++r) {
        CaptiveNavigationFlight flight = *start;
        uint64_t last = 0u;
        unsigned ticks = 0u;
        for (unsigned frame = 1u; frame <= rates[r] * 740u && flight.phase != 6u; ++frame) {
            uint64_t now = (uint64_t)frame * 1000u / rates[r];
            unsigned due = captive_navigation_flight_ticks_due(&last, now);
            while (due-- && flight.phase != 6u) {
                if (!captive_navigation_flight_update(&flight,
                        captive_transit_tables.direction_thresholds,
                        captive_transit_tables.step_thresholds,
                        captive_transit_tables.orbit_table)) return false;
                ++ticks;
            }
        }
        if (flight.phase != 6u) return false;
        if (!r) {
            reference = flight;
            reference_ticks = ticks;
        } else if (ticks != reference_ticks ||
                   flight.ship_x_16_16 != reference.ship_x_16_16 ||
                   flight.ship_y_16_16 != reference.ship_y_16_16 ||
                   flight.heading != reference.heading ||
                   flight.target_x != reference.target_x ||
                   flight.target_y != reference.target_y) return false;
    }
    return true;
}

static bool captive_native_additional_route_check(
    GameState *gs, Automap *automap_state, CreatureList *creatures,
    PuzzleList *puzzles, uint16_t index, const TextureAtlas *atlas) {
    if (!gs || gs->game_type != GAME_CAPTIVE || gs->mission != 1 ||
        gs->mode != STATE_HOLAMAP || !captive_navigation_points_valid ||
        !captive_transit_tables_valid || captive_holamap.navigation.scale != 8u ||
        index == 0u || index > CAPTIVE_NAVIGATION_ROUTE_POINT_COUNT ||
        !captive_check_connect_party(gs))
        return false;
    bool a = index <= CAPTIVE_NAVIGATION_POINT_A_COUNT;
    unsigned offset = a ? index - 1u : index - CAPTIVE_NAVIGATION_POINT_A_COUNT - 1u;
    CaptiveNavigationPoint point = a ? captive_holamap.navigation_points.set_a[offset]
                                     : captive_holamap.navigation_points.set_b[offset];
    CaptiveNavigationPointMetadata marker = a
        ? captive_holamap.navigation_points.metadata_a[offset]
        : captive_holamap.navigation_points.metadata_b[offset];
    if (marker.type == 0u || marker.type > 10u)
        return captive_route_check_failure(index, "no landing marker");
    /* Diagnostics supply probes to exercise the normal discovery transaction. */
    while (!captive_navigation_marker_discovered(gs->captive_discovery_mask, marker.type)) {
        uint8_t type;
        gs->droids[0].items[1] = ITEM_ID_PLANET_PROBE;
        if (!game_state_drop_planet_probe(gs, 0, 1, &type))
            return captive_route_check_failure(index, "discovery failed");
    }
    holamap_set_discovery_mask(&captive_holamap, gs->captive_discovery_mask);
    /* Check the same discovery focus used by a probe, independently of the
     * keyboard route below. Zooming preserves the focused world location. */
    Holamap focused = captive_holamap;
    if (!holamap_focus_discovery(&focused, marker.type))
        return captive_route_check_failure(index, "discovery focus failed");
    for (unsigned i = 0; i < 8u; ++i)
        holamap_zoom_in(&focused);
    uint16_t focused_index = 0u;
    if (!holamap_landing_target_under_cursor(&focused, &focused_index) ||
        focused_index != index)
        return captive_route_check_failure(index, "focused marker lost on zoom");
    for (unsigned i = 0; i < 8u; ++i)
        holamap_apply_navigation_action(&captive_holamap, CAPTIVE_NAV_ACTION_ZOOM_IN);
    if (!captive_check_pan_to(&captive_holamap, 72 - point.x, 56 - point.y))
        return captive_route_check_failure(index, "route cursor unreachable");
    uint16_t route = 0;
    if (!holamap_route_point_under_cursor(&captive_holamap, &route) || route != index ||
        !captive_holamap_orbit(gs))
        return captive_route_check_failure(index, "route selection failed");
    if (!captive_check_flight_cadence(&captive_native_flight))
        return captive_route_check_failure(index, "flight cadence mismatch");
    unsigned updates = 0;
    uint16_t checked_phase = 0u;
    while (updates++ < 10000u) {
        if (!captive_native_flight_checkpoint_valid(&captive_native_flight))
            return captive_route_check_failure(index, "flight target mismatch");
        if (checked_phase != captive_native_flight.phase || updates % 127u == 0u) {
            checked_phase = captive_native_flight.phase;
            if (!captive_route_check_flight_checkpoint(gs, &captive_native_flight,
                    creatures, puzzles, index))
                return captive_route_check_failure(index, "flight checkpoint continuity failed");
        }
        if (captive_native_flight.phase == 6u) break;
        if (!captive_navigation_flight_update(&captive_native_flight,
                captive_transit_tables.direction_thresholds,
                captive_transit_tables.step_thresholds,
                captive_transit_tables.orbit_table))
            return captive_route_check_failure(index, "flight update failed");
    }
    if (captive_native_flight.phase != 6u)
        return captive_route_check_failure(index, "flight did not reach orbit");
    const char *flight_audit = getenv("OPEN_CAPTIVE_FLIGHT_CHECKPOINT_ROUTE");
    if (flight_audit && strtoul(flight_audit, NULL, 10) == index &&
        getenv("OPEN_CAPTIVE_ROUTE_CHECK_SAVE_DIR")) {
        CaptiveNavigationFlight orbit = captive_native_flight;
        if (!captive_navigation_flight_update(&orbit, captive_transit_tables.direction_thresholds,
                captive_transit_tables.step_thresholds, captive_transit_tables.orbit_table) ||
            !orbit.orbit_leg_active ||
            !captive_native_flight_checkpoint_valid(&orbit) ||
            !captive_route_check_flight_checkpoint(gs, &orbit, creatures, puzzles, index))
            return captive_route_check_failure(index, "orbit leg checkpoint continuity failed");
        printf("Native point %u flight checkpoint continuity verified\n", (unsigned)index);
    }
    captive_native_flight_active = false;
    captive_native_publish_flight_position(gs);
    captive_orbit_arrived = true;
    gs->mode = STATE_ORBIT;
    /* Arrival must restore the destination after the map was moved in flight. */
    Holamap focused_route = captive_holamap;
    holamap_apply_navigation_action(&focused_route, CAPTIVE_NAV_ACTION_LEFT);
    if (focused_route.navigation.scale < 8u)
        holamap_apply_navigation_action(&focused_route, CAPTIVE_NAV_ACTION_ZOOM_IN);
    uint16_t arrival_index = UINT16_MAX;
    if (!holamap_prepare_landing_view(&focused_route, index) ||
        focused_route.navigation.scale != 0u ||
        focused_route.flight_target_index != index ||
        !holamap_route_point_under_cursor(&focused_route, &arrival_index) ||
        arrival_index != index ||
        (index && !holamap_landing_point_under_cursor(&focused_route, index)))
        return captive_route_check_failure(index, "arrival landing view failed");
    Holamap browsed_route = captive_holamap;
    uint16_t browsed_index = 0u;
    if (!holamap_focus_next_route(&browsed_route, (uint16_t)(index - 1u), false,
                                  &browsed_index) || browsed_index != index ||
        !holamap_landing_point_under_cursor(&browsed_route, index))
        return captive_route_check_failure(index, "discovered route browse failed");
    bool selected = false;
    int factor = a ? 2 : 1;
    for (int rx = 0; rx <= 8 && !selected; ++rx) {
        for (int ry = 0; ry <= 8 && !selected; ++ry) {
            int x = 72 - point.x - factor * ((int)marker.marker_x - 15) - 4 + rx;
            int y = 56 - point.y - factor * ((int)marker.marker_y - 15) - 4 + ry;
            if ((x - (int16_t)captive_holamap.navigation.x) % 4 ||
                (y - (int16_t)captive_holamap.navigation.y) % 4) continue;
            Holamap probe = captive_holamap;
            probe.navigation.x = (uint16_t)x;
            probe.navigation.y = (uint16_t)y;
            if (holamap_landing_point_under_cursor(&probe, index))
                selected = captive_check_pan_to(&captive_holamap, x, y);
        }
    }
    const char *failure = "no selectable landing cursor";
    uint64_t input_generation = captive_input_reset_generation;
    if (!selected || !captive_native_land(gs, automap_state, creatures, puzzles, &failure)) {
        fprintf(stderr, "Native point %u landing: %s\n", index, failure);
        return captive_route_check_failure(index, failure);
    }
    if (captive_input_reset_generation != input_generation + 1u)
        return captive_route_check_failure(index, "landing input reset failed");
    CaptiveNavigationSurfaceSelection selection;
    CaptiveNavigationGmHandoff handoff;
    if (!captive_navigation_surface_selection((uint16_t)captive_holamap.seed,
            index, 0u, marker.type, marker.flags, &selection) ||
        !captive_navigation_gm_handoff(&selection, &handoff) ||
        gs->mode != STATE_GAME || gs->party_dir != DIR_SOUTH ||
        gs->captive_gm_ax != handoff.ax || gs->captive_gm_bx != handoff.bx ||
        gs->captive_gm_cx != handoff.cx || gs->captive_gm_dx != handoff.dx ||
        !gs->captive_runtime_active || !gs->captive_runtime.schedule.valid)
        return false;
    if (!captive_native_view_check(gs, atlas, false))
        return captive_route_check_failure(index, "native viewport check failed");
    if (gs->mission_seed == 0u && index == 43u && gs->captive_gm_cx == 2u) {
        GameState *abandoned = malloc(sizeof(*abandoned));
        if (!abandoned) return captive_route_check_failure(index, "abandon test allocation failed");
        *abandoned = *gs;
        abandoned->mode = STATE_PAUSE;
        abandoned->paused = true;
        abandoned->captive_saved_orbit_valid = 0u;
        bool ok = !captive_abandon_dungeon_to_orbit(abandoned);
        abandoned->captive_saved_orbit_valid = gs->captive_saved_orbit_valid;
        CaptiveNavigationFlight flight = captive_native_flight;
        Holamap saved_map = captive_holamap;
        uint64_t saved_input_generation = captive_input_reset_generation;
        uint16_t target = captive_holamap.flight_target_index;
        uint64_t update = captive_native_flight_update_ms;
        bool active = captive_native_flight_active, arrived = captive_orbit_arrived;
        bool isolated = captive_isolated_landing, orbit = captive_isolated_orbit_available;
        bool edge = captive_edge_recovery;
        ok = ok && captive_abandon_dungeon_to_orbit(abandoned) &&
            abandoned->mode == STATE_ORBIT && !abandoned->paused &&
            captive_orbit_arrived && !captive_native_flight_active &&
            captive_native_flight.route_index == index &&
            captive_holamap.flight_target_index == index;
        if (ok) {
            ok = captive_route_check_abandoned_orbit_save(abandoned, index);
        }
        if (ok) {
            CreatureList relanded_actors = *creatures;
            PuzzleList relanded_puzzles = *puzzles;
            Automap relanded_map;
            ok = captive_native_request_land(abandoned, &relanded_map,
                    &relanded_actors, &relanded_puzzles) &&
                abandoned->mode == STATE_GAME &&
                abandoned->captive_route_index == index &&
                abandoned->party_x == gs->party_x && abandoned->party_y == gs->party_y &&
                abandoned->captive_gm_cx == gs->captive_gm_cx &&
                abandoned->captive_runtime_active &&
                relanded_actors.num_creatures == creatures->num_creatures;
            /* Travel to a different landing from the actual previous ship
             * position. This exercises the chained orbit and LAND path. */
            if (ok) {
                abandoned->mode = STATE_PAUSE;
                abandoned->paused = true;
                ok = captive_abandon_dungeon_to_orbit(abandoned) &&
                    holamap_focus_landing_route(&captive_holamap, 1u) &&
                    captive_native_retarget_orbit(abandoned) &&
                    abandoned->mode == STATE_SPACE_FLIGHT &&
                    abandoned->num_levels == 0 &&
                    !abandoned->captive_runtime_active &&
                    !abandoned->captive_saved_orbit_valid &&
                    abandoned->captive_navigation_snapshot.valid &&
                    captive_native_flight.route_index == 1u;
                unsigned ticks = 0u;
                while (ok && captive_native_flight.phase != 6u && ticks++ < 10000u)
                    ok = captive_navigation_flight_update(&captive_native_flight,
                        captive_transit_tables.direction_thresholds,
                        captive_transit_tables.step_thresholds,
                        captive_transit_tables.orbit_table);
                if (ok && captive_native_flight.phase == 6u) {
                    captive_native_publish_flight_position(abandoned);
                    captive_native_flight_active = false;
                    captive_orbit_arrived = true;
                    abandoned->mode = STATE_ORBIT;
                    ok = holamap_focus_landing_route(&captive_holamap, 1u) &&
                        captive_native_request_land(abandoned, &relanded_map,
                            &relanded_actors, &relanded_puzzles) &&
                        abandoned->mode == STATE_GAME && abandoned->captive_route_index == 1u &&
                        abandoned->captive_runtime_active && abandoned->mission == gs->mission &&
                        memcmp(abandoned->droids, gs->droids, sizeof(gs->droids)) == 0 &&
                        captive_route_check_save_roundtrip(abandoned, &relanded_actors,
                                                           &relanded_puzzles, 1u);
                } else ok = false;
            }
        }
        captive_native_flight = flight;
        captive_holamap = saved_map;
        captive_input_reset_generation = saved_input_generation;
        captive_holamap.flight_target_index = target;
        captive_native_flight_update_ms = update;
        captive_native_flight_active = active;
        captive_orbit_arrived = arrived;
        captive_isolated_landing = isolated;
        captive_isolated_orbit_available = orbit;
        captive_edge_recovery = edge;
        free(abandoned);
        if (!ok) return captive_route_check_failure(index, "landing abandonment failed");
        printf("Native setup landing abandonment and chained re-landing verified\n");
    }
    captive_route_audit_runtime(gs, creatures, index);
    bool setup_check_failed = false;
    if (getenv("OPEN_CAPTIVE_VERIFY_SETUP_WALK")) {
        if (gs->captive_gm_cx == 2u)
            setup_check_failed = !captive_check_setup_walk(gs, creatures, puzzles);
        else
            printf("Native point %u setup walk: not applicable\n", index);
    }
    if (gs->mission_seed == 0u && index == 1u && !captive_check_first_base_walk(gs, creatures, puzzles))
        return captive_route_check_failure(index, "first-base walk to iris failed");
    unsigned reachable = 0u;
    bool iris_reachable = false;
    CaptiveTerrainBoundary boundary;
    bool setup_reachable = false;
    if (!captive_native_terrain_reachable(gs, &reachable, &iris_reachable, &boundary,
                                         &setup_reachable, false))
        return captive_route_check_failure(index, "terrain traversal check failed");
    printf("Native point %u terrain: %u reachable cells, iris approach %s; "
           "boundary records=%u doors=%u irises=%u marked=%u walls=%u other=%u\n",
           index, reachable, iris_reachable ? "available" : "unavailable",
           boundary.record_dependent, boundary.door, boundary.iris,
           boundary.marked, boundary.wall, boundary.other);
    if (gs->captive_gm_cx == 2u && gs->captive_setup_x >= 0 &&
        gs->captive_setup_x < MAP_WIDTH && gs->captive_setup_y >= 0 &&
        gs->captive_setup_y < MAP_HEIGHT) {
        unsigned opened_reachable = 0u;
        bool opened_iris = false;
        if (!setup_reachable && !captive_native_terrain_reachable(gs, &opened_reachable,
                &opened_iris, NULL, &setup_reachable, true))
            return captive_route_check_failure(index, "setup terrain check failed");
        const MapCell *target = &gs->levels[0].cells[gs->captive_setup_y][gs->captive_setup_x];
        printf("Native point %u setup waypoint (%d,%d) with panels %s, cell=%d code=%02x\n",
               index, gs->captive_setup_x, gs->captive_setup_y,
               setup_reachable ? "reachable" : "unreachable", target->type,
               target->captive_code);
        /* This fixture's waypoint lies beyond its indexed iris. The terrain
         * probe must use the same opening transition as the live walk. */
        if (gs->mission_seed == 0u && index == 1u && !setup_reachable)
            return captive_route_check_failure(index, "first-base iris path unavailable");
    }
    if (gs->mission_seed == 0u && index == 43u &&
        (gs->party_x != 25 || gs->party_y != 0 || creatures->num_creatures != 16 ||
         !captive_iris_is_locked(gs->levels[0].cells[8][21].type) ||
         captive_is_first_base_fixture(gs)))
        return false;
    static const int dx[4] = {0, 1, 0, -1}, dy[4] = {-1, 0, 1, 0};
    int first_step = -1, onward_step = -1;
    GameState *probe = malloc(sizeof(*probe));
    if (!probe) return captive_route_check_failure(index, "movement probe allocation failed");
    for (int i = 0; i < 4; ++i) {
        int x = gs->party_x + dx[i], y = gs->party_y + dy[i];
        if (x < 0 || x >= MAP_WIDTH || y < 0 || y >= MAP_HEIGHT ||
            combat_cell_occupied(creatures, 0, x, y)) continue;
        *probe = *gs;
        if (!game_state_move_party(probe, dx[i], dy[i])) continue;
        if (first_step < 0) first_step = i;
        if (captive_native_landing_has_exit(probe, creatures)) {
            onward_step = i;
            break;
        }
    }
    free(probe);
    int chosen_step = onward_step >= 0 ? onward_step : first_step;
    if (chosen_step >= 0) {
        int i = chosen_step;
        int x = gs->party_x + dx[i], y = gs->party_y + dy[i];
        if (game_state_move_party(gs, dx[i], dy[i])) {
            captive_update_landing_recovery(gs, creatures, true);
            if (onward_step < 0 && !captive_can_recover_landing(gs))
                return captive_route_check_failure(index, "stranded landing recovery missing");
            if (onward_step < 0) {
                GameState *recovered = malloc(sizeof(*recovered));
                if (!recovered) return captive_route_check_failure(index, "recovery allocation failed");
                *recovered = *gs;
                bool recovered_to_orbit = captive_recover_isolated_landing(recovered) &&
                    recovered->mode == STATE_ORBIT && captive_orbit_arrived;
                free(recovered);
                captive_orbit_arrived = false;
                captive_update_landing_recovery(gs, creatures, true);
                if (!recovered_to_orbit)
                    return captive_route_check_failure(index, "stranded landing recovery failed");
                printf("Native point %u stranded recovery to orbit passed\n", index);
            }
            if (!captive_route_check_save_roundtrip(gs, creatures, puzzles, index))
                return captive_route_check_failure(index, "save/load round trip failed");
            if (getenv("OPEN_CAPTIVE_ROUTE_CHECK_SAVE_DIR"))
                printf("Native point %u save/load round trip passed\n", index);
            if (onward_step < 0)
                return captive_route_check_failure(index, "first step leads to a dead end");
            if (setup_check_failed)
                return captive_route_check_failure(index, "setup walk failed");
            printf("Native point %u route check passed at (%d,%d)\n", index, x, y);
            return true;
        }
    }
    /* Doors and irises can provide an exit after interaction. Exercise the
     * interaction and movement on a copy before classifying a landing as
     * isolated. The original checkpoint remains unchanged. */
    for (unsigned d = 0u; d < 4u; ++d) {
        int x = gs->party_x + dx[d], y = gs->party_y + dy[d];
        if (x < 0 || x >= MAP_WIDTH || y < 0 || y >= MAP_HEIGHT ||
            combat_cell_occupied(creatures, 0, x, y)) continue;
        bool door = game_state_can_enter_after_opening_door(gs, dx[d], dy[d]);
        if (!door && !captive_native_can_pass_iris(gs, dx[d], dy[d])) continue;
        GameState *opened = malloc(sizeof(*opened));
        if (!opened) return captive_route_check_failure(index, "iris probe allocation failed");
        *opened = *gs;
        game_state_turn_party(opened, (int)d - (int)opened->party_dir);
        bool ok;
        if (door) ok = game_state_captive_open_door(opened);
        else {
            unsigned iris = opened->levels[0].cells[y][x].captive_iris_index - 1u;
            uint16_t record = (uint16_t)(((iris & 15u) << 12u) | (iris >> 4u));
            uint8_t sequence[4];
            ok = captive_iris_sequence_from_record(record, sequence);
            for (unsigned i = 0u; ok && i < 4u; ++i) {
                int canvas_x, canvas_y;
                bool accepted = false;
                ok = captive_iris_canvas_point(opened, x, y, sequence[i], &canvas_x, &canvas_y) &&
                    captive_native_iris_click(opened, canvas_x, canvas_y, x, y, sequence[i],
                                              &accepted) && accepted;
                if (!ok) fprintf(stderr, "Landing iris click failed: direction=%u "
                    "target=(%d,%d) press=%u corner=%u\n", d, x, y, i, sequence[i]);
            }
        }
        if (ok && !door && !game_state_can_move_party(opened, dx[d], dy[d])) {
            /* An opened iris can still have a blocking animation record.
             * Advance the real runtime before attempting the passage. */
            CaptiveDungeonBridge *bridge = calloc(1u, sizeof(*bridge));
            CreatureList *moving = malloc(sizeof(*moving));
            size_t scratch = 0x0e3fu * 16u + 0xa16cu;
            ok = bridge && moving && captive_runtime_module &&
                 scratch < captive_runtime_module_size && opened->captive_runtime_active;
            if (ok) {
                *moving = *creatures;
                for (unsigned tick = 0u; tick < 32u &&
                     !game_state_can_move_party(opened, dx[d], dy[d]); ++tick) {
                    CaptiveDungeonRuntimeStep event;
                    uint16_t frame;
                    bool failed;
                    if (captive_native_transition_tick(opened, bridge, moving, &event,
                            captive_runtime_module[scratch], &frame, &failed) != CAPTIVE_BRIDGE_DONE) {
                        ok = false;
                        break;
                    }
                    game_state_tick_move_cooldown(opened);
                }
                if (ok) ok = game_state_move_party_guarded(opened, dx[d], dy[d],
                    puzzle_destination_occupied, moving) &&
                    opened->party_x == x && opened->party_y == y;
            }
            free(moving);
            free(bridge);
        } else if (ok) ok = game_state_move_party_guarded(opened, dx[d], dy[d],
                          puzzle_destination_occupied, creatures) &&
                     opened->party_x == x && opened->party_y == y;
        if (!ok) fprintf(stderr, "Landing panel passage failed: direction=%u "
            "target=(%d,%d) door=%u\n", d, x, y, (unsigned)door);
        free(opened);
        if (!ok) return captive_route_check_failure(index, "landing panel passage failed");
        if (setup_check_failed) return captive_route_check_failure(index, "setup walk failed");
        if (!captive_route_check_save_roundtrip(gs, creatures, puzzles, index))
            return captive_route_check_failure(index, "save/load round trip failed");
        if (getenv("OPEN_CAPTIVE_ROUTE_CHECK_SAVE_DIR"))
            printf("Native point %u save/load round trip passed\n", index);
        printf("Native point %u landing panel passage verified\n", index);
        return true;
    }
    /* Report the immediate boundary without exporting map data. This makes
     * an isolated landing distinguishable from a failed movement probe. */
    for (unsigned d = 0u; d < 4u; ++d) {
        int x = gs->party_x + dx[d], y = gs->party_y + dy[d];
        if (x < 0 || x >= MAP_WIDTH || y < 0 || y >= MAP_HEIGHT) {
            printf("Native point %u neighbor %u: outside map\n", index, d);
            continue;
        }
        const MapCell *cell = &gs->levels[gs->current_level].cells[y][x];
        printf("Native point %u neighbor %u: type=%u code=%02x live-marker=%u\n",
               index, d, (unsigned)cell->type, (unsigned)(cell->captive_code & 0x7Fu),
               (unsigned)((cell->flags & 0x80u) != 0u));
    }
    /* An isolated checkpoint must offer an explicit way back to orbit.
     * Verify the recovery transaction without changing the map geometry. */
    if (!captive_can_recover_landing(gs) ||
        !captive_recover_isolated_landing(gs) || gs->mode != STATE_ORBIT ||
        !captive_orbit_arrived || captive_can_recover_landing(gs))
        return captive_route_check_failure(index, "isolated landing recovery failed");
    /* Exiting a recovered orbit must release the abandoned dungeon while
     * retaining the live map flags. Exercise it on a copy before re-landing. */
    GameState *departed = malloc(sizeof(*departed));
    if (!departed) return captive_route_check_failure(index, "departure allocation failed");
    *departed = *gs;
    CaptiveNavigationFlight saved_flight = captive_native_flight;
    uint16_t saved_target = captive_holamap.flight_target_index;
    uint64_t saved_update = captive_native_flight_update_ms;
    bool saved_active = captive_native_flight_active;
    bool saved_arrived = captive_orbit_arrived;
    bool saved_path = captive_flight_path_set;
    bool saved_requested = captive_landing_requested;
    uint64_t saved_failure = captive_landing_failure_until_ms;
    CaptiveNavigationPointSnapshot expected_flags;
    bool departure_ok = captive_navigation_points_capture(&expected_flags,
        gs->captive_navigation_snapshot.valid ? gs->captive_navigation_snapshot.map_seed :
            (uint16_t)gs->mission_seed, &captive_holamap.navigation_points) &&
        captive_leave_native_orbit(departed) && departed->mode == STATE_HOLAMAP &&
        departed->num_levels == 0 && !departed->captive_runtime_active &&
        !departed->captive_route_index && !departed->captive_saved_orbit_valid &&
        memcmp(departed->captive_navigation_snapshot.flags, expected_flags.flags,
               sizeof(expected_flags.flags)) == 0;
    free(departed);
    captive_native_flight = saved_flight;
    captive_holamap.flight_target_index = saved_target;
    captive_native_flight_update_ms = saved_update;
    captive_native_flight_active = saved_active;
    captive_orbit_arrived = saved_arrived;
    captive_flight_path_set = saved_path;
    captive_landing_requested = saved_requested;
    captive_landing_failure_until_ms = saved_failure;
    if (!departure_ok || !captive_native_request_land(gs, automap_state, creatures, puzzles))
        return captive_route_check_failure(index, "isolated orbit departure or re-landing failed");
    if (!captive_route_check_save_roundtrip(gs, creatures, puzzles, index))
        return captive_route_check_failure(index, "isolated landing save/load failed");
    if (getenv("OPEN_CAPTIVE_ROUTE_CHECK_SAVE_DIR"))
        printf("Native point %u save/load round trip passed\n", index);
    return captive_route_check_failure(index, "landing has no immediate passage");
}

/* CAPPO's DOS DGROUP is relocated at runtime. The segment is authenticated
 * from its navigation and callback tables when a session starts; importing
 * only that segment avoids treating overlapping DOS memory as extra maps. */
static bool captive_import_live_dungeon_snapshot(GameState *gs,
                                                  Automap *automap_state) {
    if (!gs || gs->game_type != GAME_CAPTIVE || !captive_live_session_active ||
        !captive_dos_memory_active || !captive_dos_memory ||
        !automap_state ||
        (!captive_landing_requested && !captive_landed_reference_active) ||
        (!captive_orbit_arrived && !captive_landed_reference_active))
        return false;

    uint16_t snapshot_segment = captive_dos_ds_segment;
    CaptiveDosMapState snapshot;
    if (!captive_dos_dungeon_snapshot_decode(
            captive_dos_memory, DOS_VGA_MEMORY_SIZE, snapshot_segment,
            &snapshot) ||
        !game_state_new_captive_dos_snapshot(
            gs, captive_dos_memory, DOS_VGA_MEMORY_SIZE, snapshot_segment))
        return false;

    captive_dos_ds_segment = snapshot_segment;
    captive_landing_requested = false;
    captive_landed_reference_active = false;
    captive_orbit_arrived = false;
    captive_flight_path_set = false;
    captive_native_flight_active = false;
    captive_native_flight_update_ms = 0;
    memset(&captive_native_flight, 0, sizeof(captive_native_flight));
    memset(&captive_native_move_clock, 0, sizeof(captive_native_move_clock));
    memset(&captive_native_tick_clock, 0, sizeof(captive_native_tick_clock));
    captive_emulator_session_stop(&captive_live_session);
    captive_live_session_active = false;
    captive_live_mouse_dx = 0.0f;
    captive_live_mouse_dy = 0.0f;
    free(captive_dos_memory);
    captive_dos_memory = NULL;
    captive_dos_memory_active = false;
    automap_init(automap_state);
    combat_init(&creatures);
    puzzle_init(&puzzles);
    music_play_for_game(gs, MUSIC_BASE);
    bool gm_provenance_verified =
        gs->levels[0].cells[0][0].gm_source_type != UINT16_MAX;
    printf("Imported validated CAPPO dungeon map from runtime DS:%04X into native play; GM map provenance %s, live entity roster unresolved\n",
           snapshot_segment,
           gm_provenance_verified ? "verified" : "unresolved");
    return true;
}

static void open_captive_shop(GameState *gs, int level) {
    if (!gs) return;
    shop_return_mode = STATE_GAME;
    shop_init(&shop, &item_db, level, gs->mission_seed);
    shop.gold = gs->gold;
    gs->mode = STATE_SHOP;
    music_play_for_game(gs, MUSIC_SHOP);
    sfx_play(&sfx, SFX_DOOR_OPEN);
}

static int menu_audio_sample_rate(const StartMenu *menu) {
    static const int sample_rates[] = {22050, 44100, 48000};
    int choice = menu ? menu->audio_sample_rate : 1;
    if (choice < 0 || choice >= (int)(sizeof(sample_rates) / sizeof(sample_rates[0])))
        choice = 1;
    return sample_rates[choice];
}

static void apply_menu_audio(const StartMenu *menu) {
    if (!menu) return;

    /* The menu owns this setting, but SDL's audio stream and the MIDI
     * renderer are created before the menu loop.  Rebuild both when the
     * selected rate changes so the choice is effective for the next session
     * without requiring a process restart. */
    int sample_rate = menu_audio_sample_rate(menu);
    if ((int)sound_sys.sample_rate != sample_rate) {
        const DataVFS *vfs = music_sys.vfs;
        int old_rate = sound_sys.sample_rate ? (int)sound_sys.sample_rate
                                             : SOUND_SAMPLE_RATE;
        bool sound_enabled = sound_sys.enabled;
        bool reverb_enabled = sound_sys.reverb_enabled;
        float reverb_amount = sound_sys.reverb_amount;
        float sound_volume = sound_sys.master_volume;
        bool music_enabled = music_sys.enabled;
        float music_volume = music_sys.master_volume;
        bool high_quality = music_sys.high_quality;

        music_shutdown(&music_sys);
        sound_shutdown(&sound_sys);
        if (!sound_init(&sound_sys, (uint32_t)sample_rate)) {
            /* Keep a usable audio path if the requested device format is not
             * accepted by the host.  The menu selection remains persisted
             * and will be retried on the next session. */
            sound_init(&sound_sys, (uint32_t)old_rate);
        }
        sound_set_reverb(&sound_sys, reverb_enabled, reverb_amount);
        sound_set_volume(&sound_sys, sound_volume);
        sound_set_enabled(&sound_sys, sound_enabled);
        music_init(&music_sys, &sound_sys, vfs, (int)sound_sys.sample_rate,
                   high_quality);
        music_set_volume(&music_sys, music_volume);
        music_set_enabled(&music_sys, music_enabled);
    }

    /* Reverb is a menu-owned setting too.  Keep the amount selected by the
     * feature configuration, but apply the menu's enable/disable choice to
     * the live mixer before the next game session starts. */
    sound_set_reverb(&sound_sys, menu->audio_reverb, sound_sys.reverb_amount);
    float volume = (float)menu->master_volume / 100.0f;
    sound_set_volume(&sound_sys, volume);
    music_set_volume(&music_sys, volume);
    music_set_enabled(&music_sys, menu->music_enabled);
    sound_set_enabled(&sound_sys, menu->sfx_enabled);
}
/* The CD32 media currently verifies presentation only.  Keep the recovered
 * menu and ANIM frames live, but do not enter the older generated city and
 * 3D-projection prototype from the default game path. */
static const bool liberation_prototype_gameplay_enabled = false;
static uint32_t *liberation_mission_menu_pixels;
static uint16_t liberation_mission_menu_width;
static uint16_t liberation_mission_menu_height;

enum { LIBERATION_MISSION_MENU_Y = 56 };

static CityGrid lib_buildings;
static CityGridState lib_grid;
static CityNavState lib_nav;
static Lib3dState lib_render;
static bool liberation_texture_filter;
static bool liberation_dynamic_lighting;
static BuildingInteraction lib_interact;
static bool lib_city_generated;
static bool lib_in_building;
static int lib_entrance_anim;
/* A bar fight is resolved after leaving the bar, but its police fine is
 * offered during a later visit to a police station.  Keep that consequence
 * outside the short-lived BuildingInteraction instance. */
static bool lib_bar_fight_pending;
static LibCombatState lib_combat;
static PlotgenState lib_plot;
static bool lib_mission_briefing;
static bool lib_in_combat;
static bool lib_in_dungeon;
static int lib_dungeon_entry_x;
static int lib_dungeon_entry_y;
static int lib_inv_cursor;

/* Liberation saves keep their shared item type wide enough for the original
 * format, while the active OpenCaptive droid inventory uses the Captive
 * database's 8-bit IDs.  Never truncate a shared/save item into a different
 * runtime item. */
static bool liberation_runtime_item_id(uint16_t item_type, uint8_t *out_id) {
    if (!out_id || item_type == 0 || item_type > UINT8_MAX) return false;
    uint8_t id = (uint8_t)item_type;
    if (!item_db_get(&item_db, id)) return false;
    *out_id = id;
    return true;
}

static bool liberation_is_armor_id(uint8_t item_id) {
    const Item *item = item_db_get(&item_db, item_id);
    return item && item->category >= ITEM_ARMOR_HEAD &&
           item->category <= ITEM_ARMOR_HAND;
}

static bool liberation_is_weapon_id(uint8_t item_id) {
    const Item *item = item_db_get(&item_db, item_id);
    return item && item->category >= ITEM_WEAPON_MELEE &&
           item->category <= ITEM_WEAPON_SPRAY;
}

static void liberation_restore_nav_position(int saved_x, int saved_y,
                                            CityDirection facing) {
    int x = saved_x;
    int y = saved_y;
    if (liberation_prototype_gameplay_enabled && lib_city_generated &&
        !city_nav_is_road(&lib_grid, x, y)) {
        int best_dist = INT_MAX;
        for (int cy = 0; cy < CITYGRID_HEIGHT; cy++) {
            for (int cx = 0; cx < CITYGRID_WIDTH; cx++) {
                if (!city_nav_is_road(&lib_grid, cx, cy)) continue;
                int dist = abs(cx - saved_x) + abs(cy - saved_y);
                if (dist < best_dist) {
                    best_dist = dist;
                    x = cx;
                    y = cy;
                }
            }
        }
    }
    city_nav_init(&lib_nav, x, y, facing);
}

static int pause_cursor;
static bool captive_abandon_confirmation;
static int droid_config_cursor;
static bool droid_config_renaming;
static int droid_config_name_pos;
static char droid_config_original_name[DROID_NAME_CAPACITY];
static int taxi_flash_ttl;

static void release_liberation_session_assets(void) {
    liberation_data_close(&liberation_data);
    free(liberation_mission_menu_pixels);
    liberation_mission_menu_pixels = NULL;
    liberation_mission_menu_width = 0;
    liberation_mission_menu_height = 0;
    liberation_intro_active = false;
    liberation_mission_menu_active = false;
}


typedef struct {
    bool open;
    int selected;
    bool invulnerable;
    bool infinite_energy;
} RuntimePopup;

static RuntimePopup runtime_popup;
/* The F10 renderer is defined before the game-loop setup that assigns this
 * pointer, so the declaration must live with the other popup state. */
static CustomFeatures *custom_feat_ptr = NULL;

enum {
    POPUP_ENHANCED,
    POPUP_SCANLINES,
    POPUP_CRT,
    POPUP_BILINEAR,
    POPUP_TEXTURE_FILTER,
    POPUP_DYNAMIC_LIGHTING,
    POPUP_BRIGHTNESS,
    POPUP_MUSIC,
    POPUP_SFX,
    POPUP_INVULNERABLE,
    POPUP_INFINITE_ENERGY,
    POPUP_MINIMAP,
    POPUP_REVEAL_MAP,
    POPUP_DEBUG_HUD,
    POPUP_COMPLETE_OBJECTIVE,
    POPUP_CLOSE,
    POPUP_ITEMS,
};

static const uint8_t simple_font[][5] = {
    ['A'] = {0x7C,0x12,0x12,0x12,0x7C}, ['B'] = {0x7E,0x4A,0x4A,0x4A,0x34},
    ['C'] = {0x3C,0x42,0x42,0x42,0x24}, ['D'] = {0x7E,0x42,0x42,0x42,0x3C},
    ['E'] = {0x7E,0x4A,0x4A,0x4A,0x42}, ['F'] = {0x7E,0x0A,0x0A,0x0A,0x02},
    ['G'] = {0x3C,0x42,0x52,0x52,0x34}, ['H'] = {0x7E,0x08,0x08,0x08,0x7E},
    ['I'] = {0x42,0x42,0x7E,0x42,0x42}, ['J'] = {0x20,0x40,0x42,0x3E,0x02},
    ['K'] = {0x7E,0x08,0x14,0x22,0x40}, ['L'] = {0x7E,0x40,0x40,0x40,0x40},
    ['M'] = {0x7E,0x04,0x08,0x04,0x7E}, ['N'] = {0x7E,0x04,0x08,0x10,0x7E},
    ['O'] = {0x3C,0x42,0x42,0x42,0x3C}, ['P'] = {0x7E,0x12,0x12,0x12,0x0C},
    ['Q'] = {0x3C,0x42,0x52,0x22,0x5C}, ['R'] = {0x7E,0x12,0x32,0x52,0x0C},
    ['S'] = {0x24,0x4A,0x4A,0x4A,0x30}, ['T'] = {0x02,0x02,0x7E,0x02,0x02},
    ['U'] = {0x3E,0x40,0x40,0x40,0x3E}, ['V'] = {0x1E,0x20,0x40,0x20,0x1E},
    ['W'] = {0x3E,0x40,0x30,0x40,0x3E}, ['X'] = {0x62,0x14,0x08,0x14,0x62},
    ['Y'] = {0x06,0x08,0x70,0x08,0x06}, ['Z'] = {0x62,0x52,0x4A,0x46,0x42},
    ['a'] = {0x20,0x54,0x54,0x54,0x78}, ['b'] = {0x7E,0x48,0x44,0x44,0x38},
    ['c'] = {0x38,0x44,0x44,0x44,0x20}, ['d'] = {0x38,0x44,0x44,0x48,0x7E},
    ['e'] = {0x38,0x54,0x54,0x54,0x18}, ['f'] = {0x08,0x7C,0x0A,0x02,0x00},
    ['g'] = {0x18,0xA4,0xA4,0xA4,0x7C}, ['h'] = {0x7E,0x08,0x04,0x04,0x78},
    ['i'] = {0x00,0x44,0x7D,0x40,0x00}, ['j'] = {0x40,0x80,0x84,0x7D,0x00},
    ['k'] = {0x7E,0x10,0x28,0x44,0x00}, ['l'] = {0x00,0x42,0x7E,0x40,0x00},
    ['m'] = {0x7C,0x04,0x18,0x04,0x78}, ['n'] = {0x7C,0x08,0x04,0x04,0x78},
    ['o'] = {0x38,0x44,0x44,0x44,0x38}, ['p'] = {0xFC,0x24,0x24,0x24,0x18},
    ['q'] = {0x18,0x24,0x24,0x24,0xFC}, ['r'] = {0x7C,0x08,0x04,0x04,0x08},
    ['s'] = {0x48,0x54,0x54,0x54,0x24}, ['t'] = {0x04,0x3E,0x44,0x40,0x20},
    ['u'] = {0x3C,0x40,0x40,0x20,0x7C}, ['v'] = {0x1C,0x20,0x40,0x20,0x1C},
    ['w'] = {0x3C,0x40,0x30,0x40,0x3C}, ['x'] = {0x44,0x28,0x10,0x28,0x44},
    ['y'] = {0x0C,0x50,0x50,0x50,0x3C}, ['z'] = {0x44,0x64,0x54,0x4C,0x44},
    ['0'] = {0x3C,0x52,0x4A,0x46,0x3C}, ['1'] = {0x44,0x42,0x7E,0x40,0x40},
    ['2'] = {0x64,0x52,0x52,0x52,0x4C}, ['3'] = {0x24,0x42,0x4A,0x4A,0x34},
    ['4'] = {0x1E,0x10,0x10,0x7E,0x10}, ['5'] = {0x2E,0x4A,0x4A,0x4A,0x32},
    ['6'] = {0x3C,0x4A,0x4A,0x4A,0x30}, ['7'] = {0x02,0x72,0x0A,0x06,0x02},
    ['8'] = {0x34,0x4A,0x4A,0x4A,0x34}, ['9'] = {0x0C,0x52,0x52,0x52,0x3C},
    ['!'] = {0x00,0x00,0x5E,0x00,0x00}, [' '] = {0x00,0x00,0x00,0x00,0x00},
    ['.'] = {0x00,0x40,0x00,0x00,0x00}, [':'] = {0x00,0x36,0x36,0x00,0x00},
    ['-'] = {0x08,0x08,0x08,0x08,0x08}, ['/'] = {0x60,0x10,0x08,0x04,0x03},
    [','] = {0x00,0x80,0x60,0x00,0x00}, ['?'] = {0x04,0x02,0x52,0x0A,0x04},
    ['('] = {0x00,0x3C,0x42,0x00,0x00}, [')'] = {0x00,0x42,0x3C,0x00,0x00},
    ['+'] = {0x08,0x08,0x3E,0x08,0x08}, ['%'] = {0x46,0x26,0x10,0x64,0x62},
    ['\'']= {0x00,0x00,0x06,0x00,0x00}, ['"'] = {0x00,0x06,0x00,0x06,0x00},
    ['>'] = {0x40,0x20,0x10,0x20,0x40},
};

static uint32_t utf8_decode(const char **p) {
    const uint8_t *s = (const uint8_t *)*p;
    uint32_t cp;
    if (s[0] < 0x80) { cp = s[0]; *p += 1; }
    else if ((s[0] & 0xE0) == 0xC0 && s[1] != '\0' &&
             (s[1] & 0xC0) == 0x80) {
        cp = ((uint32_t)(s[0] & 0x1F) << 6) | (s[1] & 0x3F);
        *p += 2;
    } else if ((s[0] & 0xF0) == 0xE0 && s[1] != '\0' && s[2] != '\0' &&
               (s[1] & 0xC0) == 0x80 && (s[2] & 0xC0) == 0x80) {
        cp = ((uint32_t)(s[0] & 0x0F) << 12) | ((uint32_t)(s[1] & 0x3F) << 6) | (s[2] & 0x3F);
        *p += 3;
    } else if ((s[0] & 0xF8) == 0xF0 && s[1] != '\0' && s[2] != '\0' && s[3] != '\0' &&
               (s[1] & 0xC0) == 0x80 && (s[2] & 0xC0) == 0x80 && (s[3] & 0xC0) == 0x80) {
        cp = ((uint32_t)(s[0] & 0x07) << 18) | ((uint32_t)(s[1] & 0x3F) << 12) |
             ((uint32_t)(s[2] & 0x3F) << 6) | (s[3] & 0x3F);
        *p += 4;
    } else { cp = '?'; *p += 1; }
    return cp;
}

static uint8_t unicode_to_ascii(uint32_t cp) {
    if (cp < 128) return (uint8_t)cp;
    switch (cp) {
        case 0xC0: case 0xC1: case 0xC2: case 0xC3: case 0xC4: case 0xC5: return 'A';
        case 0xC6: return 'A';
        case 0xC7: return 'C';
        case 0xC8: case 0xC9: case 0xCA: case 0xCB: return 'E';
        case 0xCC: case 0xCD: case 0xCE: case 0xCF: return 'I';
        case 0xD0: return 'D';
        case 0xD1: return 'N';
        case 0xD2: case 0xD3: case 0xD4: case 0xD5: case 0xD6: case 0xD8: return 'O';
        case 0xD9: case 0xDA: case 0xDB: case 0xDC: return 'U';
        case 0xDD: return 'Y';
        case 0xE0: case 0xE1: case 0xE2: case 0xE3: case 0xE4: case 0xE5: return 'a';
        case 0xE6: return 'a';
        case 0xE7: return 'c';
        case 0xE8: case 0xE9: case 0xEA: case 0xEB: return 'e';
        case 0xEC: case 0xED: case 0xEE: case 0xEF: return 'i';
        case 0xF0: return 'd';
        case 0xF1: return 'n';
        case 0xF2: case 0xF3: case 0xF4: case 0xF5: case 0xF6: case 0xF8: return 'o';
        case 0xF9: case 0xFA: case 0xFB: case 0xFC: return 'u';
        case 0xFD: case 0xFF: return 'y';
        case 0x010C: case 0x010D: return 'C';
        case 0x010E: case 0x010F: return 'D';
        case 0x011A: case 0x011B: return 'E';
        case 0x0141: case 0x0142: return 'L';
        case 0x0143: case 0x0144: return 'N';
        case 0x0158: case 0x0159: return 'R';
        case 0x015A: case 0x015B: return 'S';
        case 0x0160: case 0x0161: return 'S';
        case 0x0164: case 0x0165: return 'T';
        case 0x016E: case 0x016F: return 'U';
        case 0x017D: case 0x017E: return 'Z';
        case 0x0104: case 0x0105: return 'A';
        case 0x0106: case 0x0107: return 'C';
        case 0x0118: case 0x0119: return 'E';
        case 0x0179: case 0x017A: case 0x017B: case 0x017C: return 'Z';
        default: return '?';
    }
}

static void draw_simple_text(uint32_t *fb, int pw, int ph,
                             int x, int y, const char *text, uint32_t color, int scale) {
    const char *p = text;
    int gi = 0;
    while (*p) {
        uint32_t cp = utf8_decode(&p);
        uint8_t ch = unicode_to_ascii(cp);
        if (ch >= sizeof(simple_font)/sizeof(simple_font[0])) { gi++; continue; }
        const uint8_t *glyph = simple_font[ch];
        for (int col = 0; col < 5; col++) {
            uint8_t bits = glyph[col];
            for (int row = 0; row < 7; row++) {
                if (bits & (1 << row)) {
                    for (int sy = 0; sy < scale; sy++)
                        for (int sx = 0; sx < scale; sx++) {
                            int px = x + (gi * 6 + col) * scale + sx;
                            int py = y + row * scale + sy;
                            if (px >= 0 && px < pw && py >= 0 && py < ph)
                                fb[py * pw + px] = color;
                        }
                }
            }
        }
        gi++;
    }
}

/* Draw Liberation UI text with the authentic decoded font when it is
 * available, falling back to the invented simple_font only when no real font
 * was recovered for the loaded source (the Amiga floppies).  This puts real
 * letterforms — including lowercase, which simple_font cannot render — on the
 * live building-interaction path instead of fabricated glyphs. */
static void lib_draw_text(uint32_t *fb, int pw, int ph,
                          int x, int y, const char *text, uint32_t color, int scale) {
    if (liberation_data.ui_font_loaded) {
        fnt_blit_text(&liberation_data.ui_font, fb, pw, ph, x, y, text,
                      color, 0u, scale);
        return;
    }
    draw_simple_text(fb, pw, ph, x, y, text, color, scale);
}

static void draw_centered(uint32_t *fb, int pw, int ph,
                          int y, const char *text, uint32_t color, int scale) {
    int len = 0;
    const char *p = text;
    while (*p) { utf8_decode(&p); len++; }
    int tw = len * 6 * scale;
    draw_simple_text(fb, pw, ph, (pw - tw) / 2, y, text, color, scale);
}

/* Keep native dungeon guidance inside the message panel. The panel is
 * narrower than the screen, so wrap at word boundaries using the same
 * six-pixel character advance as draw_simple_text. */
static void captive_draw_dungeon_message(uint32_t *fb, int w, int h,
                                         const char *text, uint32_t color) {
    enum { LEFT = 32, RIGHT = 176, TOP = 180, BOTTOM = 198, COLUMNS = 23 };
    if (!fb || !text || w < RIGHT || h < BOTTOM) return;
    char lines[2][128] = {{0}};
    const char *p = text;
    unsigned count = 0u;
    while (*p && count < 2u) {
        while (*p == ' ') ++p;
        if (!*p) break;
        const char *start = p, *end = p, *space = NULL;
        unsigned columns = 0u;
        while (*p && columns < COLUMNS) {
            if (*p == ' ') space = p;
            utf8_decode(&p);
            if ((size_t)(p - start) >= sizeof(lines[0])) break;
            end = p;
            ++columns;
        }
        if (*p && space && *p != ' ') end = space;
        if (end == start) return;
        size_t bytes = (size_t)(end - start);
        memcpy(lines[count++], start, bytes);
        p = end;
    }
    while (*p == ' ') ++p;
    if (*p && count == 2u) {
        size_t length = strlen(lines[1]);
        for (unsigned i = 0u; i < 3u && length; ++i) {
            do { --length; } while (length && (lines[1][length] & 0xC0) == 0x80);
        }
        memcpy(lines[1] + length, "...", 4u);
    }
    for (int y = TOP; y < BOTTOM; ++y)
        for (int x = LEFT; x < RIGHT; ++x)
            fb[y * w + x] = 0xFF303030u;
    for (unsigned i = 0u; i < count; ++i) {
        int length = 0;
        const char *q = lines[i];
        while (*q) { utf8_decode(&q); ++length; }
        int x = (LEFT + RIGHT - length * 6) / 2;
        int y = count == 1u ? TOP + 5 : TOP + 1 + (int)i * 8;
        draw_simple_text(fb, w, h, x, y, lines[i], color, 1);
    }
}

/* Exercise the same panel renderer used by the live dungeon. */
static bool captive_dungeon_message_layout_check(void) {
    static uint32_t pixels[CAPTIVE_ORIGINAL_WIDTH * CAPTIVE_ORIGINAL_HEIGHT];
    memset(pixels, 0, sizeof(pixels));
    captive_draw_dungeon_message(pixels, CAPTIVE_ORIGINAL_WIDTH,
        CAPTIVE_ORIGINAL_HEIGHT, "F1-F4: open droid panels to connect chips", 0xFFFFFF44u);
    bool first = false, second = false;
    for (int y = 0; y < CAPTIVE_ORIGINAL_HEIGHT; ++y) {
        for (int x = 0; x < CAPTIVE_ORIGINAL_WIDTH; ++x) {
            uint32_t pixel = pixels[y * CAPTIVE_ORIGINAL_WIDTH + x];
            if (pixel && (x < 32 || x >= 176 || y < 180 || y >= 198)) return false;
            if (pixel == 0xFFFFFF44u) {
                first |= y >= 181 && y < 188;
                second |= y >= 189 && y < 196;
            }
        }
    }
    return first && second;
}

/* Native navigation messages share the left-hand status panel. */
static void captive_draw_navigation_panel_line(uint32_t *fb, int y, const char *text,
                                               uint32_t color) {
    if (!fb || !text || y < 171 || y > 191) return;
    char line[128] = {0};
    const char *p = text, *cut = text;
    int length = 0;
    while (*p && length < 23) {
        const char *next = p;
        utf8_decode(&next);
        if ((size_t)(next - text) >= sizeof(line)) break;
        if (length == 20) cut = p;
        p = next;
        ++length;
    }
    if (*p && length >= 20) {
        size_t bytes = (size_t)(cut - text);
        memcpy(line, text, bytes);
        memcpy(line + bytes, "...", 4u);
        length = 23;
    } else {
        memcpy(line, text, (size_t)(p - text));
    }
    for (int row = y; row < y + 8; ++row)
        for (int x = 32; x < 176; ++x)
            fb[row * CAPTIVE_ORIGINAL_WIDTH + x] = 0xFF303030u;
    draw_simple_text(fb, CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT,
                     (32 + 176 - length * 6) / 2, y, line, color, 1);
}

/* The native view has no original control-bank bitmap. Keep the visible
 * buttons aligned with the same hit targets used by the input dispatcher. */
static void captive_draw_native_navigation_controls(uint32_t *fb, bool orbit, bool land) {
    static const struct {
        int x, y;
        CaptiveNavigationAction action;
        const char *label;
    } buttons[] = {
        {193, 65, CAPTIVE_NAV_ACTION_ORBIT, "7"},
        {242, 65, CAPTIVE_NAV_ACTION_LAND, "9"},
        {218, 65, CAPTIVE_NAV_ACTION_UP, "8"},
        {193, 85, CAPTIVE_NAV_ACTION_LEFT, "4"},
        {218, 85, CAPTIVE_NAV_ACTION_PYRAMID, "5"},
        {242, 85, CAPTIVE_NAV_ACTION_RIGHT, "6"},
        {193, 105, CAPTIVE_NAV_ACTION_ZOOM_OUT, "1"},
        {218, 105, CAPTIVE_NAV_ACTION_DOWN, "2"},
        {242, 105, CAPTIVE_NAV_ACTION_ZOOM_IN, "3"},
    };
    if (!fb) return;
    draw_simple_text(fb, CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT,
                     185, 45, _("NAV CONTROLS"), 0xffccccccu, 1);
    for (size_t i = 0u; i < sizeof(buttons) / sizeof(buttons[0]); ++i) {
        bool enabled = (buttons[i].action != CAPTIVE_NAV_ACTION_ORBIT || orbit) &&
                       (buttons[i].action != CAPTIVE_NAV_ACTION_LAND || land);
        uint32_t border = enabled ? 0xff887722u : 0xff404040u;
        uint32_t ink = enabled ? 0xffffff44u : 0xff777777u;
        for (int y = 0; y < 18; ++y)
            for (int x = 0; x < 18; ++x)
                fb[(buttons[i].y + y) * CAPTIVE_ORIGINAL_WIDTH + buttons[i].x + x] =
                    x == 0 || y == 0 || x == 17 || y == 17 ? border : 0xff181818u;
        draw_simple_text(fb, CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT,
                         buttons[i].x + 6, buttons[i].y + 5, buttons[i].label, ink, 1);
    }
    /* Match the disk shortcut's 24 by 20 canvas hit target. */
    for (int y = 0; y < 20; ++y)
        for (int x = 0; x < 24; ++x)
            fb[(104 + y) * CAPTIVE_ORIGINAL_WIDTH + 264 + x] =
                x == 0 || y == 0 || x == 23 || y == 19 ? 0xff887722u : 0xff181818u;
    for (int y = 0; y < 14; ++y)
        for (int x = 0; x < 14; ++x)
            if (y == 0 || y == 13 || x == 0 || x == 13 ||
                (y >= 8 && y <= 11 && x >= 3 && x <= 10) ||
                (y <= 4 && x >= 4 && x <= 9))
                fb[(107 + y) * CAPTIVE_ORIGINAL_WIDTH + 269 + x] = 0xffffff44u;
    draw_simple_text(fb, CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT,
                     183, 140, _("7 Orbit  9 Land"), 0xffccccccu, 1);
    draw_simple_text(fb, CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT,
                     183, 150, _("1/3 Zoom 5 Center"), 0xffccccccu, 1);
}

static bool captive_navigation_panel_layout_check(void) {
    static uint32_t pixels[CAPTIVE_ORIGINAL_WIDTH * CAPTIVE_ORIGINAL_HEIGHT];
    memset(pixels, 0, sizeof(pixels));
    captive_draw_navigation_panel_line(pixels, 172, "000W-016S", 0xFFFFFF44u);
    captive_draw_navigation_panel_line(pixels, 180, "PLANET BUTRE  LAND-LEV0", 0xFFFFFF44u);
    captive_draw_navigation_panel_line(pixels, 190, "Landing data unavailable for this destination", 0xFFFFFF44u);
    bool rows[3] = {false};
    for (int y = 0; y < CAPTIVE_ORIGINAL_HEIGHT; ++y) {
        for (int x = 0; x < CAPTIVE_ORIGINAL_WIDTH; ++x) {
            uint32_t pixel = pixels[y * CAPTIVE_ORIGINAL_WIDTH + x];
            if (pixel && (x < 32 || x >= 176 || y < 172 || y >= 198)) return false;
            if (pixel == 0xFFFFFF44u) {
                rows[0] |= y >= 172 && y < 179;
                rows[1] |= y >= 180 && y < 187;
                rows[2] |= y >= 190 && y < 197;
            }
        }
    }
    if (!rows[0] || !rows[1] || !rows[2]) return false;
    memset(pixels, 0, sizeof(pixels));
    captive_draw_native_navigation_controls(pixels, true, true);
    static const int centers[][2] = {
        {202, 74}, {251, 74}, {227, 74}, {202, 94}, {227, 94},
        {251, 94}, {202, 114}, {227, 114}, {251, 114}
    };
    static const CaptiveNavigationAction actions[] = {
        CAPTIVE_NAV_ACTION_ORBIT, CAPTIVE_NAV_ACTION_LAND, CAPTIVE_NAV_ACTION_UP,
        CAPTIVE_NAV_ACTION_LEFT, CAPTIVE_NAV_ACTION_PYRAMID, CAPTIVE_NAV_ACTION_RIGHT,
        CAPTIVE_NAV_ACTION_ZOOM_OUT, CAPTIVE_NAV_ACTION_DOWN, CAPTIVE_NAV_ACTION_ZOOM_IN
    };
    for (size_t i = 0u; i < sizeof(actions) / sizeof(actions[0]); ++i) {
        int x = centers[i][0], y = centers[i][1];
        if (captive_navigation_action_at(x, y) != actions[i] ||
            pixels[y * CAPTIVE_ORIGINAL_WIDTH + x - 9] != 0xff887722u) return false;
    }
    return pixels[104 * CAPTIVE_ORIGINAL_WIDTH + 264] == 0xff887722u &&
           pixels[107 * CAPTIVE_ORIGINAL_WIDTH + 269] == 0xffffff44u;
}

static bool captive_selected_planet_detail(char *detail, size_t size) {
    char planet[16];
    uint8_t level;
    bool has_level;
    if (!detail || !size ||
        !holamap_landing_label(&captive_holamap, planet, &level, &has_level)) return false;
    if (has_level)
        snprintf(detail, size, "PLANET %s  LAND-LEV%u", planet, (unsigned)level);
    else
        snprintf(detail, size, "PLANET %s", planet);
    return true;
}

static void captive_draw_selected_planet(uint32_t *framebuffer) {
    char detail[48];
    if (captive_selected_planet_detail(detail, sizeof(detail)))
        captive_draw_navigation_panel_line(framebuffer, 180, detail, 0xFFFFFF44u);
}

/* Open only with position records supplied by the dungeon runtime. */
static bool captive_native_password_open(SDL_Window *window, const GameState *gs,
                                        const CaptiveLandingEventState *event,
                                        uint16_t mission_word) {
    CaptivePasswordTables tables;
    if (!(window && gs && gs->game_type == GAME_CAPTIVE && gs->mode == STATE_GAME &&
        !gs->paused && !captive_live_session_active &&
        captive_password_dialog.result != CAPTIVE_DIALOG_OPEN &&
        captive_password_tables(captive_runtime_module, captive_runtime_module_size, &tables) &&
        captive_password_dialog_open(&captive_password_dialog, event, &tables, mission_word)))
        return false;
    if (!SDL_StartTextInput(window)) {
        memset(&captive_password_dialog, 0, sizeof(captive_password_dialog));
        return false;
    }
    return true;
}

static void captive_password_handle_key(SDL_Keycode key) {
    uint8_t input = 0u;
    if (key == SDLK_ESCAPE) input = 27u;
    else if (key == SDLK_BACKSPACE) input = 1u;
    else if (key == SDLK_RETURN || key == SDLK_KP_ENTER) input = 2u;
    (void)captive_password_dialog_key(&captive_password_dialog, input,
        (uint16_t)(captive_password_dialog.entry.length * 6u));
}

/* Password fragments use the original uppercase Latin alphabet. SDL supplies
 * the characters produced by the active keyboard layout. */
static void captive_password_handle_text(const char *text) {
    if (!text) return;
    for (const unsigned char *p = (const unsigned char *)text; *p; ++p) {
        uint8_t c = *p;
        if (c >= 'a' && c <= 'z') c = (uint8_t)(c - 'a' + 'A');
        if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == ' '))
            continue;
        (void)captive_password_dialog_key(&captive_password_dialog, c,
            (uint16_t)(captive_password_dialog.entry.length * 6u));
    }
}

/* SDL supplies characters using the active keyboard layout. Keep control
 * keys separate so a key event cannot enter the same character twice. */
static void captive_droid_name_handle_text(DroidUIState *ui, GameState *gs,
                                           const char *text) {
    if (!text) return;
    for (const unsigned char *p = (const unsigned char *)text; *p; ++p) {
        if (*p >= 32u && *p < 127u) (void)droid_ui_name_key(ui, gs, *p);
    }
}

static void captive_droid_name_sync_input(SDL_Window *window, const DroidUIState *ui,
                                         const GameState *gs, bool *active) {
    bool wanted = gs->game_type == GAME_CAPTIVE && gs->mode == STATE_INVENTORY &&
                  ui->entering_name && captive_password_dialog.result != CAPTIVE_DIALOG_OPEN;
    if (wanted && !*active) *active = SDL_StartTextInput(window);
    else if (!wanted && *active) {
        SDL_StopTextInput(window);
        *active = false;
    }
}

static void captive_password_render(uint32_t *fb, int w, int h) {
    if (captive_password_dialog.result != CAPTIVE_DIALOG_OPEN || !fb || w < 220 || h < 90)
        return;
    int left = (w - 220) / 2, top = (h - 76) / 2;
    for (int y = top; y < top + 76; ++y)
        for (int x = left; x < left + 220; ++x)
            fb[y * w + x] = y == top || y == top + 75 || x == left || x == left + 219
                ? 0xFF00CC66u : 0xFF001108u;
    draw_centered(fb, w, h, top + 8, _("ENTER PASSWORD"), 0xFF00FF66u, 1);
    draw_centered(fb, w, h, top + 28, captive_password_dialog.entry.text, 0xFFFFFFFFu, 1);
    draw_centered(fb, w, h, top + 54, _("ENTER: CONFIRM  ESC: CANCEL"), 0xFF88CC99u, 1);
}

static void captive_draw_native_route_hint(uint32_t *fb) {
    uint16_t index;
    char text[48];
    if (holamap_route_point_under_cursor(&captive_holamap, &index))
        snprintf(text, sizeof(text), _("Point %u"), (unsigned)index);
    else
        snprintf(text, sizeof(text), "%s", _("No point at cursor"));
    draw_simple_text(fb, CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT,
                     160, 130, text, 0xffffff44u, 1);
}

static void draw_rect(uint32_t *fb, int pw, int ph,
                      int x, int y, int w, int h, uint32_t color) {
    for (int py = y; py < y + h; py++) {
        if (py < 0 || py >= ph) continue;
        for (int px = x; px < x + w; px++)
            if (px >= 0 && px < pw) fb[py * pw + px] = color;
    }
}

static void captive_disk_select_slot(int slot) {
    if (slot < -1 || slot > 9) return;
    captive_disk_dialog.slot = slot;
    captive_disk_dialog.has_thumbnail = false;
    captive_disk_dialog.has_save = false;
    captive_disk_dialog.slot_exists = false;
    captive_disk_dialog.confirm_overwrite = false;
    char leaf[64], path[SAVE_DIRECTORY_MAX + 64];
    if (slot >= 0) snprintf(leaf, sizeof(leaf), "opencaptive_slot%d.sav", slot);
    else snprintf(leaf, sizeof(leaf), "opencaptive.sav");
    /* Overwrite protection concerns the destination, even when it cannot
     * be opened as a save. Check the write path before resolving legacy reads. */
    SDL_PathInfo info;
    if (save_path_for_write(app_save_directory, leaf, path, sizeof(path)) &&
        SDL_GetPathInfo(path, &info) && info.type != SDL_PATHTYPE_NONE)
        captive_disk_dialog.slot_exists = true;
    if (save_path_for_read(app_save_directory, leaf, path, sizeof(path))) {
        FILE *existing = fopen(path, "rb");
        if (existing) {
            captive_disk_dialog.slot_exists = true;
            fclose(existing);
        }
        captive_disk_dialog.has_save = save_game_is_captive(path);
        captive_disk_dialog.has_thumbnail = captive_disk_dialog.has_save &&
            save_read_thumbnail(path, captive_disk_dialog.thumbnail);
    }
}

static void captive_disk_feedback(void) {
    if (captive_audio_tables_ready && !captive_live_session_active)
        sfx_play(&sfx, SFX_BUTTON);
}

static void captive_disk_choose_slot(int slot) {
    int previous = captive_disk_dialog.slot;
    captive_disk_select_slot(slot);
    if (captive_disk_dialog.slot != previous) captive_disk_feedback();
}

static void captive_disk_step_slot(int step) {
    int index = (captive_disk_dialog.slot + 1 + step) % 11;
    if (index < 0) index += 11;
    captive_disk_choose_slot(index - 1);
}

static void captive_disk_dialog_render(uint32_t *fb, int w, int h) {
    if (!captive_disk_dialog.open) return;
    if (captive_disk_dialog.confirm_overwrite) {
        draw_rect(fb, w, h, 65, 65, 190, 65, 0xFF777777);
        draw_rect(fb, w, h, 67, 67, 186, 61, 0xFF181C24);
        draw_centered(fb, w, h, 76, _("OVERWRITE SAVE?"), 0xFFFFFF44, 1);
        draw_centered(fb, w, h, 94, _("ENTER: YES"), 0xFFFFFF44, 1);
        draw_centered(fb, w, h, 110, _("ESC: NO"), 0xFFBBBBBB, 1);
        return;
    }
    draw_rect(fb, w, h, 42, 10, 236, 180, 0xFF777777);
    draw_rect(fb, w, h, 44, 12, 232, 176, 0xFF181C24);
    draw_centered(fb, w, h, 18, captive_disk_dialog.saving ? _("SAVE GAME") : _("LOAD GAME"),
                  0xFFFFFF44, 1);
    for (int i = 0; i < 11; ++i) {
        int slot = i - 1;
        char label[32];
        if (slot < 0) snprintf(label, sizeof(label), "%s", _("QUICK SAVE"));
        else snprintf(label, sizeof(label), "%s %d", _("SLOT"), slot + 1);
        draw_simple_text(fb, w, h, 54, 35 + i * 12,
                         slot == captive_disk_dialog.slot ? ">" : " ", 0xFFFFFF44, 1);
        draw_simple_text(fb, w, h, 66, 35 + i * 12, label,
                         slot == captive_disk_dialog.slot ? 0xFFFFFF44 : 0xFFBBBBBB, 1);
    }
    if (captive_disk_dialog.has_thumbnail) {
        for (int y = 0; y < SAVE_THUMB_H; ++y)
            for (int x = 0; x < SAVE_THUMB_W; ++x)
                if (169 + x < w && 55 + y < h)
                    fb[(55 + y) * w + 169 + x] =
                        captive_disk_dialog.thumbnail[y * SAVE_THUMB_W + x];
    } else {
        draw_simple_text(fb, w, h, 175, 75,
                         captive_disk_dialog.has_save ? _("NO PREVIEW") : _("NO VALID SAVE"),
                         0xFF888888, 1);
    }
    draw_simple_text(fb, w, h, 169, 122, _("ENTER: OK"),
                     captive_disk_dialog.saving || captive_disk_dialog.has_save
                        ? 0xFFFFFF44 : 0xFF666666, 1);
    draw_simple_text(fb, w, h, 169, 136, _("ESC: CANCEL"), 0xFFBBBBBB, 1);
    draw_simple_text(fb, w, h, 169, 158, _("0-9: SLOT"), 0xFFBBBBBB, 1);
}

static const char *popup_toggle(bool value) {
    return value ? _("ON") : _("OFF");
}

static const char *popup_brightness(int value) {
    return value < 40 ? _("LOW") : (value > 60 ? _("HIGH") : _("NORMAL"));
}

static void popup_apply_cheats(GameState *gs) {
    if (!gs || gs->game_type == GAME_CAPTIVE) return;
    bool restored_health = false;
    if (runtime_popup.invulnerable) {
        for (int i = 0; i < 4; ++i) gs->droids[i].hp = gs->droids[i].hp_max;
        restored_health = true;
    }
    if (runtime_popup.infinite_energy) {
        for (int i = 0; i < 4; ++i) gs->droids[i].energy = gs->droids[i].energy_max;
    }
    /* A lethal hazard may set game-over during the same input event that was
     * processed after the popup's previous frame.  Invulnerability must undo
     * that transient transition as well as restore the droid HP. */
    if (restored_health && gs->mode == STATE_GAMEOVER)
        gs->mode = STATE_GAME;
}

static void popup_handle_event(GameState *gs, OpenCaptiveConfig *config,
                               OpenCaptiveRenderer *renderer,
                               CustomFeatures *features, const SDL_Event *event) {
    if (!event || event->type != SDL_EVENT_KEY_DOWN) return;
    SDL_Keycode key = event->key.key;
    if (key == SDLK_F10 || key == SDLK_ESCAPE) {
        runtime_popup.open = false;
        return;
    }
    if (key == SDLK_UP) {
        runtime_popup.selected = (runtime_popup.selected + POPUP_ITEMS - 1) % POPUP_ITEMS;
        return;
    }
    if (key == SDLK_DOWN) {
        runtime_popup.selected = (runtime_popup.selected + 1) % POPUP_ITEMS;
        return;
    }
    if (key != SDLK_LEFT && key != SDLK_RIGHT && key != SDLK_RETURN && key != SDLK_KP_ENTER)
        return;

    switch (runtime_popup.selected) {
        case POPUP_ENHANCED:
            config->render_mode = config->render_mode == CAPTIVE_RENDER_ENHANCED
                ? CAPTIVE_RENDER_ORIGINAL : CAPTIVE_RENDER_ENHANCED;
            break;
        case POPUP_SCANLINES: config->scanlines = !config->scanlines; break;
        case POPUP_CRT: config->crt_curvature = !config->crt_curvature; break;
        case POPUP_BILINEAR: config->bilinear = !config->bilinear; break;
        case POPUP_TEXTURE_FILTER:
            if (features) features->texture_filter = !features->texture_filter;
            liberation_texture_filter = features && features->texture_filter;
            lib3d_set_texture_filter(&lib_render, liberation_texture_filter);
            break;
        case POPUP_DYNAMIC_LIGHTING:
            if (features) features->dynamic_lighting = !features->dynamic_lighting;
            liberation_dynamic_lighting = features && features->dynamic_lighting;
            lib3d_set_dynamic_lighting(&lib_render, liberation_dynamic_lighting);
            break;
        case POPUP_BRIGHTNESS:
            config->brightness = config->brightness < 50 ? 50 :
                (config->brightness < 75 ? 75 : 25);
            break;
        case POPUP_MUSIC: music_set_enabled(&music_sys, !music_sys.enabled); break;
        case POPUP_SFX: sound_set_enabled(&sound_sys, !sound_sys.enabled); break;
        case POPUP_INVULNERABLE:
            if (gs->game_type != GAME_CAPTIVE)
                runtime_popup.invulnerable = !runtime_popup.invulnerable;
            break;
        case POPUP_INFINITE_ENERGY:
            if (gs->game_type != GAME_CAPTIVE)
                runtime_popup.infinite_energy = !runtime_popup.infinite_energy;
            break;
        case POPUP_MINIMAP:
            if (features) features->minimap = !features->minimap;
            break;
        case POPUP_REVEAL_MAP:
            if (features) features->reveal_map = !features->reveal_map;
            break;
        case POPUP_DEBUG_HUD:
            if (features) features->debug_hud = !features->debug_hud;
            break;
        case POPUP_COMPLETE_OBJECTIVE:
            /* No synthetic mission completion is permitted for Captive. */
            if (gs->game_type != GAME_CAPTIVE && gs->generators_total > 0) {
                gs->generators_destroyed = gs->generators_total;
                game_state_complete_mission(gs);
            }
            break;
        case POPUP_CLOSE: runtime_popup.open = false; break;
    }
    gs->config = *config;
    /* Keep the renderer's live mode/display state in sync with the popup.
     * The menu path already applies this after configuration changes, but
     * F10 must do it immediately while a game is running. */
    renderer_apply_display(renderer, config);
    renderer_set_effects(renderer, config->bilinear, config->scanlines,
                         config->crt_curvature,
                         config->brightness, config->contrast, config->gamma);
    popup_apply_cheats(gs);
}

static const char *popup_label(int item) {
    switch (item) {
        case POPUP_ENHANCED: return _("ENHANCED DISPLAY");
        case POPUP_SCANLINES: return _("SCANLINES");
        case POPUP_CRT: return _("CRT CURVE");
        case POPUP_BILINEAR: return _("BILINEAR");
        case POPUP_TEXTURE_FILTER: return _("TEXTURE FILTER");
        case POPUP_DYNAMIC_LIGHTING: return _("DYNAMIC LIGHTING");
        case POPUP_BRIGHTNESS: return _("BRIGHTNESS");
        case POPUP_MUSIC: return _("MUSIC");
        case POPUP_SFX: return _("SFX");
        case POPUP_INVULNERABLE: return _("GOD MODE");
        case POPUP_INFINITE_ENERGY: return _("INFINITE ENERGY");
        case POPUP_MINIMAP: return _("MINIMAP");
        case POPUP_REVEAL_MAP: return _("REVEAL MAP");
        case POPUP_DEBUG_HUD: return _("DEBUG HUD");
        case POPUP_COMPLETE_OBJECTIVE: return _("COMPLETE OBJECTIVE");
        case POPUP_CLOSE: return _("CLOSE");
        default: return "";
    }
}

static void popup_render(const GameState *gs, const CustomFeatures *features,
                         uint32_t *fb, int pw, int ph) {
    int x = 6, y = 6, w = pw - 12, h = ph - 12;
    bool compact = ph < 190;
    int row_start = y + (compact ? 20 : 29);
    int row_step = compact ? 7 : 9;
    draw_rect(fb, pw, ph, x, y, w, h, 0xFF101420);
    draw_rect(fb, pw, ph, x, y, w, 2, 0xFF55CCFF);
    draw_rect(fb, pw, ph, x, y + h - 2, w, 2, 0xFF55CCFF);
    draw_centered(fb, pw, ph, y + (compact ? 2 : 7),
                  _("RUNTIME OPTIONS"), 0xFFFFFFFF, 1);
    if (!compact)
        draw_centered(fb, pw, ph, y + 17, _("F10 OR ESC CLOSE"), 0xFF99AACC, 1);
    for (int i = 0; i < POPUP_ITEMS; i++) {
        int row_y = row_start + i * row_step;
        uint32_t color = i == runtime_popup.selected ? 0xFFFFFF44 : 0xFFCCDDEE;
        draw_simple_text(fb, pw, ph, x + 12, row_y, popup_label(i), color, 1);
        const char *value = "";
        switch (i) {
            case POPUP_ENHANCED:
                value = popup_toggle(gs->config.render_mode == CAPTIVE_RENDER_ENHANCED);
                break;
            case POPUP_SCANLINES: value = popup_toggle(gs->config.scanlines); break;
            case POPUP_CRT: value = popup_toggle(gs->config.crt_curvature); break;
            case POPUP_BILINEAR: value = popup_toggle(gs->config.bilinear); break;
            case POPUP_TEXTURE_FILTER:
                value = popup_toggle(features && features->texture_filter); break;
            case POPUP_DYNAMIC_LIGHTING:
                value = popup_toggle(features && features->dynamic_lighting); break;
            case POPUP_BRIGHTNESS: value = popup_brightness(gs->config.brightness); break;
            case POPUP_MUSIC: value = popup_toggle(music_sys.enabled); break;
            case POPUP_SFX: value = popup_toggle(sound_sys.enabled); break;
            case POPUP_INVULNERABLE: value = popup_toggle(runtime_popup.invulnerable); break;
            case POPUP_INFINITE_ENERGY: value = popup_toggle(runtime_popup.infinite_energy); break;
            case POPUP_MINIMAP: value = popup_toggle(features && features->minimap); break;
            case POPUP_REVEAL_MAP: value = popup_toggle(features && features->reveal_map); break;
            case POPUP_DEBUG_HUD: value = popup_toggle(features && features->debug_hud); break;
            case POPUP_COMPLETE_OBJECTIVE: value = _("ACTIVATE"); break;
            default: break;
        }
        draw_simple_text(fb, pw, ph, x + w - 80, row_y, value, color, 1);
    }
    if (!compact)
        draw_centered(fb, pw, ph, y + h - 10,
                      _("UP DOWN ENTER TOGGLE"), 0xFF99AACC, 1);
}

static void restore_liberation_save_state(GameState *gs_ptr,
                                          const LibSaveData *save) {
    if (!gs_ptr || !save) return;
    /* Pending police fines belong to the live interaction flow and are not
     * represented in the legacy Liberation save format.  Do not let a fine
     * from the pre-load session leak into the restored session. */
    lib_bar_fight_pending = false;
    memset(gs_ptr->droids, 0, sizeof(gs_ptr->droids));
    for (int i = 0; i < 4; i++)
        memset(gs_ptr->droids[i].body_part_hp, 255,
               sizeof(gs_ptr->droids[i].body_part_hp));
    gs_ptr->mission = (int)save->mission;
    gs_ptr->difficulty = (uint8_t)save->difficulty;
    gs_ptr->mission_seed = ((uint32_t)save->seed_hi << 16) | save->seed_lo;
    gs_ptr->gold = save->gold > (uint32_t)INT_MAX ? INT_MAX :
        (int)save->gold;
    gs_ptr->lib_inventory_count = save->shared_inventory_count > 40 ? 40 :
        save->shared_inventory_count;
    for (int i = 0; i < gs_ptr->lib_inventory_count; i++) {
        snprintf(gs_ptr->lib_inventory[i].name,
                 sizeof(gs_ptr->lib_inventory[i].name), "%s",
                 save->shared_inventory[i].name);
        gs_ptr->lib_inventory[i].item_type =
            save->shared_inventory[i].item_type;
    }
    gs_ptr->tick = save->tick;
    gs_ptr->generators_destroyed = (int)save->generators_destroyed;
    gs_ptr->generators_total = (int)save->generators_total;
    gs_ptr->reputation = save->version >= LIB_SAVE_REPUTATION_VERSION ? save->reputation : 0;
    if (save->version >= LIB_SAVE_CRIME_VERSION) {
        gs_ptr->crime_level = save->crime_level;
        gs_ptr->wanted = save->wanted;
    }
    memcpy(gs_ptr->lib_mission_complete, save->mission_complete,
           sizeof(gs_ptr->lib_mission_complete));
    for (int i = 0; i < 4 && i < save->num_droids; i++) {
        snprintf(gs_ptr->droids[i].name, sizeof(gs_ptr->droids[i].name),
                 "%s", save->droids[i].name);
        gs_ptr->droids[i].hp = save->droids[i].hp;
        gs_ptr->droids[i].hp_max = save->droids[i].hp_max;
        gs_ptr->droids[i].energy = save->droids[i].energy;
        gs_ptr->droids[i].energy_max = save->droids[i].energy_max;
        gs_ptr->droids[i].xp = save->droids[i].xp;
        if (save->version >= LIB_SAVE_SHIELD_VERSION) {
            uint8_t shield_id;
            const Item *shield = item_db_get(&item_db, save->droids[i].shield);
            if (save->droids[i].shield_hp >= 0 && shield &&
                shield->category == ITEM_SHIELD) {
                shield_id = save->droids[i].shield;
                gs_ptr->droids[i].shield = shield_id;
                gs_ptr->droids[i].shield_hp = save->droids[i].shield_hp;
            }
        }
        memset(gs_ptr->droids[i].skill_levels, 0,
               sizeof(gs_ptr->droids[i].skill_levels));
        memcpy(gs_ptr->droids[i].skill_levels, save->droids[i].skills, 8);
        if (save->version >= LIB_SAVE_SKILLS_VERSION)
            memcpy(gs_ptr->droids[i].skill_levels + 8,
                   save->droids[i].skills + 8, 2);
        for (int p = 0; p < 6; p++) {
            uint8_t id;
            if (liberation_runtime_item_id(save->droids[i].equipment[p], &id) &&
                liberation_is_armor_id(id))
                gs_ptr->droids[i].body_parts[p] = id;
        }
        for (int w = 0; w < 2; w++) {
            uint8_t id;
            if (liberation_runtime_item_id(save->droids[i].equipment[6 + w], &id) &&
                liberation_is_weapon_id(id))
                gs_ptr->droids[i].weapons[w] = id;
        }
        memcpy(gs_ptr->droids[i].items, save->droids[i].inventory,
               sizeof(gs_ptr->droids[i].items));
        for (size_t si = 0; si < sizeof(gs_ptr->droids[i].items); si++)
            if (!item_db_get(&item_db, gs_ptr->droids[i].items[si]))
                gs_ptr->droids[i].items[si] = 0;
        if (save->version >= LIB_SAVE_BODY_PART_VERSION)
            memcpy(gs_ptr->droids[i].body_part_hp, save->droids[i].body_part_hp,
                   sizeof(gs_ptr->droids[i].body_part_hp));
        droid_recalc_weapon_damage(&gs_ptr->droids[i], &item_db);
    }
    liberation_restore_nav_position(save->city_x, save->city_y,
                                    (CityDirection)save->facing);
}

static void start_liberation_session(GameState *gs_ptr) {
    if (!gs_ptr) return;
    if (gs_ptr->mission < 1) gs_ptr->mission = 1;
    gs_ptr->game_type = GAME_LIBERATION;
    gs_ptr->mode = STATE_GAME;
    /* These belong to the live session, not to the previous game or to a
     * save file.  Reset them before the prototype-only setup below so the
     * verified presentation path cannot inherit a stale dungeon/building/
     * combat state when starting another Liberation session. */
    lib_in_building = false;
    lib_in_combat = false;
    lib_in_dungeon = false;
    lib_bar_fight_pending = false;
    lib_inv_cursor = 0;
    liberation_intro_active = !skip_liberation_intro_requested &&
                              liberation_data.intro_frame.bitplanes != NULL;
    liberation_mission_menu_active = false;
    lib_mission_briefing = false;

    if (liberation_prototype_gameplay_enabled && !lib_city_generated) {
        uint16_t seed = (uint16_t)(gs_ptr->mission_seed & 0xFFFF);
        uint16_t seed_hi = (uint16_t)((gs_ptr->mission_seed >> 16) & 0xFFFF);
        if (!seed) seed = 0x1234;
        if (!seed_hi) seed_hi = 0x5678;
        citygen_generate(&lib_buildings, seed, (uint16_t)gs_ptr->mission);
        citygrid_init(&lib_grid, seed_hi, seed, gs_ptr->mission);
        citygrid_generate(&lib_grid);
        citygrid_map_buildings(&lib_grid, &lib_buildings);
        int start_x, start_y;
        if (lib_grid.entry_point >= 0 && lib_grid.entry_point < CITYGRID_CELLS) {
            start_x = lib_grid.entry_point % CITYGRID_WIDTH;
            start_y = lib_grid.entry_point / CITYGRID_WIDTH;
        } else {
            start_x = 32;
            start_y = 32;
        }
        if (start_x == 0 && start_y == 0) { start_x = 32; start_y = 32; }
        city_nav_init(&lib_nav, start_x, start_y, CITY_DIR_NORTH);
        lib3d_init(&lib_render);
        lib3d_set_texture_filter(&lib_render, liberation_texture_filter);
        lib3d_set_dynamic_lighting(&lib_render, liberation_dynamic_lighting);
        {
            static const struct { uint32_t sky, ground; uint8_t wall; } city_themes[] = {
                {0xFF4466AA, 0xFF446644, 0x20}, // blue sky, green ground
                {0xFF664422, 0xFF554433, 0x40}, // desert
                {0xFF222244, 0xFF333333, 0x30}, // industrial
                {0xFF446688, 0xFF335544, 0x50}, // coastal
                {0xFF553355, 0xFF443344, 0x28}, // twilight
                {0xFF445566, 0xFF334422, 0x38}, // forest
                {0xFF666655, 0xFF555544, 0x48}, // arid
                {0xFF334455, 0xFF223322, 0x58}, // tundra
            };
            int ti = (gs_ptr->mission - 1) % 8;
            lib_render.wall_color_base = city_themes[ti].wall;
        }
        building_interact_init(&lib_interact);
        lib_in_building = false;
        lib_bar_fight_pending = false;
        lib_combat_init(&lib_combat);
        lib_in_combat = false;
        lib_city_generated = true;
        gs_ptr->weather = (uint8_t)(seed % 3);

        plotgen_init(&lib_plot, seed);
        plotgen_generate_buildings(&lib_plot);
        plotgen_generate_names(&lib_plot);
        lib_mission_briefing = true;
    }
}

static bool load_liberation_mission_menu(void) {
    free(liberation_mission_menu_pixels);
    liberation_mission_menu_pixels = NULL;
    liberation_mission_menu_width = 0;
    liberation_mission_menu_height = 0;

    size_t size = 0;
    uint8_t *bytes = liberation_data_read(&liberation_data,
                                           LIBERATION_RESOURCE_MISSION_MENU,
                                           &size);
    AmosSprite sprite = {0};
    if (!bytes || !amos_sprite_get(bytes, size, 0, &sprite)) {
        free(bytes);
        return false;
    }
    /* The verified resource is a 320x109 composition placed at y=56.  Keep
     * malformed or incompatible data from making the later row copy write
     * past the native Liberation canvas. */
    if (sprite.width > LIBERATION_SCREEN_WIDTH ||
        sprite.height > LIBERATION_SCREEN_HEIGHT - LIBERATION_MISSION_MENU_Y) {
        free(bytes);
        return false;
    }
    size_t count = (size_t)sprite.width * sprite.height;
    uint32_t *pixels = calloc(count, sizeof(*pixels));
    bool ok = pixels && amos_sprite_decode_argb(&sprite, pixels, count);
    free(bytes);
    if (!ok) {
        free(pixels);
        return false;
    }
    liberation_mission_menu_pixels = pixels;
    liberation_mission_menu_width = sprite.width;
    liberation_mission_menu_height = sprite.height;
    return true;
}

static void lib_transfer_purchases(GameState *gs) {
    int moved = 0;
    while (moved < lib_interact.purchased_count) {
        if (gs->lib_inventory_count >= 40) break;
        snprintf(gs->lib_inventory[gs->lib_inventory_count].name,
                 sizeof(gs->lib_inventory[0].name), "%s",
                 lib_interact.purchased[moved].name);
        gs->lib_inventory[gs->lib_inventory_count].item_type =
            lib_interact.purchased[moved].item_type;
        gs->lib_inventory_count++;
        moved++;
    }
    /* Gold was debited when these were bought, so anything that does not fit
     * must stay pending rather than be discarded.  Clearing the count
     * unconditionally destroyed paid-for items once the city inventory
     * reached its 40-slot limit. */
    int remaining = lib_interact.purchased_count - moved;
    for (int i = 0; i < remaining; i++)
        lib_interact.purchased[i] = lib_interact.purchased[moved + i];
    lib_interact.purchased_count = remaining;
}

static bool all_droids_dead(const GameState *gs) {
    for (int i = 0; i < 4; i++)
        if (gs->droids[i].hp > 0) return false;
    return true;
}

/* Captive's starting health mapping is still unresolved. An uninitialized
 * party has zero health capacity and cannot be classified as defeated. */
static bool captive_party_defeated(const GameState *gs) {
    for (int i = 0; i < 4; ++i)
        if (gs->droids[i].hp_max > 0) return all_droids_dead(gs);
    return false;
}

static void liberation_handle_input(GameState *gs, const SDL_Event *event) {
    if (event->type != SDL_EVENT_KEY_DOWN) return;

    if (lib_in_building) {
        switch (event->key.key) {
            case SDLK_ESCAPE:
                building_interact_leave(&lib_interact);
                lib_transfer_purchases(gs);
                lib_in_building = false;
                if (lib_interact.fine_paid) {
                    lib_interact.fine_paid = false;
                    lib_bar_fight_pending = false;
                    gs->reputation += 15;
                    if (gs->reputation > 100) gs->reputation = 100;
                    msg_push(_("Fine paid. Rep +15"), 0xFF44FF44);
                }
                if (lib_interact.industrial_hazard) {
                    lib_interact.industrial_hazard = false;
                    int dmg = 5 + gs->mission * 2;
                    for (int di = 0; di < 4; di++)
                        if (gs->droids[di].hp > 0) {
                            droid_apply_environmental_damage(&gs->droids[di], dmg);
                        }
                    char hmsg[64];
                    snprintf(hmsg, sizeof(hmsg), _("Industrial hazard! %d damage!"), dmg);
                    msg_push(hmsg, 0xFFFF8800);
                    if (all_droids_dead(gs)) {
                        lib_combat.active = false;
                        lib_in_combat = false;
                        gs->mode = STATE_GAMEOVER;
                        return;
                    }
                }
                if (lib_interact.fine_refused) {
                    lib_interact.fine_refused = false;
                    lib_bar_fight_pending = false;
                    lib_combat_generate_encounter(&lib_combat,
                        (uint16_t)(gs->tick * 0x5E5 + 17U), gs->mission);
                    lib_in_combat = true;
                } else if (lib_interact.bar_fight) {
                    lib_interact.bar_fight = false;
                    lib_bar_fight_pending = true;
                    lib_combat_generate_encounter(&lib_combat,
                        (uint16_t)(gs->tick * 0x5E5), gs->mission);
                    lib_in_combat = true;
                    gs->reputation -= 10;
                    if (gs->reputation < -100) gs->reputation = -100;
                    msg_push(_("Bar fight! Rep -10"), 0xFFFF4444);
                }
                return;
            case SDLK_UP: {
                unsigned count = building_interact_choice_count(&lib_interact);
                if (count > 0) building_interact_choose(&lib_interact, 0);
                return;
            }
            case SDLK_DOWN: {
                unsigned count = building_interact_choice_count(&lib_interact);
                if (count > 1) building_interact_choose(&lib_interact, 1);
                return;
            }
            case SDLK_1: case SDLK_2: case SDLK_3: case SDLK_4:
            case SDLK_5: case SDLK_6: case SDLK_7: case SDLK_8:
            case SDLK_9: {
                unsigned idx = (unsigned)(event->key.key - SDLK_1);
                unsigned count = building_interact_choice_count(&lib_interact);
                if (idx < count) building_interact_choose(&lib_interact, idx);
                else if (count == 0 && lib_interact.shop_menu_active &&
                         (lib_interact.type == INTERACT_SHOP ||
                          lib_interact.type == INTERACT_BAR) &&
                         idx < lib_interact.shop.item_count) {
                    bool inventory_full = lib_interact.type == INTERACT_SHOP &&
                        (gs->lib_inventory_count < 0 ||
                         gs->lib_inventory_count >= 40 ||
                         lib_interact.purchased_count < 0 ||
                         lib_interact.purchased_count >= 20 ||
                         gs->lib_inventory_count + lib_interact.purchased_count >= 40);
                    if (inventory_full) {
                        msg_push(_("Shared inventory is full."), 0xFFFF8844);
                    } else if (building_interact_buy(&lib_interact, idx)) {
                        char buy_msg[96];
                        snprintf(buy_msg, sizeof(buy_msg),
                                 _("Purchased: %s"),
                                 lib_interact.shop.items[idx].name);
                        msg_push(buy_msg, 0xFF44FF44);
                    } else {
                        msg_push(_("Cannot buy that item."), 0xFFFF8844);
                    }
                }
                return;
            }
            case SDLK_RETURN:
            case SDLK_KP_ENTER:
            case SDLK_SPACE:
                building_interact_advance(&lib_interact);
                if (!lib_interact.active) {
                    lib_transfer_purchases(gs);
                    lib_in_building = false;
                    if (lib_interact.fine_paid) {
                        lib_interact.fine_paid = false;
                        lib_bar_fight_pending = false;
                        gs->reputation += 15;
                        if (gs->reputation > 100) gs->reputation = 100;
                        msg_push(_("Fine paid. Rep +15"), 0xFF44FF44);
                    }
                    if (lib_interact.industrial_hazard) {
                        lib_interact.industrial_hazard = false;
                        int dmg = 5 + gs->mission * 2;
                        for (int di = 0; di < 4; di++)
                            if (gs->droids[di].hp > 0) {
                                droid_apply_environmental_damage(&gs->droids[di], dmg);
                            }
                        char hmsg[64];
                        snprintf(hmsg, sizeof(hmsg), _("Industrial hazard! %d damage!"), dmg);
                        msg_push(hmsg, 0xFFFF8800);
                        if (all_droids_dead(gs)) {
                            lib_combat.active = false;
                            lib_in_combat = false;
                            gs->mode = STATE_GAMEOVER;
                            return;
                        }
                    }
                    if (lib_interact.fine_refused) {
                        lib_interact.fine_refused = false;
                        lib_bar_fight_pending = false;
                        lib_combat_generate_encounter(&lib_combat,
                            (uint16_t)(gs->tick * 0x5E5 + 17U), gs->mission);
                        lib_in_combat = true;
                    } else if (lib_interact.bar_fight) {
                        lib_interact.bar_fight = false;
                        lib_bar_fight_pending = true;
                        lib_combat_generate_encounter(&lib_combat,
                            (uint16_t)(gs->tick * 0x5E5), gs->mission);
                        lib_in_combat = true;
                        gs->reputation -= 10;
                        if (gs->reputation < -100) gs->reputation = -100;
                        msg_push(_("Bar fight! Rep -10"), 0xFFFF4444);
                    } else if (lib_interact.mission_complete) {
                        lib_interact.mission_complete = false;
                        lib_in_dungeon = true;
                        lib_dungeon_entry_x = lib_nav.cell_x;
                        lib_dungeon_entry_y = lib_nav.cell_y;
                        gs->current_level = 0;
                        map_generate_base(gs->levels, &gs->num_levels,
                                          gs->mission_seed + (uint32_t)gs->mission +
                                          (uint32_t)lib_interact.building_index * 7919);
                        gs->party_x = 1; gs->party_y = 1;
                        for (int y2 = 0; y2 < MAP_HEIGHT; y2++)
                            for (int x2 = 0; x2 < MAP_WIDTH; x2++)
                                if (gs->levels[0].cells[y2][x2].type == CELL_FLOOR) {
                                    gs->party_x = x2; gs->party_y = y2;
                                    goto found_start;
                                }
                        found_start:
                        gs->party_dir = DIR_SOUTH;
                        gs->generators_total = 0;
                        gs->generators_destroyed = 0;
                        for (int f = 0; f < gs->num_levels; f++)
                            for (int y3 = 0; y3 < MAP_HEIGHT; y3++)
                                for (int x3 = 0; x3 < MAP_WIDTH; x3++)
                                    if (gs->levels[f].cells[y3][x3].type == CELL_GENERATOR)
                                        gs->generators_total++;
                        combat_init(&creatures);
                        /* The interior is a freshly generated map, so stale
                         * puzzles from the previous one would sit at
                         * coordinates that now mean something else: their
                         * traps fired on unrelated cells and their matches
                         * swallowed the interact key in front of generators. */
                        puzzle_init(&puzzles);
                        combat_spawn_for_level_avoiding_party(
                            &creatures, &gs->levels[0], 0, gs->mission_seed, gs);
                        msg_push(_("Entered building interior"), 0xFF44AAFF);
                    }
                }
                return;
            default: return;
        }
    }

    if (lib_in_combat) {
        switch (event->key.key) {
            case SDLK_ESCAPE:
                lib_combat.active = false;
                lib_in_combat = false;
                return;
            case SDLK_1: case SDLK_2: case SDLK_3: case SDLK_4: {
                int droid_idx = (int)(event->key.key - SDLK_1);
                if (lib_combat_droid_attack(&lib_combat, gs, droid_idx)) {
                    if (lib_combat_is_over(&lib_combat, gs)) {
                        lib_in_combat = false;
                        lib_combat.active = false;
                        if (all_droids_dead(gs)) gs->mode = STATE_GAMEOVER;
                    } else {
                        lib_combat_enemy_turn(&lib_combat, gs);
                        if (lib_combat_is_over(&lib_combat, gs)) {
                            lib_in_combat = false;
                            lib_combat.active = false;
                            if (all_droids_dead(gs)) gs->mode = STATE_GAMEOVER;
                        }
                    }
                }
                return;
            }
            case SDLK_TAB:
                {
                    int combat_enemy_count = lib_combat.enemy_count;
                    if (combat_enemy_count < 0) combat_enemy_count = 0;
                    if (combat_enemy_count > LIB_COMBAT_MAX_ENEMIES)
                        combat_enemy_count = LIB_COMBAT_MAX_ENEMIES;
                    if (combat_enemy_count > 0) {
                    lib_combat.selected_target =
                        (lib_combat.selected_target + 1) % combat_enemy_count;
                    }
                }
                return;
            default: return;
        }
    }

    if (lib_nav.moving) return;

    switch (event->key.key) {
        case SDLK_W:
        case SDLK_UP:
            if (city_nav_can_move_forward(&lib_nav, &lib_grid))
                city_nav_move_forward(&lib_nav, &lib_grid);
            break;
        case SDLK_S:
        case SDLK_DOWN:
            if (city_nav_can_move_backward(&lib_nav, &lib_grid))
                city_nav_move_backward(&lib_nav, &lib_grid);
            break;
        case SDLK_A:
        case SDLK_LEFT:
            city_nav_turn_left(&lib_nav);
            break;
        case SDLK_D:
        case SDLK_RIGHT:
            city_nav_turn_right(&lib_nav);
            break;
        case SDLK_Q:
            city_nav_turn_around(&lib_nav);
            break;
        case SDLK_I:
            gs->mode = STATE_INVENTORY;
            break;
        case SDLK_1: gs->selected_droid = 0; break;
        case SDLK_2: gs->selected_droid = 1; break;
        case SDLK_3: gs->selected_droid = 2; break;
        case SDLK_4: gs->selected_droid = 3; break;
        case SDLK_M:
            if (event->key.mod & SDL_KMOD_SHIFT)
                gs->mode = STATE_CITY_MAP;
            else
                gs->map_overlay = !gs->map_overlay;
            break;
        case SDLK_F:
        case SDLK_RETURN:
        case SDLK_KP_ENTER: {
            if (gs->game_type == GAME_CAPTIVE && event->key.repeat) return;
            if (lib_nav.facing < CITY_DIR_NORTH || lib_nav.facing > CITY_DIR_WEST)
                break;
            int fwd_dx = (int[]){0,1,0,-1}[lib_nav.facing];
            int fwd_dy = (int[]){-1,0,1,0}[lib_nav.facing];
            int fx = lib_nav.cell_x + fwd_dx;
            int fy = lib_nav.cell_y + fwd_dy;
            if (custom_feat_ptr && custom_feat_ptr->fast_travel &&
                fx >= 0 && fx < 64 && fy >= 0 && fy < 64 &&
                city_nav_get_cell(&lib_grid, fx, fy) == 0x23 && gs->gold >= 50) {
                gs->gold -= 50;
                for (int ty = 0; ty < 64; ty++) {
                    for (int tx = 0; tx < 64; tx++) {
                        if (city_nav_get_cell(&lib_grid, tx, ty) != 0x0A) continue;
                        int off = ty * 64 + tx;
                        uint8_t raw_bid = lib_grid.building_ids[off];
                        if (raw_bid == 0 || raw_bid == 0xFF) continue;
                        uint8_t bid = raw_bid & 0x7F;
                        if (bid == 0 || lib_buildings.total_buildings == 0 ||
                            lib_buildings.total_buildings > CITYGEN_MAX_BUILDINGS)
                            continue;
                        int bg = (bid - 1) % lib_buildings.total_buildings;
                        if (bg >= 0 && bg < lib_buildings.total_buildings &&
                            lib_buildings.buildings[bg].type == 8) {
                            if (!city_nav_teleport(&lib_nav, tx, ty)) {
                                gs->gold += 50;
                                goto lib_interact_done;
                            }
                            taxi_flash_ttl = 15;
                            msg_push(_("Taxi: 50 gold"), 0xFFFFAA00);
                            goto lib_interact_done;
                        }
                    }
                }
                gs->gold += 50;
            } else if (city_nav_is_building_entrance(&lib_grid,
                    lib_nav.cell_x, lib_nav.cell_y)) {
                /* Point the dialogue generators at the authentic building
                 * descriptions from the currently loaded data (NULL falls back
                 * to the generic greeting). */
                liberation_descriptions_set(liberation_data.descriptions_loaded
                                            ? &liberation_data.descriptions
                                            : NULL);
                liberation_city_text_set(liberation_data.city_text_loaded
                                         ? &liberation_data.city_text
                                         : NULL);
                if (building_interact_enter(&lib_interact, &lib_grid,
                        &lib_buildings, lib_nav.cell_x, lib_nav.cell_y,
                        &gs->gold, &item_db)) {
                    if (lib_interact.type == INTERACT_POLICE)
                        building_interact_set_bar_fight(&lib_interact,
                                                        lib_bar_fight_pending);
                    building_interact_set_reputation(&lib_interact, gs->reputation);
                    lib_in_building = true;
                    lib_entrance_anim = 20;
                }
            }
            lib_interact_done:
            break;
        }
        case SDLK_B: {
            /* Crime system: break into a non-shop building */
            if (city_nav_is_building_entrance(&lib_grid,
                    lib_nav.cell_x, lib_nav.cell_y)) {
                int off = lib_nav.cell_y * 64 + lib_nav.cell_x;
                uint8_t raw_bid = lib_grid.building_ids[off];
                bool is_shop = false;
                if (raw_bid != 0 && raw_bid != 0xFF) {
                    uint8_t bid = raw_bid & 0x7F;
                    if (bid > 0 && lib_buildings.total_buildings > 0 &&
                        lib_buildings.total_buildings <= CITYGEN_MAX_BUILDINGS) {
                        int bg = (bid - 1) % lib_buildings.total_buildings;
                        if (lib_buildings.buildings[bg].type == 8)
                            is_shop = true;
                    }
                }
                if (!is_shop) {
                    gs->crime_level++;
                    if (gs->crime_level > 5) gs->crime_level = 5;
                    gs->wanted = 1;
                    /* Add a random item to liberation inventory */
                    if (gs->lib_inventory_count < 40) {
                        uint16_t item_type = (uint16_t)(1 + (gs->tick % 20));
                        snprintf(gs->lib_inventory[gs->lib_inventory_count].name,
                                 24, "STOLEN-%u", (unsigned)item_type);
                        gs->lib_inventory[gs->lib_inventory_count].item_type = item_type;
                        gs->lib_inventory_count++;
                    }
                    msg_push(_("BROKE INTO BUILDING - ITEM FOUND"), 0xFFFF4444);
                    if (gs->crime_level >= 3) {
                        msg_push(_("Police pursuit started!"), 0xFFFF0000);
                    }
                }
            }
            break;
        }
        case SDLK_E: {
            /* Enter bar mini-game at shop building entrance */
            if (city_nav_is_building_entrance(&lib_grid,
                    lib_nav.cell_x, lib_nav.cell_y)) {
                int off = lib_nav.cell_y * 64 + lib_nav.cell_x;
                uint8_t raw_bid = lib_grid.building_ids[off];
                if (raw_bid != 0 && raw_bid != 0xFF) {
                    uint8_t bid = raw_bid & 0x7F;
                    if (bid > 0 && lib_buildings.total_buildings > 0 &&
                        lib_buildings.total_buildings <= CITYGEN_MAX_BUILDINGS) {
                        int bg = (bid - 1) % lib_buildings.total_buildings;
                        if (lib_buildings.buildings[bg].type == 8) {
                            gs->bar_number = (uint8_t)(1 + (gs->tick % 10));
                            gs->bar_guesses = 3;
                            gs->mode = STATE_BAR;
                        }
                    }
                }
            }
            break;
        }
        case SDLK_F5: {
            LibSaveData save;
            LibSaveDroid sd[4];
            for (int i = 0; i < 4; i++) {
                snprintf(sd[i].name, sizeof(sd[i].name), "%s", gs->droids[i].name);
                sd[i].hp = gs->droids[i].hp;
                sd[i].hp_max = gs->droids[i].hp_max;
                sd[i].energy = gs->droids[i].energy;
                sd[i].energy_max = gs->droids[i].energy_max;
                sd[i].level = (uint8_t)xp_to_display_level(gs->droids[i].xp);
                sd[i].xp = gs->droids[i].xp;
                memcpy(sd[i].skills, gs->droids[i].skill_levels,
                       sizeof(sd[i].skills));
                for (int p = 0; p < 6; p++)
                    sd[i].equipment[p] = gs->droids[i].body_parts[p];
                for (int w = 0; w < 2; w++)
                    sd[i].equipment[6 + w] = gs->droids[i].weapons[w];
                memcpy(sd[i].inventory, gs->droids[i].items,
                       sizeof(sd[i].inventory));
                memcpy(sd[i].body_part_hp, gs->droids[i].body_part_hp,
                       sizeof(sd[i].body_part_hp));
                sd[i].shield = gs->droids[i].shield;
                sd[i].shield_hp = gs->droids[i].shield_hp;
            }
            uint16_t seed = (uint16_t)(gs->mission_seed & 0xFFFF);
            uint16_t seed_hi = (uint16_t)((gs->mission_seed >> 16) & 0xFFFF);
            uint32_t save_gold = gs->gold < 0 ? 0u : (uint32_t)gs->gold;
            lib_save_from_state(&save, seed_hi, seed,
                (uint16_t)gs->difficulty, (uint16_t)gs->mission,
                save_gold, gs->tick, &lib_nav, sd, 4);
            save.generators_destroyed = gs->generators_destroyed < 0 ? 0 :
                (gs->generators_destroyed > UINT16_MAX ? UINT16_MAX :
                 (uint16_t)gs->generators_destroyed);
            save.generators_total = gs->generators_total < 0 ? 0 :
                (gs->generators_total > UINT16_MAX ? UINT16_MAX :
                 (uint16_t)gs->generators_total);
            if (save.generators_destroyed > save.generators_total)
                save.generators_destroyed = save.generators_total;
            save.reputation = gs->reputation < -100 ? -100 :
                (gs->reputation > 100 ? 100 : (int16_t)gs->reputation);
            save.crime_level = gs->crime_level > 5 ? 5 : gs->crime_level;
            save.wanted = gs->wanted ? 1 : 0;
            memcpy(save.mission_complete, gs->lib_mission_complete,
                   sizeof(save.mission_complete));
            save.shared_inventory_count = gs->lib_inventory_count < 0 ? 0 :
                (gs->lib_inventory_count > 40 ? 40 : gs->lib_inventory_count);
            for (int i = 0; i < save.shared_inventory_count; i++) {
                snprintf(save.shared_inventory[i].name,
                         sizeof(save.shared_inventory[i].name), "%s",
                         gs->lib_inventory[i].name);
                save.shared_inventory[i].item_type = gs->lib_inventory[i].item_type;
            }
            {
                char path[SAVE_DIRECTORY_MAX + 64] = {0};
                if (!save_path_for_write(app_save_directory, "liberation.sav",
                                         path, sizeof(path)) ||
                    !lib_save_write(&save, path))
                    fprintf(stderr, "Could not write Liberation save: %s\n",
                            path[0] ? path : "liberation.sav");
            }
            break;
        }
        case SDLK_F9: {
            LibSaveData save;
            char save_path[SAVE_DIRECTORY_MAX + 64] = {0};
            if (save_path_for_read(app_save_directory, "liberation.sav",
                                   save_path, sizeof(save_path)) &&
                lib_save_read(&save, save_path)) {
                /* The save contains the mission seed, while the generated
                 * city is intentionally derived at runtime.  Rebuild that
                 * deterministic world before restoring the saved navigator;
                 * otherwise F9 could place a mission from one city into the
                 * buildings and plot state of the previous live session. */
                if (liberation_prototype_gameplay_enabled) {
                    gs->mission = (int)save.mission;
                    gs->mission_seed = ((uint32_t)save.seed_hi << 16) |
                                       save.seed_lo;
                    lib_city_generated = false;
                    start_liberation_session(gs);
                    liberation_intro_active = false;
                    liberation_mission_menu_active = false;
                    lib_mission_briefing = false;
                }
                restore_liberation_save_state(gs, &save);
            } else {
                fprintf(stderr, "Could not load Liberation save: %s\n",
                        save_path[0] ? save_path : "liberation.sav");
            }
            break;
        }
        default: break;
    }
}

static void captive_cycle_quicksave_slot(void) {
    if (!custom_feat_ptr || !custom_feat_ptr->quicksave) {
        captive_show_notice(_("Multiple quicksave slots are disabled"), 0xFFFFAA44);
        return;
    }
    quicksave_slot = (quicksave_slot + 1) % 10;
    char notice[64];
    snprintf(notice, sizeof(notice), _("Quicksave slot %d"), quicksave_slot + 1);
    captive_show_notice(notice, 0xFFFFFF44);
}

static void game_handle_input(GameState *gs, const SDL_Event *event, Automap *automap_state) {
    if (!gs || !event || gs->current_level < 0 ||
        gs->current_level >= gs->num_levels || gs->num_levels > MAX_LEVELS ||
        gs->party_x < 0 || gs->party_x >= MAP_WIDTH ||
        gs->party_y < 0 || gs->party_y >= MAP_HEIGHT ||
        gs->party_dir < DIR_NORTH || gs->party_dir > DIR_WEST ||
        gs->selected_droid < 0 || gs->selected_droid >= 4) return;
    if (event->type == SDL_EVENT_MOUSE_MOTION && custom_feat_ptr &&
        custom_feat_ptr->mouse_look && gs->mode == STATE_GAME) {
        float dx = event->motion.xrel * custom_feat_ptr->mouse_sensitivity;
        if (dx > 5.0f) (void)game_state_turn_party(gs, 1);
        else if (dx < -5.0f) (void)game_state_turn_party(gs, -1);
        return;
    }
    if (event->type != SDL_EVENT_KEY_DOWN) return;

    if (gs->game_type == GAME_CAPTIVE && event->key.key >= SDLK_F1 &&
        event->key.key <= SDLK_F4) {
        int record = droid_ui_party_record(gs, (int)(event->key.key - SDLK_F1));
        if (record < 0) return;
        gs->selected_droid = record;
        droid_ui_init(&droid_ui, gs->selected_droid);
        gs->mode = STATE_INVENTORY;
        return;
    }


    const DungeonLevel *lvl = &gs->levels[gs->current_level];
    int dx = 0, dy = 0;

    SDL_Keycode movement_key = event->key.key;
    /* The CAPPO bridge sends cursor Left/Right as keypad 4/6 in the
     * dungeon. Keep native input consistent with those original scans.
     * Keypad 7/9 remain the turn controls. */
    if (gs->game_type == GAME_CAPTIVE)
        movement_key = captive_native_dungeon_key(movement_key);
    switch (movement_key) {
        /* CAPTIVE's original help table uses the numeric keypad for the
         * dungeon viewport. Keep these distinct from the number-row droid
         * selectors: 1/3 climb only when the current cell is a ladder,
         * 2/4/6/8 move relative to facing, and 7/9 turn. */
        case SDLK_KP_1:
            if (combat_change_floor_if_clear(gs, &creatures, -1))
                stair_flash_ttl = 6;
            return;
        case SDLK_KP_3:
            if (combat_change_floor_if_clear(gs, &creatures, 1))
                stair_flash_ttl = 6;
            return;
        case SDLK_KP_2:
            dx = -(int[]){0,1,0,-1}[gs->party_dir];
            dy = -(int[]){-1,0,1,0}[gs->party_dir];
            break;
        case SDLK_KP_4:
            dx = -(int[]){0,1,0,-1}[(gs->party_dir+1)%4];
            dy = -(int[]){-1,0,1,0}[(gs->party_dir+1)%4];
            break;
        case SDLK_KP_5:
            return;
        case SDLK_KP_6:
            dx = (int[]){0,1,0,-1}[(gs->party_dir+1)%4];
            dy = (int[]){-1,0,1,0}[(gs->party_dir+1)%4];
            break;
        case SDLK_KP_7:
            (void)game_state_turn_party(gs, -1);
            return;
        case SDLK_KP_8:
            dx = (int[]){0,1,0,-1}[gs->party_dir];
            dy = (int[]){-1,0,1,0}[gs->party_dir];
            break;
        case SDLK_KP_9:
            (void)game_state_turn_party(gs, 1);
            return;
        case SDLK_W:
        case SDLK_UP:
            dx = (int[]){0,1,0,-1}[gs->party_dir];
            dy = (int[]){-1,0,1,0}[gs->party_dir];
            break;
        case SDLK_S:
        case SDLK_DOWN:
            dx = -(int[]){0,1,0,-1}[gs->party_dir];
            dy = -(int[]){-1,0,1,0}[gs->party_dir];
            break;
        case SDLK_Q:
            dx = -(int[]){0,1,0,-1}[(gs->party_dir+1)%4];
            dy = -(int[]){-1,0,1,0}[(gs->party_dir+1)%4];
            break;
        case SDLK_E:
            dx = (int[]){0,1,0,-1}[(gs->party_dir+1)%4];
            dy = (int[]){-1,0,1,0}[(gs->party_dir+1)%4];
            break;
        case SDLK_A:
        case SDLK_LEFT:
            (void)game_state_turn_party(gs, -1);
            return;
        case SDLK_D:
        case SDLK_RIGHT:
            (void)game_state_turn_party(gs, 1);
            return;
        case SDLK_M:
            if (gs->game_type == GAME_CAPTIVE && event->key.repeat) return;
            gs->map_overlay = !gs->map_overlay;
            return;
        case SDLK_I:
            droid_ui_init(&droid_ui, gs->selected_droid);
            gs->mode = STATE_INVENTORY;
            return;
        case SDLK_T:
            terminal_init(&terminal, gs->current_level);
            gs->mode = STATE_TERMINAL;
            return;
        case SDLK_1: case SDLK_2: case SDLK_3: case SDLK_4: {
            int record = droid_ui_party_record(gs, (int)(event->key.key - SDLK_1));
            if (record >= 0) gs->selected_droid = record;
            return;
        }
        case SDLK_SPACE:
            if (combat_droid_attack_with_items(gs, &creatures,
                                               gs->selected_droid, &item_db)) {
                sfx_play(&sfx, SFX_SHOOT);
                fire_flash_ttl = 3;
                if (creatures.creature_killed) {
                    sfx_play(&sfx, SFX_DEATH);
                    creature_death_flash_ttl = 5;
                    msg_push(_("Creature destroyed!"), 0xFF44AAFF);
                    creatures.creature_killed = false;
                }
                if (creatures.level_up_occurred) {
                    sfx_play(&sfx, SFX_LEVEL_UP);
                    msg_push(_("LEVEL UP!"), 0xFFFFFF00);
                    levelup_flash_ttl = 10;
                    creatures.level_up_occurred = false;
                }
                char atk_msg[64];
                snprintf(atk_msg, sizeof(atk_msg), _("Droid %d fires!"),
                         gs->selected_droid + 1);
                msg_push(atk_msg, 0xFF44FF44);
                if (all_droids_dead(gs)) gs->mode = STATE_GAMEOVER;
            }
            return;
        case SDLK_F:
        case SDLK_RETURN:
        case SDLK_KP_ENTER: {
            if (!captive_live_session_active && game_state_captive_setup_pending(gs)) {
                if (!captive_native_advance_setup(gs, &creatures, &puzzles, automap_state))
                    captive_show_notice(_("Unable to load the next dungeon phase. Press Enter to retry."),
                             0xFFFFFF44);
                return;
            }
            if (captive_request_edge_recovery(gs)) {
                if (gs->captive_runtime.return_clock.phase >= 2u &&
                    gs->captive_runtime.return_clock.phase <= 4u) {
                    if (captive_native_reenter(gs, &creatures, &puzzles, automap_state))
                        captive_show_notice(_("Dungeon reentry complete."), 0xFFFFFF44);
                    else
                        captive_show_notice(_("Unable to resume the dungeon. Pause to recover."), 0xFFFFFF44);
                    return;
                }
                captive_show_notice(_("Return point reached. Pause to recover."), 0xFFFFFF44);
                return;
            }
            const DungeonLevel *cur = &gs->levels[gs->current_level];
            // Check if on shop cell
            if (cur->cells[gs->party_y][gs->party_x].type == CELL_SHOP) {
                open_captive_shop(gs, gs->current_level);
                return;
            }
            // Try puzzle first, then general interact
            int fwd_x = (int[]){0,1,0,-1}[gs->party_dir];
            int fwd_y = (int[]){-1,0,1,0}[gs->party_dir];
            int tx = gs->party_x + fwd_x;
            int ty = gs->party_y + fwd_y;
            int face = (gs->party_dir + 2) % 4;
            {
                bool has_clipboard = false;
                for (int di = 0; di < 4; di++)
                    for (int si = 0; si < 10; si++)
                        if (gs->droids[di].items[si] == 49) has_clipboard = true;
                if (has_clipboard) {
                    char hint[64];
                    if (puzzle_get_clipboard_hint(&puzzles, gs, tx, ty, face, hint, sizeof(hint)) ||
                        puzzle_get_clipboard_hint(&puzzles, gs, gs->party_x, gs->party_y, gs->party_dir, hint, sizeof(hint)))
                        msg_push(hint, 0xFF88CCFF);
                }
            }
            {
                int16_t en_before = gs->droids[gs->selected_droid].energy;
                bool puzzle_handled =
                    captive_puzzle_interact(gs, automap_state, &puzzles, &creatures,
                        gs->party_x, gs->party_y, gs->party_dir) ||
                    captive_puzzle_interact(gs, automap_state, &puzzles, &creatures, tx, ty, face);
                if (gs->droids[gs->selected_droid].energy > en_before)
                    recharge_flash_ttl = 6;
                if (puzzle_handled) sfx_play(&sfx, SFX_BUTTON);
                if (!puzzle_handled) {
                int gen_before = gs->generators_destroyed;
                CellType cell_before = CELL_WALL;
                if (tx >= 0 && tx < MAP_WIDTH && ty >= 0 && ty < MAP_HEIGHT)
                    cell_before = gs->levels[gs->current_level].cells[ty][tx].type;
                if (cell_before == CELL_SHOP) {
                    open_captive_shop(gs, gs->current_level);
                    return;
                }
                if (gs->game_type == GAME_CAPTIVE && cell_before == CELL_DOOR &&
                    cur->cells[ty][tx].gm_source_type != UINT16_MAX &&
                    (cur->cells[ty][tx].gm_source_type & 0xFFu) == 0x22u) {
                    if (game_state_captive_open_door(gs)) {
                        sfx_play(&sfx, SFX_DOOR_OPEN);
                        door_flash_ttl = 4;
                    } else
                        captive_show_notice(_("Door cannot open from this position yet."), 0xFFFFFF44);
                    return;
                }
                combat_interact(gs, &item_db);
                if (gs->generators_destroyed > gen_before) {
                    sfx_play(&sfx, SFX_GENERATOR);
                    generator_flash_ttl = 12;
                }
                if (tx >= 0 && tx < MAP_WIDTH && ty >= 0 && ty < MAP_HEIGHT) {
                    CellType cell_after = gs->levels[gs->current_level].cells[ty][tx].type;
                    if (cell_before == CELL_DOOR_LOCKED && cell_after == CELL_FLOOR) {
                        sfx_play(&sfx, SFX_DOOR_OPEN);
                        door_flash_ttl = 4;
                    } else if (cell_before == CELL_DOOR && cell_after == CELL_FLOOR) {
                        sfx_play(&sfx, SFX_DOOR_OPEN);
                        door_flash_ttl = 4;
                    }
                }
            }}
            return;
        }
        case SDLK_F5:
        {
            if (event->key.repeat) return;
            char leaf[64], path[SAVE_DIRECTORY_MAX + 64];
            bool numbered = quicksave_slot >= 0;
            if (numbered)
                snprintf(leaf, sizeof(leaf), "opencaptive_slot%d.sav", quicksave_slot);
            else
                snprintf(leaf, sizeof(leaf), "opencaptive.sav");
            if (!save_path_for_write(app_save_directory, leaf, path, sizeof(path)) ||
                !save_game_with_thumbnail(gs, &creatures, &puzzles, path,
                    gs->game_type == GAME_CAPTIVE && gs->mode == STATE_PAUSE
                        ? pause_background : framebuffer,
                    CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT)) {
                captive_finish_dialog_io(false);
                fprintf(stderr, "Could not write Captive save\n");
                captive_show_notice(_("Could not save game"), 0xFFFF4444);
                return;
            }
            captive_finish_dialog_io(true);
            captive_show_notice(_("Game saved"), 0xFFFFFF44);
            if (custom_feat_ptr && custom_feat_ptr->cross_save) {
                if (numbered)
                    snprintf(leaf, sizeof(leaf), "opencaptive_slot%d.ocsv", quicksave_slot);
                else
                    snprintf(leaf, sizeof(leaf), "opencaptive.ocsv");
                if (!save_path_for_write(app_save_directory, leaf, path, sizeof(path)) ||
                    !cross_save_export(gs, path)) {
                    fprintf(stderr, "Could not write Captive cross-save\n");
                    captive_show_notice(_("Game saved. Cross-save export failed."), 0xFFFFAA44);
                }
            }
            return;
        }
        case SDLK_F6:
            if (!event->key.repeat) captive_cycle_quicksave_slot();
            return;
        case SDLK_F9:
        {
            if (event->key.repeat) return;
            char leaf[64], path[SAVE_DIRECTORY_MAX + 64];
            if (quicksave_slot >= 0)
                snprintf(leaf, sizeof(leaf), "opencaptive_slot%d.sav", quicksave_slot);
            else
                snprintf(leaf, sizeof(leaf), "opencaptive.sav");
            bool loaded = save_path_for_read(app_save_directory, leaf, path, sizeof(path)) &&
                captive_load_game(gs, &creatures, &puzzles, path);
            captive_finish_dialog_io(loaded);
            if (!loaded) {
                fprintf(stderr, "Could not load Captive save\n");
                captive_show_notice(_("Could not load game"), 0xFFFF4444);
                return;
            }
            restore_loaded_game_presentation(gs, &creatures, &puzzles, automap_state);
            captive_show_loaded_notice(gs);
            return;
        }
        case SDLK_F7:
            if (custom_feat_ptr) {
                custom_feat_ptr->debug_hud = !custom_feat_ptr->debug_hud;
            }
            return;
        case SDLK_F8:
            if (custom_feat_ptr) {
                custom_feat_ptr->minimap = !custom_feat_ptr->minimap;
            }
            return;
        case SDLK_KP_PLUS:
            if (custom_feat_ptr && custom_feat_ptr->speed_control) {
                custom_feat_ptr->game_speed *= 1.5f;
                if (custom_feat_ptr->game_speed > 4.0f)
                    custom_feat_ptr->game_speed = 4.0f;
            }
            return;
        case SDLK_KP_MINUS:
            if (custom_feat_ptr && custom_feat_ptr->speed_control) {
                custom_feat_ptr->game_speed /= 1.5f;
                if (custom_feat_ptr->game_speed < 0.25f)
                    custom_feat_ptr->game_speed = 0.25f;
            }
            return;
        case SDLK_PERIOD: // > stairs down
            if (combat_change_floor_if_clear(gs, &creatures, 1))
                stair_flash_ttl = 6;
            return;
        case SDLK_COMMA: // < stairs up
            if (combat_change_floor_if_clear(gs, &creatures, -1))
                stair_flash_ttl = 6;
            return;
        case SDLK_G: {
            Droid *gd = &gs->droids[gs->selected_droid];
            if (gd->hp <= 0) return;
            /* One grenade per press: auto-repeat would throw the whole
             * stock while the key is held. */
            if (event->key.repeat) return;
            if (!combat_throw_grenade(gs, &creatures, &item_db)) {
                msg_push(_("No grenades!"), 0xFFFF4444);
                return;
            }
            sfx_play(&sfx, SFX_GENERATOR);
            msg_push(_("Grenade thrown!"), 0xFFFF8800);
            return;
        }
        case SDLK_H:
            help_return_mode = STATE_GAME;
            gs->mode = STATE_HELP;
            return;
        case SDLK_PAGEUP:
            if (msg_scroll_offset < msg_history_count - MSG_LOG_SIZE)
                msg_scroll_offset++;
            return;
        case SDLK_PAGEDOWN:
            if (msg_scroll_offset > 0) msg_scroll_offset--;
            return;
        default: return;
    }

    /* A failed setup handoff leaves the party on its trigger. Moving away
     * would lose the retry condition and strand the current phase. */
    if (!captive_live_session_active && game_state_captive_setup_pending(gs)) return;
    if (gs->move_cooldown > 0) return;

    // Try to move
    int nx = gs->party_x + dx;
    int ny = gs->party_y + dy;
    if (nx >= 0 && nx < MAP_WIDTH && ny >= 0 && ny < MAP_HEIGHT) {
        if (captive_native_dungeon_present(gs) &&
            !game_state_captive_party_has_power(gs)) {
            bool active = false;
            for (unsigned i = 0u; i < 4u; ++i)
                active |= game_state_captive_droid_active(&gs->droids[i]);
            captive_show_notice(active ? _("Out of power. Use a battery in the droid panel.")
                                       : _("Connect a droid chip to move."), 0xFFFFAA44);
            return;
        }
        if (captive_native_dungeon_present(gs)) {
            int end_x, end_y;
            game_state_captive_step_endpoint(gs, nx, ny, &end_x, &end_y);
            if (combat_cell_occupied(&creatures, gs->current_level, nx, ny) ||
                combat_cell_occupied(&creatures, gs->current_level, end_x, end_y)) {
                captive_show_notice(_("Passage occupied."), 0xFFFFAA44);
                return;
            }
        }
        CellType cell = lvl->cells[ny][nx].type;
        if (game_state_move_party_guarded(gs, dx, dy, puzzle_destination_occupied, &creatures)) {
            {
                int total_weight = 0;
                int leg_damage = 0;
                for (int di = 0; di < 4; di++) {
                    Droid *dd = &gs->droids[di];
                    if (gs->game_type == GAME_CAPTIVE
                            ? !game_state_captive_droid_active(dd) : dd->hp <= 0) continue;
                    if (dd->energy > 0) dd->energy--;
                    for (int si = 0; si < 10; si++)
                        if (dd->items[si] != 0) total_weight += 2;
                    for (int w = 0; w < 2; w++)
                        if (dd->weapons[w] != 0) total_weight += 3;
                    if (dd->body_part_hp[4] < 128) leg_damage++;
                    if (dd->body_part_hp[5] < 128) leg_damage++;
                }
                uint32_t cd = 2 + (uint32_t)(total_weight / 20) + (uint32_t)(leg_damage / 2);
                if (cd > CAPTIVE_MOVE_COOLDOWN_MAX) cd = CAPTIVE_MOVE_COOLDOWN_MAX;
                gs->move_cooldown = cd;
                if (captive_native_dungeon_present(gs) &&
                    !game_state_captive_party_has_power(gs))
                    captive_show_notice(_("Out of power. Use a battery in the droid panel."), 0xFFFFAA44);
            }
            puzzle_check_party_step_guarded(&puzzles, gs, puzzle_destination_occupied, &creatures);
            /* A floor event can relocate the party and reveal another area. */
            if (gs->game_type == GAME_CAPTIVE && automap_state)
                automap_restore_captive(automap_state, gs);
            if (gs->mode == STATE_GAMEOVER) return;
            if (!captive_live_session_active && game_state_captive_setup_pending(gs)) {
                if (captive_native_advance_setup(gs, &creatures, &puzzles, automap_state))
                    return;
                captive_show_notice(_("Unable to load the next dungeon phase. Press Enter to retry."),
                         0xFFFFFF44);
                /* The old map remains active for retry. Do not collect items
                 * or trigger further cell effects at the handoff waypoint. */
                return;
            }
            /* A teleporter may move the party while resolving the step.
             * All post-movement effects must use the actual landing cell,
             * not the cell that triggered the move. */
            int landed_x = gs->party_x;
            int landed_y = gs->party_y;
            if (gs->game_type == GAME_CAPTIVE && !captive_live_session_active) {
                bool orbit_available = captive_native_landing_orbit_available(gs);
                captive_update_landing_recovery(gs, &creatures, orbit_available);
                if (captive_isolated_landing)
                    captive_show_notice(_("No passage available. Pause to return."), 0xFFFFFF44);
            }
            CellType landed_cell =
                gs->levels[gs->current_level].cells[landed_y][landed_x].type;
            {
                MapCell *step_cell =
                    &gs->levels[gs->current_level].cells[landed_y][landed_x];
                if (step_cell->item_id > 0) {
                    Droid *d = &gs->droids[gs->selected_droid];
                    for (int si = 0; si < 10; si++) {
                        if (d->items[si] == 0) {
                            d->items[si] = step_cell->item_id;
                            char pickup_msg[64];
                            snprintf(pickup_msg, sizeof(pickup_msg),
                                     _("Droid %d picked up item"), gs->selected_droid + 1);
                            msg_push(pickup_msg, 0xFF44AAFF);
                            sfx_play(&sfx, SFX_PICKUP);
                            step_cell->item_id = 0;
                            break;
                        }
                    }
                }
            }
            if (landed_cell == CELL_PIT) {
                for (int di = 0; di < 4; di++) {
                    if (gs->droids[di].hp > 0) {
                        int dmg = 5 + (gs->current_level * 2);
                        droid_apply_environmental_damage(&gs->droids[di], dmg);
                    }
                }
                msg_push(_("Fell into a pit!"), 0xFFFF4444);
                sfx_play(&sfx, SFX_HIT);
                if (gs->game_type == GAME_CAPTIVE ? captive_party_defeated(gs)
                                                 : all_droids_dead(gs))
                    gs->mode = STATE_GAMEOVER;
            } else if (landed_cell == CELL_PRESSURE_PLATE) {
                msg_push(_("Click!"), 0xFFAAAA44);
                sfx_play(&sfx, SFX_DOOR_OPEN);
            }
            sfx_play(&sfx, SFX_STEP);
        } else if (gs->game_type == GAME_CAPTIVE && gs->captive_runtime_active &&
                   cell == CELL_DOOR && lvl->cells[ny][nx].gm_source_type != UINT16_MAX &&
                   (lvl->cells[ny][nx].gm_source_type & 0xFFu) == 0x22u) {
            captive_show_notice(_("Face the door and press Enter, or click it to open."), 0xFFFFFF44);
        } else if (cell == CELL_DOOR_LOCKED) {
            sfx_play(&sfx, SFX_DOOR_LOCKED);
        } else if (gs->game_type == GAME_CAPTIVE && !captive_live_session_active &&
                   gs->captive_gm_cx == 2u &&
                   nx == gs->captive_setup_x && ny == gs->captive_setup_y &&
                   combat_cell_occupied(&creatures, gs->current_level, nx, ny)) {
            captive_show_notice(captive_can_abandon_dungeon(gs)
                ? _("Setup destination occupied. Wait or abandon landing from Pause.")
                : _("Setup destination occupied."), 0xFFFFFF44);
        }
    }
}

/* Render the same live dungeon behind the game view and the droid panel. */
static void captive_render_dungeon_view(const GameState *gs, const TextureAtlas *atlas,
    const uint32_t *hud, CaptiveRenderMode mode, uint32_t *pixels) {
    size_t count = CAPTIVE_ORIGINAL_WIDTH * CAPTIVE_ORIGINAL_HEIGHT;
    if (hud) memcpy(pixels, hud, count * sizeof(*pixels));
    else memset(pixels, 0, count * sizeof(*pixels));
    int camera_x, camera_y;
    captive_view_display_origin(gs, &camera_x, &camera_y);
    CaptiveViewWindow view;
    captive_view_window_build_at(gs, camera_x, camera_y, &view);
    if (mode == CAPTIVE_RENDER_ORIGINAL)
        viewport_render_original_descriptors(&view, atlas, pixels,
            CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
    else
        viewport_render(&view, atlas, pixels,
            CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
    viewport_render_creatures_at(gs, &creatures, atlas, pixels,
        CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT, camera_x, camera_y,
        mode == CAPTIVE_RENDER_ORIGINAL);
}

static bool captive_check_panel_backdrop(const GameState *gs, const TextureAtlas *atlas,
    const uint32_t *hud, CaptiveRenderMode mode) {
    static uint32_t first[CAPTIVE_ORIGINAL_WIDTH * CAPTIVE_ORIGINAL_HEIGHT];
    static uint32_t second[CAPTIVE_ORIGINAL_WIDTH * CAPTIVE_ORIGINAL_HEIGHT];
    GameState *turned = malloc(sizeof(*turned));
    if (!turned) return false;
    *turned = *gs;
    turned->party_dir = (Direction)((gs->party_dir + 1) % 4);
    captive_render_dungeon_view(gs, atlas, hud, mode, first);
    captive_render_dungeon_view(turned, atlas, hud, mode, second);
    bool changed = memcmp(first, second, sizeof(first)) != 0;
    free(turned);
    return changed;
}

/* Exercise the blocked-door feedback on a copy of the live dungeon. */
static bool captive_check_door_feedback(const GameState *original) {
    GameState *probe = malloc(sizeof(*probe));
    if (!probe) return false;
    *probe = *original;
    probe->mode = STATE_GAME;
    probe->paused = false;
    probe->move_cooldown = 0u;
    probe->captive_gm_cx = 0u;
    probe->selected_droid = 0;
    probe->droids[0].hp_max = probe->droids[0].hp = 1;
    probe->droids[0].energy_max = probe->droids[0].energy = 10;
    static const int dx[] = {0, 1, 0, -1}, dy[] = {-1, 0, 1, 0};
    int direction = -1;
    for (int d = 0; d < 4; ++d) {
        int x = probe->party_x + dx[d], y = probe->party_y + dy[d];
        if (x >= 0 && x < MAP_WIDTH && y >= 0 && y < MAP_HEIGHT &&
            !puzzle_destination_occupied(&creatures, probe->current_level, x, y)) {
            direction = d;
            MapCell *door = &probe->levels[probe->current_level].cells[y][x];
            door->type = CELL_DOOR;
            door->captive_code = 0x10u;
            door->gm_source_type = 0x22u;
            door->flags &= 0x7fu;
            break;
        }
    }
    char notice[sizeof(captive_save_notice)];
    memcpy(notice, captive_save_notice, sizeof(notice));
    uint32_t color = captive_save_notice_color;
    uint64_t until = captive_save_notice_until;
    bool ok = direction >= 0;
    if (ok) {
        probe->party_dir = (Direction)direction;
        SDL_Event input = {0};
        input.type = SDL_EVENT_KEY_DOWN;
        input.key.key = SDLK_W;
        game_handle_input(probe, &input, NULL);
        ok = probe->party_x == original->party_x && probe->party_y == original->party_y &&
             strcmp(captive_save_notice, _("Face the door and press Enter, or click it to open.")) == 0;
    }
    memcpy(captive_save_notice, notice, sizeof(notice));
    captive_save_notice_color = color;
    captive_save_notice_until = until;
    free(probe);
    return ok;
}

int main(int argc, char *argv[]) {
    static char default_data_path[512];
    get_default_data_path(default_data_path, sizeof(default_data_path));

    OpenCaptiveConfig config = {
        .platform = CAPTIVE_PLATFORM_DOS,
        .render_mode = CAPTIVE_RENDER_ORIGINAL,
        .renderer_backend = 0,
        .data_path = default_data_path,
        .scale_factor = 3,
        .window_width = 1280,
        .window_height = 800,
        .vsync = true,
        .integer_scaling = true,
        .brightness = 50,
        .contrast = 50,
        .gamma = 50,
        .master_volume = 80,
        .fps_limit = 60,
    };
    CustomFeatures custom;
    custom_features_defaults(&custom);
    Automap automap_state;
    automap_init(&automap_state);
    ReplaySystem replay;
    replay_init(&replay);
    const char *replay_output_path = "opencaptive.ocrp";

    GameType requested_game = GAME_CAPTIVE;
    bool start_directly = false;
    bool show_liberation_mission_menu_requested = false;
    bool captive_emulator_requested = false;
    bool captive_dungeon_requested = false;
    bool captive_native_route_check_requested = false;
    bool captive_flight_sweep_requested = false;
    uint16_t captive_native_additional_route_index = 0u;
    int captive_audit_seed = -1;
    bool captive_native_flow_check_requested = false;
    bool captive_continue_check_requested = false;
    bool captive_runtime_map_import_requested = false;
    bool captive_native_handoff_imported = false;
    bool captive_dos_ds_segment_explicit = false;
    const char *lang_override = NULL;
    const char *verify_data = NULL;
    const char *capture_frame_path = NULL;
    bool capture_failed = false;
    const char *dos_vga_dump_path = NULL;
    const char *dos_vga_output_path = NULL;
    const char *captive_dos_dump_path = NULL;
    const char *expected_frame_path = NULL;
    const char *actual_frame_path = NULL;
    int compare_rect[4] = {0};
    int compare_actual_rect[4] = {0};
    bool compare_rect_set = false;
    int exit_status = 0;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            printf(
                "OpenCaptive v%d.%d.%d by Daniel Nylander\n"
                "A reimplementation of Captive (1990) and Liberation: Captive 2 (1993)\n\n"
                "Usage: opencaptive [options]\n\n"
                "Options:\n"
                "  --help, -h            Show this help message\n"
                "  --version, -v         Show version information\n"
                "  --data <path>         Set game data directory\n"
                "  --data-dir <path>     Alias for --data\n"
                "  --enhanced            Enable enhanced 3D renderer\n"
                "  --platform <name>     Set playable Captive platform: dos\n"
                "  --scale <n>           Window scale factor (1-5, default 3)\n"
                "  --resolution <WxH>    Window resolution (e.g. 1920x1080)\n"
                "  --fullscreen          Start in fullscreen mode\n"
                "  --vsync               Enable vertical sync (default)\n"
                "  --no-vsync            Disable vertical sync\n"
                "  --scanlines           Enable CRT scanline effect\n"
                "  --crt                 Enable CRT curvature effect\n"
                "  --bilinear            Enable bilinear texture filtering\n"
                "  --integer-scaling     Enable integer scaling (default)\n"
                "  --no-integer-scaling  Disable integer scaling\n"
                "  --fps <n>             FPS limit: 0 (unlimited), 30, 60, 120\n"
                "  --brightness <n>      Brightness 0-100 (default 50)\n"
                "  --contrast <n>        Contrast 0-100 (default 50)\n"
                "  --game <name>         Start game directly: captive, liberation\n"
                "  --captive-dungeon    Enter a native Captive dungeon generated by the GM.EXE port\n"
                "  --captive-emulator   Launch the original Captive in DOSBox-X (use --data <CAPTIVE.BAT dir>)\n"
                "  --captive-authentic  Alias for --captive-emulator\n"
                "  --lang <code>         Language: en, sv, de, fr, es, it, etc.\n"
                "  --scan-data           Scan and verify all supported game data\n"
                "  --scan-game-data      Alias for --scan-data\n\n"
                "Custom features:\n"
                "  --all-features        Enable all custom features\n"
                "  --hd-upscale          HD texture upscaling (xBRZ)\n"
                "  --upscale-factor <n>  Upscale factor: 2, 3, or 4 (default 2)\n"
                "  --widescreen          Widescreen viewport\n"
                "  --quicksave           Multi-slot quicksave (F5/F6/F9)\n"
                "  --minimap             Persistent minimap overlay (F8 toggle)\n"
                "  --mouse-look          FPS-style mouse control\n"
                "  --debug-hud           Debug overlay (F7 toggle)\n"
                "  --reverb              Audio reverb effect\n"
                "  --hq-midi             Apply the enhanced MIDI output filter\n"
                "  --automap             Remember visited cells\n"
                "  --dynamic-lighting    Distance-based lighting\n"
                "  --speed <n>           Game speed multiplier (default 1.0)\n"
                "  --fast-travel         Enable fast travel in cities\n"
                "  --replay-record       Record inputs to opencaptive.ocrp\n"
                "  --replay-output <f>  Replay output file for recording\n"
                "  --replay-play <file>  Play back a recorded replay\n"
                "  --cross-save-export   Enable portable save export\n"
                "  --features-config <f> Load features from config file\n\n"
                "  --verify-data <name>  Verify data by SHA-256: captive, liberation, all\n\n"
                "  --capture-frame <ppm> Save one unscaled native game frame, then exit\n\n"
                "  --captive-route-check Verify native Mission 0001 navigation through LAND\n"
                "  --captive-flight-sweep Verify all native flight routes\n"
                "  --captive-route-43-check Verify the second native landing route\n"
                "  --captive-route-index-check N Verify an additional native route\n"
                "  --captive-audit-seed N  Set navigation seed for a route audit\n\n"
                "  --captive-flow-check  Drive the real menu-to-dungeon input path and save/load\n\n"
                "  --captive-continue-check  Verify Continue from a prior native dungeon save\n\n"
                "  --extract-dos-vga <dump> <ppm>  Extract a 320x200 DOS VGA reference frame\n\n"
                "  --captive-dos-dump <dump>  Decode/reload a real DOSBox-X CAPPO memory image\n"
                "  --captive-dos-ds <hex>     CAPPO data segment for the dump (default 0E3F)\n"
                "  --captive-dos-source-bank <hex>  CAPPO source-bank segment (default 0824)\n"
                "  --captive-import-runtime-map  Import a validated live dungeon map into native state\n\n"
                "  --compare-frames <expected> <actual>  Compare two native PPM frames\n"
                "  --compare-frames-rect <expected> <actual> <x> <y> <w> <h>\n"
                "                         Compare one native frame rectangle exactly\n\n"
                "  --compare-frames-regions <expected> <actual> <ex> <ey> <ax> <ay> <w> <h>\n"
                "                         Compare same-sized regions at independent offsets\n\n"
                "  --skip-intro          Skip Liberation's original intro (automation only)\n\n"
                "  --show-liberation-mission-menu\n"
                "                         Show the verified original Liberation menu (automation only)\n\n"
                "Game data:\n"
                "  Place original Captive game files (or ZIP archives containing them)\n"
                "  in the data directory. Default location:\n"
#ifdef _WIN32
                "    <install dir>\\data\n"
#else
                "    ~/.opencaptive\n"
#endif
                "  ZIP files are read transparently.\n",
                OPENCAPTIVE_VERSION_MAJOR, OPENCAPTIVE_VERSION_MINOR,
                OPENCAPTIVE_VERSION_PATCH);
            return 0;
        } else if (strcmp(argv[i], "--version") == 0 || strcmp(argv[i], "-v") == 0) {
            printf("OpenCaptive v%d.%d.%d by Daniel Nylander\n",
                   OPENCAPTIVE_VERSION_MAJOR, OPENCAPTIVE_VERSION_MINOR,
                   OPENCAPTIVE_VERSION_PATCH);
            return 0;
        } else if ((strcmp(argv[i], "--data") == 0 ||
                    strcmp(argv[i], "--data-dir") == 0) && i + 1 < argc) {
            config.data_path = argv[++i];
        } else if (strcmp(argv[i], "--enhanced") == 0) {
            config.render_mode = CAPTIVE_RENDER_ENHANCED;
        } else if (strcmp(argv[i], "--platform") == 0 && i + 1 < argc) {
            const char *platform = argv[++i];
            if (strcmp(platform, "dos") == 0) config.platform = CAPTIVE_PLATFORM_DOS;
            else {
                fprintf(stderr, "Unsupported Captive platform: %s (only dos is playable)\n",
                        platform);
                return 2;
            }
        } else if (strcmp(argv[i], "--scale") == 0 && i + 1 < argc) {
            if (!parse_int_option(argv[++i], 1, 5, &config.scale_factor)) {
                fprintf(stderr, "--scale must be an integer from 1 to 5\n");
                return 2;
            }
            /* Keep the command-line scale meaningful even though the
             * settings menu now supplies an explicit default window size.
             * A later --resolution still overrides this, as expected for
             * command-line options processed from left to right. */
            config.window_width = CAPTIVE_ORIGINAL_WIDTH * config.scale_factor;
            config.window_height = CAPTIVE_ORIGINAL_HEIGHT * config.scale_factor;
            if (config.window_width < 640) config.window_width = 640;
            if (config.window_height < 400) config.window_height = 400;
        } else if (strcmp(argv[i], "--resolution") == 0 && i + 1 < argc) {
            int rw = 0, rh = 0;
            if (parse_resolution_option(argv[++i], &rw, &rh)) {
                config.window_width = rw;
                config.window_height = rh;
            } else {
                fprintf(stderr, "--resolution must be WxH (e.g. 1920x1080, min 320x200)\n");
                return 2;
            }
        } else if (strcmp(argv[i], "--fullscreen") == 0) {
            config.fullscreen = true;
        } else if (strcmp(argv[i], "--vsync") == 0) {
            config.vsync = true;
        } else if (strcmp(argv[i], "--no-vsync") == 0) {
            config.vsync = false;
        } else if (strcmp(argv[i], "--difficulty") == 0 && i + 1 < argc) {
            int d = atoi(argv[++i]);
            if (d >= 0 && d <= 2) cmd_difficulty = d;
        } else if (strcmp(argv[i], "--scanlines") == 0) {
            config.scanlines = true;
        } else if (strcmp(argv[i], "--crt") == 0) {
            config.crt_curvature = true;
        } else if (strcmp(argv[i], "--bilinear") == 0) {
            config.bilinear = true;
        } else if (strcmp(argv[i], "--integer-scaling") == 0) {
            config.integer_scaling = true;
        } else if (strcmp(argv[i], "--no-integer-scaling") == 0) {
            config.integer_scaling = false;
        } else if (strcmp(argv[i], "--fps") == 0 && i + 1 < argc) {
            if (!parse_int_option(argv[++i], 0, 120, &config.fps_limit) ||
                (config.fps_limit != 0 && config.fps_limit != 30 &&
                 config.fps_limit != 60 && config.fps_limit != 120)) {
                fprintf(stderr, "--fps must be one of 0, 30, 60 or 120\n");
                return 2;
            }
        } else if (strcmp(argv[i], "--brightness") == 0 && i + 1 < argc) {
            if (!parse_int_option(argv[++i], 0, 100, &config.brightness)) {
                fprintf(stderr, "--brightness must be an integer from 0 to 100\n");
                return 2;
            }
        } else if (strcmp(argv[i], "--contrast") == 0 && i + 1 < argc) {
            if (!parse_int_option(argv[++i], 0, 100, &config.contrast)) {
                fprintf(stderr, "--contrast must be an integer from 0 to 100\n");
                return 2;
            }
        } else if (strcmp(argv[i], "--hd-upscale") == 0) {
            custom.hd_upscale = true;
        } else if (strcmp(argv[i], "--upscale-factor") == 0 && i + 1 < argc) {
            if (!parse_int_option(argv[++i], 2, 4, &custom.upscale_factor)) {
                fprintf(stderr, "--upscale-factor must be an integer from 2 to 4\n");
                return 2;
            }
            custom.hd_upscale = true;
        } else if (strcmp(argv[i], "--widescreen") == 0) {
            custom.widescreen = true;
        } else if (strcmp(argv[i], "--quicksave") == 0) {
            custom.quicksave = true;
        } else if (strcmp(argv[i], "--minimap") == 0) {
            custom.minimap = true;
        } else if (strcmp(argv[i], "--mouse-look") == 0) {
            custom.mouse_look = true;
        } else if (strcmp(argv[i], "--debug-hud") == 0) {
            custom.debug_hud = true;
        } else if (strcmp(argv[i], "--reverb") == 0) {
            custom.audio_reverb = true;
        } else if (strcmp(argv[i], "--hq-midi") == 0) {
            custom.hq_midi = true;
        } else if (strcmp(argv[i], "--automap") == 0) {
            custom.automap = true;
        } else if (strcmp(argv[i], "--dynamic-lighting") == 0) {
            custom.dynamic_lighting = true;
        } else if (strcmp(argv[i], "--speed") == 0 && i + 1 < argc) {
            if (!parse_float_option(argv[++i], &custom.game_speed)) {
                fprintf(stderr, "--speed must be a finite positive number\n");
                return 2;
            }
            custom.speed_control = true;
        } else if (strcmp(argv[i], "--fast-travel") == 0) {
            custom.fast_travel = true;
            custom.speed_control = true;
        } else if (strcmp(argv[i], "--replay-record") == 0) {
            custom.replay_record = true;
            replay.recording = true;
        } else if (strcmp(argv[i], "--replay-output") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "--replay-output requires a file path\n");
                return 2;
            }
            replay_output_path = argv[++i];
            custom.replay_record = true;
            replay.recording = true;
        } else if (strcmp(argv[i], "--replay-play") == 0 && i + 1 < argc) {
            if (replay_load(&replay, argv[++i])) {
                custom.replay_playback = true;
            } else {
                fprintf(stderr, "Failed to load replay: %s\n", argv[i]);
                return 2;
            }
        } else if (strcmp(argv[i], "--cross-save-export") == 0) {
            custom.cross_save = true;
        } else if (strcmp(argv[i], "--features-config") == 0 && i + 1 < argc) {
            custom_features_load(&custom, argv[++i]);
        } else if (strcmp(argv[i], "--all-features") == 0) {
            custom.hd_upscale = true;
            custom.quicksave = true;
            custom.minimap = true;
            custom.debug_hud = true;
            custom.audio_reverb = true;
            custom.hq_midi = true;
            custom.automap = true;
            custom.dynamic_lighting = true;
            custom.speed_control = true;
            custom.texture_filter = true;
        } else if (strcmp(argv[i], "--game") == 0 && i + 1 < argc) {
            const char *game = argv[++i];
            if (strcmp(game, "captive") == 0) {
                requested_game = GAME_CAPTIVE;
                start_directly = true;
            } else if (strcmp(game, "liberation") == 0) {
                requested_game = GAME_LIBERATION;
                start_directly = true;
            } else {
                fprintf(stderr, "Unknown game: %s (expected captive or liberation)\n", game);
                return 2;
            }
        } else if (strcmp(argv[i], "--captive-dungeon") == 0) {
            requested_game = GAME_CAPTIVE;
            start_directly = true;
            captive_dungeon_requested = true;
        } else if (strcmp(argv[i], "--captive-flight-sweep") == 0) {
            requested_game = GAME_CAPTIVE;
            start_directly = true;
            captive_flight_sweep_requested = true;
        } else if (strcmp(argv[i], "--captive-route-check") == 0) {
            requested_game = GAME_CAPTIVE;
            start_directly = true;
            captive_native_route_check_requested = true;
        } else if (strcmp(argv[i], "--captive-route-43-check") == 0) {
            requested_game = GAME_CAPTIVE;
            start_directly = true;
            captive_native_additional_route_index = 43u;
        } else if (strcmp(argv[i], "--captive-route-index-check") == 0 && i + 1 < argc) {
            int index;
            if (!parse_int_option(argv[++i], 1, 150, &index)) {
                fprintf(stderr, "Route index must be from 1 to 150\n");
                return 2;
            }
            requested_game = GAME_CAPTIVE;
            start_directly = true;
            captive_native_additional_route_index = (uint16_t)index;
        } else if (strcmp(argv[i], "--captive-audit-seed") == 0 && i + 1 < argc) {
            if (!parse_int_option(argv[++i], 0, 65535, &captive_audit_seed)) {
                fprintf(stderr, "Audit seed must be from 0 to 65535\n");
                return 2;
            }
        } else if (strcmp(argv[i], "--captive-flow-check") == 0) {
            requested_game = GAME_CAPTIVE;
            captive_native_flow_check_requested = true;
        } else if (strcmp(argv[i], "--captive-continue-check") == 0) {
            requested_game = GAME_CAPTIVE;
            captive_continue_check_requested = true;
        } else if (strcmp(argv[i], "--captive-emulator") == 0 ||
                   strcmp(argv[i], "--captive-authentic") == 0) {
            requested_game = GAME_CAPTIVE;
            start_directly = true;
            captive_emulator_requested = true;
        } else if (strcmp(argv[i], "--scan-data") == 0 ||
                   strcmp(argv[i], "--scan-game-data") == 0) {
            verify_data = "all";
        } else if (strcmp(argv[i], "--verify-data") == 0 && i + 1 < argc) {
            verify_data = argv[++i];
            if (strcmp(verify_data, "captive") != 0 &&
                strcmp(verify_data, "liberation") != 0 &&
                strcmp(verify_data, "all") != 0) {
                fprintf(stderr, "Unknown data set: %s (expected captive, liberation or all)\n", verify_data);
                return 2;
            }
        } else if (strcmp(argv[i], "--capture-frame") == 0 && i + 1 < argc) {
            capture_frame_path = argv[++i];
        } else if (strcmp(argv[i], "--extract-dos-vga") == 0 && i + 2 < argc) {
            dos_vga_dump_path = argv[++i];
            dos_vga_output_path = argv[++i];
        } else if (strcmp(argv[i], "--captive-dos-dump") == 0 && i + 1 < argc) {
            captive_dos_dump_path = argv[++i];
            requested_game = GAME_CAPTIVE;
            start_directly = true;
        } else if (strcmp(argv[i], "--captive-import-runtime-map") == 0) {
            captive_runtime_map_import_requested = true;
        } else if (strcmp(argv[i], "--captive-dos-ds") == 0 && i + 1 < argc) {
            char *end = NULL;
            unsigned long value = strtoul(argv[++i], &end, 16);
            if (!end || *end != '\0' || value > UINT16_MAX) {
                fprintf(stderr, "--captive-dos-ds must be a 16-bit hexadecimal segment\n");
                return 2;
            }
            captive_dos_ds_segment = (uint16_t)value;
            captive_dos_ds_segment_explicit = true;
        } else if (strcmp(argv[i], "--captive-dos-source-bank") == 0 && i + 1 < argc) {
            char *end = NULL;
            unsigned long value = strtoul(argv[++i], &end, 16);
            if (!end || *end != '\0' || value > UINT16_MAX) {
                fprintf(stderr, "--captive-dos-source-bank must be a 16-bit hexadecimal segment\n");
                return 2;
            }
            captive_dos_source_bank_segment = (uint16_t)value;
        } else if (strcmp(argv[i], "--compare-frames") == 0 && i + 2 < argc) {
            expected_frame_path = argv[++i];
            actual_frame_path = argv[++i];
        } else if (strcmp(argv[i], "--compare-frames-rect") == 0 && i + 6 < argc) {
            expected_frame_path = argv[++i];
            actual_frame_path = argv[++i];
            for (int field = 0; field < 4; ++field) {
                if (!parse_int_option(argv[++i], field < 2 ? 0 : 1, INT_MAX,
                                      &compare_rect[field])) {
                    fprintf(stderr, "Comparison rectangle must use integer x y width height\n");
                    return 2;
                }
            }
            memcpy(compare_actual_rect, compare_rect, sizeof(compare_rect));
            compare_rect_set = true;
        } else if (strcmp(argv[i], "--compare-frames-regions") == 0 && i + 8 < argc) {
            expected_frame_path = argv[++i];
            actual_frame_path = argv[++i];
            int values[6] = {0};
            for (int field = 0; field < 6; ++field) {
                if (!parse_int_option(argv[++i], field < 4 ? 0 : 1, INT_MAX,
                                      &values[field])) {
                    fprintf(stderr, "Comparison regions must use integer x y x y width height\n");
                    return 2;
                }
            }
            compare_rect[0] = values[0]; compare_rect[1] = values[1];
            compare_actual_rect[0] = values[2]; compare_actual_rect[1] = values[3];
            compare_rect[2] = compare_actual_rect[2] = values[4];
            compare_rect[3] = compare_actual_rect[3] = values[5];
            compare_rect_set = true;
        } else if (strcmp(argv[i], "--lang") == 0 && i + 1 < argc) {
            lang_override = argv[++i];
        } else if (strcmp(argv[i], "--skip-intro") == 0) {
            skip_liberation_intro_requested = true;
        } else if (strcmp(argv[i], "--show-liberation-mission-menu") == 0) {
            requested_game = GAME_LIBERATION;
            start_directly = true;
            show_liberation_mission_menu_requested = true;
        } else {
            fprintf(stderr, "Unknown option: %s\n", argv[i]);
            return 2;
        }
    }

    if (captive_audit_seed >= 0 && !captive_native_additional_route_index && !captive_flight_sweep_requested) {
        fprintf(stderr, "Audit seed requires a route check or flight sweep\n");
        return 2;
    }

    /* A frame capture is a headless game operation, not a launcher screenshot.
     * Keep the convenient `--capture-frame path` form equivalent to the
     * explicit Captive invocation while preserving an explicit --game choice
     * for Liberation captures. */
    if (capture_frame_path && !start_directly) {
        requested_game = GAME_CAPTIVE;
        start_directly = true;
    }

    if (dos_vga_dump_path)
        return write_dos_vga_reference(dos_vga_dump_path, dos_vga_output_path) ? 0 : 1;
    if (expected_frame_path)
        return compare_ppm_frames(expected_frame_path, actual_frame_path,
                                  compare_rect_set ? compare_rect : NULL,
                                  compare_rect_set ? compare_actual_rect : NULL);

    if (captive_emulator_requested)
        return captive_emulator_launch(config.data_path) ? 0 : 1;

    if (captive_dos_dump_path) {
        captive_dos_memory = load_captive_dos_dump(captive_dos_dump_path);
        if (!captive_dos_memory) return 1;
        captive_dos_memory_active = true;
        struct stat dump_stat;
        if (stat(captive_dos_dump_path, &dump_stat) == 0)
            captive_dos_dump_mtime_ns = captive_dos_dump_stamp(&dump_stat);
        printf("Loaded caller-supplied CAPPO DOSBox-X memory image (DS=%04X source-bank=%04X)\n",
               captive_dos_ds_segment, captive_dos_source_bank_segment);
    }

    if (verify_data) {
        DataVFS verify_vfs;
        LiberationData verify_liberation = {0};
        bool vfs_ok = vfs_init(&verify_vfs, config.data_path);
        bool ok = vfs_ok;
        bool check_captive = strcmp(verify_data, "liberation") != 0;
        bool check_liberation = strcmp(verify_data, "captive") != 0;
        if (check_captive) {
            bool dos_valid = vfs_ok && validate_data_path(&verify_vfs);
            bool amiga_valid = vfs_ok && captive_amiga_data_verify(&verify_vfs);
            printf("Captive source media: DOS=%s Amiga=%s\n",
                   dos_valid ? "verified" : "not verified",
                   amiga_valid ? "verified/RNC" : "not verified");
            ok = ok && (dos_valid || amiga_valid);
        }
        if (check_liberation) {
            bool valid = vfs_ok && liberation_data_open(&verify_liberation, &verify_vfs);
            printf("Liberation data: %s\n", valid ? "verified" : "not verified");
            if (valid) {
                bool intro_pixels = liberation_frame_matches_ppm_sha256(
                    &verify_liberation.intro_frame, 320, 162,
                    "c65df735ccd785dee5cbe118c3f51153f270f6260411d3e04c6ca278b2d6fab3");
                bool city_pixels = liberation_frame_matches_ppm_sha256(
                    &verify_liberation.city_frame, 320, 167,
                    "b7c326d1cdd36bb3574b33add3d68cff9739e7a5e339d800f44af3c79f510bb1");
                printf("Liberation presentation: intro=%s/%s city=%s/%s\n",
                       verify_liberation.intro_frame.bitplanes ? "decoded" : "unavailable",
                       verify_liberation.intro_script.bytes ? "SCPT" : "no-SCPT",
                       verify_liberation.city_frame.bitplanes ? "decoded" : "unavailable",
                       verify_liberation.city_script.bytes ? "SCPT" : "no-SCPT");
                printf("Liberation first-frame pixels: intro=%s city=%s\n",
                       intro_pixels ? "verified" : "not verified",
                       city_pixels ? "verified" : "not verified");
                valid = valid && intro_pixels && city_pixels;
            }
            liberation_data_close(&verify_liberation);
            ok = ok && valid;
        }
        vfs_free(&verify_vfs);
        return ok ? 0 : 1;
    }

    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO)) {
        fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }
    if (!save_paths_init(app_save_directory, sizeof(app_save_directory))) {
        const char *override = getenv("OPEN_CAPTIVE_SAVE_DIR");
        if (override && override[0]) {
            fprintf(stderr, "Could not initialize requested OpenCaptive save directory: %s\n",
                    SDL_GetError());
            SDL_Quit();
            return 1;
        }
        /* Saves remain usable from the working directory if the platform
         * preference directory cannot be resolved. */
        app_save_directory[0] = '\0';
        fprintf(stderr, "Could not resolve OpenCaptive save directory: %s\n",
                SDL_GetError());
    }

    i18n_init(lang_override);

    if (config.window_width <= 0 || config.window_height <= 0) {
        config.window_width = CAPTIVE_ORIGINAL_WIDTH * config.scale_factor;
        config.window_height = CAPTIVE_ORIGINAL_HEIGHT * config.scale_factor;
        if (config.window_width < 640) config.window_width = 640;
        if (config.window_height < 400) config.window_height = 400;
    }

    OpenCaptiveRenderer renderer = {0};
    if (!renderer_init(&renderer, &config)) {
        fprintf(stderr, "Failed to initialize renderer\n");
        SDL_Quit();
        return 1;
    }
#if defined(__APPLE__) && TARGET_OS_OSX
    macos_localize_menus();
#endif

    // State
    StartMenu menu = {0};
    sync_menu_from_config(&menu, &config, &custom, true, true);
    liberation_texture_filter = custom.texture_filter;
    liberation_dynamic_lighting = custom.dynamic_lighting;

    /* GameState owns every generated dungeon level.  Keeping it automatic
     * here can exhaust the default Windows main-thread stack before the
     * renderer has even started. */
    static GameState gs;
    game_state_init(&gs, GAME_CAPTIVE, 1);
    if (captive_audit_seed >= 0) gs.mission_seed = (uint32_t)captive_audit_seed;
    captive_holamap_reset(&gs);
    gs.config = config;
    gs.difficulty = (uint8_t)cmd_difficulty;

    // Virtual filesystem
    DataVFS vfs;
    vfs_init(&vfs, config.data_path);
    captive_load_navigation_points(&vfs);
    /* Diagnostic entry points start outside the menu, but need the same
     * authenticated energy as a normal native session. Keep audit seeds. */
    captive_apply_starting_energy(&gs);
    if (captive_dos_memory_active && !captive_dos_ds_segment_explicit) {
        uint16_t runtime_ds = 0;
        if (captive_find_navigation_runtime_segment(
                captive_dos_memory, DOS_VGA_MEMORY_SIZE, &runtime_ds)) {
            captive_dos_ds_segment = runtime_ds;
            printf("Resolved supplied CAPPO navigation segment from authenticated point and callback tables: DS:%04X\n",
                   runtime_ds);
        }
    }
    captive_holamap_reset(&gs);

    {
        struct stat st;
        if (config.data_path && stat(config.data_path, &st) != 0) {
            menu.show_setup_popup = true;
        }
    }

    // Audio
    sound_init(&sound_sys, (uint32_t)custom.audio_sample_rate);
    sound_set_reverb(&sound_sys, custom.audio_reverb, custom.reverb_amount);
    music_init(&music_sys, &sound_sys, &vfs, custom.audio_sample_rate,
               custom.hq_midi);
    apply_menu_audio(&menu);
    cdda_init(&cdda_player, &sound_sys);
    speech_init(&speech_sys, &sound_sys);

    // Items and SFX
    item_db_init(&item_db);
    sfx_init(&sfx, &sound_sys);
    // Texture atlas
    TextureAtlas atlas = {0};
    uint32_t *hud_bg = NULL;
    uint32_t *shop_bg = NULL;
    bool textures_loaded = false;
    if (config.data_path) {
        textures_loaded = reload_captive_assets(&atlas, &vfs, &hud_bg, &shop_bg);
    }

    // Intro animation (loaded on demand)
    ANMAnimation intro_anim = {0};
    bool intro_loaded = false;
    int intro_frame = 0;
    uint32_t intro_last_tick = 0;

    /* Keep command-line launches deterministic and useful for scripts and
     * desktop shortcuts.  The original HUD and intro are decoded from media;
     * do not seed the former generated dungeon beneath them. */
    if (start_directly && requested_game == GAME_CAPTIVE) {
        if (!validate_data_path(&vfs)) {
            show_missing_data_dialog_diag(config.data_path, vfs.num_zips);
            capture_failed = capture_frame_path != NULL;
        } else if (!textures_loaded) {
            /* The startup hash set is a fast identity gate.  The renderer
             * still needs every decoded PL5 surface before attaching a live
             * emulator session. */
            show_missing_data_dialog_diag(config.data_path, vfs.num_zips);
            capture_failed = capture_frame_path != NULL;
        } else {
            /* Interactive Captive renders natively, reading assets straight
             * from the VFS (zip/ADF/ISO) without extracting them. The original
             * DOS runtime is a separate manual/diagnostic launch and is never
             * started by OpenCaptive. */
            gs.game_type = GAME_CAPTIVE;
            music_play_for_game(&gs, MUSIC_BASE);
            /* game_state_init() starts at the menu.  A direct command-line
             * launch must make the same state transition as selecting
             * Captive in the menu; without this the prepared mission was
             * hidden behind the start screen. */
            if (captive_dungeon_requested) {
                /* Start at the same recovered Mission 0001 GM handoff used by
                 * native LAND. Keep this headless verifier on the supported
                 * game route instead of the unrelated mission-only defaults. */
                if (!game_state_new_captive_mission_with_gm_params(
                        &gs, 1, 0, 0, 2, 0)) {
                    fprintf(stderr,
                            "Captive Mission 0001 GM dungeon generation failed\n");
                    capture_failed = capture_frame_path != NULL;
                } else {
                    combat_init(&creatures);
                    if (!combat_import_captive_gm_entities(&gs, &creatures)) {
                        fprintf(stderr,
                                "Captive Mission 0001 GM entity import failed\n");
                        capture_failed = capture_frame_path != NULL;
                        gs.mode = STATE_MENU;
                    } else {
                        puzzle_init(&puzzles);
                        /* Optional scripted native dungeon keys for headless
                         * verification; F5/F9 also exercise save-resume. */
                        const char *moves = getenv("CAPTIVE_MOVES");
                        if (moves) {
                            for (; *moves; ++moves) {
                                SDL_Keycode k = 0;
                                switch (*moves) {
                                    case 'w': k = SDLK_W; break;
                                    case 's': k = SDLK_S; break;
                                    case 'a': k = SDLK_A; break;
                                    case 'd': k = SDLK_D; break;
                                    case '2': k = SDLK_KP_2; break;
                                    case '4': k = SDLK_KP_4; break;
                                    case '6': k = SDLK_KP_6; break;
                                    case '8': k = SDLK_KP_8; break;
                                    case '7': k = SDLK_KP_7; break;
                                    case '9': k = SDLK_KP_9; break;
                                    case 'f': k = SDLK_F5; break;
                                    case 'l': k = SDLK_F9; break;
                                    default: break;
                                }
                                if (k) {
                                    /* Scripted inputs represent separate
                                     * player presses; let the native move
                                     * cooldown elapse between them. */
                                    while (gs.move_cooldown > 0)
                                        game_state_tick_move_cooldown(&gs);
                                    int previous_x = gs.party_x;
                                    int previous_y = gs.party_y;
                                    Direction previous_dir = gs.party_dir;
                                    SDL_Event move_event = {0};
                                    move_event.type = SDL_EVENT_KEY_DOWN;
                                    move_event.key.key = k;
                                    game_handle_input(&gs, &move_event, &automap_state);
                                    printf("CAPTIVE_MOVES %c: party=(%d,%d)->(%d,%d), direction=%d->%d\n",
                                           *moves, previous_x, previous_y,
                                           gs.party_x, gs.party_y,
                                           previous_dir, gs.party_dir);
                                }
                            }
                        }
                    }
                }
            } else if (captive_dos_memory_active &&
                       captive_runtime_map_import_requested) {
                /* Prefer importing a complete, validated original dungeon
                 * handoff into the native simulation. Navigation captures
                 * still use the raw runtime renderer and cannot masquerade
                 * as a dungeon. */
                if (game_state_new_captive_dos_handoff_at(
                        &gs, captive_dos_memory, DOS_VGA_MEMORY_SIZE,
                        captive_dos_ds_segment)) {
                    captive_dos_memory_active = false;
                    captive_native_handoff_imported = true;
                    captive_landed_reference_active = false;
                    combat_init(&creatures);
                    bool gm_entities_loaded =
                        combat_import_captive_gm_entities(&gs, &creatures);
                    puzzle_init(&puzzles);
                    printf("Imported structurally validated CAPPO dungeon handoff into native state (%d GM creatures%s)\n",
                           creatures.num_creatures,
                           gm_entities_loaded ? " loaded" : " unavailable");
                } else if (game_state_new_captive_dos_snapshot(
                               &gs, captive_dos_memory, DOS_VGA_MEMORY_SIZE,
                               captive_dos_ds_segment)) {
                    captive_dos_memory_active = false;
                    captive_native_handoff_imported = true;
                    captive_landed_reference_active = false;
                    combat_init(&creatures);
                    bool gm_entities_loaded =
                        combat_import_captive_gm_entities(&gs, &creatures);
                    puzzle_init(&puzzles);
                    bool gm_provenance_verified =
                        gs.levels[0].cells[0][0].gm_source_type != UINT16_MAX;
                    printf("Imported validated live CAPPO dungeon map from authenticated DS:%04X into native state; GM map provenance %s, %d GM creatures%s\n",
                           captive_dos_ds_segment,
                           gm_provenance_verified ? "verified" : "unresolved",
                           creatures.num_creatures,
                           gm_entities_loaded ? " loaded" : " unavailable");
                } else {
                    config.render_mode = CAPTIVE_RENDER_ORIGINAL;
                    captive_landed_reference_active = false;
                    gs.mode = STATE_GAME;
                }
            } else if (captive_dos_memory_active) {
                /* The plain --captive-dos-dump path is a pixel-parity
                 * diagnostic. Keep its original CAPPO frame renderer active;
                 * native map import is an explicit separate experiment. */
                config.render_mode = CAPTIVE_RENDER_ORIGINAL;
                captive_landed_reference_active = false;
                gs.mode = STATE_GAME;
            } else if (capture_frame_path) {
                /* A capture must begin at the same original navigation state
                 * as a normal Captive launch.  The previous shortcut forced
                 * the landed dungeon checkpoint here, which made
                 * --capture-frame contradict the actual startup sequence and
                 * hid the holomap controls from verification. */
                config.render_mode = CAPTIVE_RENDER_ORIGINAL;
                captive_landed_reference_active = false;
                captive_holamap_reset(&gs);
                gs.mode = STATE_HOLAMAP;
            } else {
                /* Captive's verified startup destination is the navigation
                 * view.  The original runtime does not drop the player into
                 * a dungeon before the mission/planet selection surface has
                 * been shown. */
                captive_holamap_reset(&gs);
                gs.mode = STATE_HOLAMAP;
            }
            if (captive_dungeon_requested) {
                printf("Starting native Captive dungeon (GM.EXE-compatible generator)\n");
            } else if (captive_native_handoff_imported) {
                printf("Starting native Captive dungeon from validated CAPPO map\n");
            } else if (captive_dos_memory_active) {
                printf("Starting Captive from supplied CAPPO runtime snapshot\n");
            } else {
                printf("Starting Captive navigation view\n");
            }
        }
    } else if (start_directly && requested_game == GAME_LIBERATION) {
        if (!liberation_data_open(&liberation_data, &vfs)) {
            show_missing_liberation_data_dialog(config.data_path);
            capture_failed = capture_frame_path != NULL;
        } else {
            load_liberation_mission_menu();
            lib_city_generated = false;
            start_liberation_session(&gs);
            if (show_liberation_mission_menu_requested) {
                liberation_intro_active = false;
                liberation_mission_menu_active = liberation_mission_menu_pixels != NULL;
            }
            printf("Starting verified Liberation presentation\n");

            {
                /* Audio tracks are located by content hash through the VFS,
                 * never by filename: a file only becomes game audio if its
                 * SHA-256 matches the verified CD32 disc. */
                unsigned cdda_loaded = 0;
                for (unsigned ti = 0; ti < LIBERATION_CDDA_TRACK_COUNT; ti++) {
                    const char *want = liberation_cdda_track_sha256(ti);
                    if (!want) continue;
                    size_t tsize = 0;
                    uint8_t *tdata = vfs_find_sha256(&vfs, want, &tsize);
                    if (!tdata) continue;
                    if (tsize <= UINT32_MAX &&
                        cdda_load_track_raw(&cdda_player, ti, tdata,
                                            (uint32_t)tsize))
                        cdda_loaded++;
                    free(tdata);
                }
                if (cdda_loaded > 0)
                    printf("CDDA: loaded %u verified audio tracks from CD32 disc image\n",
                           cdda_loaded);
            }
        }
    }

    custom_feat_ptr = &custom;
    if (custom.mouse_look && gs.game_type != GAME_CAPTIVE)
        SDL_SetWindowRelativeMouseMode(renderer.window, true);

    bool running = true;
    bool droid_name_text_active = false;
    if (capture_failed) {
        running = false;
        exit_status = 1;
    }
    if (captive_flight_sweep_requested) {
        bool sweep_ok = captive_native_flight_sweep(&gs, &creatures, &puzzles);
        if (!sweep_ok) fprintf(stderr, "Native flight sweep failed\n");
        running = false;
        exit_status = sweep_ok ? 0 : 1;
    }
    if (captive_native_route_check_requested) {
        bool route_ok = captive_native_route_check(
            &gs, &automap_state, &creatures, &puzzles);
        if (!route_ok)
            fprintf(stderr, "Native Mission 0001 route check failed\n");
        running = false;
        exit_status = route_ok ? 0 : 1;
    }
    if (captive_native_additional_route_index) {
        bool route_ok = captive_native_additional_route_check(
            &gs, &automap_state, &creatures, &puzzles, captive_native_additional_route_index, &atlas);
        if (route_ok && captive_native_additional_route_index == 1u) {
            GameState *invalid = malloc(sizeof(*invalid));
            route_ok = invalid && gs.mode == STATE_GAME && gs.captive_runtime_active &&
                captive_native_setup_route_valid(&gs);
            if (route_ok) {
                *invalid = gs;
                invalid->captive_gm_ax ^= 1u;
                restore_loaded_game_presentation(invalid, &creatures, &puzzles, NULL);
                route_ok = invalid->mode == STATE_PAUSE && invalid->paused &&
                    invalid->captive_route_index == gs.captive_route_index &&
                    captive_event_pause &&
                    captive_event_pause_position == CAPTIVE_PAUSE_RUNTIME_FAILURE;
                if (route_ok) {
                    *invalid = gs;
                    invalid->captive_route_index = 0u;
                    invalid->captive_navigation_snapshot.valid = false;
                    invalid->captive_saved_orbit_valid = false;
                    invalid->captive_gm_cx = 0u;
                    invalid->captive_gm_ax = UINT16_MAX;
                    restore_loaded_game_presentation(invalid, &creatures, &puzzles, NULL);
                    route_ok = invalid->mode == STATE_PAUSE && invalid->paused &&
                        captive_event_pause &&
                        captive_event_pause_position == CAPTIVE_PAUSE_RUNTIME_FAILURE;
                }
            }
            free(invalid);
        }
        if (!route_ok)
            fprintf(stderr, "Native point %u route check failed\n", captive_native_additional_route_index);
        running = false;
        exit_status = route_ok ? 0 : 1;
    }
    SDL_Event event;
    float native_map_wheel_remainder = 0.0f;
    float captive_disk_wheel_remainder = 0.0f;
    GameStateMode native_map_wheel_mode = STATE_MENU;
    unsigned captive_flow_check_stage = 0;
    uint8_t captive_flow_saved_probe_slot = 0u;
    int captive_flow_dungeon_probe_record = -1;
    int captive_flow_dungeon_probe_x = -1, captive_flow_dungeon_probe_y = -1;
    uint16_t captive_flow_dungeon_probe_discovery = 0u;
    static CaptiveDungeonRuntime captive_flow_probe_runtime;
    static DungeonLevel captive_flow_probe_level;
    bool captive_flow_help_orbit_checked = false;
    bool captive_flow_retarget_checked = false;
    uint16_t captive_flow_retarget_index = UINT16_MAX;
    uint16_t captive_flow_retarget_mask = 0u;
    uint16_t captive_flow_retarget_game_mask = 0u;
    bool captive_flow_focus_checked = false;
    uint32_t captive_flow_focus_tick = 0u;
    uint64_t captive_flow_disk_resume_floor = 0u;
    int captive_flow_pause_saved_dir = 0;
    int captive_flow_pause_saved_slot = -1;
    int captive_flow_pause_previous_slot = -1;
    uint16_t captive_flow_expected_browse = 0u;
    uint16_t captive_flow_expected_click = 0u;
    bool captive_flow_click_checked = false;
    Holamap captive_flow_before_browse;
    CaptiveDosNavigationState captive_flow_saved_navigation = {0};
    uint16_t captive_flow_saved_discovery = 0u;
    uint8_t captive_flow_saved_focus = 0u;
    static uint32_t captive_flow_pause_frame[CAPTIVE_ORIGINAL_WIDTH * CAPTIVE_ORIGINAL_HEIGHT];
    uint64_t captive_flow_check_start_ms = SDL_GetTicks();
    uint64_t captive_flow_timeout_ms = 120000u;
    const char *flow_timeout = getenv("OPEN_CAPTIVE_FLOW_TIMEOUT_SECONDS");
    if (flow_timeout && *flow_timeout) {
        char *end = NULL;
        unsigned long seconds = strtoul(flow_timeout, &end, 10);
        if (end != flow_timeout && !*end && seconds >= 1u && seconds <= 3600u)
            captive_flow_timeout_ms = (uint64_t)seconds * 1000u;
    }
    uint64_t captive_flow_check_cancel_start_ms = 0u;
    uint64_t captive_flow_cancel_generation = 0u;
    uint64_t captive_flow_help_generation = 0u;
    uint32_t captive_flow_popup_tick = 0u;
    uint32_t captive_flow_resume_tick = 0u;
    uint64_t captive_flow_resume_ms = 0u;
    uint64_t captive_flow_move_attempt_ms = 0u;
    CaptiveNavigationFlight captive_flow_saved_flight = {0};
    uint8_t captive_flow_flight_view_scale = 0u;
    int captive_flow_check_saved_x = -1;
    Direction captive_flow_pause_direction = DIR_NORTH;
    int captive_flow_check_saved_y = -1;
    int captive_flow_check_next_x = -1, captive_flow_check_next_y = -1;
    SDL_Keycode captive_flow_check_reverse_key = 0;
    int captive_flow_disk_slot = -1;
    int captive_flow_previous_slot = -1;
    int captive_flow_pause_slot = -1;
    int captive_flow_pause_x = 0, captive_flow_pause_y = 0;
    bool captive_flow_previous_quicksave = false;
    int captive_flow_check_entry_x = -1;
    int captive_flow_check_entry_y = -1;
    int captive_flow_power_x = -1, captive_flow_power_y = -1;
    int16_t captive_flow_saved_energy[4] = {0};
    int16_t captive_flow_saved_energy_max[4] = {0};
    uint32_t captive_flow_check_orbit_x = 0u;
    uint32_t captive_flow_check_orbit_y = 0u;
    uint64_t captive_flow_disk_open_ms = 0u;
    int captive_flow_disk_initial_slot = -1;
    unsigned captive_flow_check_iris_index = 0;
    unsigned captive_flow_check_droid = 0;
    CaptiveNavigationAction native_pan_held = CAPTIVE_NAV_ACTION_NONE;
    uint64_t native_pan_next_ms = 0;
    GameStateMode native_pan_mode = STATE_MENU;
    uint64_t native_pan_keyboard_next_ms = 0u;
    CaptiveNavigationAction native_dungeon_held = CAPTIVE_NAV_ACTION_NONE;
    uint64_t native_keyboard_next_ms = 0u;
    uint64_t native_turn_next_ms = 0u;
    uint64_t native_dungeon_next_ms = 0;
    uint64_t native_input_generation = captive_input_reset_generation;
    bool native_wait_for_key_release = false;
    bool native_navigation_focus_lost = false;
    int native_droid_drag_slot = -1;
    bool native_navigation_minimized = false;
    uint64_t native_probe_focus_check_ms = 0u;
    CaptiveNavigationReveal native_probe_focus_before = {0};
    float native_mouse_turn_remainder = 0.0f;
    HolamapDrag native_map_drag = {0};
    GameStateMode native_map_drag_mode = STATE_HOLAMAP;
    static const char *const captive_flow_check_names[4] = {
        "BOSSE", "ANNA", "ERIK", "LIV"
    };

    while (running) {
        uint64_t frame_started = SDL_GetTicks();
        if (gs.mode != STATE_PAUSE) captive_abandon_confirmation = false;
        if (captive_native_flow_check_requested ||
            captive_continue_check_requested) {
            uint64_t elapsed = frame_started - captive_flow_check_start_ms;
            if (elapsed > captive_flow_timeout_ms) {
                fprintf(stderr, "Native Captive flow check timed out at stage %u\n",
                        captive_flow_check_stage);
                exit_status = 1;
                running = false;
                break;
            }
            bool pushed = true;
            if (captive_continue_check_requested &&
                captive_flow_check_stage == 0u && gs.mode == STATE_MENU) {
                if (menu.show_setup_popup) {
                    const SDL_Keycode keys[] = {SDLK_RETURN};
                    pushed = captive_flow_push_keys(keys, 1u);
                    if (pushed) captive_flow_check_stage = 10u;
                } else {
                    const SDL_Keycode keys[] = {
                        SDLK_RIGHT, SDLK_DOWN, SDLK_LEFT, SDLK_RETURN
                    };
                    pushed = captive_flow_push_keys(keys, 4u);
                    if (pushed) {
                        captive_flow_check_stage = 1u;
                        printf("Continue check: choosing Captive Continue from the menu\n");
                    }
                }
            } else if (captive_continue_check_requested &&
                       captive_flow_check_stage == 10u &&
                       gs.mode == STATE_MENU && !menu.show_setup_popup) {
                const SDL_Keycode keys[] = {
                    SDLK_RIGHT, SDLK_DOWN, SDLK_LEFT, SDLK_RETURN
                };
                pushed = captive_flow_push_keys(keys, 4u);
                if (pushed) {
                    captive_flow_check_stage = 1u;
                    printf("Continue check: choosing Captive Continue from the menu\n");
                }
            } else if (captive_continue_check_requested &&
                       captive_flow_check_stage == 1u &&
                       getenv("OPEN_CAPTIVE_TRANSIT_CHECK") &&
                       gs.mode == STATE_SPACE_FLIGHT) {
                if (!captive_native_flight_active || !captive_native_flight.active ||
                    captive_native_flight.phase < 1u || captive_native_flight.phase > 5u ||
                    captive_native_flight.route_index != 1u ||
                    gs.captive_ship_x_16_16 != captive_native_flight.ship_x_16_16 ||
                    gs.captive_ship_y_16_16 != captive_native_flight.ship_y_16_16) {
                    fprintf(stderr, "Continue did not restore the native flight\n");
                    running = false;
                    exit_status = 1;
                    break;
                }
                printf("Continue restored native transit after process restart\n");
                captive_flow_check_stage = 61u;
            } else if (captive_continue_check_requested &&
                       captive_flow_check_stage == 61u && gs.mode == STATE_ORBIT) {
                if (!captive_orbit_arrived || captive_native_flight.route_index != 1u) {
                    fprintf(stderr, "Resumed flight did not reach the selected orbit\n");
                    running = false;
                    exit_status = 1;
                    break;
                }
                /* Move away first so the status line must focus the route. */
                pushed = captive_flow_push_canvas_click(&renderer, 201.5f, 114.5f);
                if (pushed) captive_flow_check_stage = 204u;
            } else if (captive_continue_check_requested &&
                       captive_flow_check_stage == 204u && gs.mode == STATE_ORBIT) {
                if (!captive_holamap.navigation.scale) {
                    fprintf(stderr, "Could not zoom away from the landing route\n");
                    running = false; exit_status = 1; break;
                }
                /* The first status click focuses the selected route. */
                if (!captive_navigation_panel_layout_check()) {
                    fprintf(stderr, "Native navigation panel layout failed\n");
                    running = false; exit_status = 1; break;
                }
                pushed = captive_flow_push_canvas_click(&renderer, 104.5f, 193.5f);
                if (pushed) captive_flow_check_stage = 62u;
            } else if (captive_continue_check_requested &&
                       captive_flow_check_stage == 62u && gs.mode == STATE_ORBIT) {
                uint16_t index;
                CaptiveNavigationGmHandoff handoff;
                if (captive_native_landing_status(&gs, &index, &handoff) != CAPTIVE_LAND_READY ||
                    index != 1u) {
                    fprintf(stderr, "Orbit status click did not focus the landing point\n");
                    running = false;
                    exit_status = 1;
                    break;
                }
                pushed = captive_flow_push_canvas_click(&renderer, 104.5f, 193.5f);
                if (pushed) captive_flow_check_stage = 64u;
            } else if (captive_continue_check_requested &&
                       captive_flow_check_stage == 64u && gs.mode == STATE_GAME) {
                if (gs.captive_route_index != 1u || gs.num_levels != 1) {
                    fprintf(stderr, "Resumed flight landed at the wrong base\n");
                    running = false;
                    exit_status = 1;
                    break;
                }
                printf("Resumed native transit reached orbit and landed at base 1\n");
                running = false;
                exit_status = 0;
                break;
            } else if (captive_continue_check_requested &&
                       captive_flow_check_stage == 1u &&
                       gs.mode == STATE_GAME && gs.game_type == GAME_CAPTIVE) {
                bool roster_ok = true;
                for (unsigned i = 0; i < 4u; ++i)
                    roster_ok = roster_ok && gs.droids[i].chip_installed &&
                        strcmp(gs.droids[i].name, captive_flow_check_names[i]) == 0;
                if (roster_ok && gs.num_levels == 1 && gs.current_level == 0 &&
                    gs.captive_runtime_active && gs.captive_runtime.schedule.valid &&
                    gs.captive_gm_cx == 0u && gs.captive_route_index == 1u) {
                    printf("Captive Continue restored native dungeon runtime at (%d,%d)\n",
                           gs.party_x, gs.party_y);
                    running = false;
                    exit_status = 0;
                    break;
                }
                if (gs.num_levels > 0 && gs.current_level == 0 &&
                    gs.party_x == 22 && gs.party_y == 22 &&
                    automap_is_visited(&automap_state, 0, 23, 18) &&
                    automap_is_visited(&automap_state, 0, 22, 20) &&
                    automap_is_visited(&automap_state, 0, 22, 21) &&
                    roster_ok &&
                    captive_iris_is_open(
                        gs.levels[0].cells[21][22].type)) {
                    printf("Captive Continue check passed after process restart: "
                           "loaded position beyond the open iris (%d,%d)\n",
                           gs.party_x, gs.party_y);
                    running = false;
                    exit_status = 0;
                    break;
                }
                fprintf(stderr,
                        "Captive Continue loaded unexpected state: levels=%d "
                        "level=%d position=(%d,%d) iris=%d\n",
                        gs.num_levels, gs.current_level, gs.party_x, gs.party_y,
                        gs.num_levels > 0 && gs.current_level >= 0 &&
                        gs.current_level < gs.num_levels
                            ? (int)gs.levels[gs.current_level].cells[21][22].type
                            : -1);
                running = false;
                exit_status = 1;
                break;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 0u) {
                const SDL_Keycode keys[] = {SDLK_RETURN};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) {
                    captive_flow_check_stage = 1u;
                    printf("Flow check: selecting Captive from the start menu\n");
                }
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 1u &&
                       gs.mode == STATE_MENU) {
                /* The first Enter may dismiss the first-run data notice;
                 * keep using the normal menu key path until Captive starts. */
                const SDL_Keycode keys[] = {SDLK_RETURN};
                pushed = captive_flow_push_keys(keys, 1u);
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 1u &&
                       gs.mode == STATE_HOLAMAP) {
                if (fade_target != STATE_HOLAMAP || gs.game_type != GAME_CAPTIVE ||
                    gs.num_levels != 0 || !captive_native_data_available()) {
                    fprintf(stderr, "Native new game did not prepare the holomap destination\n");
                    running = false; exit_status = 1; break;
                }
                uint8_t *saved_module = captive_runtime_module;
                captive_runtime_module = NULL;
                bool missing_module_rejected = !captive_native_data_available();
                captive_runtime_module = saved_module;
                if (!missing_module_rejected) {
                    fprintf(stderr, "Native startup accepted a missing runtime module\n");
                    running = false; exit_status = 1; break;
                }
                const SDL_Keycode keys[] = {SDLK_H};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 140u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 140u && gs.mode == STATE_HELP) {
                if (help_return_mode != STATE_HOLAMAP || !captive_flow_help_pixels(framebuffer) ||
                    !captive_flow_help_footer_pixels(framebuffer)) {
                    fprintf(stderr, "Holomap help rendering failed\n");
                    running = false; exit_status = 1; break;
                }
                captive_flow_help_generation = captive_input_reset_generation;
                pushed = captive_flow_push_canvas_click(&renderer, 80.5f, 182.5f);
                if (pushed) captive_flow_check_stage = 141u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 141u && gs.mode == STATE_HOLAMAP) {
                if (captive_input_reset_generation == captive_flow_help_generation) {
                    fprintf(stderr, "Native help did not reset held input\n");
                    running = false; exit_status = 1; break;
                }
                const SDL_Keycode keys[] = {SDLK_O};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 142u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 142u && gs.mode == STATE_HOLAMAP) {
                if (captive_native_flight_active ||
                    strcmp(captive_save_notice, _("Select a discovered point with Tab")) != 0) {
                    fprintf(stderr, "Invalid native orbit did not explain selection failure\n");
                    running = false; exit_status = 1; break;
                }
                captive_save_notice_until = 0u;
                pushed = captive_flow_push_canvas_click(&renderer, 116.5f, 103.5f);
                if (pushed) captive_flow_check_stage = 10u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 10u && gs.mode == STATE_HOLAMAP) {
                if (captive_holamap.navigation.x != 60u ||
                    captive_holamap.navigation.y != 64u) {
                    fprintf(stderr, "Native map click did not center the view\n");
                    running = false;
                    exit_status = 1;
                    break;
                }
                pushed = captive_flow_push_canvas_click(&renderer, 92.5f, 119.5f);
                if (pushed) captive_flow_check_stage = 11u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 11u && gs.mode == STATE_HOLAMAP) {
                if (captive_holamap.navigation.x != 72u ||
                    captive_holamap.navigation.y != 56u) {
                    fprintf(stderr, "Native map click did not restore the view\n");
                    running = false;
                    exit_status = 1;
                    break;
                }
                pushed = captive_flow_push_canvas_drag(&renderer, 109.5f, 110.5f,
                                                        121.5f, 102.5f);
                if (pushed) captive_flow_check_stage = 111u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 111u && gs.mode == STATE_HOLAMAP) {
                if (captive_holamap.navigation.x != 60u ||
                    captive_holamap.navigation.y != 64u) {
                    fprintf(stderr, "Native map drag did not pan the view\n");
                    running = false;
                    exit_status = 1;
                    break;
                }
                pushed = captive_flow_push_canvas_drag(&renderer, 121.5f, 102.5f,
                                                        109.5f, 110.5f);
                if (pushed) captive_flow_check_stage = 112u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 112u && gs.mode == STATE_HOLAMAP) {
                if (captive_holamap.navigation.x != 72u ||
                    captive_holamap.navigation.y != 56u) {
                    fprintf(stderr, "Native map drag did not restore the view\n");
                    running = false;
                    exit_status = 1;
                    break;
                }
                captive_flow_saved_discovery = gs.captive_discovery_mask;
                /* Supply two probes only for this input diagnostic. */
                gs.droids[0].items[1] = ITEM_ID_PLANET_PROBE;
                gs.droids[2].items[4] = ITEM_ID_PLANET_PROBE;
                gs.captive_discovery_mask = 0x07FFu;
                const SDL_Keycode keys[] = {SDLK_P};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 115u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 115u && gs.mode == STATE_HOLAMAP) {
                if (captive_probe_droid != -1 || captive_probe_slot != -1 ||
                    gs.droids[0].items[1] != ITEM_ID_PLANET_PROBE ||
                    strcmp(captive_save_notice, _("All destinations discovered")) != 0 ||
                    SDL_GetTicks() >= captive_save_notice_until ||
                    gs.captive_discovery_mask != 0x07FFu) {
                    fprintf(stderr, "Native exhausted discovery selection failed\n");
                    running = false;
                    exit_status = 1;
                    break;
                }
                gs.captive_discovery_mask = captive_flow_saved_discovery;
                const SDL_Keycode keys[] = {SDLK_P};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 36u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 36u && gs.mode == STATE_HOLAMAP) {
                if (captive_probe_droid != 0 || captive_probe_slot != 1) {
                    fprintf(stderr, "Native probe selection failed\n");
                    running = false;
                    exit_status = 1;
                    break;
                }
                const SDL_Keycode keys[] = {SDLK_TAB};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 37u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 37u && gs.mode == STATE_HOLAMAP) {
                if (captive_probe_droid != 2 || captive_probe_slot != 4) {
                    fprintf(stderr, "Native probe cycling failed\n");
                    running = false;
                    exit_status = 1;
                    break;
                }
                /* An unavailable map must not consume the selected probe. */
                captive_flow_saved_discovery = gs.captive_discovery_mask;
                captive_flow_before_browse = captive_holamap;
                captive_holamap.navigation_points_valid = false;
                pushed = captive_flow_push_canvas_click(&renderer, 109.5f, 110.5f);
                if (pushed) captive_flow_check_stage = 113u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 113u && gs.mode == STATE_HOLAMAP) {
                captive_holamap.navigation_points_valid = true;
                if (captive_probe_droid != 2 || captive_probe_slot != 4 ||
                    gs.droids[2].items[4] != ITEM_ID_PLANET_PROBE ||
                    gs.captive_discovery_mask != captive_flow_saved_discovery) {
                    fprintf(stderr, "Native probe failure changed inventory or discovery\n");
                    running = false;
                    exit_status = 1;
                    break;
                }
                pushed = captive_flow_push_canvas_drag(&renderer, 160.5f, 182.5f,
                                                        201.5f, 150.5f);
                if (pushed) captive_flow_check_stage = 404u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 404u && gs.mode == STATE_HOLAMAP) {
                if (captive_probe_dragging || captive_native_reveal.active ||
                    captive_probe_droid != 2 || captive_probe_slot != 4 ||
                    gs.droids[2].items[4] != ITEM_ID_PLANET_PROBE) {
                    fprintf(stderr, "Cancelled probe drag changed inventory (drag=%u reveal=%u droid=%d slot=%d)\n",
                            (unsigned)captive_probe_dragging, (unsigned)captive_native_reveal.active,
                            captive_probe_droid, captive_probe_slot);
                    running = false; exit_status = 1; break;
                }
                pushed = captive_flow_push_canvas_drag(&renderer, 160.5f, 182.5f,
                                                        109.5f, 110.5f);
                if (pushed) captive_flow_check_stage = 114u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 114u && gs.mode == STATE_HOLAMAP) {
                if (!captive_native_reveal.active || gs.droids[2].items[4] != 0u ||
                    gs.captive_discovery_mask != captive_flow_saved_discovery ||
                    captive_holamap.navigation.x != captive_flow_before_browse.navigation.x ||
                    captive_holamap.navigation.y != captive_flow_before_browse.navigation.y ||
                    !captive_check_probe_flight_save(&gs)) {
                    fprintf(stderr, "Native probe launch changed discovery or view early\n");
                    running = false;
                    exit_status = 1;
                    break;
                }
                /* Simulate a host suspension with both focus events queued
                 * before another frame can update the reveal clock. */
                native_probe_focus_check_ms = SDL_GetTicks();
                native_probe_focus_before = captive_native_reveal;
                captive_reveal_update_ms = native_probe_focus_check_ms > 1000u
                    ? native_probe_focus_check_ms - 1000u : 0u;
                SDL_Event lost = {0}, gained = {0};
                lost.type = SDL_EVENT_WINDOW_FOCUS_LOST;
                gained.type = SDL_EVENT_WINDOW_FOCUS_GAINED;
                pushed = SDL_PushEvent(&lost) && SDL_PushEvent(&gained) &&
                    captive_flow_push_canvas_wheel(&renderer, 90.5f, 80.5f, 1.0f);
                pushed = pushed && captive_flow_push_canvas_button(&renderer, 275.5f, 114.5f,
                                                                  SDL_BUTTON_RIGHT);
                if (pushed) captive_flow_check_stage = 118u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 118u && gs.mode == STATE_HOLAMAP) {
                /* Only ticks elapsed since focus returned may be consumed. */
                CaptiveNavigationReveal expected = native_probe_focus_before;
                uint64_t elapsed = SDL_GetTicks() - native_probe_focus_check_ms;
                unsigned allowed = elapsed / 74u > 1200u ? 1200u : (unsigned)(elapsed / 74u);
                bool matched = false;
                for (unsigned i = 0u; i <= allowed; ++i) {
                    if (expected.x == captive_native_reveal.x &&
                        expected.y == captive_native_reveal.y &&
                        expected.remaining == captive_native_reveal.remaining &&
                        expected.active == captive_native_reveal.active) {
                        matched = true;
                        break;
                    }
                    if (!expected.active) break;
                    (void)captive_navigation_reveal_tick(&expected);
                }
                if (!matched) {
                    fprintf(stderr, "Native probe advanced during focus suspension\n");
                    running = false; exit_status = 1; break;
                }
                if (captive_holamap.navigation.scale != captive_flow_before_browse.navigation.scale ||
                    captive_holamap.navigation.x != captive_flow_before_browse.navigation.x ||
                    captive_holamap.navigation.y != captive_flow_before_browse.navigation.y) {
                    fprintf(stderr, "Navigation input changed the map during probe flight\n");
                    running = false;
                    exit_status = 1;
                    break;
                }
                if (!captive_disk_dialog.open || !captive_disk_dialog.saving || !gs.paused) {
                    fprintf(stderr, "Native probe disk dialog failed\n");
                    running = false; exit_status = 1; break;
                }
                const SDL_Keycode keys[] = {SDLK_ESCAPE};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 173u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 173u && !captive_disk_dialog.open &&
                       !captive_native_reveal.active) {
                int record = droid_ui_party_record(&gs, 0);
                if (record < 0) {
                    fprintf(stderr, "Native holomap has no first party slot\n");
                    running = false; exit_status = 1; break;
                }
                captive_flow_saved_probe_slot = gs.droids[record].items[4];
                gs.droids[record].items[4] = ITEM_ID_PLANET_PROBE;
                const SDL_Keycode keys[] = {SDLK_F1};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 500u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 500u) {
                if (gs.mode != STATE_INVENTORY || !droid_ui.return_to_holomap ||
                    droid_ui.droid_idx != droid_ui_party_record(&gs, 0)) {
                    fprintf(stderr, "Native holomap inventory entry failed: mode=%d levels=%d droid=%d\n",
                            gs.mode, gs.num_levels, droid_ui.droid_idx);
                    running = false; exit_status = 1; break;
                }
                const SDL_Keycode keys[] = {SDLK_TAB, SDLK_DOWN, SDLK_DOWN, SDLK_DOWN,
                                            SDLK_DOWN, SDLK_RETURN};
                pushed = captive_flow_push_keys(keys, 6u);
                if (pushed) captive_flow_check_stage = 501u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 501u && droid_ui.probe_droid >= 0) {
                const SDL_Keycode keys[] = {SDLK_H};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 502u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 502u && gs.mode == STATE_HOLAMAP) {
                int record = droid_ui_party_record(&gs, 0);
                if (record < 0 || captive_probe_droid != record || captive_probe_slot != 4 ||
                    gs.droids[record].items[4] != ITEM_ID_PLANET_PROBE) {
                    fprintf(stderr, "Native inventory probe handoff failed\n");
                    running = false; exit_status = 1; break;
                }
                const SDL_Keycode keys[] = {SDLK_ESCAPE};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 503u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 503u && gs.mode == STATE_HOLAMAP &&
                       captive_probe_droid < 0) {
                gs.droids[droid_ui_party_record(&gs, 0)].items[4] = captive_flow_saved_probe_slot;
                captive_flow_check_stage = 116u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 116u && gs.mode == STATE_HOLAMAP &&
                       !captive_native_reveal.active) {
                if (captive_probe_droid != -1 || captive_probe_slot != -1 ||
                    gs.droids[2].items[4] != 0u ||
                    gs.captive_discovery_mask == captive_flow_saved_discovery ||
                    captive_holamap.navigation.x != captive_flow_before_browse.navigation.x ||
                    captive_holamap.navigation.y != captive_flow_before_browse.navigation.y ||
                    captive_holamap.discovery_mask != gs.captive_discovery_mask) {
                    fprintf(stderr, "Native probe commit failed\n");
                    running = false;
                    exit_status = 1;
                    break;
                }
                /* The final reveal uses CAPPO's reserved point zero. */
                gs.captive_discovery_mask = 0x03FFu;
                holamap_set_discovery_mask(&captive_holamap, gs.captive_discovery_mask);
                gs.droids[2].items[4] = ITEM_ID_PLANET_PROBE;
                /* Reject a drop outside the map without consuming the probe
                 * or beginning a reveal. */
                if (captive_native_drop_probe(&gs, &captive_holamap, 2u, 4u, -1, 90) ||
                    captive_native_drop_probe(&gs, &captive_holamap, 2u, 4u, 80, 180) ||
                    gs.droids[2].items[4] != ITEM_ID_PLANET_PROBE ||
                    gs.captive_discovery_mask != 0x03FFu || captive_native_reveal.active) {
                    fprintf(stderr, "Native probe accepted an invalid drop\n");
                    running = false;
                    exit_status = 1;
                    break;
                }
                if (!captive_native_drop_probe(&gs, &captive_holamap, 2u, 4u, 109, 110) ||
                    captive_reveal_destination.discovery_mask != 0x07FFu ||
                    !captive_check_probe_flight_save(&gs)) {
                    fprintf(stderr, "Native reserved-point reveal failed\n");
                    running = false;
                    exit_status = 1;
                    break;
                }
                captive_flow_check_stage = 117u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 117u && gs.mode == STATE_HOLAMAP &&
                       !captive_native_reveal.active) {
                if (gs.captive_discovery_mask != 0x07FFu ||
                    captive_holamap.discovery_mask != 0x07FFu || gs.droids[2].items[4] != 0u) {
                    fprintf(stderr, "Native reserved-point reveal did not commit\n");
                    running = false;
                    exit_status = 1;
                    break;
                }
                /* The final discovery must also be reachable through the
                 * route browser used by Tab and Shift+Tab. */
                Holamap browse = captive_holamap;
                uint16_t first, reserved;
                if (!holamap_focus_next_route(&browse, 0u, false, &first) ||
                    !holamap_focus_next_route(&browse, first, true, &reserved) ||
                    reserved != 0u || !holamap_set_flight_target(&browse) ||
                    browse.flight_target_index != 0u) {
                    fprintf(stderr, "Native reserved route browsing failed\n");
                    running = false;
                    exit_status = 1;
                    break;
                }
                /* Restore the fixture to exercise cancellation independently. */
                gs.droids[2].items[4] = ITEM_ID_PLANET_PROBE;
                gs.captive_discovery_mask = captive_flow_saved_discovery;
                captive_holamap = captive_flow_before_browse;
                captive_probe_droid = 2;
                captive_probe_slot = 4;
                const SDL_Keycode keys[] = {SDLK_ESCAPE};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 38u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 38u && gs.mode == STATE_HOLAMAP) {
                if (captive_probe_droid != -1 || captive_probe_slot != -1 ||
                    gs.droids[0].items[1] != ITEM_ID_PLANET_PROBE ||
                    gs.droids[2].items[4] != ITEM_ID_PLANET_PROBE) {
                    fprintf(stderr, "Native probe cancellation failed\n");
                    running = false;
                    exit_status = 1;
                    break;
                }
                gs.droids[0].items[1] = gs.droids[2].items[4] = 0u;
                captive_flow_before_browse = captive_holamap;
                holamap_apply_navigation_action(&captive_holamap, CAPTIVE_NAV_ACTION_LEFT);
                Holamap centered = captive_holamap;
                holamap_center_cursor(&centered);
                if (centered.navigation.x == captive_holamap.navigation.x &&
                    centered.navigation.y == captive_holamap.navigation.y)
                    holamap_apply_navigation_action(&captive_holamap, CAPTIVE_NAV_ACTION_RIGHT);
                captive_flow_saved_navigation = centered.navigation;
                const SDL_Keycode key[] = {SDLK_KP_5};
                pushed = captive_flow_push_keys(key, 1u);
                if (pushed) captive_flow_check_stage = 251u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 251u && gs.mode == STATE_HOLAMAP) {
                if (captive_holamap.navigation.x != captive_flow_saved_navigation.x ||
                    captive_holamap.navigation.y != captive_flow_saved_navigation.y ||
                    captive_holamap.navigation.scale != captive_flow_saved_navigation.scale ||
                    captive_holamap.flight_target_index != UINT16_MAX) {
                    fprintf(stderr, "Native keypad center failed\n");
                    running = false; exit_status = 1; break;
                }
                captive_holamap = captive_flow_before_browse;
                captive_flow_check_stage = 12u;
                continue;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 12u && gs.mode == STATE_HOLAMAP) {
                /* In the isolated verifier, a corrupt save must leave the
                 * previously selected quick slot intact after a failed load. */
                if (getenv("OPEN_CAPTIVE_ISOLATED_FLOW_CHECK")) {
                    char path[SAVE_DIRECTORY_MAX + 64];
                    int previous = quicksave_slot;
                    if (!save_path_for_write(app_save_directory, "opencaptive_slot9.sav",
                                             path, sizeof(path))) {
                        running = false; exit_status = 1; break;
                    }
                    FILE *invalid = fopen(path, "wbx");
                    if (!invalid) {
                        running = false; exit_status = 1; break;
                    }
                    fclose(invalid);
                    captive_dialog_previous_slot = previous;
                    quicksave_slot = 9;
                    captive_navigation_quick_io(&gs, &creatures, &puzzles,
                                                 &automap_state, false);
                    remove(path);
                    if (quicksave_slot != previous || captive_dialog_previous_slot != -2 ||
                        gs.mode != STATE_HOLAMAP) {
                        fprintf(stderr, "Failed load changed the quick slot or game mode\n");
                        running = false; exit_status = 1; break;
                    }
                    /* A directory at the destination forces the save replacement
                     * to fail without affecting any real profile. */
                    if (!SDL_CreateDirectory(path)) {
                        running = false; exit_status = 1; break;
                    }
                    captive_dialog_previous_slot = previous;
                    quicksave_slot = 9;
                    captive_navigation_quick_io(&gs, &creatures, &puzzles,
                                                 &automap_state, true);
                    bool removed = SDL_RemovePath(path);
                    if (!removed || quicksave_slot != previous ||
                        captive_dialog_previous_slot != -2 || gs.mode != STATE_HOLAMAP) {
                        fprintf(stderr, "Failed save changed the quick slot or game mode\n");
                        running = false; exit_status = 1; break;
                    }
                }
                captive_flow_before_browse = captive_holamap;
                holamap_apply_navigation_action(&captive_flow_before_browse,
                                               CAPTIVE_NAV_ACTION_LEFT);
                pushed = captive_flow_push_canvas_click(&renderer, 201.5f, 94.5f);
                if (pushed) captive_flow_check_stage = 300u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage >= 300u && captive_flow_check_stage <= 303u &&
                       gs.mode == STATE_HOLAMAP) {
                unsigned i = captive_flow_check_stage - 300u;
                if (captive_holamap.navigation.x != captive_flow_before_browse.navigation.x ||
                    captive_holamap.navigation.y != captive_flow_before_browse.navigation.y ||
                    captive_holamap.navigation.scale != captive_flow_before_browse.navigation.scale) {
                    fprintf(stderr, "Native holomap mouse control failed at step %u\n", i);
                    running = false; exit_status = 1; break;
                }
                if (i < 3u) {
                    static const float x[] = {251.5f, 251.5f, 201.5f};
                    static const float y[] = {94.5f, 114.5f, 114.5f};
                    static const CaptiveNavigationAction actions[] = {
                        CAPTIVE_NAV_ACTION_RIGHT, CAPTIVE_NAV_ACTION_ZOOM_IN,
                        CAPTIVE_NAV_ACTION_ZOOM_OUT};
                    captive_flow_before_browse = captive_holamap;
                    holamap_apply_navigation_action(&captive_flow_before_browse, actions[i]);
                    pushed = captive_flow_push_canvas_click(&renderer, x[i], y[i]);
                    if (pushed) ++captive_flow_check_stage;
                } else {
                    const SDL_Keycode keys[] = {SDLK_A, SDLK_KP_3};
                    pushed = captive_flow_push_keys(keys, 2u);
                    if (pushed) captive_flow_check_stage = 32u;
                }
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 32u &&
                       gs.mode == STATE_HOLAMAP) {
                if (captive_holamap.navigation.scale == 8u ||
                    captive_holamap.navigation.x == 72u) {
                    fprintf(stderr, "Native holomap zoom or pan failed\n");
                    running = false;
                    exit_status = 1;
                    break;
                }
                const SDL_Keycode zoom_keys[] = {
                    SDLK_KP_3, SDLK_KP_3, SDLK_KP_3, SDLK_KP_3, SDLK_KP_3
                };
                pushed = captive_flow_push_keys(zoom_keys, 5u);
                if (pushed) captive_flow_check_stage = 45u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 45u &&
                       gs.mode == STATE_HOLAMAP) {
                if (captive_holamap.navigation.scale != 2u ||
                    captive_holamap.navigation_symbol_limit != 0x1Fu) {
                    fprintf(stderr, "Native holomap zoom symbols failed\n");
                    running = false;
                    exit_status = 1;
                    break;
                }
                /* Check the actual Tab input against the discovered route
                 * selector before testing focus persistence. */
                captive_flow_saved_discovery = gs.captive_discovery_mask;
                gs.captive_discovery_mask = 0x03FFu;
                holamap_set_discovery_mask(&captive_holamap, gs.captive_discovery_mask);
                if (!captive_flow_check_marker_picks(&captive_holamap)) {
                    fprintf(stderr, "Native mission marker picking sweep failed\n");
                    running = false; exit_status = 1; break;
                }
                captive_flow_before_browse = captive_holamap;
                Holamap expected = captive_holamap;
                uint16_t current = 0u;
                (void)holamap_landing_target_under_cursor(&expected, &current);
                if (!holamap_focus_next_route(&expected, current, false,
                                               &captive_flow_expected_browse)) {
                    fprintf(stderr, "Native route browse unavailable\n");
                    running = false;
                    exit_status = 1;
                    break;
                }
                const SDL_Keycode browse_keys[] = {SDLK_TAB};
                pushed = captive_flow_push_keys(browse_keys, 1u);
                if (pushed) captive_flow_check_stage = 46u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 46u && gs.mode == STATE_HOLAMAP) {
                if (!holamap_landing_point_under_cursor(&captive_holamap,
                                                        captive_flow_expected_browse)) {
                    fprintf(stderr, "Native Tab route browse failed\n");
                    running = false;
                    exit_status = 1;
                    break;
                }
                if (!captive_flow_click_checked) {
                    unsigned index = captive_flow_expected_browse;
                    if (!index || index > CAPTIVE_NAVIGATION_ROUTE_POINT_COUNT) {
                        fprintf(stderr, "Native route marker index is invalid\n");
                        running = false; exit_status = 1; break;
                    }
                    bool a = index <= CAPTIVE_NAVIGATION_POINT_A_COUNT;
                    size_t i = a ? index - 1u : index - CAPTIVE_NAVIGATION_POINT_A_COUNT - 1u;
                    CaptiveNavigationPoint p = a ? captive_holamap.navigation_points.set_a[i]
                                                 : captive_holamap.navigation_points.set_b[i];
                    CaptiveDosNavigationMapPoint point = {.world_x = p.x, .world_y = p.y};
                    CaptiveDosNavigationScreenPoint projected;
                    if (!captive_dos_navigation_points_project(&point, 1u,
                            &captive_holamap.navigation, &projected, 1u) || !projected.visible ||
                        !holamap_pick_landing_route(&captive_holamap,
                            CAPTIVE_NAVIGATION_FRAME_LEFT + projected.x,
                            CAPTIVE_NAVIGATION_FRAME_TOP + projected.y,
                            &captive_flow_expected_click)) {
                        fprintf(stderr, "Native route marker cannot be clicked\n");
                        running = false; exit_status = 1; break;
                    }
                    pushed = captive_flow_push_canvas_click(&renderer,
                        CAPTIVE_NAVIGATION_FRAME_LEFT + 0.5f + projected.x,
                        CAPTIVE_NAVIGATION_FRAME_TOP + 0.5f + projected.y);
                    if (pushed) captive_flow_check_stage = 146u;
                    continue;
                }
                captive_holamap = captive_flow_before_browse;
                /* Exercise probe-focus persistence through the real save
                 * path without changing the later route diagnostic. */
                captive_flow_saved_focus = 0u;
                for (uint8_t type = 1u; type <= 10u; ++type) {
                    if (holamap_focus_discovery(&captive_holamap, type)) {
                        captive_flow_saved_focus = type;
                        break;
                    }
                }
                if (!captive_flow_saved_focus) {
                    fprintf(stderr, "Native probe focus unavailable\n");
                    running = false;
                    exit_status = 1;
                    break;
                }
                captive_flow_saved_navigation = captive_holamap.navigation;
                pushed = captive_flow_push_canvas_button(
                    &renderer, 275.5f, 114.5f, SDL_BUTTON_RIGHT);
                if (pushed) captive_flow_check_stage = 55u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 146u && gs.mode == STATE_HOLAMAP) {
                if (!holamap_landing_point_under_cursor(&captive_holamap,
                                                       captive_flow_expected_click)) {
                    fprintf(stderr, "Native route marker click failed\n");
                    running = false; exit_status = 1; break;
                }
                captive_flow_click_checked = true;
                captive_flow_check_stage = 46u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 55u && captive_disk_dialog.open) {
                captive_flow_disk_initial_slot = captive_disk_dialog.slot;
                const SDL_Keycode keys[] = {SDLK_KP_2};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 155u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 155u && captive_disk_dialog.open) {
                if (captive_disk_dialog.slot != (captive_flow_disk_initial_slot + 2) % 11 - 1) {
                    fprintf(stderr, "Native disk keypad down failed\n");
                    running = false; exit_status = 1; break;
                }
                const SDL_Keycode keys[] = {SDLK_KP_8};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 156u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 156u && captive_disk_dialog.open) {
                if (captive_disk_dialog.slot != captive_flow_disk_initial_slot) {
                    fprintf(stderr, "Native disk keypad navigation failed\n");
                    running = false; exit_status = 1; break;
                }
                pushed = captive_flow_push_canvas_wheel(&renderer, 90.5f, 80.5f, -1.0f);
                if (pushed) captive_flow_check_stage = 157u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 157u && captive_disk_dialog.open) {
                if (captive_disk_dialog.slot != (captive_flow_disk_initial_slot + 2) % 11 - 1) {
                    fprintf(stderr, "Native disk wheel down failed\n");
                    running = false; exit_status = 1; break;
                }
                pushed = captive_flow_push_canvas_wheel(&renderer, 90.5f, 80.5f, 1.0f);
                if (pushed) captive_flow_check_stage = 158u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 158u && captive_disk_dialog.open) {
                if (captive_disk_dialog.slot != captive_flow_disk_initial_slot) {
                    fprintf(stderr, "Native disk wheel navigation failed\n");
                    running = false; exit_status = 1; break;
                }
                const SDL_Keycode key[] = {SDLK_3};
                pushed = captive_flow_push_keys(key, 1u);
                if (pushed) captive_flow_check_stage = 159u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 159u && captive_disk_dialog.open) {
                if (captive_disk_dialog.slot != 2) {
                    fprintf(stderr, "Native disk numeric selection failed\n");
                    running = false; exit_status = 1; break;
                }
                SDL_Keycode keys[11];
                size_t count = (size_t)((captive_flow_disk_initial_slot - 2 + 11) % 11);
                for (size_t i = 0u; i < count; ++i) keys[i] = SDLK_DOWN;
                pushed = captive_flow_push_keys(keys, count);
                if (pushed) captive_flow_check_stage = 160u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 160u && captive_disk_dialog.open) {
                if (captive_disk_dialog.slot != captive_flow_disk_initial_slot) {
                    fprintf(stderr, "Native disk numeric selection restore failed\n");
                    running = false; exit_status = 1; break;
                }
                captive_flow_disk_open_ms = SDL_GetTicks();
                captive_flow_check_stage = 56u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 56u &&
                       SDL_GetTicks() - captive_flow_disk_open_ms >= 250u) {
                if (!captive_disk_dialog.open || !gs.paused ||
                    captive_holamap.navigation.x != captive_flow_saved_navigation.x ||
                    captive_holamap.navigation.y != captive_flow_saved_navigation.y ||
                    captive_holamap.navigation.scale != captive_flow_saved_navigation.scale) {
                    fprintf(stderr, "Native holomap changed while disk dialog was open\n");
                    running = false;
                    exit_status = 1;
                    break;
                }
                const SDL_Keycode keys[] = {SDLK_RETURN, SDLK_MINUS};
                pushed = captive_flow_push_keys(keys, 2u);
                if (pushed) captive_flow_check_stage = 33u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 33u &&
                       gs.mode == STATE_HOLAMAP) {
                if (strcmp(captive_save_notice, _("Game saved")) != 0 ||
                    captive_holamap.navigation.scale == captive_flow_saved_navigation.scale) {
                    fprintf(stderr, "Native holomap save or zoom out failed\n");
                    running = false;
                    exit_status = 1;
                    break;
                }
                /* Simulate state left by an earlier orbit before loading. */
                captive_native_flight_active = true;
                captive_orbit_arrived = true;
                captive_flight_path_set = true;
                captive_landing_requested = true;
                captive_native_move_clock.tick_millis = 540u;
                captive_native_tick_clock.tick_millis = 999u;
                native_pan_held = CAPTIVE_NAV_ACTION_UP;
                native_dungeon_held = CAPTIVE_NAV_ACTION_UP;
                captive_event_pause = true;
                const SDL_Keycode keys[] = {SDLK_RETURN};
                pushed = captive_flow_push_canvas_button(
                    &renderer, 275.5f, 114.5f, SDL_BUTTON_LEFT) &&
                    captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 34u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 34u &&
                       gs.mode == STATE_HOLAMAP) {
                if (strcmp(captive_save_notice, _("Game loaded")) != 0 ||
                    captive_native_flight_active || captive_orbit_arrived ||
                    captive_flight_path_set || captive_landing_requested ||
                    captive_native_move_clock.tick_millis != 0u ||
                    captive_native_tick_clock.tick_millis != 0u ||
                    native_pan_held != CAPTIVE_NAV_ACTION_NONE ||
                    native_dungeon_held != CAPTIVE_NAV_ACTION_NONE ||
                    captive_event_pause ||
                    captive_holamap.focused_discovery != captive_flow_saved_focus ||
                    captive_holamap.navigation_symbol_mode != 0xFFu ||
                    captive_holamap.navigation_symbol_limit != 0x1Fu ||
                    captive_holamap.navigation.x != captive_flow_saved_navigation.x ||
                    captive_holamap.navigation.y != captive_flow_saved_navigation.y ||
                    captive_holamap.navigation.scale != captive_flow_saved_navigation.scale) {
                    fprintf(stderr, "Native holomap load failed\n");
                    running = false;
                    exit_status = 1;
                    break;
                }
                holamap_apply_navigation_action(&captive_holamap, CAPTIVE_NAV_ACTION_LEFT);
                if (captive_holamap.focused_discovery != 0u) {
                    fprintf(stderr, "Native pan did not release probe focus\n");
                    running = false;
                    exit_status = 1;
                    break;
                }
                gs.captive_discovery_mask = captive_flow_saved_discovery;
                gs.captive_view_valid = 0u;
                gs.captive_view_focused_discovery = 0u;
                gs.captive_view_symbols_valid = 0u;
                captive_holamap_reset(&gs);
                /* A stale drag can outlive a load in the same event batch. */
                captive_flow_saved_navigation = captive_holamap.navigation;
                SDL_Event release;
                if (!holamap_drag_begin(&native_map_drag, 109, 110) ||
                    !captive_flow_canvas_button_event(&renderer, 110.5f, 110.5f,
                                                     SDL_BUTTON_LEFT, &release)) {
                    running = false; exit_status = 1; break;
                }
                native_map_drag_mode = STATE_HOLAMAP;
                ++captive_input_reset_generation;
                release.type = SDL_EVENT_MOUSE_BUTTON_UP;
                release.button.down = false;
                pushed = SDL_PushEvent(&release);
                if (pushed) captive_flow_check_stage = 350u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 350u &&
                       gs.mode == STATE_HOLAMAP) {
                if (native_map_drag.active ||
                    captive_holamap.navigation.x != captive_flow_saved_navigation.x ||
                    captive_holamap.navigation.y != captive_flow_saved_navigation.y ||
                    captive_holamap.navigation.scale != captive_flow_saved_navigation.scale) {
                    fprintf(stderr, "Stale map drag survived a session reset\n");
                    running = false; exit_status = 1; break;
                }
                captive_flow_check_stage = 35u;
                continue;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 35u &&
                       gs.mode == STATE_HOLAMAP) {
                /* Simulate a pending probe selection when ORBIT is requested. */
                captive_probe_droid = 0;
                captive_probe_slot = 0;
                SDL_Keycode keys[13];
                size_t count = 0;
                keys[count++] = SDLK_EQUALS;
                keys[count++] = SDLK_A;
                for (unsigned i = 0; i < 9u; ++i)
                    keys[count++] = SDLK_W;
                keys[count++] = SDLK_O;
                pushed = captive_flow_push_keys(keys, count);
                if (pushed) {
                    captive_flow_check_stage = 2u;
                    printf("Flow check: selecting the CAPPO route and requesting orbit\n");
                }
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 2u &&
                       gs.mode == STATE_SPACE_FLIGHT) {
                if (captive_probe_droid != -1 || captive_probe_slot != -1) {
                    fprintf(stderr, "Native flight retained the probe selection\n");
                    running = false; exit_status = 1; break;
                }
                SDL_Event lost = {0};
                lost.type = SDL_EVENT_WINDOW_FOCUS_LOST;
                pushed = SDL_PushEvent(&lost);
                if (pushed) captive_flow_check_stage = 146u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 146u && native_navigation_focus_lost) {
                captive_flow_saved_flight = captive_native_flight;
                captive_flow_check_cancel_start_ms = SDL_GetTicks();
                captive_flow_check_stage = 147u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 147u &&
                       SDL_GetTicks() - captive_flow_check_cancel_start_ms >= 250u) {
                if (!captive_flight_states_equal(&captive_flow_saved_flight,
                                                &captive_native_flight)) {
                    fprintf(stderr, "Native flight advanced while unfocused\n");
                    running = false; exit_status = 1; break;
                }
                SDL_Event gained = {0};
                gained.type = SDL_EVENT_WINDOW_FOCUS_GAINED;
                pushed = SDL_PushEvent(&gained);
                if (pushed) {
                    captive_flow_check_cancel_start_ms = SDL_GetTicks();
                    captive_flow_check_stage = 30u;
                    printf("Native flight focus suspension verified\n");
                }
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 30u &&
                       gs.mode == STATE_SPACE_FLIGHT &&
                       SDL_GetTicks() - captive_flow_check_cancel_start_ms >= 250u) {
                captive_flow_flight_view_scale = captive_holamap.navigation.scale;
                const SDL_Keycode keys[] = {SDLK_MINUS};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 200u;
            } else if (!captive_continue_check_requested && captive_flow_check_stage == 200u &&
                       gs.mode == STATE_SPACE_FLIGHT) {
                if (captive_holamap.navigation.scale == captive_flow_flight_view_scale ||
                    captive_native_flight.route_index != captive_flow_saved_flight.route_index) {
                    fprintf(stderr, "Native flight map zoom failed\n");
                    running = false; exit_status = 1; break;
                }
                const SDL_Keycode keys[] = {SDLK_EQUALS};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 201u;
            } else if (!captive_continue_check_requested && captive_flow_check_stage == 201u &&
                       gs.mode == STATE_SPACE_FLIGHT) {
                if (captive_holamap.navigation.scale != captive_flow_flight_view_scale) {
                    fprintf(stderr, "Native flight map zoom restore failed\n");
                    running = false; exit_status = 1; break;
                }
                pushed = captive_flow_push_canvas_wheel(&renderer, 90.5f, 80.5f,
                    captive_flow_flight_view_scale == 8u ? 1.0f : -1.0f);
                if (pushed) captive_flow_check_stage = 237u;
            } else if (!captive_continue_check_requested && captive_flow_check_stage == 237u &&
                       gs.mode == STATE_SPACE_FLIGHT) {
                if (captive_holamap.navigation.scale == captive_flow_flight_view_scale) {
                    fprintf(stderr, "Native flight wheel zoom failed\n");
                    running = false; exit_status = 1; break;
                }
                pushed = captive_flow_push_canvas_wheel(&renderer, 90.5f, 80.5f,
                    captive_flow_flight_view_scale == 8u ? -1.0f : 1.0f);
                if (pushed) captive_flow_check_stage = 238u;
            } else if (!captive_continue_check_requested && captive_flow_check_stage == 238u &&
                       gs.mode == STATE_SPACE_FLIGHT) {
                if (captive_holamap.navigation.scale != captive_flow_flight_view_scale ||
                    captive_native_flight.route_index != captive_flow_saved_flight.route_index) {
                    fprintf(stderr, "Native flight wheel zoom restore failed\n");
                    running = false; exit_status = 1; break;
                }
                pushed = captive_flow_push_canvas_button(&renderer, 275.5f, 114.5f,
                                                         SDL_BUTTON_RIGHT);
                if (pushed) captive_flow_check_stage = 170u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 170u && captive_disk_dialog.open) {
                if (gs.mode != STATE_SPACE_FLIGHT || !gs.paused ||
                    !captive_disk_dialog.saving) {
                    fprintf(stderr, "Native flight disk dialog failed\n");
                    running = false; exit_status = 1; break;
                }
                /* Model a suspended host closing the dialog before another
                 * simulation frame has a chance to reanchor the clock. */
                captive_flow_disk_resume_floor = SDL_GetTicks();
                captive_native_flight_update_ms = captive_flow_disk_resume_floor > 7400u
                    ? captive_flow_disk_resume_floor - 7400u : 0u;
                const SDL_Keycode keys[] = {SDLK_ESCAPE};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 172u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 172u && !captive_disk_dialog.open &&
                       gs.mode == STATE_SPACE_FLIGHT) {
                if (captive_native_flight_update_ms < captive_flow_disk_resume_floor) {
                    fprintf(stderr, "Native flight clock retained dialog time\n");
                    running = false; exit_status = 1; break;
                }
                printf("Native flight disk dialog verified\n");
                /* Preserve a valid discovery focus across an in-flight load. */
                if (!captive_navigation_marker_discovered(gs.captive_discovery_mask,
                                                          captive_flow_saved_focus)) {
                    fprintf(stderr, "Native flight focus fixture unavailable\n");
                    running = false; exit_status = 1; break;
                }
                captive_holamap.focused_discovery = captive_flow_saved_focus;
                const SDL_Keycode keys[] = {SDLK_F5, SDLK_F9};
                pushed = captive_flow_push_keys(keys,
                    getenv("OPEN_CAPTIVE_TRANSIT_CHECK") ? 1u : 2u);
                if (pushed) captive_flow_check_stage = 60u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 60u) {
                const CaptiveNavigationFlight *saved = &captive_flow_saved_flight;
                if (getenv("OPEN_CAPTIVE_TRANSIT_CHECK")) {
                    if (strcmp(captive_save_notice, _("Game saved")) != 0) {
                        fprintf(stderr, "Could not save native transit for restart\n");
                        running = false;
                        exit_status = 1;
                    } else {
                        printf("Native transit saved for process restart\n");
                        running = false;
                        exit_status = 0;
                    }
                    break;
                }
                if (gs.mode != STATE_SPACE_FLIGHT || !captive_native_flight_active ||
                    !captive_native_flight.active ||
                    captive_native_flight.phase != saved->phase ||
                    captive_native_flight.route_index != saved->route_index ||
                    captive_native_flight.ship_x_16_16 != saved->ship_x_16_16 ||
                    captive_native_flight.ship_y_16_16 != saved->ship_y_16_16 ||
                    captive_native_flight.heading != saved->heading ||
                    captive_native_flight.schedule.remaining != saved->schedule.remaining ||
                    captive_holamap.focused_discovery != captive_flow_saved_focus ||
                    strcmp(captive_save_notice, _("Game loaded")) != 0) {
                    fprintf(stderr, "Native in-flight save/load failed\n");
                    running = false;
                    exit_status = 1;
                    break;
                }
                printf("Native in-flight save/load restored the flight state\n");
                captive_flow_cancel_generation = captive_input_reset_generation;
                pushed = captive_flow_push_canvas_button(&renderer, 109.5f, 110.5f,
                                                        SDL_BUTTON_RIGHT);
                if (pushed) captive_flow_check_stage = 20u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 20u &&
                       gs.mode == STATE_HOLAMAP) {
                if (captive_input_reset_generation != captive_flow_cancel_generation + 1u ||
                    captive_native_flight_active || captive_orbit_arrived ||
                    captive_native_flight.route_index != 0u ||
                    captive_holamap.flight_target_index != UINT16_MAX ||
                    captive_holamap.ship_world_x_16_16 != gs.captive_ship_x_16_16 ||
                    captive_holamap.ship_world_y_16_16 != gs.captive_ship_y_16_16 ||
                    captive_holamap.ship_heading != gs.captive_ship_heading) {
                    fprintf(stderr, "Native flight cancellation retained route state\n");
                    running = false;
                    exit_status = 1;
                    break;
                }
                const SDL_Keycode keys[] = {SDLK_KP_7};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 202u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 202u && gs.mode == STATE_SPACE_FLIGHT) {
                captive_flow_flight_view_scale = captive_holamap.navigation.scale;
                pushed = captive_flow_push_canvas_button(&renderer,
                                                         captive_flow_flight_view_scale ? 251.5f : 201.5f, 114.5f,
                                                         SDL_BUTTON_LEFT) &&
                         captive_flow_push_canvas_button(&renderer, 201.5f, 94.5f,
                                                         SDL_BUTTON_LEFT);
                if (pushed) captive_flow_check_stage = 203u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 203u && gs.mode == STATE_SPACE_FLIGHT) {
                if (captive_holamap.navigation.scale == captive_flow_flight_view_scale ||
                    captive_native_flight.route_index != 1u) {
                    fprintf(stderr, "Native flight pointer navigation failed: scale=%u route=%u\n",
                            captive_holamap.navigation.scale, captive_native_flight.route_index);
                    running = false; exit_status = 1; break;
                }
                const SDL_Keycode keys[] = {SDLK_H};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 213u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 213u && gs.mode == STATE_HELP) {
                if (help_return_mode != STATE_SPACE_FLIGHT || !captive_flow_help_pixels(framebuffer)) {
                    fprintf(stderr, "Native flight help failed\n");
                    running = false; exit_status = 1; break;
                }
                captive_flow_saved_flight = captive_native_flight;
                captive_flow_check_cancel_start_ms = SDL_GetTicks();
                captive_flow_check_stage = 214u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 214u && gs.mode == STATE_HELP &&
                       SDL_GetTicks() - captive_flow_check_cancel_start_ms >= 250u) {
                if (!captive_flight_states_equal(&captive_flow_saved_flight, &captive_native_flight)) {
                    fprintf(stderr, "Native flight advanced while help was open\n");
                    running = false; exit_status = 1; break;
                }
                const SDL_Keycode keys[] = {SDLK_H};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 21u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 21u && gs.mode == STATE_ORBIT &&
                       !captive_flow_help_orbit_checked) {
                uint16_t route;
                if (captive_holamap.navigation.scale != 0u ||
                    !holamap_route_point_under_cursor(&captive_holamap, &route) ||
                    route != captive_native_flight.route_index) {
                    fprintf(stderr, "Native arrival failed to refocus the landing route\n");
                    running = false; exit_status = 1; break;
                }
                if (!captive_flow_retarget_checked) {
                    /* Supply additional discovered destinations for this
                     * isolated input test, then restore the original mask. */
                    captive_flow_retarget_mask = captive_holamap.discovery_mask;
                    captive_flow_retarget_game_mask = gs.captive_discovery_mask;
                    gs.captive_discovery_mask = 0x07ffu;
                    holamap_set_discovery_mask(&captive_holamap, 0x07ffu);
                    const SDL_Keycode keys[] = {SDLK_TAB};
                    pushed = captive_flow_push_keys(keys, 1u);
                    if (pushed) captive_flow_check_stage = 235u;
                } else {
                    const SDL_Keycode keys[] = {SDLK_H};
                    pushed = captive_flow_push_keys(keys, 1u);
                    if (pushed) captive_flow_check_stage = 142u;
                }
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 235u && gs.mode == STATE_ORBIT) {
                if (!holamap_route_point_under_cursor(&captive_holamap,
                        &captive_flow_retarget_index) ||
                    captive_flow_retarget_index == captive_native_flight.route_index) {
                    fprintf(stderr, "Native orbit destination browse failed\n");
                    running = false; exit_status = 1; break;
                }
                const SDL_Keycode keys[] = {SDLK_O};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 231u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 231u && gs.mode == STATE_SPACE_FLIGHT) {
                if (captive_native_flight.route_index != captive_flow_retarget_index) {
                    fprintf(stderr, "Native retarget flight selected the wrong route\n");
                    running = false; exit_status = 1; break;
                }
                captive_flow_saved_flight = captive_native_flight;
                const SDL_Keycode keys[] = {SDLK_F5, SDLK_F9};
                pushed = captive_flow_push_keys(keys, 2u);
                if (pushed) captive_flow_check_stage = 233u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 233u && gs.mode == STATE_SPACE_FLIGHT) {
                if (!captive_native_flight_active ||
                    !captive_flight_states_equal(&captive_flow_saved_flight,
                                                  &captive_native_flight) ||
                    captive_holamap.ship_world_x_16_16 != captive_native_flight.ship_x_16_16 ||
                    captive_holamap.ship_world_y_16_16 != captive_native_flight.ship_y_16_16 ||
                    strcmp(captive_save_notice, _("Game loaded")) != 0) {
                    fprintf(stderr, "Native retarget flight save/load failed "
                        "(active=%u equal=%u position=%u notice=%s)\n",
                        (unsigned)captive_native_flight_active,
                        (unsigned)captive_flight_states_equal(&captive_flow_saved_flight,
                                                              &captive_native_flight),
                        (unsigned)(captive_holamap.ship_world_x_16_16 == captive_native_flight.ship_x_16_16 &&
                                   captive_holamap.ship_world_y_16_16 == captive_native_flight.ship_y_16_16),
                        captive_save_notice);
                    running = false; exit_status = 1; break;
                }
                captive_flow_check_stage = 234u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 234u && gs.mode == STATE_ORBIT) {
                if (captive_native_flight.route_index != captive_flow_retarget_index ||
                    !holamap_focus_landing_route(&captive_holamap, 1u)) {
                    fprintf(stderr, "Native orbit retarget failed\n");
                    running = false; exit_status = 1; break;
                }
                const SDL_Keycode keys[] = {SDLK_O};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 232u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 232u && gs.mode == STATE_ORBIT) {
                if (captive_native_flight.route_index != 1u) {
                    fprintf(stderr, "Native orbit return retarget failed\n");
                    running = false; exit_status = 1; break;
                }
                holamap_set_discovery_mask(&captive_holamap, captive_flow_retarget_mask);
                gs.captive_discovery_mask = captive_flow_retarget_game_mask;
                captive_flow_retarget_checked = true;
                captive_flow_check_stage = 21u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 142u && gs.mode == STATE_HELP) {
                if (help_return_mode != STATE_ORBIT || !captive_flow_help_pixels(framebuffer) ||
                    !captive_flow_help_footer_pixels(framebuffer)) {
                    fprintf(stderr, "Orbit help rendering failed\n");
                    running = false; exit_status = 1; break;
                }
                captive_flow_saved_flight = captive_native_flight;
                captive_flow_check_cancel_start_ms = SDL_GetTicks();
                captive_flow_check_stage = 148u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 148u && gs.mode == STATE_HELP &&
                       SDL_GetTicks() - captive_flow_check_cancel_start_ms >= 250u) {
                if (!captive_flight_states_equal(&captive_flow_saved_flight,
                                                 &captive_native_flight) ||
                    captive_native_flight_update_ms < captive_flow_check_cancel_start_ms + 150u) {
                    fprintf(stderr, "Native orbit clock advanced or accumulated time in help\n");
                    running = false; exit_status = 1; break;
                }
                const SDL_Keycode keys[] = {SDLK_SPACE};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 143u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 143u && gs.mode == STATE_ORBIT) {
                captive_flow_help_orbit_checked = true;
                captive_flow_check_stage = 21u;
                continue;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 21u &&
                       gs.mode == STATE_ORBIT) {
                static uint32_t orbit_pixels[CAPTIVE_ORIGINAL_WIDTH * CAPTIVE_ORIGINAL_HEIGHT];
                bool orbit_surface_ok = captive_orbit_reference
                    ? captive_orbit_reference_width == CAPTIVE_ORIGINAL_WIDTH &&
                      captive_orbit_reference_height == CAPTIVE_ORIGINAL_HEIGHT &&
                      captive_render_orbit_reference(orbit_pixels, CAPTIVE_ORIGINAL_WIDTH,
                                                     CAPTIVE_ORIGINAL_HEIGHT)
                    : captive_render_native_orbit(orbit_pixels, CAPTIVE_ORIGINAL_WIDTH,
                                                 CAPTIVE_ORIGINAL_HEIGHT);
                for (size_t i = 0; captive_orbit_reference && orbit_surface_ok &&
                     i < CAPTIVE_ORIGINAL_WIDTH * CAPTIVE_ORIGINAL_HEIGHT; ++i) {
                    const uint8_t *p = captive_orbit_reference + i * 4u;
                    uint32_t expected = ((uint32_t)p[3] << 24) | ((uint32_t)p[0] << 16) |
                                        ((uint32_t)p[1] << 8) | p[2];
                    if (orbit_pixels[i] != expected) orbit_surface_ok = false;
                }
                if (!orbit_surface_ok) {
                    fprintf(stderr, "Native orbit surface differs from its reference\n");
                    running = false;
                    exit_status = 1;
                    break;
                }
                /* Check the interactive map panel independently of the
                 * surrounding authenticated orbit frame. */
                static uint32_t composed[CAPTIVE_ORIGINAL_WIDTH * CAPTIVE_ORIGINAL_HEIGHT];
                static uint32_t map_panel[CAPTIVE_ORIGINAL_WIDTH * CAPTIVE_ORIGINAL_HEIGHT];
                Holamap saved_map = captive_holamap;
                while (captive_holamap.navigation.scale) holamap_zoom_in(&captive_holamap);
                Holamap panel_map = captive_holamap;
                if (!panel_map.reference_rgba) {
                    panel_map.reference_width = CAPTIVE_ORIGINAL_WIDTH;
                    panel_map.reference_height = CAPTIVE_ORIGINAL_HEIGHT;
                }
                bool panel_ok = holamap_render_navigation_points(&panel_map, map_panel,
                        CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT) &&
                    captive_render_native_orbit(composed, CAPTIVE_ORIGINAL_WIDTH,
                                                CAPTIVE_ORIGINAL_HEIGHT);
                for (int y = 0; panel_ok && y < CAPTIVE_ORIGINAL_HEIGHT; ++y)
                    for (int x = 0; x < CAPTIVE_ORIGINAL_WIDTH; ++x) {
                        int at = y * CAPTIVE_ORIGINAL_WIDTH + x;
                        uint32_t expected = (x >= 3 && x < 147 && y >= 35 && y < 147)
                            ? map_panel[at] : orbit_pixels[at];
                        if (composed[at] != expected) { panel_ok = false; break; }
                    }
                /* An empty map must not reuse the previous panel. */
                captive_holamap.reference_rgba = NULL;
                captive_holamap.navigation_points_valid = false;
                panel_ok = panel_ok && captive_render_native_orbit(composed,
                    CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
                for (int y = 35; panel_ok && y < 147; ++y)
                    for (int x = 3; x < 147; ++x)
                        if (composed[y * CAPTIVE_ORIGINAL_WIDTH + x] != 0xff000000u) {
                            panel_ok = false;
                            break;
                        }
                captive_holamap = saved_map;
                if (!panel_ok) {
                    fprintf(stderr, "Native orbit map panel composition failed\n");
                    running = false;
                    exit_status = 1;
                    break;
                }
                if (captive_holamap.ship_world_x_16_16 !=
                        captive_native_flight.ship_x_16_16 ||
                    captive_holamap.ship_world_y_16_16 !=
                        captive_native_flight.ship_y_16_16 ||
                    gs.captive_ship_x_16_16 != captive_holamap.ship_world_x_16_16 ||
                    gs.captive_ship_y_16_16 != captive_holamap.ship_world_y_16_16 ||
                    gs.captive_ship_heading != captive_holamap.ship_heading) {
                    fprintf(stderr, "Native orbit map lost the flight position\n");
                    running = false;
                    exit_status = 1;
                    break;
                }
                const SDL_Keycode keys[] = {SDLK_F5, SDLK_KP_3, SDLK_F9};
                pushed = captive_flow_push_keys(keys, 3u);
                if (pushed) captive_flow_check_stage = 40u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 40u) {
                if (gs.mode != STATE_ORBIT || !captive_orbit_arrived ||
                    !captive_native_flight.active || captive_native_flight.phase != 6u ||
                    captive_native_flight.route_index != 1u ||
                    strcmp(captive_save_notice, _("Game loaded")) != 0 ||
                    captive_holamap.ship_world_x_16_16 != captive_native_flight.ship_x_16_16 ||
                    captive_holamap.ship_world_y_16_16 != captive_native_flight.ship_y_16_16) {
                    fprintf(stderr, "Native orbit save/load failed\n");
                    running = false;
                    exit_status = 1;
                    break;
                }
                const SDL_Keycode keys[] = {SDLK_ESCAPE, SDLK_ESCAPE};
                pushed = captive_flow_push_keys(keys, 2u);
                if (pushed) captive_flow_check_stage = 43u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 43u && gs.mode == STATE_MENU) {
                if (!menu.captive_save_exists) {
                    fprintf(stderr, "Orbit checkpoint missing from Continue menu\n");
                    running = false;
                    exit_status = 1;
                    break;
                }
                const SDL_Keycode keys[] = {
                    SDLK_RIGHT, SDLK_DOWN, SDLK_LEFT, SDLK_RETURN
                };
                pushed = captive_flow_push_keys(keys, 4u);
                if (pushed) captive_flow_check_stage = 44u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 44u && gs.mode == STATE_ORBIT) {
                if (!captive_orbit_arrived || captive_native_flight.route_index != 1u) {
                    fprintf(stderr, "Continue did not restore the orbit route\n");
                    running = false;
                    exit_status = 1;
                    break;
                }
                captive_flow_previous_slot = quicksave_slot;
                captive_flow_previous_quicksave = custom.quicksave;
                custom.quicksave = true;
                const SDL_Keycode keys[] = {SDLK_F6};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 96u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 96u && gs.mode == STATE_ORBIT &&
                       quicksave_slot == (captive_flow_previous_slot + 1) % 10) {
                quicksave_slot = captive_flow_previous_slot;
                custom.quicksave = captive_flow_previous_quicksave;
                pushed = captive_flow_push_canvas_button(
                    &renderer, 275.5f, 114.5f, SDL_BUTTON_RIGHT);
                if (pushed) captive_flow_check_stage = 52u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 52u &&
                       gs.mode == STATE_ORBIT && captive_disk_dialog.open) {
                captive_flow_check_orbit_x = captive_holamap.ship_world_x_16_16;
                captive_flow_check_orbit_y = captive_holamap.ship_world_y_16_16;
                captive_flow_disk_open_ms = SDL_GetTicks();
                captive_flow_check_stage = 53u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 53u &&
                       SDL_GetTicks() - captive_flow_disk_open_ms >= 250u) {
                if (!captive_disk_dialog.open || !captive_disk_dialog.saving ||
                    captive_holamap.ship_world_x_16_16 != captive_flow_check_orbit_x ||
                    captive_holamap.ship_world_y_16_16 != captive_flow_check_orbit_y) {
                    fprintf(stderr, "Native orbit advanced while disk dialog was open\n");
                    running = false;
                    exit_status = 1;
                    break;
                }
                const SDL_Keycode keys[] = {SDLK_ESCAPE};
                SDL_Event gained = {0};
                gained.type = SDL_EVENT_WINDOW_FOCUS_GAINED;
                pushed = SDL_PushEvent(&gained) && captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 54u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 54u &&
                       gs.mode == STATE_ORBIT && !captive_disk_dialog.open) {
                captive_flow_check_orbit_x = captive_holamap.ship_world_x_16_16;
                captive_flow_check_orbit_y = captive_holamap.ship_world_y_16_16;
                captive_flow_check_stage = 22u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 22u && gs.mode == STATE_ORBIT &&
                       (captive_holamap.ship_world_x_16_16 != captive_flow_check_orbit_x ||
                        captive_holamap.ship_world_y_16_16 != captive_flow_check_orbit_y)) {
                if (captive_holamap.ship_world_x_16_16 != captive_native_flight.ship_x_16_16 ||
                    captive_holamap.ship_world_y_16_16 != captive_native_flight.ship_y_16_16) {
                    fprintf(stderr, "Native orbit update lost the flight position\n");
                    running = false;
                    exit_status = 1;
                    break;
                }
                SDL_Keycode keys[15];
                size_t count = 0;
                for (unsigned i = 0; i < 7u; ++i)
                    keys[count++] = i == 0u ? SDLK_EQUALS : SDLK_KP_3;
                pushed = captive_flow_push_keys(keys, count);
                /* Exercise the orbit arrow control through SDL as well as
                 * keyboard navigation. The click follows the zoom events. */
                if (pushed)
                    pushed = captive_flow_push_canvas_click(&renderer, 201.5f, 94.5f);
                count = 0;
                keys[count++] = SDLK_A;
                for (unsigned i = 0; i < 5u; ++i)
                    keys[count++] = SDLK_W;
                keys[count++] = SDLK_L;
                keys[count++] = SDLK_RETURN;
                if (pushed) pushed = captive_flow_push_keys(keys, count);
                if (pushed) {
                    captive_flow_check_stage = 3u;
                    printf("Flow check: selecting the original LAND-LEV0 point\n");
                }
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 3u && gs.mode == STATE_GAME &&
                       !captive_flow_focus_checked) {
                SDL_Event lost = {0};
                lost.type = SDL_EVENT_WINDOW_FOCUS_LOST;
                captive_flow_focus_tick = gs.tick;
                pushed = SDL_PushEvent(&lost);
                if (pushed) captive_flow_check_stage = 144u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 144u && gs.mode == STATE_PAUSE) {
                GameState *setup = malloc(sizeof(*setup));
                bool setup_pause_ok = false;
                if (setup) {
                    *setup = gs;
                    setup->captive_runtime_active = 0u;
                    setup->captive_gm_cx = 2u;
                    setup->captive_route_index = 1u;
                    int disk_first = captive_pause_disk_first(setup);
                    setup_pause_ok = disk_first >= 0 &&
                        captive_pause_disk_key(setup, disk_first) == SDLK_F5 &&
                        captive_pause_disk_key(setup, disk_first + 1) == SDLK_F9 &&
                        captive_pause_option_count(setup) == disk_first + 2;
                    free(setup);
                }
                if (!setup_pause_ok || !gs.paused || gs.tick != captive_flow_focus_tick ||
                    captive_pause_disk_first(&gs) < 0 ||
                    pause_option_at_point(&gs, 160.0f, 81.0f, 320) != 1 ||
                    pause_option_at_point(&gs, 0.0f, 130.0f, 320) != -1 ||
                    pause_option_at_point(&gs, 319.0f, 130.0f, 320) != -1 ||
                    captive_pause_disk_key(&gs, captive_pause_disk_first(&gs)) != SDLK_F5 ||
                    captive_pause_disk_key(&gs, captive_pause_disk_first(&gs) + 1) != SDLK_F9) {
                    fprintf(stderr, "Native focus pause advanced the dungeon\n");
                    running = false; exit_status = 1; break;
                }
                pushed = captive_flow_push_canvas_click(&renderer, 160.5f,
                    (float)captive_pause_row_y(&gs, captive_pause_disk_first(&gs)) + 0.5f);
                if (pushed) captive_flow_check_stage = 231u;
            } else if (!captive_continue_check_requested && captive_flow_check_stage == 231u &&
                       captive_disk_dialog.open) {
                SDL_Event lost = {0};
                lost.type = SDL_EVENT_WINDOW_FOCUS_LOST;
                pushed = SDL_PushEvent(&lost);
                if (pushed) captive_flow_check_stage = 310u;
            } else if (!captive_continue_check_requested && captive_flow_check_stage == 310u &&
                       native_navigation_focus_lost) {
                if (captive_disk_dialog.open || gs.mode != STATE_PAUSE || !gs.paused ||
                    gs.tick != captive_flow_focus_tick || !native_wait_for_key_release ||
                    native_pan_held != CAPTIVE_NAV_ACTION_NONE ||
                    native_dungeon_held != CAPTIVE_NAV_ACTION_NONE) {
                    fprintf(stderr, "Native pause dialog focus cancellation failed\n");
                    running = false; exit_status = 1; break;
                }
                SDL_Event gained = {0};
                gained.type = SDL_EVENT_WINDOW_FOCUS_GAINED;
                pushed = SDL_PushEvent(&gained);
                if (pushed) captive_flow_check_stage = 311u;
            } else if (!captive_continue_check_requested && captive_flow_check_stage == 311u &&
                       !native_navigation_focus_lost && gs.mode == STATE_PAUSE) {
                pushed = captive_flow_push_canvas_click(&renderer, 160.5f,
                    (float)captive_pause_row_y(&gs, captive_pause_disk_first(&gs)) + 0.5f);
                if (pushed) captive_flow_check_stage = 312u;
            } else if (!captive_continue_check_requested && captive_flow_check_stage == 312u &&
                       captive_disk_dialog.open) {
                if (!captive_disk_dialog.saving || !gs.paused) { running = false; exit_status = 1; break; }
                /* Never overwrite an existing save during the flow check. */
                int slot = 0;
                for (; slot < 10; ++slot) {
                    captive_disk_select_slot(slot);
                    if (!captive_disk_dialog.slot_exists) break;
                }
                if (slot == 10) {
                    fprintf(stderr, "Native pause check needs a free save slot\n");
                    running = false; exit_status = 1; break;
                }
                captive_flow_pause_previous_slot = quicksave_slot;
                captive_flow_pause_saved_slot = slot;
                captive_flow_pause_saved_dir = gs.party_dir;
                const SDL_Keycode keys[] = {SDLK_RETURN};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 300u;
            } else if (!captive_continue_check_requested && captive_flow_check_stage == 300u &&
                       !captive_disk_dialog.open && gs.mode == STATE_PAUSE) {
                char leaf[64], path[SAVE_DIRECTORY_MAX + 64];
                snprintf(leaf, sizeof(leaf), "opencaptive_slot%d.sav", captive_flow_pause_saved_slot);
                if (!gs.paused || quicksave_slot != captive_flow_pause_saved_slot ||
                    !save_path_for_read(app_save_directory, leaf, path, sizeof(path)) ||
                    !save_game_is_captive(path)) {
                    fprintf(stderr, "Native pause save failed\n");
                    running = false; exit_status = 1; break;
                }
                gs.party_dir = (Direction)((captive_flow_pause_saved_dir + 1) & 3);
                pushed = captive_flow_push_canvas_click(&renderer, 160.5f,
                    (float)captive_pause_row_y(&gs, captive_pause_disk_first(&gs) + 1) + 0.5f);
                if (pushed) captive_flow_check_stage = 233u;
            } else if (!captive_continue_check_requested && captive_flow_check_stage == 233u &&
                       captive_disk_dialog.open) {
                if (captive_disk_dialog.saving || !gs.paused) { running = false; exit_status = 1; break; }
                const SDL_Keycode keys[] = {SDLK_RETURN};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 301u;
            } else if (!captive_continue_check_requested && captive_flow_check_stage == 301u &&
                       !captive_disk_dialog.open && gs.mode == STATE_GAME) {
                if ((int)gs.party_dir != captive_flow_pause_saved_dir) {
                    fprintf(stderr, "Native pause load did not restore direction\n");
                    running = false; exit_status = 1; break;
                }
                quicksave_slot = captive_flow_pause_previous_slot;
                const SDL_Keycode keys[] = {SDLK_ESCAPE};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 302u;
            } else if (!captive_continue_check_requested && captive_flow_check_stage == 302u &&
                       gs.mode == STATE_PAUSE) {
                captive_flow_focus_tick = gs.tick;
                captive_flow_check_stage = 234u;
                continue;
            } else if (!captive_continue_check_requested && captive_flow_check_stage == 234u &&
                       !captive_disk_dialog.open && gs.mode == STATE_PAUSE) {
                if (!gs.paused || gs.tick != captive_flow_focus_tick) { running = false; exit_status = 1; break; }
                const SDL_Keycode keys[] = {SDLK_KP_8, SDLK_KP_8, SDLK_KP_8,
                                             SDLK_KP_8, SDLK_KP_8, SDLK_KP_2};
                pushed = captive_flow_push_keys(keys, sizeof(keys) / sizeof(keys[0]));
                if (pushed) captive_flow_check_stage = 230u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 230u && gs.mode == STATE_PAUSE) {
                if (pause_cursor != 1) {
                    fprintf(stderr, "Native keypad pause selection failed\n");
                    running = false; exit_status = 1; break;
                }
                const SDL_Keycode keys[] = {SDLK_KP_8, SDLK_KP_ENTER};
                pushed = captive_flow_push_keys(keys, 2u);
                if (pushed) captive_flow_check_stage = 145u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 145u && gs.mode == STATE_GAME && !gs.paused) {
                captive_flow_focus_checked = true;
                captive_flow_check_stage = 3u;
                continue;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 3u &&
                       gs.mode == STATE_GAME && gs.num_levels > 0) {
                if (!captive_check_door_feedback(&gs)) {
                    fprintf(stderr, "Native blocked-door feedback check failed\n");
                    running = false; exit_status = 1; break;
                }
                if (!captive_native_view_check(&gs, &atlas, true)) {
                    fprintf(stderr, "Native dungeon viewport check failed\n");
                    running = false;
                    exit_status = 1;
                    break;
                }
                if (!captive_check_panel_backdrop(&gs, &atlas, hud_bg, config.render_mode)) {
                    fprintf(stderr, "Native dungeon backdrop rotation check failed\n");
                    running = false; exit_status = 1; break;
                }
                printf("Flow check: native viewport rendering and rotation verified\n");
                captive_flow_check_entry_x = gs.party_x;
                captive_flow_check_entry_y = gs.party_y;
                const SDL_Keycode keys[] = {SDLK_W};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) {
                    captive_flow_check_stage = 400u;
                }
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 400u && gs.mode == STATE_GAME) {
                if (!captive_dungeon_message_layout_check() ||
                    gs.party_x != captive_flow_check_entry_x ||
                    gs.party_y != captive_flow_check_entry_y ||
                    !captive_movement_hint(&gs) ||
                    strcmp(captive_save_notice, _("Connect a droid chip to move.")) != 0) {
                    fprintf(stderr, "Native unconnected movement gate failed\n");
                    running = false; exit_status = 1; break;
                }
                captive_flow_pause_direction = gs.party_dir;
                const SDL_Keycode keys[] = {SDLK_F5};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) {
                    captive_flow_check_stage = 401u;
                }
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 401u && gs.mode == STATE_GAME &&
                       strcmp(captive_save_notice, _("Game saved")) == 0) {
                const SDL_Keycode keys[] = {SDLK_D};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 402u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 402u && gs.mode == STATE_GAME &&
                       gs.party_dir != captive_flow_pause_direction) {
                const SDL_Keycode keys[] = {SDLK_F9};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 403u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 403u && gs.mode == STATE_GAME &&
                       strcmp(captive_save_notice, _("Game loaded")) == 0) {
                if (gs.party_dir != captive_flow_pause_direction ||
                    gs.party_x != captive_flow_check_entry_x ||
                    gs.party_y != captive_flow_check_entry_y ||
                    !captive_movement_hint(&gs)) {
                    fprintf(stderr, "Unconnected landing save/load failed\n");
                    running = false; exit_status = 1; break;
                }
                captive_flow_dungeon_probe_record = droid_ui_party_record(&gs, 0);
                if (captive_flow_dungeon_probe_record < 0) {
                    fprintf(stderr, "Native dungeon has no first party slot\n");
                    running = false; exit_status = 1; break;
                }
                captive_flow_dungeon_probe_x = gs.party_x;
                captive_flow_dungeon_probe_y = gs.party_y;
                captive_flow_saved_probe_slot = gs.droids[captive_flow_dungeon_probe_record].items[4];
                gs.droids[captive_flow_dungeon_probe_record].items[4] = ITEM_ID_PLANET_PROBE;
                const SDL_Keycode keys[] = {SDLK_F1};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 510u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 510u && gs.mode == STATE_INVENTORY) {
                const SDL_Keycode keys[] = {SDLK_TAB, SDLK_DOWN, SDLK_DOWN, SDLK_DOWN,
                                            SDLK_DOWN, SDLK_RETURN, SDLK_F2};
                pushed = captive_flow_push_keys(keys, 7u) &&
                    captive_flow_push_key_repeat(SDLK_F3);
                if (pushed) captive_flow_check_stage = 516u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 516u && gs.mode == STATE_INVENTORY) {
                if (droid_ui.droid_idx != droid_ui_party_record(&gs, 1) ||
                    droid_ui.probe_droid != captive_flow_dungeon_probe_record ||
                    droid_ui.probe_slot != 4) {
                    fprintf(stderr, "Native inventory function-key selection failed\n");
                    running = false; exit_status = 1; break;
                }
                const SDL_Keycode keys[] = {SDLK_F1, SDLK_H};
                pushed = captive_flow_push_keys(keys, 2u);
                if (pushed) captive_flow_check_stage = 511u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 511u && gs.mode == STATE_HOLAMAP) {
                if (!captive_probe_dungeon_overlay || !gs.captive_runtime_active ||
                    captive_probe_droid != captive_flow_dungeon_probe_record ||
                    captive_probe_slot != 4 ||
                    gs.droids[captive_flow_dungeon_probe_record].items[4] != ITEM_ID_PLANET_PROBE) {
                    fprintf(stderr, "Native dungeon probe handoff failed\n");
                    running = false; exit_status = 1; break;
                }
                captive_flow_saved_discovery = gs.captive_discovery_mask;
                captive_flow_probe_runtime = gs.captive_runtime;
                captive_flow_probe_level = gs.levels[gs.current_level];
                const SDL_Keycode keys[] = {SDLK_F5, SDLK_F9};
                pushed = captive_flow_push_keys(keys, 2u);
                if (pushed) captive_flow_check_stage = 517u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 517u && gs.mode == STATE_GAME &&
                       strcmp(captive_save_notice, _("Game loaded")) == 0) {
                if (captive_probe_dungeon_overlay || !gs.captive_runtime_active ||
                    gs.party_x != captive_flow_dungeon_probe_x ||
                    gs.party_y != captive_flow_dungeon_probe_y ||
                    gs.droids[captive_flow_dungeon_probe_record].items[4] != ITEM_ID_PLANET_PROBE) {
                    fprintf(stderr, "Native dungeon overlay save/load failed\n");
                    running = false; exit_status = 1; break;
                }
                const SDL_Keycode keys[] = {SDLK_F1, SDLK_TAB, SDLK_DOWN, SDLK_DOWN,
                    SDLK_DOWN, SDLK_DOWN, SDLK_RETURN, SDLK_H};
                pushed = captive_flow_push_keys(keys, 8u);
                if (pushed) captive_flow_check_stage = 518u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 518u && gs.mode == STATE_HOLAMAP) {
                if (!captive_probe_dungeon_overlay || captive_probe_droid != captive_flow_dungeon_probe_record ||
                    captive_probe_slot != 4) {
                    fprintf(stderr, "Native dungeon overlay reopen failed\n");
                    running = false; exit_status = 1; break;
                }
                captive_flow_probe_runtime = gs.captive_runtime;
                captive_flow_probe_level = gs.levels[gs.current_level];
                const SDL_Keycode keys[] = {SDLK_SPACE, SDLK_F5};
                pushed = captive_flow_push_keys(keys, 2u);
                if (pushed) captive_flow_check_stage = 519u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 519u && gs.mode == STATE_HOLAMAP) {
                if (strcmp(captive_save_notice, _("Game saved")) != 0 ||
                    !captive_native_reveal.active) {
                    fprintf(stderr, "Native dungeon reveal save failed: %s\n", captive_save_notice);
                    running = false; exit_status = 1; break;
                }
                pushed = captive_flow_push_canvas_click(&renderer, 275.5f, 114.5f);
                if (pushed) captive_flow_check_stage = 520u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 520u && captive_disk_dialog.open) {
                if (captive_disk_dialog.saving || !captive_disk_dialog.has_save) {
                    fprintf(stderr, "Native dungeon reveal load dialog failed\n");
                    running = false; exit_status = 1; break;
                }
                const SDL_Keycode keys[] = {SDLK_RETURN};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 521u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 521u && !captive_disk_dialog.open &&
                       strcmp(captive_save_notice, _("Game saved")) != 0) {
                if (!captive_probe_dungeon_overlay || !gs.captive_runtime_active ||
                    !captive_native_reveal.active ||
                    !captive_native_flight.active || captive_native_flight.phase != 6u ||
                    captive_native_flight.route_index != gs.captive_route_index ||
                    !captive_can_abandon_dungeon(&gs) ||
                    strcmp(captive_save_notice, _("Game loaded")) != 0 ||
                    gs.droids[captive_flow_dungeon_probe_record].items[4] != 0u) {
                    fprintf(stderr, "Native dungeon reveal save/load failed: overlay=%u runtime=%u reveal=%u notice=%s\n",
                        (unsigned)captive_probe_dungeon_overlay, (unsigned)gs.captive_runtime_active,
                        (unsigned)captive_native_reveal.active, captive_save_notice);
                    running = false; exit_status = 1; break;
                }
                captive_flow_check_stage = 513u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 513u && gs.mode == STATE_HOLAMAP &&
                       !captive_native_reveal.active) {
                if (!captive_probe_dungeon_overlay || captive_disk_dialog.open ||
                    gs.droids[captive_flow_dungeon_probe_record].items[4] != 0u ||
                    gs.captive_discovery_mask == captive_flow_saved_discovery ||
                    memcmp(&gs.captive_runtime, &captive_flow_probe_runtime,
                           sizeof(captive_flow_probe_runtime)) != 0 ||
                    memcmp(&gs.levels[gs.current_level], &captive_flow_probe_level,
                           sizeof(captive_flow_probe_level)) != 0) {
                    fprintf(stderr, "Native dungeon probe discovery failed\n");
                    running = false; exit_status = 1; break;
                }
                const SDL_Keycode keys[] = {SDLK_ESCAPE};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 512u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 512u && gs.mode == STATE_GAME) {
                if (captive_probe_dungeon_overlay || captive_disk_dialog.open ||
                    !gs.captive_runtime_active || gs.party_x != captive_flow_dungeon_probe_x ||
                    gs.party_y != captive_flow_dungeon_probe_y ||
                    gs.droids[captive_flow_dungeon_probe_record].items[4] != 0u ||
                    gs.captive_discovery_mask == captive_flow_saved_discovery) {
                    fprintf(stderr, "Native dungeon probe return failed\n");
                    running = false; exit_status = 1; break;
                }
                captive_flow_dungeon_probe_discovery = gs.captive_discovery_mask;
                const SDL_Keycode keys[] = {SDLK_F5};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 514u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 514u && gs.mode == STATE_GAME &&
                       strcmp(captive_save_notice, _("Game saved")) == 0) {
                const SDL_Keycode keys[] = {SDLK_F9};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 515u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 515u && gs.mode == STATE_GAME &&
                       strcmp(captive_save_notice, _("Game loaded")) == 0) {
                if (gs.captive_discovery_mask != captive_flow_dungeon_probe_discovery ||
                    gs.droids[captive_flow_dungeon_probe_record].items[4] != 0u ||
                    gs.party_x != captive_flow_dungeon_probe_x ||
                    gs.party_y != captive_flow_dungeon_probe_y || !gs.captive_runtime_active) {
                    fprintf(stderr, "Native dungeon probe save/load failed\n");
                    running = false; exit_status = 1; break;
                }
                gs.captive_discovery_mask = captive_flow_saved_discovery;
                holamap_set_discovery_mask(&captive_holamap, gs.captive_discovery_mask);
                gs.droids[captive_flow_dungeon_probe_record].items[4] = captive_flow_saved_probe_slot;
                const SDL_Keycode keys[] = {SDLK_F5, SDLK_F1};
                pushed = captive_flow_push_keys(keys, 2u);
                if (pushed) {
                    captive_flow_check_stage = 16u;
                    printf("Flow check: dungeon probe return verified; opening droid panels\n");
                }
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 16u &&
                       gs.mode == STATE_INVENTORY) {
                if (captive_flow_check_droid == 0u) {
                    pushed = captive_flow_push_canvas_drag(&renderer, 30, 160, 166, 160);
                    if (pushed) captive_flow_check_stage = 250u;
                } else {
                    const SDL_Keycode keys[] = {SDLK_TAB, SDLK_RETURN};
                    pushed = captive_flow_push_keys(keys, 2u) &&
                        captive_flow_push_key_repeat(SDLK_RETURN);
                    if (pushed) captive_flow_check_stage = 219u;
                }
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 250u && gs.mode == STATE_INVENTORY) {
                if (gs.captive_party_order[0] != 1u || gs.captive_party_order[2] != 3u ||
                    droid_ui.droid_idx != 3) {
                    fprintf(stderr, "Native party slot drag failed\n");
                    running = false; exit_status = 1; break;
                }
                const SDL_Keycode keys[] = {SDLK_1};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 252u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 252u && gs.mode == STATE_INVENTORY) {
                if (gs.selected_droid != 1 || droid_ui.droid_idx != 1) {
                    fprintf(stderr, "Native party slot keyboard selection failed\n");
                    running = false; exit_status = 1; break;
                }
                pushed = captive_flow_push_canvas_drag(&renderer, 166, 160, 30, 160);
                if (pushed) captive_flow_check_stage = 251u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 251u && gs.mode == STATE_INVENTORY) {
                if (gs.captive_party_order[0] != 3u || gs.captive_party_order[2] != 1u) {
                    fprintf(stderr, "Native party slot drag restore failed\n");
                    running = false; exit_status = 1; break;
                }
                const SDL_Keycode keys[] = {SDLK_TAB, SDLK_RETURN};
                pushed = captive_flow_push_keys(keys, 2u) && captive_flow_push_key_repeat(SDLK_RETURN);
                if (pushed) captive_flow_check_stage = 219u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 219u && gs.mode == STATE_INVENTORY) {
                if (droid_ui.chip_slot < 0 || droid_ui.entering_name) {
                    fprintf(stderr, "Repeated inventory confirmation was accepted\n");
                    running = false;
                    exit_status = 1;
                    break;
                }
                const SDL_Keycode keys[] = {SDLK_RETURN};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 17u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 17u && droid_ui.entering_name) {
                const char *name = captive_flow_check_names[captive_flow_check_droid];
                const SDL_Keycode key[] = {SDLK_X};
                const SDL_Keycode edit[] = {SDLK_BACKSPACE};
                const SDL_Keycode submit[] = {SDLK_RETURN};
                /* A physical key and its text event must enter one character.
                 * Delete it before checking the final saved name. */
                pushed = captive_flow_push_keys(key, 1u) && captive_flow_push_text("x") &&
                    captive_flow_push_keys(edit, 1u) && captive_flow_push_text(name) &&
                    captive_flow_push_keys(submit, 1u);
                if (pushed) captive_flow_check_stage = 18u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 18u &&
                       gs.droids[droid_ui_party_record(&gs, (int)captive_flow_check_droid)].chip_installed &&
                       !droid_ui.entering_name) {
                const SDL_Keycode keys[] = {SDLK_ESCAPE};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 19u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 19u && gs.mode == STATE_GAME) {
                SDL_Keycode keys[1];
                if (captive_flow_check_droid < 3u) {
                    keys[0] = (SDL_Keycode)(SDLK_F1 + ++captive_flow_check_droid);
                    captive_flow_check_stage = 16u;
                } else {
                    if (captive_movement_hint(&gs)) {
                        fprintf(stderr, "Native powered movement hint did not clear\n");
                        running = false; exit_status = 1; break;
                    }
                    keys[0] = SDLK_W;
                    /* Exercise the real movement gate at the last unit of power. */
                    for (int i = 0; i < 4; ++i) {
                        captive_flow_saved_energy[i] = gs.droids[i].energy;
                        captive_flow_saved_energy_max[i] = gs.droids[i].energy_max;
                        if (game_state_captive_droid_active(&gs.droids[i])) {
                            gs.droids[i].energy = 1;
                            gs.droids[i].energy_max = 1;
                        }
                    }
                    captive_flow_check_stage = 220u;
                }
                pushed = captive_flow_push_keys(keys, 1u);
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 220u && gs.mode == STATE_GAME &&
                       (gs.party_x != captive_flow_check_entry_x ||
                        gs.party_y != captive_flow_check_entry_y)) {
                bool exhausted_exit = captive_native_landing_has_exit(&gs, &creatures);
                for (int i = 0; i < 4; ++i)
                    if (game_state_captive_droid_active(&gs.droids[i])) gs.droids[i].energy = 1;
                bool powered_exit = captive_native_landing_has_exit(&gs, &creatures);
                for (int i = 0; i < 4; ++i)
                    if (game_state_captive_droid_active(&gs.droids[i])) gs.droids[i].energy = 0;
                if (game_state_captive_party_has_power(&gs) ||
                    !captive_movement_hint(&gs) ||
                    !exhausted_exit || exhausted_exit != powered_exit ||
                    !captive_check_linked_landing_exit(&gs) ||
                    captive_isolated_landing ||
                    strcmp(captive_save_notice, _("Out of power. Use a battery in the droid panel.")) != 0) {
                    fprintf(stderr, "Native movement power notice failed\n");
                    running = false; exit_status = 1; break;
                }
                captive_flow_power_x = gs.party_x;
                captive_flow_power_y = gs.party_y;
                captive_flow_check_stage = 221u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 221u && gs.move_cooldown == 0u) {
                const SDL_Keycode keys[] = {SDLK_W};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 222u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 222u && gs.mode == STATE_GAME) {
                if (gs.party_x != captive_flow_power_x || gs.party_y != captive_flow_power_y) {
                    fprintf(stderr, "Native movement accepted an exhausted party\n");
                    running = false; exit_status = 1; break;
                }
                for (int i = 0; i < 4; ++i) {
                    gs.droids[i].energy = captive_flow_saved_energy[i];
                    gs.droids[i].energy_max = captive_flow_saved_energy_max[i];
                }
                if (getenv("OPEN_CAPTIVE_ISOLATED_FLOW_CHECK")) {
                    char path[SAVE_DIRECTORY_MAX + 64];
                    int previous = quicksave_slot;
                    if (!save_path_for_write(app_save_directory, "opencaptive_slot8.sav",
                                             path, sizeof(path)) || !SDL_CreateDirectory(path)) {
                        running = false; exit_status = 1; break;
                    }
                    captive_dialog_previous_slot = previous;
                    quicksave_slot = 8;
                    SDL_Event save = {0};
                    save.type = SDL_EVENT_KEY_DOWN;
                    save.key.key = SDLK_F5;
                    game_handle_input(&gs, &save, &automap_state);
                    bool removed = SDL_RemovePath(path);
                    if (!removed || quicksave_slot != previous ||
                        captive_dialog_previous_slot != -2 || gs.mode != STATE_GAME) {
                        fprintf(stderr, "Failed dungeon save changed the quick slot or mode\n");
                        running = false; exit_status = 1; break;
                    }
                    captive_dialog_previous_slot = previous;
                    quicksave_slot = 8;
                    game_handle_input(&gs, &save, &automap_state);
                    bool written = save_game_is_captive(path);
                    bool selected = quicksave_slot == 8 && captive_dialog_previous_slot == -2;
                    bool cleaned = written && remove(path) == 0;
                    quicksave_slot = previous;
                    if (!cleaned || !selected || gs.mode != STATE_GAME) {
                        fprintf(stderr, "Successful dungeon save did not select its slot\n");
                        running = false; exit_status = 1; break;
                    }
                }
                captive_flow_check_stage = 4u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 4u &&
                       (gs.party_x != captive_flow_check_entry_x ||
                        gs.party_y != captive_flow_check_entry_y)) {
                const SDL_Keycode keys[] = {SDLK_F5};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) {
                    captive_flow_check_saved_x = gs.party_x;
                    captive_flow_check_saved_y = gs.party_y;
                    captive_flow_check_stage = 5u;
                    printf("Flow check: saving dungeon position (%d,%d)\n",
                           gs.party_x, gs.party_y);
                }
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 5u &&
                       gs.move_cooldown == 0u) {
                if (strcmp(captive_save_notice, _("Game saved")) != 0) {
                    fprintf(stderr, "Native save feedback missing\n");
                    running = false;
                    exit_status = 1;
                    break;
                }
                /* Exercise the same active-tick replay dispatch used in play.
                 * The next stage checks the resulting position before loading. */
                replay_init(&replay);
                replay.recording = true;
                uint8_t action;
                if (!captive_replay_encode_key(SDLK_RIGHT, &action)) {
                    fprintf(stderr, "Native movement replay encoding failed\n");
                    running = false;
                    exit_status = 1;
                    break;
                }
                replay_record_input(&replay, gs.tick, action, 0u);
                if (!captive_replay_encode_key(SDLK_LEFT, &action)) {
                    fprintf(stderr, "Native movement replay timing failed\n");
                    running = false;
                    exit_status = 1;
                    break;
                }
                replay_record_input(&replay, gs.tick + CAPTIVE_MOVE_COOLDOWN_MAX,
                                    action, 0u);
                replay.recording = false;
                replay.playing = true;
                custom.replay_playback = true;
                captive_flow_check_stage = 6u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 6u && replay.playback_pos >= 1) {
                if (!custom.replay_playback ||
                    (replay.playback_pos == 1 &&
                     (gs.party_x != captive_flow_check_saved_x - 1 ||
                      gs.party_y != captive_flow_check_saved_y))) {
                    fprintf(stderr, "Native movement replay first step failed\n");
                    running = false;
                    exit_status = 1;
                    break;
                }
                captive_flow_check_stage = 110u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 110u && replay.playback_pos == 2 &&
                       gs.move_cooldown == 0u) {
                if (gs.party_x != captive_flow_check_saved_x ||
                    gs.party_y != captive_flow_check_saved_y || gs.party_dir != DIR_SOUTH) {
                    fprintf(stderr, "Native movement replay return step failed: position %d,%d expected %d,%d\n",
                            gs.party_x, gs.party_y, captive_flow_check_saved_x,
                            captive_flow_check_saved_y);
                    running = false;
                    exit_status = 1;
                    break;
                }
                custom.replay_playback = false;
                replay_init(&replay);
                printf("Flow check: native movement replay verified\n");
                replay.recording = true;
                custom.replay_record = true;
                const SDL_Keycode keys[] = {SDLK_RIGHT};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 215u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 215u && gs.move_cooldown == 0u &&
                       gs.party_x == captive_flow_check_saved_x - 1 &&
                       gs.party_y == captive_flow_check_saved_y) {
                const SDL_Keycode keys[] = {SDLK_LEFT};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 216u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 216u && gs.move_cooldown == 0u &&
                       gs.party_x == captive_flow_check_saved_x &&
                       gs.party_y == captive_flow_check_saved_y && gs.party_dir == DIR_SOUTH) {
                if (replay.count != 2 || replay.inputs[0].action != 4u ||
                    replay.inputs[1].action != 3u ||
                    replay.inputs[1].tick < replay.inputs[0].tick) {
                    fprintf(stderr, "Native arrow recording failed\n");
                    running = false; exit_status = 1; break;
                }
                custom.replay_record = false;
                replay_init(&replay);
                const SDL_Keycode keys[] = {SDLK_F9};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 7u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 7u &&
                       gs.mode == STATE_GAME &&
                       gs.move_cooldown == 0u &&
                       gs.party_x == captive_flow_check_saved_x &&
                       gs.party_y == captive_flow_check_saved_y) {
                if (strcmp(captive_save_notice, _("Game loaded")) != 0 ||
                    gs.captive_route_index != 1u) {
                    fprintf(stderr, "Native load feedback or route identity missing\n");
                    running = false;
                    exit_status = 1;
                    break;
                }
                const SDL_Keycode keys[] = {SDLK_KP_6};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 65u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 65u && gs.party_x == 22 &&
                       gs.party_y == 19 && gs.move_cooldown == 0u) {
                const SDL_Keycode keys[] = {SDLK_KP_8};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 66u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 66u && gs.party_x == 22 &&
                       gs.party_y == 20 && gs.move_cooldown == 0u &&
                       gs.party_dir == DIR_SOUTH) {
                const SDL_Keycode keys[] = {SDLK_F10};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 160u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 160u && runtime_popup.open) {
                captive_flow_popup_tick = gs.tick;
                captive_flow_check_cancel_start_ms = SDL_GetTicks();
                captive_flow_check_stage = 161u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 161u &&
                       SDL_GetTicks() - captive_flow_check_cancel_start_ms >= 250u) {
                if (!runtime_popup.open || gs.tick != captive_flow_popup_tick) {
                    fprintf(stderr, "Native dungeon advanced while settings were open\n");
                    running = false; exit_status = 1; break;
                }
                SDL_Event lost = {0};
                lost.type = SDL_EVENT_WINDOW_FOCUS_LOST;
                pushed = SDL_PushEvent(&lost);
                if (pushed) captive_flow_check_stage = 239u;
            } else if (!captive_continue_check_requested && captive_flow_check_stage == 239u) {
                if (gs.mode != STATE_PAUSE || !gs.paused || runtime_popup.open) {
                    fprintf(stderr, "Focus loss left a hidden settings modal\n");
                    running = false; exit_status = 1; break;
                }
                /* Model a suspended host whose clock was last sampled
                 * before focus returned. Resume is queued in the same batch. */
                captive_flow_resume_tick = gs.tick;
                captive_flow_resume_ms = SDL_GetTicks();
                captive_native_tick_clock.initialized = true;
                captive_native_tick_clock.last_update_ms = captive_flow_resume_ms > 1000u
                    ? captive_flow_resume_ms - 1000u : 0u;
                SDL_Event gained = {0};
                gained.type = SDL_EVENT_WINDOW_FOCUS_GAINED;
                const SDL_Keycode keys[] = {SDLK_ESCAPE};
                pushed = SDL_PushEvent(&gained) && captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 240u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 240u && gs.mode == STATE_GAME) {
                uint64_t elapsed = SDL_GetTicks() - captive_flow_resume_ms;
                if ((uint32_t)(gs.tick - captive_flow_resume_tick) > elapsed * 60u / 1000u + 2u) {
                    fprintf(stderr, "Native dungeon consumed suspended time on resume\n");
                    running = false; exit_status = 1; break;
                }
                captive_flow_check_stage = 162u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 162u && !runtime_popup.open) {
                printf("Native dungeon settings suspension verified\n");
                const SDL_Keycode keys[] = {SDLK_ESCAPE};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 163u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 163u && gs.mode == STATE_PAUSE) {
                /* Simulate a rolled-back placement pass at the pause UI. */
                captive_stop_runtime_at(CAPTIVE_PAUSE_PLACEMENT);
                captive_pause_placement_offset = 24u;
                captive_pause_placement_reason = CAPTIVE_PLACEMENT_REASON_SOURCE_MARKER;
                const SDL_Keycode keys[] = {SDLK_ESCAPE, SDLK_RETURN};
                pushed = captive_flow_push_keys(keys, 2u);
                if (pushed) captive_flow_check_stage = 164u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 164u) {
                if (gs.mode != STATE_PAUSE || !gs.paused || !captive_event_pause ||
                    captive_event_pause_position != CAPTIVE_PAUSE_PLACEMENT ||
                    captive_pause_placement_offset != 24u ||
                    captive_pause_placement_reason != CAPTIVE_PLACEMENT_REASON_SOURCE_MARKER) {
                    fprintf(stderr, "Unsupported event allowed an unsafe resume\n");
                    running = false; exit_status = 1; break;
                }
                captive_stop_runtime_at(CAPTIVE_PAUSE_RUNTIME_FAILURE);
                const SDL_Keycode retry[] = {SDLK_ESCAPE, SDLK_RETURN};
                pushed = captive_flow_push_keys(retry, 2u);
                if (pushed) captive_flow_check_stage = 238u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 238u) {
                if (gs.mode != STATE_PAUSE || !gs.paused || !captive_event_pause ||
                    captive_event_pause_position != CAPTIVE_PAUSE_RUNTIME_FAILURE) {
                    fprintf(stderr, "Failed runtime allowed an unsafe resume\n");
                    running = false; exit_status = 1; break;
                }
                if (!getenv("OPEN_CAPTIVE_ISOLATED_FLOW_CHECK")) {
                    captive_event_pause = false;
                    const SDL_Keycode keys[] = {SDLK_ESCAPE};
                    pushed = captive_flow_push_keys(keys, 1u);
                    if (pushed) captive_flow_check_stage = 165u;
                    continue;
                }
                captive_flow_pause_slot = quicksave_slot;
                quicksave_slot = 9;
                captive_flow_pause_x = gs.party_x;
                captive_flow_pause_y = gs.party_y;
                const SDL_Keycode keys[] = {SDLK_F5, SDLK_F9};
                pushed = captive_flow_push_keys(keys, 2u);
                if (pushed) captive_flow_check_stage = 236u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 236u && gs.mode == STATE_GAME) {
                if (gs.paused || captive_event_pause ||
                    gs.party_x != captive_flow_pause_x || gs.party_y != captive_flow_pause_y ||
                    strcmp(captive_save_notice, _("Game loaded")) != 0) {
                    fprintf(stderr, "Unsupported-event save did not restore playable state\n");
                    running = false; exit_status = 1; break;
                }
                char path[SAVE_DIRECTORY_MAX + 64];
                if (!save_path_for_write(app_save_directory, "opencaptive_slot9.sav", path, sizeof(path))) {
                    fprintf(stderr, "Could not prepare damaged checkpoint test\n");
                    running = false; exit_status = 1; break;
                }
                FILE *damaged = fopen(path, "wb");
                if (!damaged) {
                    fprintf(stderr, "Could not open damaged checkpoint test\n");
                    running = false; exit_status = 1; break;
                }
                bool written = fputs("invalid checkpoint", damaged) >= 0;
                if (fclose(damaged) != 0 || !written) {
                    fprintf(stderr, "Could not write damaged checkpoint test\n");
                    running = false; exit_status = 1; break;
                }
                const SDL_Keycode keys[] = {SDLK_F9};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 237u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 237u && gs.mode == STATE_GAME) {
                if (gs.paused || captive_event_pause ||
                    gs.party_x != captive_flow_pause_x || gs.party_y != captive_flow_pause_y ||
                    strcmp(captive_save_notice, _("Could not load game")) != 0) {
                    fprintf(stderr, "Damaged checkpoint changed the active game\n");
                    running = false; exit_status = 1; break;
                }
                quicksave_slot = captive_flow_pause_slot;
                captive_flow_check_stage = 165u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 165u && gs.mode == STATE_GAME) {
                printf("Native unsupported-event pause recovery verified\n");
                CaptiveLandingEventState event = {.position = 42u, .records = {42u, 99u}};
                if (!captive_native_password_open(renderer.window, &gs, &event, 123u)) {
                    fprintf(stderr, "Could not open diagnostic password dialog\n");
                    running = false; exit_status = 1; break;
                }
                const SDL_Keycode keys[] = {SDLK_RETURN};
                pushed = captive_flow_push_text("X") && captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 166u;
            } else if (!captive_continue_check_requested && captive_flow_check_stage == 166u) {
                if (captive_password_dialog.result != CAPTIVE_DIALOG_REJECTED ||
                    captive_password_dialog.event.event != 0u) {
                    fprintf(stderr, "Native password rejection failed\n");
                    running = false; exit_status = 1; break;
                }
                CaptiveLandingEventState event = {.position = 99u, .records = {42u, 99u}};
                SDL_Event lost = {0};
                lost.type = SDL_EVENT_WINDOW_FOCUS_LOST;
                if (!captive_native_password_open(renderer.window, &gs, &event, 123u) ||
                    !SDL_PushEvent(&lost)) {
                    fprintf(stderr, "Could not test password focus cancellation\n");
                    running = false; exit_status = 1; break;
                }
                captive_flow_check_stage = 168u;
            } else if (!captive_continue_check_requested && captive_flow_check_stage == 168u) {
                if (captive_password_dialog.result != CAPTIVE_DIALOG_CANCELLED ||
                    captive_password_dialog.event.event != 0u || gs.mode != STATE_PAUSE) {
                    fprintf(stderr, "Native password focus cancellation failed\n");
                    running = false; exit_status = 1; break;
                }
                SDL_Event gained = {0};
                gained.type = SDL_EVENT_WINDOW_FOCUS_GAINED;
                const SDL_Keycode resume[] = {SDLK_ESCAPE};
                pushed = SDL_PushEvent(&gained) && captive_flow_push_keys(resume, 1u);
                if (pushed) captive_flow_check_stage = 169u;
            } else if (!captive_continue_check_requested && captive_flow_check_stage == 169u &&
                       gs.mode == STATE_GAME) {
                CaptiveLandingEventState event = {.position = 99u, .records = {42u, 99u}};
                static char password[CAPTIVE_PASSWORD_CAPACITY];
                if (!captive_native_password_open(renderer.window, &gs, &event, 123u) ||
                    !captive_password_generate(&captive_password_dialog.tables, 1u, 123u,
                                               true, password)) {
                    fprintf(stderr, "Could not prepare diagnostic password\n");
                    running = false; exit_status = 1; break;
                }
                const SDL_Keycode keys[] = {SDLK_RETURN};
                pushed = captive_flow_push_text(password) && captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 167u;
            } else if (!captive_continue_check_requested && captive_flow_check_stage == 167u) {
                if (captive_password_dialog.result != CAPTIVE_DIALOG_ACCEPTED ||
                    captive_password_dialog.event.records[1] != UINT16_MAX ||
                    captive_password_dialog.event.event != 0x5bu) {
                    fprintf(stderr, "Native password confirmation failed\n");
                    running = false; exit_status = 1; break;
                }
                printf("Native password dialog input verified with diagnostic records\n");
                captive_flow_check_stage = 8u;
                printf("Flow check: exercising first-base iris through SDL mouse input\n");
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 8u) {
                static const unsigned iris_code[4] = {0u, 2u, 1u, 3u};
                const MapCell *iris =
                    &gs.levels[gs.current_level].cells[21][22];
                if (captive_flow_check_iris_index < 4u) {
                    pushed = captive_flow_push_iris_click(
                        &renderer, &gs, 22, 21,
                        iris_code[captive_flow_check_iris_index]);
                    if (pushed) ++captive_flow_check_iris_index;
                } else if (captive_iris_is_open(iris->type)) {
                    captive_flow_check_stage = 9u;
                    printf("Flow check: iris opened; attempting passage and save/load\n");
                }
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 9u) {
                const SDL_Keycode keys[] = {SDLK_KP_8};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 12u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 12u &&
                       gs.party_x == 22 && gs.party_y == 21 &&
                       captive_iris_is_open(
                           gs.levels[gs.current_level].cells[21][22].type)) {
                /* The map must already reflect movement while the overlay
                 * was hidden, including the step through the iris. */
                if (!automap_is_visited(&automap_state, 0, 23, 18) ||
                    !automap_is_visited(&automap_state, 0, 22, 20) ||
                    !automap_is_visited(&automap_state, 0, 22, 21)) {
                    fprintf(stderr, "Native automap was not updated during movement\n");
                    running = false; exit_status = 1; break;
                }
                custom.automap = true;
                custom.minimap = false;
                const SDL_Keycode keys[] = {SDLK_F8};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 31u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 31u && gs.mode == STATE_GAME &&
                       custom.minimap) {
                if (!automap_is_visited(&automap_state, 0, 23, 18) ||
                    !automap_is_visited(&automap_state, 0, 22, 20) ||
                    !automap_is_visited(&automap_state, 0, 22, 21)) {
                    fprintf(stderr, "Native minimap lost visited cells\n");
                    running = false;
                    exit_status = 1;
                    break;
                }
                const SDL_Keycode keys[] = {SDLK_F5};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) {
                    captive_flow_check_saved_x = gs.party_x;
                    captive_flow_check_saved_y = gs.party_y;
                    captive_flow_check_stage = 13u;
                    printf("Flow check: saving inside the open first-base iris\n");
                }
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 13u &&
                       gs.move_cooldown == 0u) {
                const SDL_Keycode keys[] = {SDLK_KP_2};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 14u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 14u &&
                       (gs.party_x != captive_flow_check_saved_x ||
                        gs.party_y != captive_flow_check_saved_y)) {
                const SDL_Keycode keys[] = {SDLK_F9};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 15u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 15u &&
                       gs.mode == STATE_GAME &&
                       gs.move_cooldown == 0u &&
                       gs.party_x == captive_flow_check_saved_x &&
                       gs.party_y == captive_flow_check_saved_y &&
                       automap_is_visited(&automap_state, 0, 23, 18) &&
                       automap_is_visited(&automap_state, 0, 22, 20) &&
                       automap_is_visited(&automap_state, 0, 22, 21) &&
                       captive_iris_is_open(
                           gs.levels[gs.current_level].cells[21][22].type)) {
                /* Continue beyond the saved iris using real movement input.
                 * The party faces south at this checkpoint. */
                static const int dx[] = {0, 1, -1}, dy[] = {1, 0, 0};
                static const SDL_Keycode forward[] = {SDLK_W, SDLK_Q, SDLK_E};
                static const SDL_Keycode reverse[] = {SDLK_S, SDLK_E, SDLK_Q};
                int direction = -1;
                for (int d = 0; d < 3; ++d) {
                    int x = gs.party_x + dx[d], y = gs.party_y + dy[d];
                    if (game_state_can_move_party(&gs, dx[d], dy[d]) &&
                        !combat_cell_occupied(&creatures, gs.current_level, x, y)) {
                        direction = d;
                        captive_flow_check_next_x = x;
                        captive_flow_check_next_y = y;
                        captive_flow_check_reverse_key = reverse[d];
                        break;
                    }
                }
                if (direction < 0 || gs.party_dir != DIR_SOUTH) {
                    fprintf(stderr, "No verified onward move from first iris\n");
                    running = false;
                    exit_status = 1;
                    break;
                }
                const SDL_Keycode keys[] = {forward[direction]};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) {
                    captive_flow_check_stage = 32u;
                    captive_flow_move_attempt_ms = SDL_GetTicks();
                }
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 32u &&
                       captive_flow_move_attempt_ms && gs.captive_runtime_active &&
                       gs.captive_gm_cx == 0u && gs.mode == STATE_GAME) {
                /* Reaching the setup waypoint regenerates the dungeon.
                 * The new entry has its own coordinates and runtime. */
                captive_flow_check_saved_x = gs.party_x;
                captive_flow_check_saved_y = gs.party_y;
                const SDL_Keycode keys[] = {SDLK_F5};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 90u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 90u && gs.mode == STATE_GAME &&
                       gs.move_cooldown == 0u &&
                       strcmp(captive_save_notice, _("Game saved")) == 0) {
                static const int vx[] = {0, 1, 0, -1}, vy[] = {-1, 0, 1, 0};
                static const SDL_Keycode keys[] = {SDLK_W, SDLK_E, SDLK_S, SDLK_Q};
                int direction = -1;
                for (int d = 0; d < 4; ++d) {
                    int absolute = (gs.party_dir + d) & 3;
                    int x = gs.party_x + vx[absolute], y = gs.party_y + vy[absolute];
                    if (game_state_can_move_party(&gs, vx[absolute], vy[absolute]) &&
                        !combat_cell_occupied(&creatures, gs.current_level, x, y)) {
                        direction = d;
                        break;
                    }
                }
                if (direction < 0) {
                    fprintf(stderr, "Native dungeon entry has no traversable neighbor\n");
                    running = false;
                    exit_status = 1;
                    break;
                }
                pushed = captive_flow_push_keys(&keys[direction], 1u);
                if (pushed) captive_flow_check_stage = 91u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 91u &&
                       (gs.paused || gs.mode != STATE_GAME)) {
                fprintf(stderr, "Native dungeon movement interrupted: mode=%d paused=%d "
                        "runtime_event=%d position=(%d,%d)\n", gs.mode, gs.paused,
                        gs.captive_runtime.event_pending, gs.party_x, gs.party_y);
                running = false;
                exit_status = 1;
                break;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 91u &&
                       (gs.party_x != captive_flow_check_saved_x ||
                        gs.party_y != captive_flow_check_saved_y)) {
                const SDL_Keycode keys[] = {SDLK_F9};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 92u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 92u && gs.mode == STATE_GAME &&
                       strcmp(captive_save_notice, _("Game loaded")) == 0) {
                if (!gs.captive_runtime_active || gs.captive_gm_cx != 0u ||
                    gs.party_x != captive_flow_check_saved_x ||
                    gs.party_y != captive_flow_check_saved_y) {
                    fprintf(stderr, "Native dungeon phase save/load failed\n");
                    running = false;
                    exit_status = 1;
                    break;
                }
                const SDL_Keycode keys[] = {SDLK_ESCAPE};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 93u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 93u && gs.mode == STATE_PAUSE) {
                captive_flow_previous_slot = quicksave_slot;
                captive_flow_previous_quicksave = custom.quicksave;
                custom.quicksave = true;
                const SDL_Keycode keys[] = {SDLK_F6};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 97u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 97u && gs.mode == STATE_PAUSE &&
                       quicksave_slot == (captive_flow_previous_slot + 1) % 10) {
                char notice[64];
                snprintf(notice, sizeof(notice), _("Quicksave slot %d"), quicksave_slot + 1);
                if (strcmp(captive_save_notice, notice) != 0) {
                    fprintf(stderr, "Quicksave slot selection notice missing\n");
                    running = false;
                    exit_status = 1;
                    break;
                }
                const SDL_Keycode keys[] = {SDLK_F5};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 94u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 94u && gs.mode == STATE_PAUSE &&
                       strcmp(captive_save_notice, _("Game saved")) == 0) {
                char leaf[64], path[SAVE_DIRECTORY_MAX + 64];
                uint32_t thumbnail[SAVE_THUMB_PIXELS];
                if (quicksave_slot >= 0)
                    snprintf(leaf, sizeof(leaf), "opencaptive_slot%d.sav", quicksave_slot);
                else
                    snprintf(leaf, sizeof(leaf), "opencaptive.sav");
                bool thumbnail_ok = save_path_for_read(app_save_directory, leaf, path,
                                                       sizeof(path)) &&
                                    save_read_thumbnail(path, thumbnail);
                for (int y = 0; thumbnail_ok && y < SAVE_THUMB_H; ++y)
                    for (int x = 0; x < SAVE_THUMB_W; ++x) {
                        size_t sy = (size_t)y * CAPTIVE_ORIGINAL_HEIGHT / SAVE_THUMB_H;
                        size_t sx = (size_t)x * CAPTIVE_ORIGINAL_WIDTH / SAVE_THUMB_W;
                        if (thumbnail[y * SAVE_THUMB_W + x] !=
                            pause_background[sy * CAPTIVE_ORIGINAL_WIDTH + sx]) {
                            thumbnail_ok = false;
                            break;
                        }
                    }
                if (!thumbnail_ok) {
                    fprintf(stderr, "Paused dungeon save preview differs from game frame\n");
                    running = false;
                    exit_status = 1;
                    break;
                }
                const SDL_Keycode keys[] = {SDLK_F9};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 95u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 95u && gs.mode == STATE_GAME &&
                       gs.move_cooldown == 0u &&
                       strcmp(captive_save_notice, _("Game loaded")) == 0) {
                if (gs.paused || gs.party_x != captive_flow_check_saved_x ||
                    gs.party_y != captive_flow_check_saved_y) {
                    fprintf(stderr, "Paused save did not restore playable position\n");
                    running = false;
                    exit_status = 1;
                    break;
                }
                static const int vx[] = {0, 1, 0, -1}, vy[] = {-1, 0, 1, 0};
                static const SDL_Keycode keys[] = {SDLK_W, SDLK_E, SDLK_S, SDLK_Q};
                int direction = -1;
                for (int d = 0; d < 4; ++d) {
                    int absolute = (gs.party_dir + d) & 3;
                    int x = gs.party_x + vx[absolute], y = gs.party_y + vy[absolute];
                    if (game_state_can_move_party(&gs, vx[absolute], vy[absolute]) &&
                        !combat_cell_occupied(&creatures, gs.current_level, x, y)) {
                        direction = d;
                        captive_flow_check_next_x = x;
                        captive_flow_check_next_y = y;
                        break;
                    }
                }
                if (direction < 0) {
                    fprintf(stderr, "Loaded dungeon has no traversable neighbor\n");
                    running = false;
                    exit_status = 1;
                    break;
                }
                pushed = captive_flow_push_keys(&keys[direction], 1u);
                if (pushed) captive_flow_check_stage = 98u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 98u && gs.mode == STATE_GAME &&
                       !gs.paused && gs.party_x == captive_flow_check_next_x &&
                       gs.party_y == captive_flow_check_next_y) {
                quicksave_slot = captive_flow_previous_slot;
                custom.quicksave = captive_flow_previous_quicksave;
                printf("Flow check: setup handoff, dungeon movement and pause save/load "
                       "with resumed movement verified\n");
                /* The original starting health mapping remains unresolved.
                 * Supply a healthy party for this isolated recovery check. */
                for (int i = 0; i < 4; ++i)
                    gs.droids[i].hp = gs.droids[i].hp_max = 100;
                const SDL_Keycode keys[] = {SDLK_F5};
                pushed = captive_flow_push_keys(keys, 1u);
                captive_flow_check_stage = 75u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 32u &&
                       captive_flow_move_attempt_ms &&
                       SDL_GetTicks() - captive_flow_move_attempt_ms > 2000u &&
                       (gs.party_x != captive_flow_check_next_x ||
                        gs.party_y != captive_flow_check_next_y)) {
                fprintf(stderr, "Native iris passage failed: at (%d,%d), expected (%d,%d), "
                        "direction=%d mode=%d cooldown=%u\n",
                        gs.party_x, gs.party_y, captive_flow_check_next_x,
                        captive_flow_check_next_y, gs.party_dir, gs.mode,
                        (unsigned)gs.move_cooldown);
                running = false;
                exit_status = 1;
                break;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 32u &&
                       gs.party_x == captive_flow_check_next_x &&
                       gs.party_y == captive_flow_check_next_y &&
                       gs.move_cooldown == 0u) {
                pushed = captive_flow_push_canvas_button(
                    &renderer, 275.5f, 114.5f, SDL_BUTTON_RIGHT);
                if (pushed) captive_flow_check_stage = 49u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 49u && captive_disk_dialog.open) {
                if (!captive_disk_dialog.saving || !gs.paused) {
                    fprintf(stderr, "Native disk dialog did not pause for saving\n");
                    running = false;
                    exit_status = 1;
                    break;
                }
                captive_flow_disk_slot = captive_disk_dialog.slot;
                const SDL_Keycode keys[] = {SDLK_DOWN};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 50u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 50u && captive_disk_dialog.open) {
                if (captive_disk_dialog.slot == captive_flow_disk_slot) {
                    fprintf(stderr, "Native disk slot selection failed\n");
                    running = false;
                    exit_status = 1;
                    break;
                }
                SDL_Event lost = {0};
                lost.type = SDL_EVENT_WINDOW_FOCUS_LOST;
                pushed = SDL_PushEvent(&lost);
                if (pushed) captive_flow_check_stage = 210u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 210u && native_navigation_focus_lost) {
                if (captive_disk_dialog.open || captive_disk_dialog.confirm_overwrite ||
                    gs.mode != STATE_PAUSE || !gs.paused || !native_wait_for_key_release ||
                    native_map_drag.active || captive_probe_dragging ||
                    native_pan_held != CAPTIVE_NAV_ACTION_NONE ||
                    native_dungeon_held != CAPTIVE_NAV_ACTION_NONE) {
                    fprintf(stderr, "Native disk focus cancellation failed\n");
                    running = false; exit_status = 1; break;
                }
                SDL_Event gained = {0};
                gained.type = SDL_EVENT_WINDOW_FOCUS_GAINED;
                pushed = SDL_PushEvent(&gained);
                if (pushed) captive_flow_check_stage = 211u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 211u && !native_navigation_focus_lost) {
                const SDL_Keycode keys[] = {SDLK_ESCAPE};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 51u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 51u && !captive_disk_dialog.open) {
                if (gs.paused || quicksave_slot != captive_flow_disk_slot) {
                    fprintf(stderr, "Native disk cancellation changed the game\n");
                    running = false;
                    exit_status = 1;
                    break;
                }
                const SDL_Keycode keys[] = {SDLK_RETURN};
                pushed = captive_flow_push_canvas_button(
                    &renderer, 275.5f, 114.5f, SDL_BUTTON_RIGHT) &&
                    captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 57u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 57u &&
                       captive_disk_dialog.confirm_overwrite) {
                if (!captive_disk_dialog.open || !gs.paused) {
                    fprintf(stderr, "Overwrite confirmation did not pause play\n");
                    running = false;
                    exit_status = 1;
                    break;
                }
                const SDL_Keycode keys[] = {SDLK_ESCAPE};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 58u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 58u && captive_disk_dialog.open &&
                       !captive_disk_dialog.confirm_overwrite) {
                const SDL_Keycode keys[] = {SDLK_RETURN};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 59u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 59u &&
                       captive_disk_dialog.confirm_overwrite) {
                const SDL_Keycode keys[] = {SDLK_RETURN, captive_flow_check_reverse_key};
                pushed = captive_flow_push_keys(keys, 2u);
                if (pushed) captive_flow_check_stage = 46u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 46u &&
                       gs.party_x == captive_flow_check_saved_x &&
                       gs.party_y == captive_flow_check_saved_y) {
                if (strcmp(captive_save_notice, _("Game saved")) != 0) {
                    fprintf(stderr, "Could not save beyond the first iris\n");
                    running = false;
                    exit_status = 1;
                    break;
                }
                const SDL_Keycode keys[] = {SDLK_RETURN};
                pushed = captive_flow_push_canvas_button(
                    &renderer, 275.5f, 114.5f, SDL_BUTTON_LEFT) &&
                    captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 47u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 47u &&
                       gs.mode == STATE_GAME &&
                       strcmp(captive_save_notice, _("Game loaded")) == 0) {
                if (gs.party_x != captive_flow_check_next_x ||
                    gs.party_y != captive_flow_check_next_y ||
                    !captive_iris_is_open(gs.levels[0].cells[21][22].type)) {
                    fprintf(stderr, "Beyond-iris save restored incorrectly\n");
                    running = false;
                    exit_status = 1;
                    break;
                }
                const SDL_Keycode keys[] = {captive_flow_check_reverse_key};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 33u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 33u &&
                       gs.party_x == captive_flow_check_saved_x &&
                       gs.party_y == captive_flow_check_saved_y) {
                printf("Flow check: onward move to (%d,%d) and return verified\n",
                       captive_flow_check_next_x, captive_flow_check_next_y);
                const SDL_Keycode keys[] = {SDLK_ESCAPE};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 23u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 23u &&
                       gs.mode == STATE_PAUSE) {
                memcpy(captive_flow_pause_frame, framebuffer,
                       sizeof(captive_flow_pause_frame));
                captive_flow_check_stage = 24u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 24u &&
                       gs.mode == STATE_PAUSE) {
                if (memcmp(captive_flow_pause_frame, framebuffer,
                           sizeof(captive_flow_pause_frame)) != 0) {
                    fprintf(stderr, "Native pause frame changed while paused\n");
                    running = false;
                    exit_status = 1;
                    break;
                }
                const SDL_Keycode keys[] = {SDLK_ESCAPE};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 25u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 25u &&
                       gs.mode == STATE_GAME && !gs.paused &&
                       gs.party_x == captive_flow_check_saved_x &&
                       gs.party_y == captive_flow_check_saved_y) {
                const SDL_Keycode keys[] = {SDLK_ESCAPE};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 26u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 26u && gs.mode == STATE_PAUSE) {
                const SDL_Keycode keys[] = {SDLK_DOWN, SDLK_RETURN};
                pushed = captive_flow_push_keys(keys, 2u);
                if (pushed) captive_flow_check_stage = 27u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 27u &&
                       gs.mode == STATE_MENU && pause_settings_active && menu.in_settings) {
                const SDL_Keycode keys[] = {SDLK_ESCAPE};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 28u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 28u &&
                       gs.mode == STATE_PAUSE && gs.paused && !pause_settings_active) {
                const SDL_Keycode keys[] = {SDLK_ESCAPE};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 29u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 29u &&
                       gs.mode == STATE_GAME && !gs.paused &&
                       gs.party_x == captive_flow_check_saved_x &&
                       gs.party_y == captive_flow_check_saved_y) {
                captive_flow_pause_direction = gs.party_dir;
                const SDL_Keycode keys[] = {SDLK_ESCAPE};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 70u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 70u && gs.mode == STATE_PAUSE) {
                const SDL_Keycode keys[] = {SDLK_F5};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 71u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 71u && gs.mode == STATE_PAUSE &&
                       strcmp(captive_save_notice, _("Game saved")) == 0) {
                const SDL_Keycode keys[] = {SDLK_ESCAPE, SDLK_D};
                pushed = captive_flow_push_keys(keys, 2u);
                if (pushed) captive_flow_check_stage = 72u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 72u && gs.mode == STATE_GAME &&
                       gs.party_dir != captive_flow_pause_direction) {
                const SDL_Keycode keys[] = {SDLK_ESCAPE};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 73u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 73u && gs.mode == STATE_PAUSE) {
                const SDL_Keycode keys[] = {SDLK_F9};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 74u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 74u && gs.mode == STATE_GAME) {
                if (gs.paused || gs.party_x != captive_flow_check_saved_x ||
                    gs.party_y != captive_flow_check_saved_y ||
                    gs.party_dir != captive_flow_pause_direction ||
                    strcmp(captive_save_notice, _("Game loaded")) != 0) {
                    fprintf(stderr, "Native pause save/load failed\n");
                    running = false;
                    exit_status = 1;
                    break;
                }
                bool original_overlay = gs.map_overlay;
                SDL_Event map_key = {0};
                map_key.type = SDL_EVENT_KEY_DOWN;
                map_key.key.key = SDLK_M;
                game_handle_input(&gs, &map_key, &automap_state);
                bool toggled_overlay = gs.map_overlay != original_overlay;
                map_key.key.repeat = true;
                game_handle_input(&gs, &map_key, &automap_state);
                bool repeat_ignored = gs.map_overlay != original_overlay;
                map_key.key.repeat = false;
                game_handle_input(&gs, &map_key, &automap_state);
                if (!toggled_overlay || !repeat_ignored || gs.map_overlay != original_overlay) {
                    fprintf(stderr, "Native dungeon map toggle failed\n");
                    running = false;
                    exit_status = 1;
                    break;
                }
                const SDL_Keycode keys[] = {SDLK_ESCAPE};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 300u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 300u && gs.mode == STATE_PAUSE) {
                if (!captive_can_abandon_dungeon(&gs)) {
                    fprintf(stderr, "Native dungeon cannot return to its orbit\n");
                    running = false; exit_status = 1; break;
                }
                const SDL_Keycode keys[] = {SDLK_DOWN, SDLK_DOWN, SDLK_DOWN,
                                             SDLK_RETURN, SDLK_RETURN};
                pushed = captive_flow_push_keys(keys, 5u);
                if (pushed) captive_flow_check_stage = 301u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 301u && gs.mode == STATE_ORBIT) {
                const SDL_Keycode keys[] = {SDLK_L};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 302u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 302u && gs.mode == STATE_ORBIT) {
                uint16_t selected;
                if (!holamap_route_point_under_cursor(&captive_holamap, &selected) ||
                    selected != captive_native_flight.route_index) {
                    fprintf(stderr, "Returned orbit did not focus its landing\n");
                    running = false; exit_status = 1; break;
                }
                const SDL_Keycode keys[] = {SDLK_TAB};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 303u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 303u && gs.mode == STATE_ORBIT) {
                if (!holamap_route_point_under_cursor(&captive_holamap,
                        &captive_flow_retarget_index) ||
                    captive_flow_retarget_index == captive_native_flight.route_index) {
                    fprintf(stderr, "No alternate native destination selected\n");
                    running = false; exit_status = 1; break;
                }
                const SDL_Keycode keys[] = {SDLK_O};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 306u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 306u && gs.mode == STATE_SPACE_FLIGHT) {
                if (gs.num_levels != 0 ||
                    captive_native_flight.route_index != captive_flow_retarget_index) {
                    fprintf(stderr, "Retargeted flight retained the old dungeon or route\n");
                    running = false; exit_status = 1; break;
                }
                captive_flow_saved_flight = captive_native_flight;
                const SDL_Keycode keys[] = {SDLK_F5, SDLK_F9};
                pushed = captive_flow_push_keys(keys, 2u);
                if (pushed) captive_flow_check_stage = 307u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 307u && gs.mode == STATE_SPACE_FLIGHT) {
                if (!captive_flight_states_equal(&captive_flow_saved_flight,
                                                  &captive_native_flight) ||
                    strcmp(captive_save_notice, _("Game loaded")) != 0) {
                    fprintf(stderr, "Retargeted flight did not survive save/load\n");
                    running = false; exit_status = 1; break;
                }
                captive_flow_check_stage = 304u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 304u && gs.mode == STATE_ORBIT &&
                       captive_orbit_arrived) {
                if (gs.num_levels != 0 ||
                    captive_native_flight.route_index != captive_flow_retarget_index) {
                    fprintf(stderr, "Retargeted orbit retained the old dungeon or route\n");
                    running = false; exit_status = 1; break;
                }
                /* Exercise recovery from an invalid orbit model. Keep the
                 * verified state only for continuing this diagnostic. */
                captive_flow_saved_flight = captive_native_flight;
                captive_flow_cancel_generation = captive_input_reset_generation;
                captive_native_flight.phase = 0u;
                captive_native_flight_update_ms = SDL_GetTicks() >= 74u
                    ? SDL_GetTicks() - 74u : 0u;
                captive_flow_check_stage = 308u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 308u && gs.mode == STATE_HOLAMAP) {
                if (captive_orbit_arrived || captive_native_flight_active ||
                    captive_holamap.flight_target_index != UINT16_MAX ||
                    captive_input_reset_generation != captive_flow_cancel_generation + 1u) {
                    fprintf(stderr, "Invalid native orbit did not recover to the map\n");
                    running = false; exit_status = 1; break;
                }
                /* Loading a well-formed token for the wrong point must also
                 * report the fallback, even when the file itself loaded. */
                gs.captive_saved_orbit_valid = 1u;
                gs.captive_saved_orbit = captive_flow_saved_flight;
                gs.captive_saved_orbit.point_x ^= 1u;
                restore_loaded_game_presentation(&gs, &creatures, &puzzles, &automap_state);
                captive_show_continue_notice(&gs, true);
                if (gs.mode != STATE_HOLAMAP || gs.captive_saved_orbit_valid ||
                    strcmp(captive_save_notice, _("Loaded route could not be verified.")) != 0) {
                    fprintf(stderr, "Invalid loaded route did not report map recovery\n");
                    running = false; exit_status = 1; break;
                }
                captive_native_flight = captive_flow_saved_flight;
                captive_orbit_arrived = true;
                captive_holamap.flight_target_index = captive_native_flight.route_index;
                captive_native_flight_update_ms = SDL_GetTicks();
                gs.mode = STATE_ORBIT;
                const SDL_Keycode keys[] = {SDLK_RETURN};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 305u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 305u && gs.mode == STATE_GAME) {
                if (gs.captive_route_index != captive_flow_retarget_index ||
                    !gs.captive_runtime_active) {
                    fprintf(stderr, "Retargeted landing did not enter the selected dungeon\n");
                    running = false; exit_status = 1; break;
                }
                /* A structurally valid token can still name the wrong
                 * point. Loading must offer map recovery for that case. */
                gs.captive_saved_orbit.point_x ^= 1;
                const SDL_Keycode keys[] = {SDLK_F5, SDLK_F9};
                pushed = captive_flow_push_keys(keys, 2u);
                if (pushed) captive_flow_check_stage = 359u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 359u && gs.mode == STATE_GAME) {
                if (!gs.captive_saved_orbit_valid || captive_can_abandon_dungeon(&gs) ||
                    !captive_can_abandon_to_map(&gs) ||
                    strcmp(captive_save_notice, _("Game loaded")) != 0) {
                    fprintf(stderr, "Mismatched orbit token recovery failed\n");
                    running = false; exit_status = 1; break;
                }
                /* Also exercise an older save with no token at all. */
                gs.captive_saved_orbit_valid = 0u;
                const SDL_Keycode keys[] = {SDLK_F5, SDLK_F9};
                pushed = captive_flow_push_keys(keys, 2u);
                if (pushed) captive_flow_check_stage = 360u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 360u && gs.mode == STATE_GAME) {
                if (gs.captive_saved_orbit_valid || !captive_can_abandon_to_map(&gs) ||
                    strcmp(captive_save_notice, _("Game loaded")) != 0) {
                    fprintf(stderr, "Legacy dungeon did not offer map recovery\n");
                    running = false; exit_status = 1; break;
                }
                const SDL_Keycode keys[] = {SDLK_ESCAPE};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 361u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 361u && gs.mode == STATE_PAUSE) {
                const SDL_Keycode keys[] = {SDLK_DOWN, SDLK_DOWN, SDLK_DOWN,
                                             SDLK_RETURN, SDLK_RETURN};
                pushed = captive_flow_push_keys(keys, 5u);
                if (pushed) captive_flow_check_stage = 362u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 362u && gs.mode == STATE_HOLAMAP) {
                if (gs.num_levels || gs.captive_runtime_active ||
                    !gs.captive_navigation_snapshot.valid || gs.paused ||
                    !captive_holamap.navigation_points_valid) {
                    fprintf(stderr, "Legacy dungeon map recovery failed\n");
                    running = false; exit_status = 1; break;
                }
                printf("Native menu-to-dungeon flow check passed: route, orbit, "
                       "LAND, iris clicks, passage, save/load, abandonment, "
                       "retargeted landing and legacy map recovery\n");
                running = false;
                exit_status = 0;
                break;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 75u && gs.mode == STATE_GAME &&
                       strcmp(captive_save_notice, _("Game saved")) == 0) {
                for (int i = 0; i < 4; ++i) gs.droids[i].hp = 0;
                captive_flow_check_stage = 76u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 76u && gs.mode == STATE_GAMEOVER) {
                captive_flow_previous_slot = quicksave_slot;
                captive_flow_previous_quicksave = custom.quicksave;
                custom.quicksave = true;
                const SDL_Keycode keys[] = {SDLK_F6};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 241u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 241u && gs.mode == STATE_GAMEOVER) {
                if (quicksave_slot != (captive_flow_previous_slot + 1) % 10) {
                    fprintf(stderr, "Game over slot selection failed\n");
                    running = false; exit_status = 1; break;
                }
                const SDL_Keycode keys[] = {SDLK_HOME};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 242u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 242u && gs.mode == STATE_GAMEOVER) {
                if (quicksave_slot != -1) {
                    fprintf(stderr, "Game over default slot selection failed\n");
                    running = false; exit_status = 1; break;
                }
                quicksave_slot = captive_flow_previous_slot;
                custom.quicksave = captive_flow_previous_quicksave;
                const SDL_Keycode keys[] = {SDLK_F9};
                pushed = captive_flow_push_keys(keys, 1u);
                if (pushed) captive_flow_check_stage = 77u;
            } else if (!captive_continue_check_requested &&
                       captive_flow_check_stage == 77u && gs.mode == STATE_GAME) {
                if (all_droids_dead(&gs) ||
                    strcmp(captive_save_notice, _("Game loaded")) != 0) {
                    fprintf(stderr, "Native defeat recovery failed\n");
                    running = false;
                    exit_status = 1;
                    break;
                }
                /* An interaction can move the party while the map is hidden. */
                GameState *probe = malloc(sizeof(*probe));
                PuzzleList *saved_puzzles = malloc(sizeof(*saved_puzzles));
                Automap *probe_map = calloc(1u, sizeof(*probe_map));
                bool map_ok = false;
                if (probe && saved_puzzles && probe_map) {
                    *probe = gs;
                    *saved_puzzles = puzzles;
                    probe->party_dir = DIR_SOUTH;
                    probe->levels[probe->current_level].cells[probe->party_y][probe->party_x].type = CELL_FLOOR;
                    for (int y = 0; y < MAP_HEIGHT && !map_ok; ++y) {
                        for (int x = 0; x < MAP_WIDTH && !map_ok; ++x) {
                            MapCell *cell = &probe->levels[probe->current_level].cells[y][x];
                            if (cell->type != CELL_FLOOR || (cell->captive_code & 0x7eu) == 0x60u ||
                                (x == probe->party_x && y == probe->party_y) ||
                                puzzle_destination_occupied(&creatures, probe->current_level, x, y)) continue;
                            cell->captive_aux &= 0x7fu;
                            automap_restore_captive(probe_map, probe);
                            puzzle_init(&puzzles);
                            puzzles.num_puzzles = 1;
                            puzzles.puzzles[0] = (Puzzle){.type = PUZZLE_TELEPORTER_TRAP,
                                .level = probe->current_level, .x = probe->party_x, .y = probe->party_y,
                                .face = DIR_SOUTH, .target_x = x, .target_y = y};
                            SDL_Event input = {0};
                            input.type = SDL_EVENT_KEY_DOWN;
                            input.key.key = SDLK_RETURN;
                            game_handle_input(probe, &input, probe_map);
                            map_ok = probe->party_x == x && probe->party_y == y &&
                                automap_is_visited(probe_map, probe->current_level, x, y);
                        }
                    }
                    puzzles = *saved_puzzles;
                }
                free(probe_map); free(saved_puzzles); free(probe);
                if (!map_ok) {
                    fprintf(stderr, "Native interaction map synchronization failed\n");
                    running = false; exit_status = 1; break;
                }
                printf("Native menu-to-dungeon flow check passed: route, orbit, "
                       "LAND, iris clicks, passage, pause and defeat recovery; "
                       "returned to (%d,%d)\n", gs.party_x, gs.party_y);
                running = false;
                exit_status = 0;
                break;
            }
            if (!pushed) {
                fprintf(stderr, "Could not queue the native flow-check input at stage %u\n",
                        captive_flow_check_stage);
                running = false;
                exit_status = 1;
                break;
            }
        }
        /* A DOSBox-X debugger session can overwrite MEMDUMP.BIN after each
         * real keypad/mouse action.  Reload only after the file is complete;
         * this keeps the application synchronized with original CAPPO state
         * without inventing a local flight, map or dungeon model. */
        if (captive_dos_memory_active && captive_dos_dump_path) {
            struct stat dump_stat;
            if (stat(captive_dos_dump_path, &dump_stat) == 0 &&
                dump_stat.st_size == (off_t)DOS_VGA_MEMORY_SIZE &&
                captive_dos_dump_stamp(&dump_stat) != captive_dos_dump_mtime_ns) {
                uint8_t *fresh_memory =
                    load_captive_dos_dump(captive_dos_dump_path);
                if (fresh_memory) {
                    free(captive_dos_memory);
                    captive_dos_memory = fresh_memory;
                    captive_dos_dump_mtime_ns = captive_dos_dump_stamp(&dump_stat);
                    captive_dos_runtime_reported = false;
                    printf("Reloaded CAPPO DOSBox-X memory image\n");
                    captive_accept_live_frame(&gs, fresh_memory);
                }
            }
        }
        if (captive_live_session_active &&
            captive_emulator_session_dump_ready(&captive_live_session)) {
            struct stat live_stat;
            if (stat(captive_live_session.dump_path, &live_stat) == 0 &&
                captive_dos_dump_stamp(&live_stat) != captive_dos_dump_mtime_ns) {
                uint8_t *fresh_memory =
                    load_captive_dos_dump(captive_live_session.dump_path);
                if (fresh_memory) {
                    free(captive_dos_memory);
                    captive_dos_memory = fresh_memory;
                    captive_dos_memory_active = true;
                    captive_dos_dump_mtime_ns = captive_dos_dump_stamp(&live_stat);
                    captive_dos_runtime_reported = false;
                    captive_accept_live_frame(&gs, fresh_memory);
                }
            }
        }
        if (captive_live_session_active &&
            ((captive_flight_path_set && gs.mode == STATE_SPACE_FLIGHT) ||
             captive_landing_requested ||
             (gs.mode == STATE_GAME && captive_landed_reference_active))) {
            uint32_t now = SDL_GetTicks();
            if (now - captive_last_transit_wait_ms >= 250U) {
                /* Advance CAPPO's own timer during transit, a requested
                 * landing animation, and the authenticated landed game. No
                 * local coordinates, arrival threshold, or synthetic planet
                 * is introduced. */
                if (captive_emulator_session_wait(&captive_live_session, 8))
                    captive_last_transit_wait_ms = now;
            }
        }
        /* In a live Mission 0001 run, 2,160 CAPPO VRT ticks took 31,472 ms
         * and reached phase 6 at native model update 424. Use the measured
         * 74 ms average cadence; intermediate timing/state parity is still
         * unverified and can vary with DOSBox-X's frame pacing. */
        bool native_flight_surface =
            (captive_native_flight_active && gs.mode == STATE_SPACE_FLIGHT) ||
            (captive_orbit_arrived && !captive_live_session_active && gs.mode == STATE_ORBIT);
        if (native_flight_surface && (native_navigation_focus_lost ||
            native_navigation_minimized || gs.paused || captive_disk_dialog.open)) {
            captive_native_flight_update_ms = SDL_GetTicks();
        } else if (!native_flight_surface && !captive_live_session_active &&
                   (captive_native_flight_active || captive_orbit_arrived)) {
            /* Help and other modal surfaces suspend the orbit clock. Do not
             * replay their elapsed time when the navigation view returns. */
            captive_native_flight_update_ms = SDL_GetTicks();
        } else if (native_flight_surface) {
            /* The input check exercises two extra real flights. Advance
             * their normal update budget without waiting for wall time. */
            if (captive_native_flow_check_requested && gs.mode == STATE_SPACE_FLIGHT &&
                (captive_flow_check_stage == 231u || captive_flow_check_stage == 232u ||
                 captive_flow_check_stage == 234u)) {
                uint64_t now = SDL_GetTicks();
                if (now >= 592u) captive_native_flight_update_ms = now - 592u;
            }
            unsigned ticks = captive_navigation_flight_ticks_due(
                &captive_native_flight_update_ms, SDL_GetTicks());
            while (ticks-- > 0u) {
                if (!captive_navigation_flight_update(
                        &captive_native_flight,
                        captive_transit_tables.direction_thresholds,
                        captive_transit_tables.step_thresholds,
                        captive_transit_tables.orbit_table)) {
                    /* An abandoned dungeon may still be retained in orbit.
                     * Use the normal departure transaction before returning
                     * to the map. If it cannot be saved, keep the dungeon. */
                    if (gs.mode == STATE_ORBIT && gs.num_levels > 0) {
                        if (!captive_holamap.navigation_points_valid ||
                            !captive_leave_native_orbit(&gs)) {
                            captive_native_clear_flight();
                            gs.mode = STATE_GAME;
                            gs.paused = false;
                            ++captive_input_reset_generation;
                            captive_show_notice(_("Orbit interrupted. Returned to the dungeon."),
                                                0xFFFFFF44);
                        } else
                            captive_show_notice(_("Flight interrupted. Select a destination to retry."),
                                                0xFFFFFF44);
                    } else {
                        captive_native_abort_navigation(&gs);
                        captive_show_notice(_("Flight interrupted. Select a destination to retry."),
                                            0xFFFFFF44);
                    }
                    fprintf(stderr,
                            "Native CAPPO flight model rejected its state\n");
                    break;
                }
                captive_native_publish_flight_position(&gs);
                if (captive_native_flight.phase == 6U &&
                    gs.mode == STATE_SPACE_FLIGHT) {
                    /* Panning during transit can move the cursor away from
                     * the destination. Do not publish an unusable orbit. */
                    if (!holamap_prepare_landing_view(&captive_holamap,
                                                       captive_native_flight.route_index)) {
                        captive_native_abort_navigation(&gs);
                        captive_show_notice(_("Landing view unavailable. Select a destination to retry."),
                                            0xFFFFFF44);
                        break;
                    }
                    captive_native_flight_active = false;
                    captive_orbit_arrived = true;
                    gs.mode = STATE_ORBIT;
                    printf("Native CAPPO flight reached verified orbit phase "
                           "for route %u\n",
                           captive_native_flight.route_index);
                    break;
                }
            }
        }
        /* Captive's original holomap/orbit controls use an absolute mouse
         * pointer.  Do not let the optional FPS mouse-look mode hide/capture
         * it while the player is in the real navigation surface. */
        if (gs.game_type == GAME_CAPTIVE &&
            (gs.mode == STATE_HOLAMAP || gs.mode == STATE_ORBIT ||
             gs.mode == STATE_LANDING)) {
            SDL_SetWindowRelativeMouseMode(renderer.window, false);
            SDL_ShowCursor();
        }
        /* The flight clock may advance between queuing the check input and
         * dispatching it. Compare against the state at dispatch time. */
        if (captive_flow_check_stage == 60u)
            captive_flow_saved_flight = captive_native_flight;
        if (gs.game_type == GAME_CAPTIVE && !captive_live_session_active) {
            bool relative = custom.mouse_look && gs.mode == STATE_GAME && !gs.paused &&
                !runtime_popup.open && !captive_disk_dialog.open &&
                captive_password_dialog.result != CAPTIVE_DIALOG_OPEN &&
                !native_navigation_focus_lost && !native_navigation_minimized;
            if (SDL_GetWindowRelativeMouseMode(renderer.window) != relative)
                (void)SDL_SetWindowRelativeMouseMode(renderer.window, relative);
            if (!relative) native_mouse_turn_remainder = 0.0f;
        }
        captive_droid_name_sync_input(renderer.window, &droid_ui, &gs, &droid_name_text_active);
        while (SDL_PollEvent(&event)) {
            /* A load or handoff can occur earlier in this same event batch.
             * Never apply a release from the old view to the new state. */
            if (native_input_generation != captive_input_reset_generation) {
                native_input_generation = captive_input_reset_generation;
                native_map_drag.active = false;
                captive_probe_dragging = false;
                native_droid_drag_slot = -1;
                native_pan_held = CAPTIVE_NAV_ACTION_NONE;
                native_dungeon_held = CAPTIVE_NAV_ACTION_NONE;
                native_pan_next_ms = native_pan_keyboard_next_ms = 0u;
                native_keyboard_next_ms = native_dungeon_next_ms = 0u;
                native_turn_next_ms = 0u;
                native_wait_for_key_release = true;
            }
            captive_droid_name_sync_input(renderer.window, &droid_ui, &gs, &droid_name_text_active);
            if (event.type == SDL_EVENT_QUIT) {
                running = false;
                break;
            }
            if (droid_name_text_active) {
                if (event.type == SDL_EVENT_TEXT_INPUT) {
                    captive_droid_name_handle_text(&droid_ui, &gs, event.text.text);
                    continue;
                }
                if (event.type == SDL_EVENT_KEY_DOWN) {
                    SDL_Keycode key = event.key.key;
                    if (key == SDLK_ESCAPE || key == SDLK_BACKSPACE ||
                        key == SDLK_RETURN || key == SDLK_KP_ENTER) {
                        int input = key == SDLK_ESCAPE ? 0x1b :
                            key == SDLK_BACKSPACE ? 0x08 : 0x0d;
                        (void)droid_ui_name_key(&droid_ui, &gs, input);
                        captive_droid_name_sync_input(renderer.window, &droid_ui, &gs,
                                                      &droid_name_text_active);
                    }
                    continue;
                }
                if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST ||
                    event.type == SDL_EVENT_WINDOW_MINIMIZED) {
                    (void)droid_ui_name_key(&droid_ui, &gs, 0x1b);
                    captive_droid_name_sync_input(renderer.window, &droid_ui, &gs,
                                                  &droid_name_text_active);
                }
            }
            if (captive_password_dialog.result == CAPTIVE_DIALOG_OPEN &&
                (event.type == SDL_EVENT_TEXT_INPUT ||
                 event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_KEY_UP ||
                 event.type == SDL_EVENT_MOUSE_BUTTON_DOWN || event.type == SDL_EVENT_MOUSE_BUTTON_UP ||
                 event.type == SDL_EVENT_MOUSE_WHEEL)) {
                if (event.type == SDL_EVENT_TEXT_INPUT)
                    captive_password_handle_text(event.text.text);
                else if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat) {
                    captive_password_handle_key(event.key.key);
                    if (captive_password_dialog.result != CAPTIVE_DIALOG_OPEN)
                        SDL_StopTextInput(renderer.window);
                }
                continue;
            }
            if ((event.type == SDL_EVENT_WINDOW_FOCUS_LOST ||
                 event.type == SDL_EVENT_WINDOW_MINIMIZED) &&
                captive_password_dialog.result == CAPTIVE_DIALOG_OPEN)
            {
                (void)captive_password_dialog_key(&captive_password_dialog, 27u, 0u);
                SDL_StopTextInput(renderer.window);
            }
            if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST ||
                event.type == SDL_EVENT_WINDOW_MINIMIZED)
                native_mouse_turn_remainder = 0.0f;
            if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST ||
                event.type == SDL_EVENT_WINDOW_MINIMIZED) {
                native_droid_drag_slot = -1;
                captive_probe_dragging = false;
                if (gs.game_type == GAME_CAPTIVE && !captive_live_session_active) {
                    /* Minimized windows may retain keyboard focus on some
                     * hosts. Never repeat a control across that boundary. */
                    native_map_drag.active = false;
                    native_pan_held = CAPTIVE_NAV_ACTION_NONE;
                    native_dungeon_held = CAPTIVE_NAV_ACTION_NONE;
                    native_wait_for_key_release = true;
                }
            }
            if (gs.mode != STATE_HOLAMAP || captive_probe_droid < 0 ||
                event.type == SDL_EVENT_KEY_DOWN)
                captive_probe_dragging = false;
            if (event.type == SDL_EVENT_MOUSE_BUTTON_UP && gs.mode != STATE_INVENTORY)
                native_droid_drag_slot = -1;
            if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST)
                native_navigation_focus_lost = true;
            else if (event.type == SDL_EVENT_WINDOW_FOCUS_GAINED)
                native_navigation_focus_lost = false;
            else if (event.type == SDL_EVENT_WINDOW_MINIMIZED)
                native_navigation_minimized = true;
            else if (event.type == SDL_EVENT_WINDOW_RESTORED)
                native_navigation_minimized = false;
            /* Focus loss and regain can both be queued while the host is
             * suspended. Reanchor here even if no frame ran while unfocused. */
            if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST ||
                event.type == SDL_EVENT_WINDOW_FOCUS_GAINED ||
                event.type == SDL_EVENT_WINDOW_MINIMIZED ||
                event.type == SDL_EVENT_WINDOW_RESTORED) {
                uint64_t now = SDL_GetTicks();
                if (gs.game_type == GAME_CAPTIVE && !captive_live_session_active) {
                    /* A pause and resume can be processed before another
                     * simulation frame. Preserve the fractional dungeon tick
                     * while discarding elapsed host time. */
                    captive_native_tick_clock.initialized = false;
                    captive_native_tick_clock.last_update_ms = now;
                    captive_native_move_clock.initialized = false;
                    captive_native_move_clock.last_update_ms = now;
                    captive_native_move_clock.tick_millis = 0u;
                }
                if (captive_native_reveal.active) captive_reveal_update_ms = now;
                if (captive_native_flight_active || captive_orbit_arrived)
                    captive_native_flight_update_ms = now;
            }

            /* Discard pending disk actions when focus is lost. The dungeon
             * focus handler below can then pause the underlying game. */
            if ((event.type == SDL_EVENT_WINDOW_FOCUS_LOST ||
                 event.type == SDL_EVENT_WINDOW_MINIMIZED) && captive_disk_dialog.open) {
                captive_disk_dialog.open = false;
                captive_disk_dialog.confirm_overwrite = false;
                captive_disk_wheel_remainder = 0.0f;
                gs.paused = gs.mode == STATE_PAUSE;
                if (gs.game_type == GAME_CAPTIVE && !captive_live_session_active)
                    captive_reanchor_modal_clocks(SDL_GetTicks());
            }

            /* A native dungeon must stop immediately when its window loses
             * focus. Release held controls before the next simulation frame. */
            if ((event.type == SDL_EVENT_WINDOW_FOCUS_LOST ||
                 event.type == SDL_EVENT_WINDOW_MINIMIZED) &&
                captive_native_dungeon_present(&gs) &&
                gs.mode == STATE_GAME && !gs.paused && !captive_live_session_active) {
                /* The settings popup is only visible in gameplay. Close it
                 * before pausing so it cannot consume the pause menu input. */
                runtime_popup.open = false;
                memcpy(pause_background, framebuffer, sizeof(pause_background));
                pause_cursor = 0;
                gs.mode = STATE_PAUSE;
                gs.paused = true;
                native_pan_held = CAPTIVE_NAV_ACTION_NONE;
                native_dungeon_held = CAPTIVE_NAV_ACTION_NONE;
                native_wait_for_key_release = true;
                continue;
            }

            /* The dungeon probe view keeps the dungeon and its scheduler alive.
             * Save or load the underlying dungeon, never a navigation save. */
            if (captive_probe_dungeon_overlay && !captive_disk_dialog.open &&
                gs.mode == STATE_HOLAMAP &&
                (event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_KEY_UP ||
                 event.type == SDL_EVENT_MOUSE_BUTTON_DOWN ||
                 event.type == SDL_EVENT_MOUSE_BUTTON_UP ||
                 event.type == SDL_EVENT_MOUSE_MOTION || event.type == SDL_EVENT_MOUSE_WHEEL)) {
                if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
                    SDL_Keycode shortcut = captive_disk_mouse_shortcut(&renderer, &event.button);
                    if (shortcut) {
                        memcpy(captive_disk_dialog.background, framebuffer,
                               sizeof(captive_disk_dialog.background));
                        captive_disk_dialog.open = true;
                        captive_disk_wheel_remainder = 0.0f;
                        captive_disk_dialog.saving = shortcut == SDLK_F5;
                        captive_disk_select_slot(quicksave_slot);
                        captive_disk_feedback();
                        gs.paused = true;
                        continue;
                    }
                }
                if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat &&
                    (event.key.key == SDLK_F5 || event.key.key == SDLK_F9)) {
                    captive_probe_overlay_disk_io(&gs, &creatures, &puzzles, &automap_state,
                                                 event.key.key == SDLK_F5);
                    continue;
                }
                if (captive_native_reveal.active) continue;
                bool close = event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat &&
                             event.key.key == SDLK_ESCAPE;
                close |= event.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
                         event.button.button == SDL_BUTTON_RIGHT;
                if (close) {
                    captive_probe_droid = captive_probe_slot = -1;
                    captive_probe_dragging = false;
                    captive_probe_dungeon_overlay = false;
                    gs.mode = STATE_GAME;
                    ++captive_input_reset_generation;
                    captive_reanchor_modal_clocks(SDL_GetTicks());
                    continue;
                }
                if (event.type == SDL_EVENT_KEY_DOWN) {
                    switch (event.key.key) {
                        case SDLK_UP: case SDLK_W: case SDLK_KP_8:
                            holamap_apply_navigation_action(&captive_holamap, CAPTIVE_NAV_ACTION_UP);
                            break;
                        case SDLK_DOWN: case SDLK_S: case SDLK_KP_2:
                            holamap_apply_navigation_action(&captive_holamap, CAPTIVE_NAV_ACTION_DOWN);
                            break;
                        case SDLK_LEFT: case SDLK_A: case SDLK_KP_4:
                            holamap_apply_navigation_action(&captive_holamap, CAPTIVE_NAV_ACTION_LEFT);
                            break;
                        case SDLK_RIGHT: case SDLK_D: case SDLK_KP_6:
                            holamap_apply_navigation_action(&captive_holamap, CAPTIVE_NAV_ACTION_RIGHT);
                            break;
                        case SDLK_EQUALS: case SDLK_PLUS: case SDLK_KP_3:
                            holamap_zoom_in(&captive_holamap);
                            break;
                        case SDLK_MINUS: case SDLK_KP_1:
                            holamap_zoom_out(&captive_holamap);
                            break;
                        case SDLK_KP_5:
                            if (!event.key.repeat) holamap_center_cursor(&captive_holamap);
                            break;
                        case SDLK_SPACE:
                            if (!event.key.repeat)
                                captive_drop_selected_probe(&gs, CAPTIVE_NAVIGATION_FRAME_LEFT + 72,
                                                            CAPTIVE_NAVIGATION_FRAME_TOP + 56);
                            break;
                        default: break;
                    }
                } else if (event.type == SDL_EVENT_MOUSE_WHEEL) {
                    if (event.wheel.y > 0) holamap_zoom_in(&captive_holamap);
                    if (event.wheel.y < 0) holamap_zoom_out(&captive_holamap);
                } else if ((event.type == SDL_EVENT_MOUSE_BUTTON_DOWN ||
                            event.type == SDL_EVENT_MOUSE_BUTTON_UP) &&
                           event.button.button == SDL_BUTTON_LEFT && captive_probe_droid >= 0) {
                    float x, y;
                    if (window_to_canvas(&renderer, event.button.x, event.button.y, &x, &y)) {
                        if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && captive_probe_handle_at(x, y))
                            captive_probe_dragging = true;
                        else if ((event.type == SDL_EVENT_MOUSE_BUTTON_DOWN || captive_probe_dragging) &&
                                 holamap_contains_map_pixel((int)x, (int)y))
                            captive_drop_selected_probe(&gs, (int)x, (int)y);
                    }
                    if (event.type == SDL_EVENT_MOUSE_BUTTON_UP) captive_probe_dragging = false;
                }
                continue;
            }

            if (captive_disk_dialog.open) {
                bool confirm = false, cancel = false;
                bool overwrite_approved = false;
                if (captive_disk_dialog.confirm_overwrite) {
                    if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat) {
                        overwrite_approved = event.key.key == SDLK_RETURN ||
                                             event.key.key == SDLK_KP_ENTER;
                        cancel = event.key.key == SDLK_ESCAPE;
                    } else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
                        float x, y;
                        if (event.button.button == SDL_BUTTON_RIGHT) cancel = true;
                        else if (event.button.button == SDL_BUTTON_LEFT &&
                                 window_to_canvas(&renderer, event.button.x, event.button.y,
                                                  &x, &y) && x >= 67 && x < 253) {
                            overwrite_approved = y >= 91 && y < 106;
                            cancel = y >= 106 && y < 125;
                        }
                    }
                    if (cancel || overwrite_approved)
                        captive_disk_dialog.confirm_overwrite = false;
                    if (!overwrite_approved) continue;
                    confirm = true;
                }
                else if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat) {
                    switch (event.key.key) {
                        case SDLK_UP: case SDLK_W: case SDLK_KP_8:
                            captive_disk_step_slot(-1);
                            break;
                        case SDLK_DOWN: case SDLK_S: case SDLK_KP_2:
                            captive_disk_step_slot(1);
                            break;
                        case SDLK_HOME: captive_disk_choose_slot(-1); break;
                        case SDLK_END: captive_disk_choose_slot(9); break;
                        case SDLK_0: captive_disk_choose_slot(9); break;
                        case SDLK_1: case SDLK_2: case SDLK_3: case SDLK_4: case SDLK_5:
                        case SDLK_6: case SDLK_7: case SDLK_8: case SDLK_9:
                            captive_disk_choose_slot((int)event.key.key - SDLK_1);
                            break;
                        case SDLK_RETURN: case SDLK_KP_ENTER: confirm = true; break;
                        case SDLK_ESCAPE: cancel = true; break;
                        default: break;
                    }
                } else if (event.type == SDL_EVENT_MOUSE_WHEEL) {
                    float x, y;
                    if (window_to_canvas(&renderer, event.wheel.mouse_x, event.wheel.mouse_y,
                                         &x, &y) && x >= 50 && x < 155 && y >= 35 && y < 167) {
                        float delta = event.wheel.y;
                        if (event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED) delta = -delta;
                        int steps = captive_navigation_wheel_steps(&captive_disk_wheel_remainder, delta);
                        if (steps) captive_disk_step_slot(-steps);
                    }
                } else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
                    float x, y;
                    if (event.button.button == SDL_BUTTON_RIGHT) cancel = true;
                    else if (event.button.button == SDL_BUTTON_LEFT &&
                             window_to_canvas(&renderer, event.button.x, event.button.y, &x, &y)) {
                        if (x >= 50 && x < 155 && y >= 35 && y < 167) {
                            captive_disk_choose_slot((int)(y - 35) / 12 - 1);
                            confirm = event.button.clicks >= 2;
                        } else if (x >= 165 && x < 268 && y >= 118 && y < 134)
                            confirm = true;
                        else if (x >= 165 && x < 268 && y >= 134 && y < 150)
                            cancel = true;
                    }
                }
                /* A file may have appeared since the slot was selected.
                 * Refresh before asking for overwrite approval. */
                if (confirm && captive_disk_dialog.saving && !overwrite_approved)
                    captive_disk_select_slot(captive_disk_dialog.slot);
                if (confirm && !captive_disk_dialog.saving && !captive_disk_dialog.has_save)
                    confirm = false;
                if (confirm && captive_disk_dialog.saving && captive_disk_dialog.slot_exists &&
                    !overwrite_approved) {
                    captive_disk_dialog.confirm_overwrite = true;
                    captive_disk_feedback();
                    continue;
                }
                if (!confirm && !cancel) continue;
                captive_disk_feedback();
                captive_disk_dialog.open = false;
                captive_disk_wheel_remainder = 0.0f;
                gs.paused = gs.mode == STATE_PAUSE;
                if (gs.game_type == GAME_CAPTIVE && !captive_live_session_active)
                    captive_reanchor_modal_clocks(SDL_GetTicks());
                memcpy(framebuffer, captive_disk_dialog.background,
                       sizeof(captive_disk_dialog.background));
                if (cancel) continue;
                captive_dialog_previous_slot = quicksave_slot;
                quicksave_slot = captive_disk_dialog.slot;
                SDL_Event key = {0};
                key.type = SDL_EVENT_KEY_DOWN;
                key.key.key = captive_disk_dialog.saving ? SDLK_F5 : SDLK_F9;
                if (captive_probe_dungeon_overlay && gs.mode == STATE_HOLAMAP) {
                    captive_probe_overlay_disk_io(&gs, &creatures, &puzzles, &automap_state,
                                                 captive_disk_dialog.saving);
                    continue;
                }
                event = key;
            }

            /* Suspend navigation during the reveal. Disk shortcuts remain
             * available through the keyboard and the visible disk icon. */
            if (gs.mode == STATE_HOLAMAP && captive_native_reveal.active &&
                !(event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat &&
                  (event.key.key == SDLK_F5 || event.key.key == SDLK_F9)) &&
                !(event.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
                  captive_disk_mouse_shortcut(&renderer, &event.button)))
                continue;
            if (gs.game_type == GAME_CAPTIVE && !captive_live_session_active &&
                event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_F6 &&
                (gs.mode == STATE_HOLAMAP || gs.mode == STATE_SPACE_FLIGHT ||
                 gs.mode == STATE_ORBIT || gs.mode == STATE_GAMEOVER ||
                 (gs.mode == STATE_PAUSE && captive_native_dungeon_present(&gs)))) {
                if (!event.key.repeat) captive_cycle_quicksave_slot();
                continue;
            }
            if (gs.game_type == GAME_CAPTIVE &&
                ((gs.mode == STATE_GAME && gs.num_levels > 0) ||
                 gs.mode == STATE_HOLAMAP || gs.mode == STATE_SPACE_FLIGHT ||
                 gs.mode == STATE_ORBIT) &&
                !captive_live_session_active &&
                event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
                SDL_Keycode shortcut = captive_disk_mouse_shortcut(&renderer, &event.button);
                if (shortcut) {
                    memcpy(captive_disk_dialog.background, framebuffer,
                           sizeof(captive_disk_dialog.background));
                    captive_disk_dialog.open = true;
                    captive_disk_wheel_remainder = 0.0f;
                    captive_disk_dialog.saving = shortcut == SDLK_F5;
                    captive_disk_select_slot(quicksave_slot);
                    captive_disk_feedback();
                    native_pan_held = CAPTIVE_NAV_ACTION_NONE;
                    native_dungeon_held = CAPTIVE_NAV_ACTION_NONE;
                    gs.paused = true;
                    continue;
                }
            }

            /* Map clicks focus a discovered route or center the view.
             * A drag pans without also triggering a click. */
            if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST ||
                (native_map_drag.active && (gs.mode != native_map_drag_mode ||
                 gs.paused || captive_live_session_active || captive_probe_droid >= 0)))
                native_map_drag.active = false;
            if (gs.game_type == GAME_CAPTIVE && !captive_live_session_active &&
                !gs.paused && captive_probe_droid < 0 &&
                (gs.mode == STATE_HOLAMAP || gs.mode == STATE_ORBIT ||
                 gs.mode == STATE_SPACE_FLIGHT)) {
                float mx, my;
                if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
                    event.button.button == SDL_BUTTON_LEFT &&
                    window_to_canvas(&renderer, event.button.x, event.button.y, &mx, &my) &&
                    holamap_drag_begin(&native_map_drag, (int)mx, (int)my)) {
                    native_map_drag_mode = gs.mode;
                    continue;
                }
                bool release = event.type == SDL_EVENT_MOUSE_BUTTON_UP &&
                               event.button.button == SDL_BUTTON_LEFT;
                if (native_map_drag.active &&
                    (event.type == SDL_EVENT_MOUSE_MOTION || release)) {
                    float wx = release ? event.button.x : event.motion.x;
                    float wy = release ? event.button.y : event.motion.y;
                    bool on_canvas = window_to_canvas(&renderer, wx, wy, &mx, &my);
                    if (release) {
                        if (holamap_drag_end(&captive_holamap, &native_map_drag,
                                             on_canvas, on_canvas ? (int)mx : 0,
                                             on_canvas ? (int)my : 0)) {
                            uint16_t route;
                            if (!holamap_pick_landing_route(&captive_holamap,
                                    native_map_drag.x, native_map_drag.y, &route) ||
                                !holamap_focus_landing_route(&captive_holamap, route))
                                (void)holamap_center_map_pixel(&captive_holamap,
                                    native_map_drag.x, native_map_drag.y);
                        }
                    } else if (on_canvas)
                        holamap_drag_update(&captive_holamap, &native_map_drag, (int)mx, (int)my);
                    continue;
                }
            }

            /* Holding a native map arrow repeats the same discrete CAPPO
             * pan action as a click. Other controls remain single press. */
            if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST ||
                (event.type == SDL_EVENT_MOUSE_BUTTON_UP &&
                 event.button.button == SDL_BUTTON_LEFT)) {
                native_pan_held = CAPTIVE_NAV_ACTION_NONE;
                native_dungeon_held = CAPTIVE_NAV_ACTION_NONE;
            }
            if (gs.game_type == GAME_CAPTIVE && !captive_live_session_active &&
                (gs.mode == STATE_HOLAMAP || gs.mode == STATE_ORBIT ||
                 gs.mode == STATE_SPACE_FLIGHT) &&
                event.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
                event.button.button == SDL_BUTTON_LEFT) {
                CaptiveNavigationAction action;
                if (captive_navigation_mouse_action(&renderer, &event.button,
                                                     &action) &&
                    (action == CAPTIVE_NAV_ACTION_UP ||
                     action == CAPTIVE_NAV_ACTION_DOWN ||
                     action == CAPTIVE_NAV_ACTION_LEFT ||
                     action == CAPTIVE_NAV_ACTION_RIGHT)) {
                    native_pan_held = action;
                    native_pan_mode = gs.mode;
                    native_pan_next_ms = SDL_GetTicks() + 300u;
                }
            }

            if (gs.game_type == GAME_CAPTIVE && gs.mode == STATE_GAME &&
                !captive_live_session_active && event.type == SDL_EVENT_KEY_DOWN &&
                captive_native_movement_key(event.key.key)) {
                /* Host key-repeat timing varies. Movement is repeated by the
                 * native clock below and recorded once per dispatched input. */
                if (event.key.repeat) continue;
                if (captive_native_turn_key(event.key.key))
                    native_turn_next_ms = SDL_GetTicks() + 75u;
                else
                    native_keyboard_next_ms = SDL_GetTicks() + 75u;
            }

            if (gs.game_type == GAME_CAPTIVE && !captive_live_session_active &&
                (gs.mode == STATE_HOLAMAP || gs.mode == STATE_ORBIT ||
                 gs.mode == STATE_SPACE_FLIGHT) &&
                event.type == SDL_EVENT_KEY_DOWN &&
                captive_native_pan_key(event.key.key) != CAPTIVE_NAV_ACTION_NONE) {
                if (event.key.repeat) continue;
                native_pan_keyboard_next_ms = SDL_GetTicks() + 75u;
            }

            /* Ignore host-generated repeats before recording an interaction.
             * Held movement uses its own simulation cadence. */
            if (gs.game_type == GAME_CAPTIVE && gs.mode == STATE_GAME &&
                event.type == SDL_EVENT_KEY_DOWN && event.key.repeat &&
                captive_native_interaction_key(event.key.key))
                continue;

            if (custom.replay_record && gs.game_type == GAME_CAPTIVE &&
                gs.mode == STATE_GAME && event.type == SDL_EVENT_KEY_DOWN) {
                uint8_t action;
                if (captive_replay_encode_key(event.key.key, &action))
                    replay_record_input(&replay, gs.tick, action, 0);
            }

            if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat &&
                event.key.key == SDLK_F10 &&
                gs.mode == STATE_GAME) {
                runtime_popup.open = !runtime_popup.open;
                continue;
            }
            if (runtime_popup.open) {
                popup_handle_event(&gs, &config, &renderer, &custom, &event);
                /* A runtime option may change the game mode (for example
                 * COMPLETE OBJECTIVE enters the Captive holomap).  The
                 * popup is only rendered in STATE_GAME; leaving it marked
                 * open here would create an invisible modal that swallowed
                 * every subsequent event until F10/Escape was pressed. */
                if (gs.mode != STATE_GAME)
                    runtime_popup.open = false;
                continue;
            }

            /* The native center button is also available on keypad 5.
             * Live CAPPO keeps its original scan behavior. */
            if (gs.game_type == GAME_CAPTIVE && !captive_live_session_active &&
                (gs.mode == STATE_HOLAMAP || gs.mode == STATE_ORBIT ||
                 gs.mode == STATE_SPACE_FLIGHT) &&
                event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_KP_5) {
                if (!event.key.repeat) holamap_center_cursor(&captive_holamap);
                continue;
            }

            if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST ||
                native_map_wheel_mode != gs.mode) {
                native_map_wheel_remainder = 0.0f;
                native_map_wheel_mode = gs.mode;
            }
            if (event.type == SDL_EVENT_MOUSE_WHEEL &&
                gs.game_type == GAME_CAPTIVE && !captive_live_session_active &&
                (gs.mode == STATE_HOLAMAP || gs.mode == STATE_ORBIT ||
                 gs.mode == STATE_SPACE_FLIGHT)) {
                float x, y;
                if (window_to_canvas(&renderer, event.wheel.mouse_x,
                        event.wheel.mouse_y, &x, &y) &&
                    holamap_contains_map_pixel((int)x, (int)y)) {
                    float delta = event.wheel.y;
                    if (event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED)
                        delta = -delta;
                    int steps = captive_navigation_wheel_steps(
                        &native_map_wheel_remainder, delta);
                    while (steps > 0) {
                        holamap_zoom_in(&captive_holamap);
                        --steps;
                    }
                    while (steps < 0) {
                        holamap_zoom_out(&captive_holamap);
                        ++steps;
                    }
                }
                continue;
            }

            switch (gs.mode) {
                case STATE_MENU: {
                    menu_idle_ticks = 0;
                    MenuResult result;
                    if (event.type == SDL_EVENT_MOUSE_MOTION) {
                        float mx, my;
                        if (window_to_canvas(&renderer, event.motion.x, event.motion.y, &mx, &my))
                            start_menu_handle_mouse_motion(&menu, mx, my);
                        result = MENU_RESULT_NONE;
                    } else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
                        event.button.button == SDL_BUTTON_LEFT) {
                        float x, y;
                        result = window_to_canvas(&renderer, event.button.x, event.button.y, &x, &y)
                            ? start_menu_handle_click(&menu, x, y)
                            : MENU_RESULT_NONE;
                    } else {
                        result = start_menu_handle_event(&menu, &event);
                    }
                    if (pause_settings_active) {
                        if (!menu.in_settings) {
                            apply_menu_config(&config, &menu, &custom);
                            gs.config = config;
                            renderer_set_effects(&renderer, config.bilinear,
                                config.scanlines, config.crt_curvature,
                                config.brightness, config.contrast, config.gamma);
                            renderer_apply_display(&renderer, &config);
                            apply_menu_audio(&menu);
                            pause_settings_active = false;
                            gs.mode = STATE_PAUSE;
                            gs.paused = true;
                        }
                        break;
                    }
                    switch (result) {
                        case MENU_RESULT_START_CAPTIVE:
                            quicksave_slot = custom.quicksave ? 0 : -1;
                            /* Starting a new session must not inherit the
                             * previous dungeon after returning from pause.
                             * Continue uses load_game() below and therefore
                             * deliberately does not take this path. */
                            combat_init(&creatures);
                            puzzle_init(&puzzles);
                            automap_init(&automap_state);
                            apply_menu_config(&config, &menu, &custom);
                            renderer_set_effects(&renderer, config.bilinear,
                                                 config.scanlines,
                                                 config.crt_curvature,
                                                 config.brightness,
                                                 config.contrast, config.gamma);
                            renderer_apply_display(&renderer, &config);
                            apply_menu_audio(&menu);
                            vfs_free(&vfs);
                            vfs_init(&vfs, config.data_path);
                            /* Bind navigation data to this VFS even when
                             * validation fails; the loader clears any cached
                             * values before attempting to read CAPPO.EXE. */
                            captive_load_navigation_points(&vfs);
                            if (!validate_data_path(&vfs)) {
                                show_missing_data_dialog(config.data_path);
                                break;
                            }
                            if (!captive_native_data_ready(renderer.window)) break;
                            captive_init_native_state(&gs);
                            gs.config = config;
                            /* Starting from mission 1 resets the holomap
                             * view after binding its decoded points. */
                            captive_reset_session_presentation();
                            gs.mode = STATE_HOLAMAP;
                            captive_holamap_reset(&gs);
                            /* Captive renders natively, reading its assets
                             * directly from the archive (zip/ADF/ISO) via the
                             * VFS.  OpenCaptive never shells out to DOSBox and
                             * never unpacks game data to disk. */
                            fade_target = gs.mode;
                            gs.mode = STATE_LOADING;
                            loading_frames = 0;
                            break;
                        case MENU_RESULT_START_LIBERATION:
                            /* A fresh Liberation game must not inherit the
                             * previous Captive/Liberation session. Continue
                             * uses the save-specific path below. */
                            game_state_init(&gs, GAME_LIBERATION, 1);
                            combat_init(&creatures);
                            puzzle_init(&puzzles);
                            apply_menu_config(&config, &menu, &custom);
                            gs.config = config;
                            renderer_set_effects(&renderer, config.bilinear,
                                                 config.scanlines,
                                                 config.crt_curvature,
                                                 config.brightness,
                                                 config.contrast, config.gamma);
                            renderer_apply_display(&renderer, &config);
                            apply_menu_audio(&menu);
                            vfs_free(&vfs);
                            vfs_init(&vfs, config.data_path);
                            liberation_data_close(&liberation_data);
                            if (!liberation_data_open_source(&liberation_data, &vfs,
                                                             (LiberationSource)menu.liberation_source_choice)) {
                                show_missing_liberation_data_dialog(config.data_path);
                                break;
                            }
                            load_liberation_mission_menu();
                            lib_city_generated = false;
                            start_liberation_session(&gs);
                            fade_target = gs.mode;
                            gs.mode = STATE_LOADING;
                            loading_frames = 0;
                            break;
                        case MENU_RESULT_CONTINUE_CAPTIVE:
                            gs.game_type = GAME_CAPTIVE;
                            apply_menu_config(&config, &menu, &custom);
                            gs.config = config;
                            renderer_set_effects(&renderer, config.bilinear,
                                                 config.scanlines,
                                                 config.crt_curvature,
                                                 config.brightness,
                                                 config.contrast, config.gamma);
                            renderer_apply_display(&renderer, &config);
                            apply_menu_audio(&menu);
                            vfs_free(&vfs);
                            vfs_init(&vfs, config.data_path);
                            /* Keep fallback navigation data tied to the
                             * selected directory, including failed saves or
                             * a subsequently rejected data path. */
                            captive_load_navigation_points(&vfs);
                            if (!validate_data_path(&vfs)) {
                                show_missing_data_dialog_diag(config.data_path, vfs.num_zips);
                                break;
                            }
                            if (!captive_native_data_ready(renderer.window)) break;
                            textures_loaded = reload_captive_assets(&atlas, &vfs, &hud_bg, &shop_bg);
                            if (!textures_loaded) {
                                show_missing_data_dialog_diag(config.data_path, vfs.num_zips);
                                break;
                            }
                            {
                                int continue_slot = -1;
                                bool used_fallback = false;
                                bool loaded = start_menu_load_captive_save(
                                    &menu, &gs, &creatures, &puzzles,
                                    &continue_slot, &used_fallback);
                                if (loaded) {
                                    restore_loaded_game_presentation(&gs, &creatures, &puzzles, &automap_state);
                                    quicksave_slot = continue_slot;
                                    captive_show_continue_notice(&gs, used_fallback);
                                } else {
                                    /* Keep the launcher open when no save
                                     * can be loaded. Starting a new game here
                                     * would discard the player's intent. */
                                    start_menu_check_saves(&menu);
                                    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR,
                                        _("Could not load game"),
                                        _("No valid Captive save could be loaded."),
                                        renderer.window);
                                }
                            }
                            break;
                        case MENU_RESULT_CONTINUE_LIBERATION:
                            apply_menu_config(&config, &menu, &custom);
                            gs.config = config;
                            renderer_set_effects(&renderer, config.bilinear,
                                                 config.scanlines,
                                                 config.crt_curvature,
                                                 config.brightness,
                                                 config.contrast, config.gamma);
                            renderer_apply_display(&renderer, &config);
                            apply_menu_audio(&menu);
                            vfs_free(&vfs);
                            vfs_init(&vfs, config.data_path);
                            liberation_data_close(&liberation_data);
                            if (!liberation_data_open(&liberation_data, &vfs)) {
                                show_missing_liberation_data_dialog(config.data_path);
                                break;
                            }
                            load_liberation_mission_menu();
                            {
                                LibSaveData save;
                                char spath[SAVE_DIRECTORY_MAX + 64];
                                if (save_path_for_read(app_save_directory,
                                        "liberation.sav", spath, sizeof(spath)) &&
                                    lib_save_read(&save, spath)) {
                                    gs.mission = (int)save.mission;
                                    gs.mission_seed =
                                        ((uint32_t)save.seed_hi << 16) |
                                        save.seed_lo;
                                    lib_city_generated = false;
                                    start_liberation_session(&gs);
                                    restore_liberation_save_state(&gs, &save);
                                } else {
                                    /* Do not continue with a stale session if
                                     * the advertised save disappeared or is
                                     * corrupt between menu scan and load. */
                                    OpenCaptiveConfig preserved_config = gs.config;
                                    game_state_init(&gs, GAME_LIBERATION, 1);
                                    gs.config = preserved_config;
                                    combat_init(&creatures);
                                    puzzle_init(&puzzles);
                                    lib_city_generated = false;
                                    start_liberation_session(&gs);
                                }
                                fade_target = gs.mode;
                                gs.mode = STATE_LOADING;
                                loading_frames = 0;
                            }
                            break;
                        case MENU_RESULT_START_CAPTIVE_EMULATOR:
                            apply_menu_config(&config, &menu, &custom);
                            gs.config = config;
                            vfs_free(&vfs);
                            vfs_init(&vfs, config.data_path);
                            captive_load_navigation_points(&vfs);
                            if (!captive_start_live_session(config.data_path,
                                                            &gs)) {
                                SDL_ShowSimpleMessageBox(
                                    SDL_MESSAGEBOX_ERROR,
                                    "Unable to start Captive emulator session",
                                    "Check that the configured local game "
                                    "folder contains CAPTIVE.BAT and that "
                                    "DOSBox-X and Expect are installed. The "
                                    "original files are read in place.",
                                    renderer.window);
                            } else {
                                /* The original emulator owns game audio. */
                                music_stop(&music_sys);
                            }
                            break;
                        case MENU_RESULT_QUIT:
                            running = false;
                            break;
                        default: break;
                    }
                    break;
                }
                case STATE_INTRO:
                    if (event.type == SDL_EVENT_KEY_DOWN) {
                        if (intro_loaded) {
                            anm_free(&intro_anim);
                            intro_loaded = false;
                        }
                        intro_frame = 0;
                        music_play_for_game(&gs, MUSIC_BASE);
                        captive_holamap_reset(&gs);
                        gs.mode = STATE_HOLAMAP;
                    }
                    break;
                case STATE_DROID_CONFIG:
                    if (event.type == SDL_EVENT_KEY_DOWN) {
                        if (droid_config_renaming) {
                            SDL_Keycode k = event.key.key;
                            Droid *rd = &gs.droids[droid_config_cursor];
                            if (k == SDLK_RETURN || k == SDLK_KP_ENTER) {
                                droid_config_renaming = false;
                            } else if (k == SDLK_ESCAPE) {
                                snprintf(rd->name, sizeof(rd->name), "%s",
                                         droid_config_original_name);
                                droid_config_name_pos = (int)strlen(rd->name);
                                droid_config_renaming = false;
                            } else if (k == SDLK_BACKSPACE && droid_config_name_pos > 0) {
                                rd->name[--droid_config_name_pos] = '\0';
                            } else if (droid_config_name_pos <
                                       (gs.game_type == GAME_CAPTIVE
                                            ? DROID_NAME_MAX_LENGTH : 14)) {
                                char ch = 0;
                                if (k >= SDLK_A && k <= SDLK_Z)
                                    ch = (char)('A' + (k - SDLK_A));
                                else if (k >= SDLK_0 && k <= SDLK_9)
                                    ch = (char)('0' + (k - SDLK_0));
                                else if (k == SDLK_MINUS) ch = '-';
                                else if (k == SDLK_SPACE) ch = ' ';
                                if (ch) {
                                    rd->name[droid_config_name_pos++] = ch;
                                    rd->name[droid_config_name_pos] = '\0';
                                }
                            }
                        } else {
                            if (event.key.key == SDLK_UP && droid_config_cursor > 0)
                                droid_config_cursor--;
                            else if (event.key.key == SDLK_DOWN && droid_config_cursor < 3)
                                droid_config_cursor++;
                            else if (event.key.key == SDLK_R) {
                                droid_config_renaming = true;
                                snprintf(droid_config_original_name,
                                         sizeof(droid_config_original_name), "%s",
                                         gs.droids[droid_config_cursor].name);
                                droid_config_name_pos = (int)strlen(gs.droids[droid_config_cursor].name);
                            } else if (event.key.key == SDLK_S) {
                                // Swap weapons between selected droid and next
                                int next = (droid_config_cursor + 1) % 4;
                                uint8_t tmp[2];
                                tmp[0] = gs.droids[droid_config_cursor].weapons[0];
                                tmp[1] = gs.droids[droid_config_cursor].weapons[1];
                                gs.droids[droid_config_cursor].weapons[0] = gs.droids[next].weapons[0];
                                gs.droids[droid_config_cursor].weapons[1] = gs.droids[next].weapons[1];
                                gs.droids[next].weapons[0] = tmp[0];
                                gs.droids[next].weapons[1] = tmp[1];
                                uint16_t td = gs.droids[droid_config_cursor].weapon_damage;
                                gs.droids[droid_config_cursor].weapon_damage = gs.droids[next].weapon_damage;
                                gs.droids[next].weapon_damage = td;
                            } else if (event.key.key == SDLK_RETURN ||
                                       event.key.key == SDLK_KP_ENTER) {
                                if (gs.game_type == GAME_CAPTIVE && gs.num_levels == 0) {
                                    /* CAPPO's original mission/base records are
                                     * still being decoded.  Never substitute
                                     * map_gen output when real Captive media is
                                     * present; keep the authentic holomap path. */
                                }
                                captive_holamap_reset(&gs);
                                gs.mode = STATE_HOLAMAP;
                            }
                        }
                    }
                    break;
                case STATE_GAME:
                    if (gs.game_type == GAME_CAPTIVE &&
                        captive_live_session_active &&
                        event.type == SDL_EVENT_KEY_DOWN &&
                        event.key.key == SDLK_F11 &&
                        !captive_import_live_dungeon_snapshot(
                            &gs, &automap_state)) {
                        printf("No unique validated CAPPO dungeon snapshot is ready; wait until LAND completes, then press F11 again\n");
                    } else if (gs.game_type == GAME_CAPTIVE &&
                        captive_live_session_active &&
                        event.type == SDL_EVENT_KEY_DOWN &&
                        event.key.key == SDLK_F12) {
                        /* F12 is the host-side escape hatch. The original
                         * Escape key remains available to CAPPO below. */
                        captive_emulator_session_stop(&captive_live_session);
                        captive_live_session_active = false;
                        captive_live_mouse_dx = 0.0f;
                        captive_live_mouse_dy = 0.0f;
                        free(captive_dos_memory);
                        captive_dos_memory = NULL;
                        captive_dos_memory_active = false;
                        gs.mode = STATE_MENU;
                        sync_menu_from_config(&menu, &config, &custom,
                                              music_sys.enabled,
                                              sound_sys.enabled);
                    } else if (event.type == SDL_EVENT_KEY_DOWN &&
                               event.key.key == SDLK_ESCAPE) {
                        if (gs.game_type == GAME_CAPTIVE &&
                            captive_landed_reference_active &&
                            !captive_live_session_active) {
                            /* The original landed frame is a real CAPPO
                             * checkpoint. Until live dungeon records are
                             * decoded, Escape is the safe state change from
                             * this authenticated presentation. */
                            captive_landed_reference_active = false;
                            captive_holamap_reset(&gs);
                            gs.mode = STATE_HOLAMAP;
                            music_play_for_game(&gs, MUSIC_HOLOMAP);
                            break;
                        }
                        if (gs.game_type == GAME_LIBERATION && liberation_intro_active) {
                            liberation_intro_active = false;
                            liberation_mission_menu_active =
                                liberation_mission_menu_pixels != NULL;
                        } else {
                            memcpy(pause_background, framebuffer,
                                   sizeof(pause_background));
                            captive_event_pause = false;
                            pause_cursor = 0;
                            gs.mode = STATE_PAUSE;
                            gs.paused = true;
                        }
                    } else if (gs.game_type == GAME_CAPTIVE &&
                               captive_live_session_active &&
                               event.type == SDL_EVENT_MOUSE_MOTION) {
                        captive_live_send_mouse_motion(event.motion.xrel,
                                                       event.motion.yrel);
                    } else if (gs.game_type == GAME_CAPTIVE && !captive_live_session_active &&
                               event.type == SDL_EVENT_MOUSE_MOTION && custom.mouse_look &&
                               !gs.paused && !custom.replay_playback &&
                               !runtime_popup.open && !captive_disk_dialog.open &&
                               SDL_GetWindowRelativeMouseMode(renderer.window)) {
                        int turns = captive_native_mouse_turn_steps(&native_mouse_turn_remainder,
                            event.motion.xrel * custom.mouse_sensitivity);
                        int direction = turns < 0 ? -1 : 1;
                        while (turns) {
                            if (custom.replay_record)
                                replay_record_input(&replay, gs.tick, direction < 0 ? 5 : 6, 0u);
                            (void)game_state_turn_party(&gs, direction);
                            turns -= direction;
                        }
                    } else if (gs.game_type == GAME_CAPTIVE &&
                               captive_live_session_active &&
                               (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN ||
                                event.type == SDL_EVENT_MOUSE_BUTTON_UP)) {
                        uint8_t dos_button;
                        switch (event.button.button) {
                            case SDL_BUTTON_LEFT: dos_button = 0; break;
                            case SDL_BUTTON_RIGHT: dos_button = 1; break;
                            case SDL_BUTTON_MIDDLE: dos_button = 2; break;
                            default: break;
                        }
                        if (event.button.button == SDL_BUTTON_LEFT ||
                            event.button.button == SDL_BUTTON_RIGHT ||
                            event.button.button == SDL_BUTTON_MIDDLE)
                            (void)captive_emulator_session_send_mouse_button(
                                &captive_live_session, dos_button,
                                event.type == SDL_EVENT_MOUSE_BUTTON_DOWN);
                    } else if (gs.game_type == GAME_CAPTIVE &&
                               captive_live_session_active &&
                               event.type == SDL_EVENT_KEY_DOWN) {
                        (void)captive_live_send_game_key(event.key.key);
                    } else if (gs.game_type == GAME_CAPTIVE &&
                               gs.num_levels > 0 &&
                               event.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
                               event.button.button == SDL_BUTTON_LEFT) {
                        float canvas_x, canvas_y;
                        int map_x, map_y, face;
                        unsigned corner;
                        if (window_to_canvas(&renderer, event.button.x,
                                             event.button.y, &canvas_x, &canvas_y) &&
                            captive_native_start_checked_carving(&gs, (int)canvas_x,
                                (int)canvas_y, &captive_dungeon_bridge)) {
                            /* The original command starts the timed map operation. */
                        } else if (window_to_canvas(&renderer, event.button.x,
                                             event.button.y,
                                             &canvas_x, &canvas_y) &&
                            viewport_iris_button_at(
                                &gs, (int)canvas_x, (int)canvas_y,
                                &map_x, &map_y, &corner) &&
                            map_x >= 0 && map_x < MAP_WIDTH &&
                            map_y >= 0 && map_y < MAP_HEIGHT) {
                            if (gs.levels[gs.current_level].cells[map_y][map_x].captive_iris_index) {
                                bool accepted = false;
                                bool clicked = captive_native_iris_click(&gs, (int)canvas_x,
                                    (int)canvas_y, map_x, map_y, corner, &accepted);
                                if (clicked && custom.replay_record) {
                                    uint8_t action, param;
                                    if (captive_replay_encode_viewport((int)canvas_x, (int)canvas_y,
                                                                  &action, &param))
                                        replay_record_input(&replay, gs.tick, action, param);
                                }
                                const MapCell *iris =
                                    &gs.levels[gs.current_level].cells[map_y][map_x];
                                if (!accepted)
                                    msg_push(_("Iris sequence reset"), 0xFFFFAA44);
                                else if (captive_iris_is_open(iris->type))
                                    msg_push(_("Iris open"), 0xFF44FF44);
                                else {
                                    /* Report the number of distinct controls without
                                     * revealing whether their order is correct. */
                                    switch (captive_iris_pressed_count(iris->type)) {
                                        case 1u: msg_push(_("Iris controls 1/4"), 0xFF88CCFF); break;
                                        case 2u: msg_push(_("Iris controls 2/4"), 0xFF88CCFF); break;
                                        case 3u: msg_push(_("Iris controls 3/4"), 0xFF88CCFF); break;
                                        default: msg_push(_("Iris control accepted"), 0xFF88CCFF); break;
                                    }
                                }
                            } else {
                                msg_push(_("Iris sequence for this base is not yet verified"),
                                         0xFFFFFF44);
                            }
                        } else if (window_to_canvas(&renderer, event.button.x,
                                                    event.button.y,
                                                    &canvas_x, &canvas_y) &&
                                   viewport_wall_control_at(&gs, (int)canvas_x,
                                       (int)canvas_y, &map_x, &map_y, &face)) {
                            if (captive_puzzle_interact(&gs, &automap_state, &puzzles,
                                    &creatures, map_x, map_y, face))
                            {
                                sfx_play(&sfx, SFX_BUTTON);
                                if (custom.replay_record) {
                                    uint8_t action, param;
                                    if (captive_replay_encode_viewport((int)canvas_x, (int)canvas_y,
                                                                  &action, &param))
                                        replay_record_input(&replay, gs.tick, action, param);
                                }
                            }
                        } else if (window_to_canvas(&renderer, event.button.x,
                                                    event.button.y,
                                                    &canvas_x, &canvas_y) &&
                                   captive_front_interaction_at(&gs, (int)canvas_x,
                                                                (int)canvas_y)) {
                            SDL_Event interaction = {0};
                            interaction.type = SDL_EVENT_KEY_DOWN;
                            interaction.key.key = SDLK_RETURN;
                            game_handle_input(&gs, &interaction, &automap_state);
                            if (custom.replay_record) {
                                uint8_t action, param;
                                if (captive_replay_encode_viewport((int)canvas_x, (int)canvas_y,
                                                                   &action, &param))
                                    replay_record_input(&replay, gs.tick, action, param);
                            }
                        } else {
                            CaptiveNavigationAction action;
                            if (captive_navigation_mouse_action(&renderer, &event.button,
                                                               &action)) {
                                SDL_Keycode key = captive_native_dungeon_control_key(action);
                                if (key) {
                                    SDL_Event control = {0};
                                    control.type = SDL_EVENT_KEY_DOWN;
                                    control.key.key = key;
                                    if (custom.replay_record) {
                                        uint8_t recorded_action;
                                        if (captive_replay_encode_key(key, &recorded_action))
                                            replay_record_input(&replay, gs.tick, recorded_action, 0u);
                                    }
                                    game_handle_input(&gs, &control, &automap_state);
                                }
                                if (action == CAPTIVE_NAV_ACTION_UP ||
                                    action == CAPTIVE_NAV_ACTION_DOWN ||
                                    action == CAPTIVE_NAV_ACTION_LEFT ||
                                    action == CAPTIVE_NAV_ACTION_RIGHT ||
                                    action == CAPTIVE_NAV_ACTION_ORBIT ||
                                    action == CAPTIVE_NAV_ACTION_LAND) {
                                    native_dungeon_held = action;
                                    native_dungeon_next_ms = SDL_GetTicks() + 300u;
                                }
                            }
                        }
                    } else if (gs.game_type == GAME_CAPTIVE &&
                               gs.num_levels > 0 &&
                               event.type == SDL_EVENT_KEY_DOWN) {
                        /* Native dungeon input shares Captive's regular
                         * movement, interaction, save and load handlers. */
                        game_handle_input(&gs, &event, &automap_state);
                        /* Successful steps are throttled by the committed
                         * movement cooldown. Keep a held key ready as soon
                         * as that cooldown expires. Failed attempts retain
                         * the short retry delay. */
                        if (event.type == SDL_EVENT_KEY_DOWN &&
                            captive_native_movement_key(event.key.key) &&
                            !captive_native_turn_key(event.key.key) &&
                            gs.move_cooldown && gs.mode == STATE_GAME)
                            native_keyboard_next_ms = SDL_GetTicks();
                    } else if (gs.game_type == GAME_LIBERATION) {
                        if (liberation_intro_active && event.type == SDL_EVENT_KEY_DOWN) {
                            liberation_intro_active = false;
                            liberation_mission_menu_active =
                                liberation_mission_menu_pixels != NULL;
                        } else if (liberation_mission_menu_active &&
                                   event.type == SDL_EVENT_KEY_DOWN &&
                                   (event.key.key == SDLK_RETURN ||
                                    event.key.key == SDLK_KP_ENTER ||
                                    event.key.key == SDLK_SPACE)) {
                            liberation_mission_menu_active = false;
                        } else if (liberation_mission_menu_active &&
                                   event.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
                                   event.button.button == SDL_BUTTON_LEFT) {
                            float canvas_x, canvas_y;
                            if (!window_to_canvas(&renderer, event.button.x, event.button.y, &canvas_x, &canvas_y))
                                break;
                            int x = (int)canvas_x;
                            int y = (int)canvas_y;
                            int local_y = y - LIBERATION_MISSION_MENU_Y;
                            if (x >= 89 && x < 233 &&
                                local_y >= 89 && local_y < liberation_mission_menu_height)
                                liberation_mission_menu_active = false;
                        } else if (lib_mission_briefing &&
                                   event.type == SDL_EVENT_KEY_DOWN &&
                                   (event.key.key == SDLK_RETURN ||
                                    event.key.key == SDLK_KP_ENTER)) {
                            lib_mission_briefing = false;
                        } else if (liberation_prototype_gameplay_enabled &&
                                   !liberation_intro_active && !liberation_mission_menu_active &&
                                   !lib_mission_briefing && lib_city_generated) {
                            if (lib_in_dungeon) {
                                if (event.type == SDL_EVENT_KEY_DOWN &&
                                    event.key.key == SDLK_ESCAPE) {
                                    lib_in_dungeon = false;
                                    msg_push(_("Left building"), 0xFF44AAFF);
                                } else if (event.type == SDL_EVENT_KEY_DOWN &&
                                           (event.key.key == SDLK_F5 ||
                                            event.key.key == SDLK_F9)) {
                                    /* Building interiors run the Captive
                                     * dungeon loop, but the session is still
                                     * Liberation: save_game() rejects it, so
                                     * routing quicksave here would silently
                                     * discard the interior's progress. */
                                    liberation_handle_input(&gs, &event);
                                } else {
                                    game_handle_input(&gs, &event, &automap_state);
                                    popup_apply_cheats(&gs);
                                    if (gs.generators_destroyed >= gs.generators_total &&
                                        gs.generators_total > 0) {
                                        lib_in_dungeon = false;
                                        if (gs.mission > 0 && gs.mission <= 256)
                                            gs.lib_mission_complete[(gs.mission - 1) / 8] |=
                                                (uint8_t)(1U << ((gs.mission - 1) % 8));
                                        gs.reputation += 20;
                                        if (gs.reputation > 100) gs.reputation = 100;
                                        msg_push(_("Mission complete. Rep +20"), 0xFF44FF44);
                                        gs.mission++;
                                        if (gs.mission >= 256) {
                                            gs.mode = STATE_VICTORY;
                                        } else {
                                            gs.mission_seed = gs.mission_seed * 0x5E5 + gs.mission;
                                            lib_city_generated = false;
                                            start_liberation_session(&gs);
                                        }
                                    }
                                }
                            } else {
                                liberation_handle_input(&gs, &event);
                                popup_apply_cheats(&gs);
                            }
                        }
                    } else if (gs.game_type == GAME_CAPTIVE) {
                        /* No native compatibility input is allowed in the
                         * source-backed Captive path.  Without a live CAPPO
                         * process, forwarding keys would mutate generated
                         * GameState values while leaving the real VGA frame
                         * unchanged. */
                    } else {
                        game_handle_input(&gs, &event, &automap_state);
                        popup_apply_cheats(&gs);
                    }
                    break;
                case STATE_BAR:
                    if (event.type == SDL_EVENT_KEY_DOWN) {
                        if (event.key.key == SDLK_ESCAPE) {
                            gs.mode = STATE_GAME;
                        } else if (event.key.key >= SDLK_1 && event.key.key <= SDLK_9) {
                            int guess = (int)(event.key.key - SDLK_1) + 1;
                            if (guess == gs.bar_number) {
                                int reward = 100 + (int)(gs.tick % 401);
                                gs.gold += reward;
                                char bmsg[64];
                                snprintf(bmsg, sizeof(bmsg), _("Correct! Won %d gold!"), reward);
                                msg_push(bmsg, 0xFF44FF44);
                                gs.mode = STATE_GAME;
                            } else {
                                gs.bar_guesses =
                                    liberation_bar_consume_wrong_guess(gs.bar_guesses);
                                if (gs.bar_guesses == 0) {
                                    msg_push(_("No guesses left! Better luck next time."), 0xFFFF8844);
                                    gs.mode = STATE_GAME;
                                } else {
                                    char bmsg[64];
                                    snprintf(bmsg, sizeof(bmsg),
                                             _("Wrong! %d guesses left."), gs.bar_guesses);
                                    msg_push(bmsg, 0xFFFFAA00);
                                }
                            }
                        } else if (event.key.key == SDLK_0) {
                            /* Guess 10 */
                            if (gs.bar_number == 10) {
                                int reward = 100 + (int)(gs.tick % 401);
                                gs.gold += reward;
                                char bmsg[64];
                                snprintf(bmsg, sizeof(bmsg), _("Correct! Won %d gold!"), reward);
                                msg_push(bmsg, 0xFF44FF44);
                                gs.mode = STATE_GAME;
                            } else {
                                gs.bar_guesses =
                                    liberation_bar_consume_wrong_guess(gs.bar_guesses);
                                if (gs.bar_guesses == 0) {
                                    msg_push(_("No guesses left! Better luck next time."), 0xFFFF8844);
                                    gs.mode = STATE_GAME;
                                } else {
                                    char bmsg[64];
                                    snprintf(bmsg, sizeof(bmsg),
                                             _("Wrong! %d guesses left."), gs.bar_guesses);
                                    msg_push(bmsg, 0xFFFFAA00);
                                }
                            }
                        }
                    }
                    break;
                case STATE_TERMINAL:
                    if (event.type == SDL_EVENT_KEY_DOWN) {
                        switch (event.key.key) {
                            case SDLK_ESCAPE:
                                if (terminal.page != TERM_MAIN)
                                    terminal_handle_key(&terminal, 0x1B);
                                else
                                    gs.mode = STATE_GAME;
                                break;
                            case SDLK_UP:
                                terminal_handle_key(&terminal, 0x50);
                                break;
                            case SDLK_DOWN:
                                terminal_handle_key(&terminal, 0x51);
                                break;
                            case SDLK_RETURN:
                            case SDLK_KP_ENTER:
                                terminal_handle_key(&terminal, 0x0D);
                                if (!terminal.active) gs.mode = STATE_GAME;
                                break;
                            default: break;
                        }
                    }
                    break;
                case STATE_INVENTORY:
                    if (gs.game_type == GAME_CAPTIVE &&
                        event.type == SDL_EVENT_MOUSE_BUTTON_UP &&
                        event.button.button == SDL_BUTTON_LEFT) {
                        float cx, cy;
                        if (native_droid_drag_slot >= 0 &&
                            window_to_canvas(&renderer, event.button.x, event.button.y, &cx, &cy)) {
                            int target = droid_ui_party_slot_at((int)cx, (int)cy);
                            (void)droid_ui_swap_party_slots(&gs, native_droid_drag_slot, target);
                        }
                        native_droid_drag_slot = -1;
                    }
                    if (gs.game_type == GAME_CAPTIVE && event.type == SDL_EVENT_KEY_DOWN &&
                        event.key.repeat && (event.key.key == SDLK_RETURN ||
                                             event.key.key == SDLK_KP_ENTER))
                        break;
                    if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
                        event.button.button == SDL_BUTTON_LEFT &&
                        gs.game_type == GAME_CAPTIVE) {
                        float cx, cy;
                        if (window_to_canvas(&renderer, event.button.x, event.button.y, &cx, &cy)) {
                            native_droid_drag_slot = droid_ui.active && !droid_ui.entering_name
                                ? droid_ui_party_slot_at((int)cx, (int)cy) : -1;
                            droid_ui_handle_click(&droid_ui, &gs, &item_db, (int)cx, (int)cy,
                                                  CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
                        }
                    }
                    if (event.type == SDL_EVENT_KEY_DOWN) {
                        if (gs.game_type == GAME_CAPTIVE && droid_ui.entering_name) {
                            int key = (int)event.key.key;
                            if (key == SDLK_KP_ENTER) key = 0x0D;
                            droid_ui_name_key(&droid_ui, &gs, key);
                            break;
                        }
                        if (gs.game_type == GAME_LIBERATION) {
                            switch (event.key.key) {
                                case SDLK_ESCAPE:
                                    gs.mode = STATE_GAME;
                                    break;
                                case SDLK_UP:
                                    if (lib_inv_cursor > 0) lib_inv_cursor--;
                                    break;
                                case SDLK_DOWN:
                                    if (lib_inv_cursor < gs.lib_inventory_count - 1)
                                        lib_inv_cursor++;
                                    break;
                                case SDLK_1: gs.selected_droid = 0; break;
                                case SDLK_2: gs.selected_droid = 1; break;
                                case SDLK_3: gs.selected_droid = 2; break;
                                case SDLK_4: gs.selected_droid = 3; break;
                                case SDLK_RETURN:
                                case SDLK_KP_ENTER: {
                                    if (lib_inv_cursor >= 0 &&
                                        lib_inv_cursor < gs.lib_inventory_count) {
                                        Droid *d = &gs.droids[gs.selected_droid];
                                        uint8_t item_id;
                                        if (!liberation_runtime_item_id(
                                                gs.lib_inventory[lib_inv_cursor].item_type,
                                                &item_id))
                                            break;
                                        for (int si = 0; si < 10; si++) {
                                            if (d->items[si] == 0) {
                                                d->items[si] = item_id;
                                                for (int j = lib_inv_cursor; j < gs.lib_inventory_count - 1; j++)
                                                    gs.lib_inventory[j] = gs.lib_inventory[j + 1];
                                                gs.lib_inventory_count--;
                                                if (lib_inv_cursor >= gs.lib_inventory_count && lib_inv_cursor > 0)
                                                    lib_inv_cursor--;
                                                break;
                                            }
                                        }
                                    }
                                    break;
                                }
                                case SDLK_U: {
                                    Droid *d = &gs.droids[gs.selected_droid];
                                    for (int si = 0; si < 10; si++) {
                                        if (d->items[si] != 0 && gs.lib_inventory_count < 40) {
                                            const Item *it = item_db_get(&item_db, d->items[si]);
                                            snprintf(gs.lib_inventory[gs.lib_inventory_count].name,
                                                     sizeof(gs.lib_inventory[0].name), "%s",
                                                     it ? it->name : "ITEM");
                                            gs.lib_inventory[gs.lib_inventory_count].item_type = d->items[si];
                                            gs.lib_inventory_count++;
                                            d->items[si] = 0;
                                            break;
                                        }
                                    }
                                    break;
                                }
                                case SDLK_E: {
                                    Droid *d = &gs.droids[gs.selected_droid];
                                    for (int si = 0; si < 10; si++) {
                                        if (d->items[si] != 0) {
                                            const Item *it = item_db_get(&item_db, d->items[si]);
                                            if (it && (it->category >= ITEM_WEAPON_MELEE &&
                                                       it->category <= ITEM_WEAPON_SPRAY)) {
                                                for (int w = 0; w < 2; w++) {
                                                    if (d->weapons[w] == 0) {
                                                        d->weapons[w] = d->items[si];
                                                        d->items[si] = 0;
                                                        droid_recalc_weapon_damage(d, &item_db);
                                                        goto lib_equip_done;
                                                    }
                                                }
                                                uint8_t old = d->weapons[0];
                                                d->weapons[0] = d->items[si];
                                                d->items[si] = old;
                                                droid_recalc_weapon_damage(d, &item_db);
                                                goto lib_equip_done;
                                            }
                                        }
                                    }
                                    lib_equip_done:
                                    break;
                                }
                                default: break;
                            }
                        } else {
                            switch (event.key.key) {
                                case SDLK_ESCAPE:
                                    if (droid_ui_cancel_probe(&droid_ui)) break;
                                    if (droid_ui.chip_slot >= 0) {
                                        droid_ui.chip_slot = -1;
                                        break;
                                    }
                                    gs.mode = droid_ui.return_to_holomap ? STATE_HOLAMAP : STATE_GAME;
                                    break;
                                case SDLK_H:
                                    if (!event.key.repeat && droid_ui.probe_droid >= 0 &&
                                        (droid_ui.return_to_holomap ||
                                        captive_native_dungeon_present(&gs))) {
                                        bool from_dungeon = !droid_ui.return_to_holomap;
                                        if (from_dungeon && (!captive_holamap.navigation_points_valid ||
                                            captive_holamap.seed != gs.mission_seed))
                                            captive_holamap_prepare(&gs);
                                        if (captive_holamap.navigation_points_valid &&
                                            droid_ui_take_probe_for_holomap(&droid_ui, &gs,
                                                &captive_probe_droid, &captive_probe_slot)) {
                                            captive_probe_dungeon_overlay = from_dungeon;
                                            if (from_dungeon) ++captive_input_reset_generation;
                                            holamap_set_discovery_mask(&captive_holamap,
                                                                       gs.captive_discovery_mask);
                                            gs.mode = STATE_HOLAMAP;
                                        }
                                    }
                                    break;
                                case SDLK_UP:
                                    droid_ui_handle_key(&droid_ui, &gs, &item_db, 0x50);
                                    break;
                                case SDLK_DOWN:
                                    droid_ui_handle_key(&droid_ui, &gs, &item_db, 0x51);
                                    break;
                                case SDLK_TAB:
                                    droid_ui_handle_key(&droid_ui, &gs, &item_db, 0x09);
                                    break;
                                case SDLK_1: case SDLK_2:
                                case SDLK_3: case SDLK_4:
                                case SDLK_F1: case SDLK_F2:
                                case SDLK_F3: case SDLK_F4: {
                                    if (event.key.repeat) break;
                                    int slot = event.key.key >= SDLK_F1 && event.key.key <= SDLK_F4
                                        ? (int)(event.key.key - SDLK_F1)
                                        : (int)(event.key.key - SDLK_1);
                                    int droid_idx = droid_ui_party_record(&gs, slot);
                                    if (droid_idx < 0) break;
                                    gs.selected_droid = droid_idx;
                                    droid_ui_select_droid(&droid_ui, droid_idx);
                                    break;
                                }
                                case SDLK_RETURN:
                                case SDLK_KP_ENTER:
                                    droid_ui_handle_key(&droid_ui, &gs, &item_db, 0x0D);
                                    break;
                                default: break;
                            }
                        }
                    }
                    break;
                case STATE_SHOP:
                    if (event.type == SDL_EVENT_KEY_DOWN) {
                        switch (event.key.key) {
                            case SDLK_ESCAPE:
                                gs.gold = shop.gold;
                                gs.mode = shop_return_mode;
                                shop_return_mode = STATE_GAME;
                                music_play_for_game(&gs,
                                           gs.mode == STATE_HOLAMAP ?
                                           MUSIC_HOLOMAP : MUSIC_BASE);
                                break;
                            case SDLK_UP:
                                if (shop.selected > 0) shop.selected--;
                                break;
                            case SDLK_DOWN:
                                shop.selected = shop_next_selection(&shop);
                                break;
                            case SDLK_RETURN:
                            case SDLK_KP_ENTER:
                                /* Purchases and repairs commit gold on every
                                 * press.  Without this guard, holding the key
                                 * let auto-repeat buy the same item until the
                                 * inventory filled and the gold ran out. */
                                if (!event.key.repeat)
                                    shop_buy(&shop, &item_db, &gs);
                                break;
                            case SDLK_R:
                                if (!event.key.repeat)
                                    shop_repair(&shop, &gs, gs.selected_droid);
                                break;
                            default: break;
                        }
                    }
                    break;
                case STATE_HOLAMAP:
                    if (captive_native_reveal.active &&
                        !(event.type == SDL_EVENT_KEY_DOWN &&
                          (event.key.key == SDLK_F5 || event.key.key == SDLK_F9)))
                        break;
                    if (event.type == SDL_EVENT_MOUSE_MOTION) {
                        if (captive_live_session_active) {
                            captive_live_send_mouse_motion(event.motion.xrel,
                                                           event.motion.yrel);
                        }
                    } else if (event.type == SDL_EVENT_MOUSE_BUTTON_UP &&
                               event.button.button == SDL_BUTTON_LEFT &&
                               captive_probe_dragging) {
                        captive_probe_dragging = false;
                        float x, y;
                        if (window_to_canvas(&renderer, event.button.x, event.button.y, &x, &y) &&
                            holamap_contains_map_pixel((int)x, (int)y))
                            captive_drop_selected_probe(&gs, (int)x, (int)y);
                    } else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
                               event.button.button == SDL_BUTTON_RIGHT &&
                               captive_probe_droid >= 0) {
                        captive_probe_dragging = false;
                        captive_probe_droid = captive_probe_slot = -1;
                    } else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
                               event.button.button == SDL_BUTTON_LEFT) {
                        if (!captive_live_session_active && captive_probe_droid >= 0) {
                            float x, y;
                            if (window_to_canvas(&renderer, event.button.x, event.button.y, &x, &y)) {
                                if (captive_probe_handle_at(x, y)) {
                                    captive_probe_dragging = true;
                                    break;
                                }
                                if (holamap_contains_map_pixel((int)x, (int)y)) {
                                    captive_drop_selected_probe(&gs, (int)x, (int)y);
                                    break;
                                }
                            }
                        }
                        if (captive_holamap_center_click(&renderer, &event.button))
                            break;
                        (void)captive_holamap_mouse_move(&renderer,
                                                         &event.button,
                                                         &captive_holamap, &gs);
                    } else if (event.type == SDL_EVENT_KEY_DOWN) {
                        switch (event.key.key) {
                            case SDLK_I:
                            case SDLK_F1:
                            case SDLK_F2:
                            case SDLK_F3:
                            case SDLK_F4: {
                                if (captive_live_session_active || event.key.repeat ||
                                    gs.game_type != GAME_CAPTIVE)
                                    break;
                                int slot = event.key.key == SDLK_I ? 0 :
                                           (int)(event.key.key - SDLK_F1);
                                int record = droid_ui_party_record(&gs, slot);
                                if (record < 0) break;
                                gs.selected_droid = record;
                                droid_ui_init(&droid_ui, record);
                                droid_ui.return_to_holomap = true;
                                gs.mode = STATE_INVENTORY;
                                break;
                            }
                            case SDLK_H:
                                if (!captive_live_session_active && !event.key.repeat) {
                                    help_return_mode = STATE_HOLAMAP;
                                    gs.mode = STATE_HELP;
                                }
                                break;
                            case SDLK_F5:
                            case SDLK_F9:
                                if (!event.key.repeat && !captive_live_session_active)
                                    captive_navigation_quick_io(&gs, &creatures, &puzzles,
                                        &automap_state, event.key.key == SDLK_F5);
                                break;
                            case SDLK_P:
                                if (!captive_live_session_active && !event.key.repeat) {
                                    if (captive_probe_droid >= 0) {
                                        captive_probe_droid = captive_probe_slot = -1;
                                        break;
                                    }
                                    uint8_t next_marker;
                                    if (!captive_navigation_next_discovery(
                                            gs.captive_discovery_mask, &next_marker)) {
                                        captive_show_notice(_("All destinations discovered"), 0xFFFFFF44);
                                        break;
                                    }
                                    if (!game_state_next_planet_probe(
                                            &gs, &captive_probe_droid, &captive_probe_slot))
                                        captive_show_notice(_("No planet probe available"), 0xFFFFFF44);
                                }
                                break;
                            case SDLK_TAB:
                                if (captive_probe_droid >= 0 && !event.key.repeat)
                                    (void)game_state_next_planet_probe(
                                        &gs, &captive_probe_droid, &captive_probe_slot);
                                else if (!captive_live_session_active && !event.key.repeat) {
                                    uint16_t current = 0u, next;
                                    (void)holamap_landing_target_under_cursor(
                                        &captive_holamap, &current);
                                    if (!holamap_focus_next_route(&captive_holamap, current,
                                            (event.key.mod & SDL_KMOD_SHIFT) != 0, &next))
                                        captive_show_notice(_("No discovered landing point available"),
                                                 0xFFFFFF44);
                                }
                                break;
                            case SDLK_UP:
                            case SDLK_W:
                            case SDLK_KP_8:
                                if (captive_live_session_active) {
                                    if (event.key.key == SDLK_KP_8)
                                        (void)captive_live_send_scan(0x48);
                                    else
                                        (void)captive_live_send_action(CAPTIVE_NAV_ACTION_UP);
                                } else
                                    holamap_apply_navigation_action(
                                        &captive_holamap, CAPTIVE_NAV_ACTION_UP);
                                break;
                            case SDLK_DOWN:
                            case SDLK_S:
                            case SDLK_KP_2:
                                if (captive_live_session_active)
                                    (void)captive_live_send_scan(
                                        0x50);
                                else
                                    holamap_apply_navigation_action(
                                        &captive_holamap, CAPTIVE_NAV_ACTION_DOWN);
                                break;
                            case SDLK_LEFT:
                            case SDLK_A:
                            case SDLK_KP_4:
                                if (captive_live_session_active)
                                    (void)captive_live_send_scan(
                                        0x4B);
                                else
                                    holamap_apply_navigation_action(
                                        &captive_holamap, CAPTIVE_NAV_ACTION_LEFT);
                                break;
                            case SDLK_RIGHT:
                            case SDLK_D:
                            case SDLK_KP_6:
                                if (captive_live_session_active)
                                    (void)captive_live_send_scan(
                                        0x4D);
                                else
                                    holamap_apply_navigation_action(
                                        &captive_holamap, CAPTIVE_NAV_ACTION_RIGHT);
                                break;
                            case SDLK_SPACE:
                                if (!captive_live_session_active && !event.key.repeat &&
                                    captive_probe_droid >= 0) {
                                    /* The fixed holomap cursor is at the map center. */
                                    captive_drop_selected_probe(&gs, CAPTIVE_NAVIGATION_FRAME_LEFT + 72, CAPTIVE_NAVIGATION_FRAME_TOP + 56);
                                }
                                break;
                            case SDLK_KP_7:
                                if (captive_live_session_active || !event.key.repeat)
                                    (void)captive_request_holamap_orbit(&gs);
                                break;
                            case SDLK_O:
                                if (!captive_live_session_active && !event.key.repeat)
                                    (void)captive_request_holamap_orbit(&gs);
                                break;
                            case SDLK_MINUS:
                                if (captive_live_session_active)
                                    (void)captive_live_send_action(CAPTIVE_NAV_ACTION_ZOOM_OUT);
                                else
                                    holamap_zoom_out(&captive_holamap);
                                break;
                            case SDLK_EQUALS:
                            case SDLK_PLUS:
                                if (captive_live_session_active)
                                    (void)captive_live_send_action(CAPTIVE_NAV_ACTION_ZOOM_IN);
                                else
                                    holamap_zoom_in(&captive_holamap);
                                break;
                            case SDLK_KP_1:
                                if (captive_live_session_active)
                                    (void)captive_live_send_action(CAPTIVE_NAV_ACTION_ZOOM_OUT);
                                if (!captive_live_session_active)
                                    holamap_zoom_out(&captive_holamap);
                                break;
                            case SDLK_KP_3:
                                if (captive_live_session_active)
                                    (void)captive_live_send_action(CAPTIVE_NAV_ACTION_ZOOM_IN);
                                if (!captive_live_session_active)
                                    holamap_zoom_in(&captive_holamap);
                                break;
                            case SDLK_KP_5:
                                break;
                            case SDLK_RETURN:
                            case SDLK_KP_ENTER:
                                /* Pyramid is a control-bank click; Enter is
                                 * not an authenticated CAPPO alias. */
                                break;
                            case SDLK_ESCAPE:
                                if (event.key.repeat) break;
                                if (captive_probe_droid >= 0) {
                                    captive_probe_droid = captive_probe_slot = -1;
                                    break;
                                }
                                if (captive_live_session_active) {
                                    captive_emulator_session_stop(
                                        &captive_live_session);
                                    captive_live_session_active = false;
                                    free(captive_dos_memory);
                                    captive_dos_memory = NULL;
                                    captive_dos_memory_active = false;
                                }
                                gs.mode = STATE_MENU;
                                sync_menu_from_config(&menu, &config, &custom,
                                                      music_sys.enabled,
                                                      sound_sys.enabled);
                                music_stop(&music_sys);
                                break;
                            default: break;
                        }
                    }
                    break;
                case STATE_ORBIT:
                    if (event.type == SDL_EVENT_KEY_DOWN &&
                        (event.key.key == SDLK_F5 || event.key.key == SDLK_F9)) {
                        if (event.key.repeat || captive_live_session_active) break;
                        char leaf[64], path[SAVE_DIRECTORY_MAX + 64];
                        if (quicksave_slot >= 0)
                            snprintf(leaf, sizeof(leaf), "opencaptive_slot%d.sav", quicksave_slot);
                        else
                            snprintf(leaf, sizeof(leaf), "opencaptive.sav");
                        bool saving = event.key.key == SDLK_F5;
                        bool ok = saving
                            ? save_path_for_write(app_save_directory, leaf, path, sizeof(path)) &&
                              captive_save_holomap(&gs, path)
                            : save_path_for_read(app_save_directory, leaf, path, sizeof(path)) &&
                              captive_load_game(&gs, &creatures, &puzzles, path);
                        captive_finish_dialog_io(ok);
                        if (ok && !saving) {
                            restore_loaded_game_presentation(&gs, &creatures, &puzzles, &automap_state);
                        }
                        if (ok && !saving) captive_show_loaded_notice(&gs);
                        else captive_show_notice(ok
                            ? (saving ? _("Game saved") : _("Game loaded"))
                            : (saving ? _("Could not save game") : _("Could not load game")),
                            ok ? 0xFFFFFF44 : 0xFFFF4444);
                    } else if (event.type == SDL_EVENT_KEY_DOWN &&
                        event.key.key == SDLK_F11) {
                        if (!captive_import_live_dungeon_snapshot(
                                &gs, &automap_state))
                            printf("No unique validated CAPPO dungeon snapshot is ready; wait until LAND completes, then press F11 again\n");
                    } else if (captive_live_session_active &&
                        event.type == SDL_EVENT_MOUSE_MOTION) {
                        /* Orbit is still CAPPO's live Holomap. Keep routing
                         * host pointer motion through the same discrete
                         * original cursor keys used before arrival; the
                         * captured VGA frame has no native cursor overlay. */
                        captive_live_send_mouse_motion(event.motion.xrel,
                                                       event.motion.yrel);
                    } else if (captive_live_session_active &&
                               event.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
                               event.button.button == SDL_BUTTON_LEFT) {
                        /* The visible CAPPO control bank remains clickable
                         * after the orbit frame is authenticated. */
                        (void)captive_orbit_mouse_move(&renderer,
                            &event.button, &gs, &automap_state, &creatures,
                            &puzzles);
                    } else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
                        event.button.button == SDL_BUTTON_LEFT) {
                        if (captive_native_orbit_status_click(&renderer, &event.button,
                                &gs, &automap_state, &creatures, &puzzles))
                            break;
                        if (captive_holamap_center_click(&renderer, &event.button))
                            break;
                        (void)captive_orbit_mouse_move(&renderer,
                            &event.button, &gs, &automap_state, &creatures,
                            &puzzles);
                    } else if (event.type == SDL_EVENT_KEY_DOWN) {
                        switch (event.key.key) {
                            case SDLK_H:
                                if (!captive_live_session_active && !event.key.repeat) {
                                    help_return_mode = STATE_ORBIT;
                                    gs.mode = STATE_HELP;
                                }
                                break;
                            case SDLK_L:
                                if (!event.key.repeat && !captive_live_session_active &&
                                    captive_orbit_arrived) {
                                    if (!holamap_focus_landing_route(&captive_holamap,
                                            captive_native_flight.route_index))
                                        captive_show_notice(
                                            _("Landing point cannot be focused"), 0xFFFFAA44);
                                }
                                break;
                            case SDLK_TAB:
                                if (!captive_live_session_active && !event.key.repeat) {
                                    uint16_t current = 0u, next;
                                    (void)holamap_landing_target_under_cursor(
                                        &captive_holamap, &current);
                                    if (!holamap_focus_next_route(&captive_holamap, current,
                                            (event.key.mod & SDL_KMOD_SHIFT) != 0, &next))
                                        captive_show_notice(_("No discovered landing point available"),
                                                            0xFFFFFF44);
                                }
                                break;
                            case SDLK_O: case SDLK_KP_7:
                                if (!event.key.repeat && !captive_live_session_active &&
                                    !captive_native_retarget_orbit(&gs))
                                    captive_show_notice(
                                        _("Select another destination first."), 0xFFFFFF44);
                                break;
                            case SDLK_LEFT: case SDLK_A: case SDLK_KP_4:
                                if (captive_live_session_active)
                                    (void)captive_live_send_action(
                                        CAPTIVE_NAV_ACTION_LEFT);
                                else
                                    holamap_apply_navigation_action(
                                        &captive_holamap,
                                        CAPTIVE_NAV_ACTION_LEFT);
                                break;
                            case SDLK_RIGHT: case SDLK_D: case SDLK_KP_6:
                                if (captive_live_session_active)
                                    (void)captive_live_send_action(
                                        CAPTIVE_NAV_ACTION_RIGHT);
                                else
                                    holamap_apply_navigation_action(
                                        &captive_holamap,
                                        CAPTIVE_NAV_ACTION_RIGHT);
                                break;
                            case SDLK_UP: case SDLK_W: case SDLK_KP_8:
                                if (captive_live_session_active)
                                    (void)captive_live_send_action(
                                        CAPTIVE_NAV_ACTION_UP);
                                else
                                    holamap_apply_navigation_action(
                                        &captive_holamap,
                                        CAPTIVE_NAV_ACTION_UP);
                                break;
                            case SDLK_DOWN: case SDLK_S: case SDLK_KP_2:
                                if (captive_live_session_active)
                                    (void)captive_live_send_action(
                                        CAPTIVE_NAV_ACTION_DOWN);
                                else
                                    holamap_apply_navigation_action(
                                        &captive_holamap,
                                        CAPTIVE_NAV_ACTION_DOWN);
                                break;
                            case SDLK_MINUS:
                                if (captive_live_session_active)
                                    (void)captive_live_send_action(CAPTIVE_NAV_ACTION_ZOOM_OUT);
                                else
                                    holamap_zoom_out(&captive_holamap);
                                break;
                            case SDLK_EQUALS:
                            case SDLK_PLUS:
                                if (captive_live_session_active)
                                    (void)captive_live_send_action(CAPTIVE_NAV_ACTION_ZOOM_IN);
                                else
                                    holamap_zoom_in(&captive_holamap);
                                break;
                            case SDLK_KP_1:
                                if (captive_live_session_active)
                                    (void)captive_live_send_action(
                                        CAPTIVE_NAV_ACTION_ZOOM_OUT);
                                else
                                    holamap_zoom_out(&captive_holamap);
                                break;
                            case SDLK_KP_3:
                                if (captive_live_session_active)
                                    (void)captive_live_send_action(
                                        CAPTIVE_NAV_ACTION_ZOOM_IN);
                                else
                                    holamap_zoom_in(&captive_holamap);
                                break;
                            /* Native Enter activates the displayed LAND action
                             * through the same gate as keypad 9. Live CAPPO
                             * retains its original key handling. */
                            case SDLK_RETURN:
                            case SDLK_KP_ENTER:
                                if (!captive_live_session_active && !event.key.repeat)
                                    (void)captive_native_request_land(
                                        &gs, &automap_state, &creatures, &puzzles);
                                break;
                            case SDLK_KP_9:
                                if (event.key.repeat) break;
                                if (captive_live_session_active) {
                                    if (!captive_orbit_arrived) break;
                                    if (captive_live_send_action(CAPTIVE_NAV_ACTION_LAND))
                                        captive_landing_requested = true;
                                } else
                                    (void)captive_native_request_land(
                                        &gs, &automap_state, &creatures,
                                        &puzzles);
                                break;
                            case SDLK_ESCAPE:
                                if (!captive_live_session_active) {
                                    bool had_dungeon = gs.num_levels > 0;
                                    if (captive_leave_native_orbit(&gs) && had_dungeon) {
                                        combat_init(&creatures);
                                        puzzle_init(&puzzles);
                                        automap_init(&automap_state);
                                    }
                                } else gs.mode = STATE_HOLAMAP;
                                break;
                            default: break;
                        }
                    }
                    break;
                case STATE_LANDING:
                    /* Keep the verified landing reference visible.  The
                     * decoded CAPPO dungeon/runtime handoff is still gated;
                     * never replace it with map_gen output. */
                    if (event.type == SDL_EVENT_KEY_DOWN &&
                        event.key.key == SDLK_F11) {
                        if (!captive_import_live_dungeon_snapshot(
                                &gs, &automap_state))
                            printf("No unique validated CAPPO dungeon snapshot is ready; wait until LAND completes, then press F11 again\n");
                    } else if (event.type == SDL_EVENT_KEY_DOWN &&
                        event.key.key == SDLK_ESCAPE) {
                        captive_landed_reference_active = false;
                        captive_orbit_arrived = false;
                        gs.mode = STATE_ORBIT;
                    }
                    break;
                case STATE_SPACE_FLIGHT:
                    if (gs.game_type == GAME_CAPTIVE && !captive_live_session_active &&
                        event.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
                        event.button.button == SDL_BUTTON_RIGHT) {
                        (void)captive_native_cancel_flight(&gs);
                        break;
                    }
                    if (gs.game_type == GAME_CAPTIVE &&
                        event.type == SDL_EVENT_KEY_DOWN &&
                        (event.key.key == SDLK_F5 || event.key.key == SDLK_F9)) {
                        if (!event.key.repeat && !captive_live_session_active)
                            captive_navigation_quick_io(&gs, &creatures, &puzzles,
                                &automap_state, event.key.key == SDLK_F5);
                        break;
                    }
                    if (gs.game_type == GAME_CAPTIVE &&
                        event.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
                        event.button.button == SDL_BUTTON_LEFT) {
                        CaptiveNavigationAction action;
                        if (captive_navigation_mouse_action(&renderer,
                                                             &event.button,
                                                             &action)) {
                            if (captive_live_session_active)
                                (void)captive_live_send_action(action);
                            else if (action == CAPTIVE_NAV_ACTION_PYRAMID)
                                holamap_center_cursor(&captive_holamap);
                            else if (action == CAPTIVE_NAV_ACTION_UP ||
                                     action == CAPTIVE_NAV_ACTION_DOWN ||
                                     action == CAPTIVE_NAV_ACTION_LEFT ||
                                     action == CAPTIVE_NAV_ACTION_RIGHT ||
                                     action == CAPTIVE_NAV_ACTION_ZOOM_IN ||
                                     action == CAPTIVE_NAV_ACTION_ZOOM_OUT)
                                holamap_apply_navigation_action(&captive_holamap, action);
                        }
                        break;
                    }
                    if (event.type == SDL_EVENT_KEY_DOWN) {
                        if (gs.game_type == GAME_CAPTIVE) {
                            if (event.key.key == SDLK_H && !event.key.repeat &&
                                !captive_live_session_active) {
                                help_return_mode = STATE_SPACE_FLIGHT;
                                gs.mode = STATE_HELP;
                                break;
                            }
                            /* Captive flight uses CAPPO's live state when an
                             * emulator is active, or the recovered native
                             * route model otherwise. Neither path uses
                             * Liberation's modern thrust controls. */
                            /* CAPPO help: Turn Right (keypad 9) commences
                             * landing at the logged position. Arrival itself
                             * is a DOS runtime state, not a wall-clock timer. */
                            CaptiveNavigationAction pan = captive_native_pan_key(event.key.key);
                            if (!captive_live_session_active && pan != CAPTIVE_NAV_ACTION_NONE) {
                                holamap_apply_navigation_action(&captive_holamap, pan);
                            } else if (!captive_live_session_active &&
                                       (event.key.key == SDLK_MINUS || event.key.key == SDLK_KP_1)) {
                                holamap_zoom_out(&captive_holamap);
                            } else if (!captive_live_session_active &&
                                       (event.key.key == SDLK_EQUALS || event.key.key == SDLK_PLUS ||
                                        event.key.key == SDLK_KP_3)) {
                                holamap_zoom_in(&captive_holamap);
                            } else if (captive_live_send_key(event.key.key)) {
                                /* The raw scan is now owned by CAPPO.  The
                                 * state changes only when its authentic VGA
                                 * frame is observed by the handoff below. */
                            } else if (event.key.key == SDLK_ESCAPE) {
                                (void)captive_native_cancel_flight(&gs);
                            } else if (event.key.key == SDLK_KP_7) {
                                /* No emulator session: fail closed rather
                                 * than inventing a transit state. */
                            }
                            break;
                        }
                        switch (event.key.key) {
                            case SDLK_UP: case SDLK_W:
                                if (gs.space_fuel > 0) {
                                    gs.space_vy -= SPACE_THRUST;
                                    gs.space_fuel -= 1.0f;
                                }
                                break;
                            case SDLK_DOWN: case SDLK_S:
                                if (gs.space_fuel > 0) {
                                    gs.space_vy += SPACE_THRUST;
                                    gs.space_fuel -= 1.0f;
                                }
                                break;
                            case SDLK_LEFT: case SDLK_A:
                                if (gs.space_fuel > 0) {
                                    gs.space_vx -= SPACE_THRUST;
                                    gs.space_fuel -= 1.0f;
                                }
                                break;
                            case SDLK_RIGHT: case SDLK_D:
                                if (gs.space_fuel > 0) {
                                    gs.space_vx += SPACE_THRUST;
                                    gs.space_fuel -= 1.0f;
                                }
                                break;
                            case SDLK_SPACE:
                                if (gs.space_fuel >= 10.0f) {
                                    float dx = gs.space_target_x - gs.space_x;
                                    float dy = gs.space_target_y - gs.space_y;
                                    float d = sqrtf(dx * dx + dy * dy);
                                    if (d > 0.01f) {
                                        gs.space_vx += (dx / d) * SPACE_THRUST * 5;
                                        gs.space_vy += (dy / d) * SPACE_THRUST * 5;
                                    }
                                    gs.space_fuel -= 10.0f;
                                }
                                break;
                            case SDLK_ESCAPE:
                                gs.mode = STATE_HOLAMAP;
                                break;
                            default: break;
                        }
                    }
                    break;
                case STATE_GAMEOVER:
                case STATE_VICTORY:
                    if (gs.mode == STATE_GAMEOVER && gs.game_type == GAME_CAPTIVE &&
                        event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat &&
                        event.key.key == SDLK_HOME) {
                        quicksave_slot = -1;
                    } else if (gs.mode == STATE_GAMEOVER && gs.game_type == GAME_CAPTIVE &&
                        event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat &&
                        event.key.key == SDLK_F9) {
                        captive_navigation_quick_io(&gs, &creatures, &puzzles,
                                                   &automap_state, false);
                    } else if (event.type == SDL_EVENT_KEY_DOWN &&
                        event.key.key == SDLK_ESCAPE) {
                        gs.mode = STATE_MENU;
                        sync_menu_from_config(&menu, &config, &custom,
                                              music_sys.enabled,
                                              sound_sys.enabled);
                        music_stop(&music_sys);
                    }
                    break;
                case STATE_HELP:
                    if (event.type == SDL_EVENT_KEY_DOWN) {
                        if (!event.key.repeat) captive_close_help(&gs);
                    } else if (gs.game_type == GAME_CAPTIVE &&
                               event.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
                               event.button.button == SDL_BUTTON_LEFT) {
                        float x, y;
                        if (window_to_canvas(&renderer, event.button.x, event.button.y,
                                             &x, &y))
                            captive_close_help(&gs);
                    }
                    break;
                case STATE_CITY_MAP:
                    if (event.type == SDL_EVENT_KEY_DOWN) {
                        gs.mode = STATE_GAME;
                    }
                    break;
                case STATE_DEMO:
                    if (event.type == SDL_EVENT_KEY_DOWN) {
                        gs.mode = STATE_MENU;
                        start_menu_reinit(&menu);
                    }
                    break;
                case STATE_STORY:
                    if (event.type == SDL_EVENT_KEY_DOWN) {
                        gs.mode = post_story_mode;
                        if (post_story_mode == STATE_DROID_CONFIG)
                            droid_config_cursor = 0;
                    }
                    break;
                case STATE_LOADING:
                    break;
                case STATE_PAUSE:
                    if (captive_native_dungeon_present(&gs) &&
                        event.type == SDL_EVENT_KEY_DOWN &&
                        (event.key.key == SDLK_F5 || event.key.key == SDLK_F9)) {
                        game_handle_input(&gs, &event, &automap_state);
                        break;
                    }
                    if (event.type == SDL_EVENT_MOUSE_MOTION) {
                        int canvas_height = (gs.game_type == GAME_LIBERATION && !lib_in_dungeon)
                            ? LIBERATION_SCREEN_HEIGHT : CAPTIVE_ORIGINAL_HEIGHT;
                        float canvas_x, my;
                        if (!window_to_canvas(&renderer, event.motion.x, event.motion.y, &canvas_x, &my))
                            break;
                        int row = pause_option_at_point(&gs, canvas_x, my, renderer.canvas_width);
                        if (row >= 0) {
                            if (row != 3) captive_abandon_confirmation = false;
                            pause_cursor = row;
                        }
                    } else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
                               event.button.button == SDL_BUTTON_LEFT) {
                        int canvas_height = (gs.game_type == GAME_LIBERATION && !lib_in_dungeon)
                            ? LIBERATION_SCREEN_HEIGHT : CAPTIVE_ORIGINAL_HEIGHT;
                        float canvas_x, my;
                        if (!window_to_canvas(&renderer, event.button.x, event.button.y, &canvas_x, &my))
                            break;
                        int clicked = pause_option_at_point(&gs, canvas_x, my, renderer.canvas_width);
                        if (clicked >= 0) {
                            pause_cursor = clicked;
                            goto pause_activate;
                        }
                    } else if (event.type == SDL_EVENT_KEY_DOWN) {
                        switch (event.key.key) {
                            case SDLK_ESCAPE:
                                if (captive_abandon_confirmation) {
                                    captive_abandon_confirmation = false;
                                    break;
                                }
                                if (captive_event_pause) break;
                                gs.mode = STATE_GAME;
                                gs.paused = false;
                                break;
                            case SDLK_UP: case SDLK_W: case SDLK_KP_8:
                                captive_abandon_confirmation = false;
                                if (pause_cursor > 0) pause_cursor--;
                                break;
                            case SDLK_DOWN: case SDLK_S: case SDLK_KP_2:
                                captive_abandon_confirmation = false;
                                if (pause_cursor < captive_pause_option_count(&gs) - 1)
                                    pause_cursor++;
                                break;
                            case SDLK_RETURN:
                            case SDLK_KP_ENTER:
                            case SDLK_RETURN2:
                            pause_activate:
                                if (event.type == SDL_EVENT_KEY_DOWN && event.key.repeat) break;
                                SDL_Keycode disk_key = captive_pause_disk_key(&gs, pause_cursor);
                                if (disk_key) {
                                    memcpy(captive_disk_dialog.background, framebuffer,
                                           sizeof(captive_disk_dialog.background));
                                    captive_disk_dialog.open = true;
                                    captive_disk_wheel_remainder = 0.0f;
                                    captive_disk_dialog.saving = disk_key == SDLK_F5;
                                    captive_disk_select_slot(quicksave_slot);
                                    captive_disk_feedback();
                                    gs.paused = true;
                                    break;
                                }
                                if (pause_cursor != 3) captive_abandon_confirmation = false;
                                if (pause_cursor == 0) {
                                    if (captive_event_pause) break;
                                    gs.mode = STATE_GAME;
                                    gs.paused = false;
                                } else if (pause_cursor == 1) {
                                    gs.mode = STATE_MENU;
                                    pause_settings_active = true;
                                    sync_menu_from_config(&menu, &config, &custom,
                                                          music_sys.enabled,
                                                          sound_sys.enabled);
                                    /* SETTINGS must enter the settings view;
                                     * otherwise it was indistinguishable from
                                     * QUIT and silently discarded the user's
                                     * selection. */
                                    menu.in_settings = true;
                                    menu.settings_cursor = 0;
                                    gs.paused = true;
                                } else if (pause_cursor == 3) {
                                    if (captive_can_recover_landing(&gs)) {
                                        if (captive_recover_isolated_landing(&gs) &&
                                            gs.mode == STATE_HOLAMAP) {
                                            combat_init(&creatures);
                                            puzzle_init(&puzzles);
                                            automap_init(&automap_state);
                                        }
                                    } else if (captive_can_abandon_dungeon(&gs) ||
                                             captive_can_abandon_to_map(&gs)) {
                                        if (!captive_abandon_confirmation)
                                            captive_abandon_confirmation = true;
                                        else {
                                            captive_abandon_confirmation = false;
                                            bool left = captive_can_abandon_dungeon(&gs)
                                                ? captive_abandon_dungeon_to_orbit(&gs)
                                                : captive_abandon_dungeon_to_map(&gs, &creatures,
                                                    &puzzles, &automap_state);
                                            if (!left)
                                                msg_push(_("Unable to verify the landing."), 0xFFFFFF44);
                                        }
                                    }
                                } else if (pause_cursor == 2) {
                                    captive_isolated_landing = false;
                                    gs.mode = STATE_MENU;
                                    sync_menu_from_config(&menu, &config, &custom,
                                                          music_sys.enabled,
                                                          sound_sys.enabled);
                                    music_stop(&music_sys);
                                    gs.paused = false;
                                }
                                break;
                            default: break;
                        }
                    }
                    break;
                default: break;
            }
        }

        if (native_input_generation != captive_input_reset_generation) {
            native_input_generation = captive_input_reset_generation;
            native_map_drag.active = false;
            captive_probe_dragging = false;
            native_droid_drag_slot = -1;
            native_pan_held = CAPTIVE_NAV_ACTION_NONE;
            native_dungeon_held = CAPTIVE_NAV_ACTION_NONE;
            native_pan_next_ms = native_pan_keyboard_next_ms = 0u;
            native_keyboard_next_ms = native_dungeon_next_ms = 0u;
            native_turn_next_ms = 0u;
            native_wait_for_key_release = true;
        }
        if (native_wait_for_key_release && !native_navigation_focus_lost &&
            !native_navigation_minimized) {
            int key_count = 0;
            const bool *keys = SDL_GetKeyboardState(&key_count);
            if (!captive_native_held_movement(keys, key_count) &&
                captive_native_held_pan(keys, key_count) == CAPTIVE_NAV_ACTION_NONE)
                native_wait_for_key_release = false;
        }
        if (native_pan_held != CAPTIVE_NAV_ACTION_NONE) {
            float mouse_x, mouse_y, canvas_x, canvas_y;
            SDL_MouseButtonFlags buttons = SDL_GetMouseState(&mouse_x, &mouse_y);
            if (gs.mode != native_pan_mode || gs.paused || captive_live_session_active ||
                captive_native_reveal.active ||
                SDL_GetMouseFocus() != renderer.window ||
                !(buttons & SDL_BUTTON_LMASK) ||
                !window_to_canvas(&renderer, mouse_x, mouse_y, &canvas_x, &canvas_y) ||
                captive_navigation_action_at((int)canvas_x, (int)canvas_y) !=
                    native_pan_held) {
                native_pan_held = CAPTIVE_NAV_ACTION_NONE;
            } else {
                uint64_t now = SDL_GetTicks();
                if (now >= native_pan_next_ms) {
                    holamap_apply_navigation_action(&captive_holamap, native_pan_held);
                    native_pan_next_ms = now + 75u;
                }
            }
        }
        if (captive_native_reveal.active) {
            native_map_drag.active = false;
            native_pan_held = CAPTIVE_NAV_ACTION_NONE;
            if (gs.mode != STATE_HOLAMAP || gs.paused || captive_disk_dialog.open ||
                native_navigation_focus_lost || native_navigation_minimized ||
                runtime_popup.open)
                captive_reveal_update_ms = SDL_GetTicks();
            else
                captive_native_reveal_update(&gs);
        }
        if (gs.game_type == GAME_CAPTIVE && !captive_live_session_active &&
            !captive_native_reveal.active &&
            (gs.mode == STATE_HOLAMAP || gs.mode == STATE_ORBIT ||
             gs.mode == STATE_SPACE_FLIGHT) &&
            !native_wait_for_key_release &&
            !native_navigation_focus_lost && !native_navigation_minimized &&
            !gs.paused && !captive_disk_dialog.open && !runtime_popup.open &&
            native_pan_held == CAPTIVE_NAV_ACTION_NONE &&
            SDL_GetKeyboardFocus() == renderer.window &&
            SDL_GetTicks() >= native_pan_keyboard_next_ms) {
            int key_count = 0;
            const bool *keys = SDL_GetKeyboardState(&key_count);
            CaptiveNavigationAction action = captive_native_held_pan(keys, key_count);
            if (action != CAPTIVE_NAV_ACTION_NONE) {
                holamap_apply_navigation_action(&captive_holamap, action);
                native_pan_keyboard_next_ms = SDL_GetTicks() + 75u;
            }
        }
        if (native_dungeon_held != CAPTIVE_NAV_ACTION_NONE) {
            float mouse_x, mouse_y, canvas_x, canvas_y;
            SDL_MouseButtonFlags buttons = SDL_GetMouseState(&mouse_x, &mouse_y);
            if (gs.game_type != GAME_CAPTIVE || gs.mode != STATE_GAME || gs.paused ||
                captive_live_session_active || runtime_popup.open ||
                captive_password_dialog.result == CAPTIVE_DIALOG_OPEN || custom.replay_playback ||
                SDL_GetMouseFocus() != renderer.window ||
                !(buttons & SDL_BUTTON_LMASK) ||
                !window_to_canvas(&renderer, mouse_x, mouse_y, &canvas_x, &canvas_y) ||
                captive_navigation_action_at((int)canvas_x, (int)canvas_y) !=
                    native_dungeon_held) {
                native_dungeon_held = CAPTIVE_NAV_ACTION_NONE;
            } else if (SDL_GetTicks() >= native_dungeon_next_ms &&
                       (gs.move_cooldown == 0u || captive_native_turn_key(
                            captive_native_dungeon_control_key(native_dungeon_held)))) {
                /* A held movement button waits for the same committed
                 * cooldown as a held keyboard key. Keep the deadline due
                 * while waiting so the next step can run immediately. */
                SDL_Event control = {0};
                control.type = SDL_EVENT_KEY_DOWN;
                control.key.key = captive_native_dungeon_control_key(native_dungeon_held);
                if (custom.replay_record) {
                    uint8_t action;
                    if (captive_replay_encode_key(control.key.key, &action))
                        replay_record_input(&replay, gs.tick, action, 0u);
                }
                game_handle_input(&gs, &control, &automap_state);
                uint64_t now = SDL_GetTicks();
                native_dungeon_next_ms = captive_native_control_repeat_deadline(
                    now, control.key.key, gs.mode == STATE_GAME ? gs.move_cooldown : 0u);
            }
        }

        if (gs.game_type == GAME_CAPTIVE && gs.mode == STATE_GAME &&
            !native_wait_for_key_release &&
            !native_navigation_focus_lost && !native_navigation_minimized &&
            !gs.paused && !captive_live_session_active && !runtime_popup.open &&
            captive_password_dialog.result != CAPTIVE_DIALOG_OPEN &&
            !custom.replay_playback &&
            SDL_GetKeyboardFocus() == renderer.window) {
            int key_count = 0;
            const bool *key_state = SDL_GetKeyboardState(&key_count);
            uint64_t now = SDL_GetTicks();
            SDL_Keycode keys[2];
            captive_native_due_keys(key_state, key_count, now, native_turn_next_ms,
                                    native_keyboard_next_ms, gs.move_cooldown, keys);
            /* A held mouse control owns its input category. The keyboard can
             * still supply the other category while the button is held. */
            if (native_dungeon_held != CAPTIVE_NAV_ACTION_NONE) {
                SDL_Keycode mouse_key = captive_native_dungeon_control_key(native_dungeon_held);
                keys[captive_native_turn_key(mouse_key) ? 0 : 1] = 0;
            }
            /* Turning remains responsive while a step is cooling down. */
            for (unsigned i = 0u; i < 2u; ++i) {
                SDL_Keycode key = keys[i];
                if (!key || gs.mode != STATE_GAME || gs.paused) continue;
                SDL_Event control = {0};
                control.type = SDL_EVENT_KEY_DOWN;
                control.key.key = key;
                if (custom.replay_record) {
                    uint8_t action;
                    if (captive_replay_encode_key(key, &action))
                        replay_record_input(&replay, gs.tick, action, 0);
                }
                game_handle_input(&gs, &control, &automap_state);
                if (i == 0u) native_turn_next_ms = now + 75u;
                else native_keyboard_next_ms = captive_native_move_repeat_deadline(
                    now, gs.mode == STATE_GAME ? gs.move_cooldown : 0u);
            }
        }

        /* Native defeat remains recoverable through the load action. Stale
         * prototype results still return to navigation. */
        if (gs.game_type == GAME_CAPTIVE && gs.captive_runtime_active &&
            gs.mode == STATE_GAME && captive_party_defeated(&gs)) {
            gs.mode = STATE_GAMEOVER;
            gs.paused = false;
        }
        if (gs.game_type == GAME_CAPTIVE &&
            ((gs.mode == STATE_GAMEOVER && !captive_party_defeated(&gs)) || gs.mode == STATE_VICTORY)) {
            captive_holamap_reset(&gs);
            gs.mode = STATE_HOLAMAP;
        }
        if (gs.game_type == GAME_CAPTIVE && gs.mode == STATE_DROID_CONFIG) {
            /* The droid-config screen in this native path is populated from
             * generated GameState defaults, not decoded CAPPO records.  It
             * must never be visible when real Captive media is in use. */
            captive_holamap_reset(&gs);
            gs.mode = STATE_HOLAMAP;
        }

        /* The native dungeon advances movement and replay on the same
         * committed ticks as the dungeon runtime. Other modes retain the
         * host-clock adapter. */
        if (!gs.captive_runtime_active) {
            if (gs.game_type == GAME_CAPTIVE && (runtime_popup.open ||
                captive_password_dialog.result == CAPTIVE_DIALOG_OPEN)) {
                captive_native_move_clock.last_update_ms = SDL_GetTicks();
                captive_native_move_clock.tick_millis = 0u;
                captive_native_move_clock.initialized = false;
            } else {
                game_state_update_native_move_cooldown(
                    &gs, &captive_native_move_clock, SDL_GetTicks());
            }
        }
        uint32_t previous_native_tick = gs.tick;
        if (!captive_live_session_active && gs.game_type == GAME_CAPTIVE &&
            (runtime_popup.open || captive_password_dialog.result == CAPTIVE_DIALOG_OPEN)) {
            /* Keep the fractional tick and reanchor on closing settings. */
            captive_native_tick_clock.initialized = false;
            captive_native_tick_clock.last_update_ms = SDL_GetTicks();
        } else if (!captive_live_session_active)
            game_state_update_native_ticks(&gs, &captive_native_tick_clock,
                                           SDL_GetTicks());
        if (!captive_live_session_active && gs.captive_runtime_active &&
            gs.game_type == GAME_CAPTIVE && gs.mode == STATE_GAME && !gs.paused) {
            uint32_t elapsed_ticks = gs.tick - previous_native_tick;
            gs.tick = previous_native_tick;
            for (uint32_t i = 0u; i < elapsed_ticks; ++i) {
                if (!captive_dungeon_bridge)
                    captive_dungeon_bridge = calloc(1u, sizeof(*captive_dungeon_bridge));
                if (custom.replay_playback) {
                    const ReplayInput *input;
                    while ((input = replay_next(&replay, gs.tick)) != NULL) {
                        captive_replay_apply(&gs, &automap_state, &puzzles, &creatures, input);
                    }
                    if (gs.mode != STATE_GAME || gs.paused) break;
                }
                CaptiveDungeonRuntimeStep step;
                size_t scratch = 0x0E3Fu * 16u + 0xA16Cu;
                uint16_t view_frame = 0u;
                bool transition_failed = false;
                CaptiveDungeonBridgeResult result = CAPTIVE_BRIDGE_INVALID;
                if (captive_dungeon_bridge && captive_runtime_module &&
                    scratch < captive_runtime_module_size)
                    result = captive_native_transition_tick(&gs, captive_dungeon_bridge,
                        &creatures, &step, captive_runtime_module[scratch],
                        &view_frame, &transition_failed);
                if (result != CAPTIVE_BRIDGE_DONE) {
                    memcpy(pause_background, framebuffer, sizeof(pause_background));
                    pause_cursor = 0;
                    captive_stop_runtime_at(result != CAPTIVE_BRIDGE_EVENT
                        ? CAPTIVE_PAUSE_RUNTIME_FAILURE : step.placement_deferred
                        ? CAPTIVE_PAUSE_PLACEMENT : step.group.packed_position);
                    if (result == CAPTIVE_BRIDGE_EVENT && step.placement_deferred) {
                        captive_pause_placement_offset = step.deferred_placement_offset;
                        captive_pause_placement_reason = step.deferred_placement_reason;
                    }
                    gs.mode = STATE_PAUSE;
                    gs.paused = true;
                    captive_show_notice(transition_failed
                        ? _("Dungeon map transition could not advance.")
                        : result == CAPTIVE_BRIDGE_EVENT
                            ? _("Dungeon event requires an unsupported effect.")
                            : _("Dungeon runtime could not advance."), 0xFFFFFF44);
                    break;
                }
                game_state_tick_move_cooldown(&gs);
                captive_native_update_camera(&gs, view_frame);
                captive_event_pause = false;
                /* The counter can complete a return even while the edge
                 * interaction is waiting for the animation. */
                if (!captive_edge_recovery || gs.captive_runtime.special_counter) {
                    bool reentered;
                    if (!captive_native_dispatch_special(&gs, &creatures, &puzzles,
                                                         &automap_state, &reentered)) {
                        memcpy(pause_background, framebuffer, sizeof(pause_background));
                        pause_cursor = 0;
                        captive_stop_runtime_at(CAPTIVE_PAUSE_RUNTIME_FAILURE);
                        gs.mode = STATE_PAUSE;
                        gs.paused = true;
                        captive_show_notice(_("Unable to resume the dungeon. Pause to recover."), 0xFFFFFF44);
                        break;
                    }
                    if (reentered) break;
                }
                if (captive_edge_recovery && captive_can_recover_landing(&gs) &&
                    gs.captive_runtime.return_clock.phase >= 2u &&
                    gs.captive_runtime.return_clock.phase <= 4u &&
                    gs.captive_runtime.navigation_dirty) {
                    if (captive_native_finish_pending_edge(&gs, &creatures, &puzzles,
                                                          &automap_state)) {
                        msg_push(_("Dungeon reentry complete."), 0xFFFFFF44);
                        break;
                    }
                    memcpy(pause_background, framebuffer, sizeof(pause_background));
                    pause_cursor = 0;
                    captive_stop_runtime_at(CAPTIVE_PAUSE_RUNTIME_FAILURE);
                    gs.mode = STATE_PAUSE;
                    gs.paused = true;
                    msg_push(_("Unable to resume the dungeon. Pause to recover."), 0xFFFFFF44);
                    break;
                }
            }
        }

        /* Liberation is a PAL CD32 presentation and therefore uses a taller
         * canvas than Captive's 320x200 shell.  Switch at the game boundary,
         * not by stretching one game's framebuffer into the other. */
        int frame_width, frame_height;
        if (gs.mode == STATE_MENU) {
            frame_width = MENU_WIDTH;
            frame_height = MENU_HEIGHT;
        } else {
            bool liberation_canvas = false;
            if (gs.game_type == GAME_LIBERATION) {
                switch (gs.mode) {
                    case STATE_GAME:
                    case STATE_PAUSE:
                    case STATE_HELP:
                        liberation_canvas = !lib_in_dungeon;
                        break;
                    case STATE_INVENTORY:
                    case STATE_CITY_MAP:
                    case STATE_BAR:
                        liberation_canvas = true;
                        break;
                    default:
                        break;
                }
            }
            if (liberation_canvas) {
                frame_width = LIBERATION_SCREEN_WIDTH;
                frame_height = LIBERATION_SCREEN_HEIGHT;
            } else {
                frame_width = CAPTIVE_ORIGINAL_WIDTH;
                frame_height = CAPTIVE_ORIGINAL_HEIGHT;
            }
        }
        bool renderer_ready = true;
        if (renderer.canvas_width != frame_width || renderer.canvas_height != frame_height)
            renderer_ready = renderer_set_canvas(&renderer, frame_width, frame_height,
                                                 &config);
        if (renderer_ready)
            renderer_ready = renderer_set_upscale(
                &renderer,
                custom.hd_upscale && frame_width <= 640 && frame_height <= 400,
                custom.upscale_factor);
        if (renderer_ready)
            renderer_ready = renderer_set_widescreen(
                &renderer,
                custom.widescreen && frame_width <= 640 && frame_height <= 400,
                custom.widescreen_width);
        if (!renderer_ready) {
            fprintf(stderr, "Could not resize renderer framebuffer: %s\n",
                    SDL_GetError());
            exit_status = 1;
            break;
        }

        memset(framebuffer, 0, (size_t)frame_width * frame_height * sizeof(uint32_t));

        if (gs.mode == STATE_MENU)
            start_menu_update(&menu);

        if (gs.mode == STATE_SPACE_FLIGHT) {
            if (gs.game_type != GAME_CAPTIVE) {
                space_flight_update(&gs);
                float dx = gs.space_target_x - gs.space_x;
                float dy = gs.space_target_y - gs.space_y;
                if (sqrtf(dx * dx + dy * dy) < SPACE_ARRIVAL_DIST) {
                    gs.mode = STATE_ORBIT;
                    gs.orbit_angle = 0.0f;
                }
            }
        }
        if (gs.mode == STATE_ORBIT) {
            gs.orbit_angle += ORBIT_SPEED;
        }
        if (gs.mode == STATE_LANDING && gs.game_type != GAME_CAPTIVE) {
            gs.landing_tick++;
            if (gs.landing_tick >= LANDING_TICKS) {
                if (game_state_new_mission(&gs, gs.mission + 1)) {
                    automap_init(&automap_state);
                    gs.mode = STATE_DROID_CONFIG;
                    droid_config_cursor = 0;
                    music_play_for_game(&gs, MUSIC_BASE);
                }
            }
        }
        switch (gs.mode) {
            case STATE_MENU:
                menu_idle_ticks++;
                if (menu_idle_ticks > 1800) {
                    /* Do not enter the old generated Captive attract mode.
                     * Real Captive media is required for every game frame. */
                    menu_idle_ticks = 0;
                }
                start_menu_render(&menu, framebuffer, MENU_WIDTH, MENU_HEIGHT);
                break;

            case STATE_INTRO:
                if (!intro_loaded || intro_anim.frame_count <= 0) {
                    /* A corrupt or empty ANM must not leave the launcher on
                     * a permanent black intro screen.  Treat it like a
                     * missing intro and continue to the verified navigation
                     * surface. */
                    if (intro_loaded) {
                        anm_free(&intro_anim);
                        intro_loaded = false;
                    }
                    music_play_for_game(&gs, MUSIC_BASE);
                    captive_holamap_reset(&gs);
                    gs.mode = STATE_HOLAMAP;
                    break;
                }
                if (intro_loaded && intro_anim.frame_count > 0) {
                    uint32_t now = SDL_GetTicks();
                    uint32_t elapsed = now - intro_last_tick;
                    if (elapsed >= 100U) {
                        uint32_t advance = elapsed / 100U;
                        uint32_t remaining = (uint32_t)intro_anim.frame_count -
                                             (uint32_t)intro_frame;
                        if (advance >= remaining) {
                            anm_free(&intro_anim);
                            intro_loaded = false;
                            music_play_for_game(&gs, MUSIC_BASE);
                            captive_holamap_reset(&gs);
                            gs.mode = STATE_HOLAMAP;
                            break;
                        }
                        intro_frame += (int)advance;
                        /* Preserve the original cadence instead of dropping
                         * all elapsed time when a render frame was delayed. */
                        intro_last_tick += advance * 100U;
                    }
                    // Convert indexed frame to ARGB
                    const uint8_t *frame = intro_anim.frames[intro_frame];
                    for (int i = 0; i < CAPTIVE_ORIGINAL_WIDTH * CAPTIVE_ORIGINAL_HEIGHT; i++) {
                        framebuffer[i] = intro_anim.palette[frame[i]];
                    }
                }
                break;

            case STATE_GAME: {
                /* Cheats stay live while the F10 overlay is open as well;
                 * changing a toggle takes effect on the very next frame. */
                popup_apply_cheats(&gs);
                if (gs.game_type == GAME_CAPTIVE && captive_dos_memory_active) {
                    /* The memory image is the complete authority for this
                     * diagnostic session.  The HUD is decoded original
                     * media; the viewport is the raw CAPPO draw list.  A
                     * failed decode remains visibly empty instead of being
                     * replaced by GameState/map_gen content. */
                    if (hud_bg)
                        memcpy(framebuffer, hud_bg,
                               CAPTIVE_ORIGINAL_WIDTH *
                               CAPTIVE_ORIGINAL_HEIGHT * sizeof(uint32_t));
                    else
                        memset(framebuffer, 0, sizeof(framebuffer));
                    bool rendered = captive_dos_runtime_render(
                        captive_dos_memory, DOS_VGA_MEMORY_SIZE,
                        captive_dos_ds_segment,
                        captive_dos_source_bank_segment, framebuffer,
                        CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
                    if (!rendered && !captive_dos_runtime_reported) {
                        fprintf(stderr,
                                "CAPPO DOSBox-X viewport decode failed; no synthetic fallback enabled\n");
                        captive_dos_runtime_reported = true;
                    }
                } else if (gs.game_type == GAME_CAPTIVE && gs.num_levels > 0) {
                    captive_render_dungeon_view(&gs, &atlas, hud_bg,
                        config.render_mode, framebuffer);
                } else if (gs.game_type == GAME_LIBERATION && !lib_in_dungeon) {
                    memset(framebuffer, 0, sizeof(framebuffer));
                    if (liberation_intro_active) {
                        if (liberation_data.intro_frame.bitplanes) {
                            liberation_anim_blit(&liberation_data.intro_frame,
                                framebuffer, LIBERATION_SCREEN_WIDTH,
                                LIBERATION_SCREEN_HEIGHT, 0, 47);
                        }
                    } else if (liberation_mission_menu_active && liberation_mission_menu_pixels) {
                        int copy_w = liberation_mission_menu_width;
                        if (copy_w > LIBERATION_SCREEN_WIDTH) copy_w = LIBERATION_SCREEN_WIDTH;
                        for (uint16_t y = 0; y < liberation_mission_menu_height; ++y) {
                            if (y + LIBERATION_MISSION_MENU_Y >= LIBERATION_SCREEN_HEIGHT) break;
                            memcpy(framebuffer + (size_t)(y + LIBERATION_MISSION_MENU_Y) *
                                   LIBERATION_SCREEN_WIDTH,
                                   liberation_mission_menu_pixels +
                                   (size_t)y * liberation_mission_menu_width,
                                   (size_t)copy_w * sizeof(*framebuffer));
                        }
                    } else if (liberation_prototype_gameplay_enabled &&
                               lib_mission_briefing && lib_city_generated) {
                        draw_centered(framebuffer, LIBERATION_SCREEN_WIDTH,
                                      LIBERATION_SCREEN_HEIGHT, 30,
                                      _("MISSION BRIEFING"), 0xFF44FF44, 2);
                        char line[128];
                        snprintf(line, sizeof(line), _("City: %s"), lib_plot.city_name);
                        draw_centered(framebuffer, LIBERATION_SCREEN_WIDTH,
                                      LIBERATION_SCREEN_HEIGHT, 70, line, 0xFFFFFF44, 1);
                        snprintf(line, sizeof(line), _("Find: %s (%s)"),
                                 lib_plot.victim_name, lib_plot.victim_title);
                        draw_centered(framebuffer, LIBERATION_SCREEN_WIDTH,
                                      LIBERATION_SCREEN_HEIGHT, 90, line, 0xFFFFAAAA, 1);
                        snprintf(line, sizeof(line), _("Source: %s"), lib_plot.news_source);
                        draw_centered(framebuffer, LIBERATION_SCREEN_WIDTH,
                                      LIBERATION_SCREEN_HEIGHT, 110, line, 0xFF8888CC, 1);
                        snprintf(line, sizeof(line), _("%d buildings in city"),
                                 lib_plot.num_buildings);
                        draw_centered(framebuffer, LIBERATION_SCREEN_WIDTH,
                                      LIBERATION_SCREEN_HEIGHT, 140, line, 0xFFAAAAAA, 1);
                        draw_centered(framebuffer, LIBERATION_SCREEN_WIDTH,
                                      LIBERATION_SCREEN_HEIGHT, 180,
                                      _("PRESS ENTER TO BEGIN"), 0xFF888888, 1);
                    } else if (liberation_prototype_gameplay_enabled && lib_city_generated) {
                        uint32_t now = SDL_GetTicks();
                        float dt = (now - gs.last_frame_ms) / 1000.0f;
                        if (dt > 0.1f) dt = 0.1f;
                        gs.last_frame_ms = now;
                        /* Liberation uses the shared game tick for its
                         * day/night clock and encounter seed. Captive's
                         * tick is advanced in its game branch below, so
                         * advance it here once per city frame as well. */
                        gs.tick++;
                        bool was_moving = lib_nav.moving;
                        city_nav_update(&lib_nav, dt);
                        if (was_moving && !lib_nav.moving && !lib_in_combat && !lib_in_building) {
                            uint16_t encounter_roll = (uint16_t)(gs.tick * 0x5E5 + lib_nav.cell_x * 31 + lib_nav.cell_y * 17);
                            if ((encounter_roll & 0x1F) == 0) {
                                lib_combat_generate_encounter(&lib_combat, encounter_roll, gs.mission);
                                lib_in_combat = true;
                            }
                        }
                        {
                            int hour = (int)((gs.tick / 60) % 24);
                            if (hour >= 6 && hour < 18) {
                                lib_render.sky_color = 0xFF4466AA;
                                lib_render.ground_color = 0xFF446644;
                            } else if (hour >= 18 && hour < 21) {
                                lib_render.sky_color = 0xFF332255;
                                lib_render.ground_color = 0xFF333322;
                            } else {
                                lib_render.sky_color = 0xFF111133;
                                lib_render.ground_color = 0xFF222211;
                            }
                        }
                        lib_render.palette = liberation_data.city_frame.palette;
                        lib_render.pal_size = 32;
                        city_nav_render(&lib_nav, &lib_grid, &lib_render,
                                        NULL,
                                        liberation_data.city_frame.palette, 32);
                        for (int dy = 0; dy < LIBERATION_SCREEN_HEIGHT - 40; dy++) {
                            int sy = dy * LIB3D_VP_HEIGHT / (LIBERATION_SCREEN_HEIGHT - 40);
                            for (int dx = 0; dx < LIBERATION_SCREEN_WIDTH; dx++) {
                                int sx = dx * LIB3D_VP_WIDTH / LIBERATION_SCREEN_WIDTH;
                                framebuffer[dy * LIBERATION_SCREEN_WIDTH + dx] =
                                    lib_render.framebuffer[sy * LIB3D_VP_WIDTH + sx];
                            }
                        }
                        if (gs.weather == 1) {
                            uint32_t rs = gs.tick * 0x5E5;
                            for (int ri = 0; ri < 80; ri++) {
                                rs = rs * 1103515245 + 12345;
                                int rx = (int)(rs % LIBERATION_SCREEN_WIDTH);
                                rs = rs * 1103515245 + 12345;
                                int ry = (int)(rs % (LIBERATION_SCREEN_HEIGHT - 40));
                                for (int rr = 0; rr < 4 && ry + rr < LIBERATION_SCREEN_HEIGHT - 40; rr++)
                                    framebuffer[(ry+rr) * LIBERATION_SCREEN_WIDTH + rx] = 0xFF8888CC;
                            }
                        } else if (gs.weather == 2) {
                            for (int i = 0; i < LIBERATION_SCREEN_WIDTH * (LIBERATION_SCREEN_HEIGHT - 40); i++) {
                                uint32_t c = framebuffer[i];
                                uint8_t r = (uint8_t)(((c>>16)&0xFF)*3/4 + 32);
                                uint8_t g2 = (uint8_t)(((c>>8)&0xFF)*3/4 + 32);
                                uint8_t b = (uint8_t)((c&0xFF)*3/4 + 40);
                                framebuffer[i] = 0xFF000000 | ((uint32_t)r<<16) | ((uint32_t)g2<<8) | b;
                            }
                        }
                        if (taxi_flash_ttl > 0) {
                            taxi_flash_ttl--;
                            uint32_t g = (uint32_t)taxi_flash_ttl * 17;
                            if (g > 255) g = 255;
                            uint32_t flash = 0xFF000000 | (g << 8);
                            for (int i = 0; i < LIBERATION_SCREEN_WIDTH * (LIBERATION_SCREEN_HEIGHT - 40); i++)
                                framebuffer[i] = flash;
                            draw_centered(framebuffer, LIBERATION_SCREEN_WIDTH,
                                          LIBERATION_SCREEN_HEIGHT, 80,
                                          _("TAXI"), 0xFFFFFF00, 3);
                        }
                        char pos_str[64];
                        snprintf(pos_str, sizeof(pos_str), _("%s (%d,%d) %s"),
                            lib_plot.city_name[0] ? lib_plot.city_name : lib_buildings.city_name,
                            lib_nav.cell_x, lib_nav.cell_y,
                            city_nav_is_building_entrance(&lib_grid,
                                lib_nav.cell_x, lib_nav.cell_y) ? _("[ENTER]") : "");
                        draw_simple_text(framebuffer, LIBERATION_SCREEN_WIDTH,
                            LIBERATION_SCREEN_HEIGHT, 2, LIBERATION_SCREEN_HEIGHT - 10,
                            pos_str, 0xFFFFFFFF, 1);
                        if (lib_in_combat) {
                            for (int y = 0; y < LIBERATION_SCREEN_HEIGHT; y++)
                                for (int x = 0; x < LIBERATION_SCREEN_WIDTH; x++)
                                    framebuffer[y * LIBERATION_SCREEN_WIDTH + x] =
                                        (framebuffer[y * LIBERATION_SCREEN_WIDTH + x] & 0xFF000000) |
                                        ((framebuffer[y * LIBERATION_SCREEN_WIDTH + x] & 0xFEFEFE) >> 1);
                            draw_simple_text(framebuffer, LIBERATION_SCREEN_WIDTH,
                                LIBERATION_SCREEN_HEIGHT, 8, 8, _("COMBAT"), 0xFFFF0000, 1);
                            int combat_enemy_count = lib_combat.enemy_count;
                            if (combat_enemy_count < 0) combat_enemy_count = 0;
                            if (combat_enemy_count > LIB_COMBAT_MAX_ENEMIES)
                                combat_enemy_count = LIB_COMBAT_MAX_ENEMIES;
                            for (int ei = 0; ei < combat_enemy_count; ei++) {
                                LibCombatEnemy *e = &lib_combat.enemies[ei];
                                char line[80];
                                snprintf(line, sizeof(line), _("%s%s HP:%d/%d DMG:%d"),
                                    ei == lib_combat.selected_target ? ">" : " ",
                                    e->name, e->hp, e->hp_max, e->damage);
                                uint32_t color = e->alive ? 0xFFFFFFFF : 0xFF666666;
                                draw_simple_text(framebuffer, LIBERATION_SCREEN_WIDTH,
                                    LIBERATION_SCREEN_HEIGHT, 8, 22 + ei * 10, line, color, 1);
                            }
                            draw_simple_text(framebuffer, LIBERATION_SCREEN_WIDTH,
                                LIBERATION_SCREEN_HEIGHT, 8, LIBERATION_SCREEN_HEIGHT - 30,
                                _("1-4:Attack TAB:Target ESC:Flee"), 0xFFCCCCCC, 1);
                            if (lib_combat_is_over(&lib_combat, &gs)) {
                                draw_simple_text(framebuffer, LIBERATION_SCREEN_WIDTH,
                                    LIBERATION_SCREEN_HEIGHT, 8, LIBERATION_SCREEN_HEIGHT / 2,
                                    lib_combat_player_won(&lib_combat) ? _("VICTORY!") : _("DEFEATED"),
                                    0xFFFFFF00, 1);
                            }
                        } else if (lib_in_building) {
                            if (lib_entrance_anim > 0) {
                                float t = (float)lib_entrance_anim / 20.0f;
                                int cx = LIBERATION_SCREEN_WIDTH / 2;
                                int cy = LIBERATION_SCREEN_HEIGHT / 2;
                                int radius = (int)((1.0f - t) * (LIBERATION_SCREEN_WIDTH / 2 + 40));
                                for (int y = 0; y < LIBERATION_SCREEN_HEIGHT; y++) {
                                    for (int x = 0; x < LIBERATION_SCREEN_WIDTH; x++) {
                                        int dx = x - cx, dy = y - cy;
                                        if (dx * dx + dy * dy > radius * radius)
                                            framebuffer[y * LIBERATION_SCREEN_WIDTH + x] = 0xFF000000;
                                    }
                                }
                                lib_entrance_anim--;
                            }
                            const char *text = building_interact_text(&lib_interact);
                            if (text) {
                                for (int y = LIBERATION_SCREEN_HEIGHT / 2;
                                     y < LIBERATION_SCREEN_HEIGHT; y++)
                                    for (int x = 0; x < LIBERATION_SCREEN_WIDTH; x++)
                                        framebuffer[y * LIBERATION_SCREEN_WIDTH + x] =
                                            (framebuffer[y * LIBERATION_SCREEN_WIDTH + x] & 0xFF000000) |
                                            ((framebuffer[y * LIBERATION_SCREEN_WIDTH + x] & 0xFCFCFC) >> 2);
                                // NPC type indicator (portrait substitute)
                                {
                                    const char *npc_icons[] = {"[?]","[S]","[B]","[C]","[L]","[P]","[R]","[H]","[I]","[!]"};
                                    int ti = lib_interact.type;
                                    if (ti < 0 || ti > 9) ti = 0;
                                    lib_draw_text(framebuffer, LIBERATION_SCREEN_WIDTH,
                                        LIBERATION_SCREEN_HEIGHT,
                                        LIBERATION_SCREEN_WIDTH - 30,
                                        LIBERATION_SCREEN_HEIGHT / 2 + 4,
                                        npc_icons[ti], 0xFFFFAA00, 2);
                                }
                                lib_draw_text(framebuffer, LIBERATION_SCREEN_WIDTH,
                                    LIBERATION_SCREEN_HEIGHT, 8, LIBERATION_SCREEN_HEIGHT / 2 + 8,
                                    text, 0xFFFFFFFF, 1);
                                unsigned count = building_interact_choice_count(&lib_interact);
                                for (unsigned ci = 0; ci < count && ci < 6; ci++) {
                                    char label[64];
                                    snprintf(label, sizeof(label), "%d. %s", ci + 1,
                                        building_interact_choice_label(&lib_interact, ci));
                                    lib_draw_text(framebuffer, LIBERATION_SCREEN_WIDTH,
                                        LIBERATION_SCREEN_HEIGHT, 8,
                                        LIBERATION_SCREEN_HEIGHT / 2 + 20 + (int)ci * 10,
                                        label, 0xFFCCCCCC, 1);
                                }
                                if ((lib_interact.type == INTERACT_SHOP || lib_interact.type == INTERACT_BAR) &&
                                    lib_interact.shop.item_count > 0) {
                                    char shop_info[80];
                                    snprintf(shop_info, sizeof(shop_info),
                                        _("%d items available. Gold: %d"),
                                        lib_interact.shop.item_count, gs.gold);
                                    lib_draw_text(framebuffer, LIBERATION_SCREEN_WIDTH,
                                        LIBERATION_SCREEN_HEIGHT, 8,
                                        LIBERATION_SCREEN_HEIGHT - 12,
                                        shop_info, 0xFFAAAA00, 1);
                                }
                            }
                        }
                    } else if (liberation_data.city_frame.bitplanes) {
                        liberation_anim_blit(&liberation_data.city_frame,
                            framebuffer, LIBERATION_SCREEN_WIDTH,
                            LIBERATION_SCREEN_HEIGHT, 0, 44);
                    } else {
                        draw_centered(framebuffer, LIBERATION_SCREEN_WIDTH,
                                      LIBERATION_SCREEN_HEIGHT, 118,
                                      _("VERIFIED LIBERATION PRESENTATION DATA REQUIRED"),
                                      0xFFCCDDEE, 1);
                    }
                } else {
                    /* CAPPO owns the live Captive tick and viewport. Keep
                     * this compatibility loop limited to Liberation; the
                     * native GM dungeon has its own explicit renderer above,
                     * while the authenticated landing checkpoint remains a
                     * source-backed still frame. */
                    if (gs.game_type == GAME_CAPTIVE) {
                        if (captive_landed_reference_active &&
                            captive_landed_dungeon_reference) {
                            holamap_render_reference_frame(
                                captive_landed_dungeon_reference,
                                captive_landed_dungeon_reference_width,
                                captive_landed_dungeon_reference_height,
                                framebuffer, CAPTIVE_ORIGINAL_WIDTH,
                                CAPTIVE_ORIGINAL_HEIGHT);
                        } else if (hud_bg) {
                            memcpy(framebuffer, hud_bg,
                                   CAPTIVE_ORIGINAL_WIDTH *
                                   CAPTIVE_ORIGINAL_HEIGHT * sizeof(uint32_t));
                        }
                        break;
                    }

                    if (custom.replay_playback && gs.game_type == GAME_CAPTIVE &&
                        gs.mode == STATE_GAME) {
                        const ReplayInput *input;
                        while ((input = replay_next(&replay, gs.tick)) != NULL) {
                            captive_replay_apply(&gs, &automap_state, &puzzles, &creatures, input);
                            popup_apply_cheats(&gs);
                        }
                    }
                    gs.tick++;
                    game_state_tick_move_cooldown(&gs);
                    /* Do not synthesize a Captive ambient loop.  The three
                     * ambient enum values are compatibility aliases, not
                     * authenticated CAPPO sequences; verified event SFX
                     * remain edge-triggered below. */
                    if (gs.tick % 300 == 0) {
                        for (int di = 0; di < 4; di++) {
                            if (gs.droids[di].hp > 0) {
                                if (gs.droids[di].energy < gs.droids[di].energy_max)
                                    gs.droids[di].energy++;
                                if (gs.droids[di].hp < gs.droids[di].hp_max)
                                    gs.droids[di].hp++;
                            }
                        }
                    }
                    if (gs.tick % 10 == 0) {
                        combat_tick(&creatures, &gs);
                        if (creatures.attack_occurred) {
                            int ti = creatures.last_attack_target;
                            if (ti < 0 || ti >= 4) ti = 0;
                            char msg[64];
                            snprintf(msg, sizeof(msg), _("Droid %d hit for %d!"),
                                     ti + 1,
                                     creatures.last_attack_damage);
                            msg_push(msg, 0xFFFF4444);
                            damage_flash_ttl = 8;
                            sfx_play(&sfx, SFX_HIT);
                            if (ti >= 0 && ti < 4 && gs.droids[ti].hp <= 0) {
                                char dmsg[64];
                                snprintf(dmsg, sizeof(dmsg), _("Droid %d destroyed!"), ti + 1);
                                msg_push(dmsg, 0xFFFF0000);
                                sfx_play(&sfx, SFX_DEATH);
                                int alive = 0;
                                for (int di = 0; di < 4; di++)
                                    if (gs.droids[di].hp > 0) alive++;
                                if (alive == 0 && gs.game_type != GAME_CAPTIVE) {
                                    msg_push(_("All droids destroyed! Mission failed."), 0xFFFF0000);
                                    gs.mode = STATE_GAMEOVER;
                                }
                            }
                        }
                        /* Feature 3: city destruction from combat */
                        if (gs.game_type == GAME_LIBERATION && !lib_in_dungeon &&
                            creatures.attack_occurred && gs.tick % 5 == 0) {
                            /* 20% chance: damage a random adjacent building cell */
                            int dx_list[] = {0, 1, 0, -1};
                            int dy_list[] = {-1, 0, 1, 0};
                            int dir_pick = (int)(gs.tick % 4);
                            int dmg_x = gs.party_x + dx_list[dir_pick];
                            int dmg_y = gs.party_y + dy_list[dir_pick];
                            if (dmg_x >= 0 && dmg_x < 64 && dmg_y >= 0 && dmg_y < 64) {
                                int dmg_off = dmg_y * 64 + dmg_x;
                                if (lib_grid.building_ids[dmg_off] != 0) {
                                    lib_grid.building_ids[dmg_off] = 0;
                                    msg_push(_("BUILDING DAMAGED BY COMBAT!"), 0xFFFF2222);
                                }
                            }
                        }
                    }
                    /* Crime decay: reduce crime_level by 1 every 600 ticks */
                    if (gs.game_type == GAME_LIBERATION && gs.tick % 600 == 0 &&
                        gs.crime_level > 0) {
                        gs.crime_level--;
                        if (gs.crime_level == 0)
                            gs.wanted = 0;
                    }
                    for (int mi = 0; mi < MSG_LOG_SIZE; mi++)
                        if (msg_log[mi].ttl > 0) msg_log[mi].ttl--;
                    /* Captive's live gameplay pixels come from the runtime
                     * dump, not the compatibility GameState. Keep the
                     * authenticated landing checkpoint intact. */
                    if (gs.game_type == GAME_CAPTIVE &&
                        captive_landed_reference_active &&
                        captive_landed_dungeon_reference) {
                        holamap_render_reference_frame(
                            captive_landed_dungeon_reference,
                            captive_landed_dungeon_reference_width,
                            captive_landed_dungeon_reference_height,
                            framebuffer, CAPTIVE_ORIGINAL_WIDTH,
                            CAPTIVE_ORIGINAL_HEIGHT);
                    } else if (gs.game_type == GAME_CAPTIVE) {
                        /* Native navigation has no dungeon records to render. */
                        if (hud_bg) {
                            memcpy(framebuffer, hud_bg,
                                   CAPTIVE_ORIGINAL_WIDTH *
                                   CAPTIVE_ORIGINAL_HEIGHT * sizeof(uint32_t));
                        }
                    } else {
                        /* Liberation compatibility viewport. */
                        if (hud_bg) {
                            memcpy(framebuffer, hud_bg,
                                   CAPTIVE_ORIGINAL_WIDTH *
                                   CAPTIVE_ORIGINAL_HEIGHT * sizeof(uint32_t));
                        }
                    }
                    if (gs.game_type != GAME_CAPTIVE && msg_scroll_offset > 0) {
                        int start = msg_history_count - MSG_LOG_SIZE - msg_scroll_offset;
                        if (start < 0) start = 0;
                        for (int mi = 0; mi < MSG_LOG_SIZE; mi++) {
                            int idx = start + mi;
                            if (idx < 0 || idx >= msg_history_count) continue;
                            draw_simple_text(framebuffer, CAPTIVE_ORIGINAL_WIDTH,
                                CAPTIVE_ORIGINAL_HEIGHT, 4, 170 + mi * 8,
                                msg_history[idx].text, msg_history[idx].color, 1);
                        }
                    } else if (gs.game_type != GAME_CAPTIVE) {
                        for (int mi = 0; mi < MSG_LOG_SIZE; mi++) {
                            if (msg_log[mi].ttl <= 0) continue;
                            uint32_t mc = msg_log[mi].color;
                            if (msg_log[mi].ttl < 30) {
                                uint8_t a = (uint8_t)(msg_log[mi].ttl * 255 / 30);
                                mc = (mc & 0x00FFFFFF) | ((uint32_t)a << 24);
                            }
                            draw_simple_text(framebuffer, CAPTIVE_ORIGINAL_WIDTH,
                                CAPTIVE_ORIGINAL_HEIGHT, 4, 170 + mi * 8,
                                msg_log[mi].text, mc, 1);
                        }
                    }
                }
                break;
            }

            case STATE_TERMINAL:
                terminal_render(&terminal, &gs, framebuffer,
                                CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
                break;

            case STATE_INVENTORY:
                if (gs.game_type == GAME_LIBERATION) {
                    memset(framebuffer, 0, sizeof(framebuffer));
                    draw_centered(framebuffer, LIBERATION_SCREEN_WIDTH,
                                  LIBERATION_SCREEN_HEIGHT, 4,
                                  _("INVENTORY"), 0xFF44AAFF, 2);
                    {
                        int sel_x = 10 + gs.selected_droid * 78;
                        const Droid *sd = &gs.droids[gs.selected_droid];
                        for (int di = 0; di < 4; di++) {
                            int col_x = 10 + di * 78;
                            char dname[20];
                            snprintf(dname, sizeof(dname), "DROID %d", di + 1);
                            draw_simple_text(framebuffer, LIBERATION_SCREEN_WIDTH,
                                LIBERATION_SCREEN_HEIGHT, col_x, 22, dname,
                                di == gs.selected_droid ? 0xFFFFAA00 : 0xFFAAAAAA, 1);
                        }
                        char hp_str[16];
                        snprintf(hp_str, sizeof(hp_str), "HP %d/%d", sd->hp, sd->hp_max);
                        draw_simple_text(framebuffer, LIBERATION_SCREEN_WIDTH,
                            LIBERATION_SCREEN_HEIGHT, sel_x, 32, hp_str, 0xFF00AA00, 1);
                        char en_str[16];
                        snprintf(en_str, sizeof(en_str), "EN %d/%d", sd->energy, sd->energy_max);
                        draw_simple_text(framebuffer, LIBERATION_SCREEN_WIDTH,
                            LIBERATION_SCREEN_HEIGHT, sel_x, 42, en_str, 0xFF0088CC, 1);
                        for (int w = 0; w < 2; w++) {
                            const Item *wi = sd->weapons[w] ? item_db_get(&item_db, sd->weapons[w]) : NULL;
                            char wstr[32];
                            snprintf(wstr, sizeof(wstr), "%s: %s", w == 0 ? "LH" : "RH",
                                     wi ? wi->name : "EMPTY");
                            draw_simple_text(framebuffer, LIBERATION_SCREEN_WIDTH,
                                LIBERATION_SCREEN_HEIGHT, sel_x, 52 + w * 10, wstr, 0xFF88FF88, 1);
                        }
                        for (int si = 0; si < 10; si++) {
                            if (sd->items[si] == 0) continue;
                            const Item *it = item_db_get(&item_db, sd->items[si]);
                            if (!it) continue;
                            draw_simple_text(framebuffer, LIBERATION_SCREEN_WIDTH,
                                LIBERATION_SCREEN_HEIGHT, sel_x, 72 + si * 8, it->name,
                                0xFFAAAADD, 1);
                        }
                    }
                    draw_simple_text(framebuffer, LIBERATION_SCREEN_WIDTH,
                                  LIBERATION_SCREEN_HEIGHT, 10, 160,
                                  _("SHARED ITEMS"), 0xFFAAAA44, 1);
                    for (int i = 0; i < gs.lib_inventory_count && i < 20; i++) {
                        int ix = 10 + (i % 2) * 155;
                        int iy = 172 + (i / 2) * 10;
                        bool sel = (i == lib_inv_cursor);
                        draw_simple_text(framebuffer, LIBERATION_SCREEN_WIDTH,
                            LIBERATION_SCREEN_HEIGHT, ix, iy,
                            gs.lib_inventory[i].name,
                            sel ? 0xFFFFFF00 : 0xFFCCCCCC, 1);
                    }
                    char gold_str[32];
                    snprintf(gold_str, sizeof(gold_str), "GOLD: %d", gs.gold);
                    draw_simple_text(framebuffer, LIBERATION_SCREEN_WIDTH,
                                  LIBERATION_SCREEN_HEIGHT, 10, 240,
                                  gold_str, 0xFFFFFF00, 1);
                    draw_simple_text(framebuffer, LIBERATION_SCREEN_WIDTH,
                                  LIBERATION_SCREEN_HEIGHT, 10, 250,
                                  "1-4:DROID ENTER:GIVE E:EQUIP U:UNEQUIP", 0xFF666688, 1);
                } else if (gs.game_type == GAME_CAPTIVE) {
                    if (gs.num_levels > 0 && !captive_dos_memory_active)
                        captive_render_dungeon_view(&gs, &atlas, hud_bg,
                            config.render_mode, framebuffer);
                    else
                        holamap_render_reference_frame(
                            captive_landed_dungeon_reference,
                            captive_landed_dungeon_reference_width,
                            captive_landed_dungeon_reference_height, framebuffer,
                            CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
                    droid_ui_render(&droid_ui, &gs, &item_db, framebuffer,
                                    CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
                } else {
                    droid_ui_render(&droid_ui, &gs, &item_db, framebuffer,
                                    CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
                }
                break;

            case STATE_SHOP:
                shop_render(&shop, &item_db, framebuffer,
                            CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT,
                            shop_bg);
                break;

            case STATE_BAR: {
                memset(framebuffer, 0, sizeof(framebuffer));
                /* Dark bar interior */
                for (int by = 20; by < CAPTIVE_ORIGINAL_HEIGHT - 20; by++)
                    for (int bx = 20; bx < CAPTIVE_ORIGINAL_WIDTH - 20; bx++)
                        framebuffer[by * CAPTIVE_ORIGINAL_WIDTH + bx] = 0xFF1A1020;
                /* Counter */
                for (int by = 120; by < 130; by++)
                    for (int bx = 40; bx < CAPTIVE_ORIGINAL_WIDTH - 40; bx++)
                        framebuffer[by * CAPTIVE_ORIGINAL_WIDTH + bx] = 0xFF553311;
                draw_centered(framebuffer, CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT,
                              30, _("CITY BAR"), 0xFFFFCC44, 2);
                draw_centered(framebuffer, CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT,
                              60, _("Guess my number (1-10)!"), 0xFFCCCCCC, 1);
                char guess_str[48];
                snprintf(guess_str, sizeof(guess_str),
                         _("Guesses remaining: %d"), gs.bar_guesses);
                draw_centered(framebuffer, CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT,
                              80, guess_str, 0xFFAABBFF, 1);
                draw_centered(framebuffer, CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT,
                              100, _("Press 1-0 to guess, ESC to leave"), 0xFF888888, 1);
                /* Show messages */
                for (int mi = 0; mi < MSG_LOG_SIZE; mi++) {
                    if (msg_log[mi].ttl <= 0) continue;
                    draw_simple_text(framebuffer, CAPTIVE_ORIGINAL_WIDTH,
                        CAPTIVE_ORIGINAL_HEIGHT, 4, 170 + mi * 8,
                        msg_log[mi].text, msg_log[mi].color, 1);
                }
                break;
            }

            case STATE_GAMEOVER:
                /* Native recovery screen until the original result frame is
                 * decoded. Loading remains available after party defeat. */
                memset(framebuffer, 0, sizeof(framebuffer));
                draw_centered(framebuffer, CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT,
                              60, _("GAME OVER"), 0xFFFF2222, 3);
                draw_centered(framebuffer, CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT,
                              100, _("ALL DROIDS DESTROYED"), 0xFFAAAAAA, 1);
                draw_centered(framebuffer, CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT,
                              gs.game_type == GAME_CAPTIVE ? 116 : 130,
                              gs.game_type == GAME_CAPTIVE ? _("F9 LOAD GAME") : _("PRESS ESCAPE"),
                              0xFF888888, 1);
                if (gs.game_type == GAME_CAPTIVE)
                    draw_centered(framebuffer, CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT,
                                  164, _("ESCAPE TO MENU"), 0xFF888888, 1);
                if (gs.game_type == GAME_CAPTIVE) {
                    char slot[48];
                    if (quicksave_slot < 0) snprintf(slot, sizeof(slot), "%s", _("DEFAULT SLOT"));
                    else snprintf(slot, sizeof(slot), _("SLOT %d"), quicksave_slot + 1);
                    draw_centered(framebuffer, CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT,
                                  132, slot, 0xFFAAAAAA, 1);
                    draw_centered(framebuffer, CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT,
                                  148, custom_feat_ptr && custom_feat_ptr->quicksave
                                      ? _("F6: NEXT  HOME: DEFAULT") : _("HOME: DEFAULT"),
                                  0xFF888888, 1);
                }
                break;

            case STATE_HOLAMAP: {
                /* Compose the native point layers over the reference frame. */
                memset(framebuffer, 0, sizeof(framebuffer));
                if (captive_live_session_active && captive_dos_memory_active)
                    (void)captive_dos_runtime_render(
                        captive_dos_memory, DOS_VGA_MEMORY_SIZE,
                        captive_dos_ds_segment, captive_dos_source_bank_segment,
                        framebuffer, CAPTIVE_ORIGINAL_WIDTH,
                        CAPTIVE_ORIGINAL_HEIGHT);
                else
                    holamap_render(&captive_holamap, framebuffer,
                                   CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
                if (!captive_live_session_active)
                    holamap_render_flight_markers(&captive_holamap, &captive_flight_style,
                        NULL, framebuffer, CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
                if (!captive_live_session_active && !captive_holamap_reference) {
                    draw_simple_text(framebuffer, CAPTIVE_ORIGINAL_WIDTH,
                        CAPTIVE_ORIGINAL_HEIGHT, 183, 161,
                        captive_probe_dungeon_overlay ? _("Space: drop") : _("Tab: select"), 0xffccccccu, 1);
                    captive_draw_native_navigation_controls(framebuffer, true, false);
                    if (!captive_probe_dungeon_overlay) captive_draw_native_route_hint(framebuffer);
                }
                if (!captive_live_session_active && captive_native_reveal.active)
                    holamap_render_probe_reveal(&captive_holamap, &captive_native_reveal,
                        &captive_reveal_style, framebuffer,
                        CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
                if (!captive_live_session_active && !captive_native_reveal.active &&
                    captive_probe_droid < 0)
                    captive_draw_selected_planet(framebuffer);
                if (captive_probe_droid >= 0) {
                    char probe_hint[80];
                    snprintf(probe_hint, sizeof(probe_hint),
                             captive_probe_dungeon_overlay ? _("Droid %d slot %d: drop probe") :
                                 _("Droid %d slot %d: drag to map, Tab select"),
                             captive_probe_droid + 1, captive_probe_slot + 1);
                    uint32_t border = captive_probe_dragging ? 0xFFFFFFFFu : 0xFF887722u;
                    draw_rect(framebuffer, CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT,
                              12, 174, 296, 1, border);
                    draw_rect(framebuffer, CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT,
                              12, 196, 296, 1, border);
                    draw_centered(framebuffer, CAPTIVE_ORIGINAL_WIDTH,
                                  CAPTIVE_ORIGINAL_HEIGHT, 179,
                                  probe_hint, 0xFFFFFF44u, 1);
                    draw_centered(framebuffer, CAPTIVE_ORIGINAL_WIDTH,
                                  CAPTIVE_ORIGINAL_HEIGHT, 190,
                                  captive_probe_dungeon_overlay ? _("Space/click drop, Esc return") :
                                      _("Space/click drop, Esc cancel"), 0xFFFFFF44u, 1);
                } else if (captive_probe_dungeon_overlay && !captive_native_reveal.active) {
                    draw_centered(framebuffer, CAPTIVE_ORIGINAL_WIDTH,
                                  CAPTIVE_ORIGINAL_HEIGHT, 190,
                                  _("Esc: return to dungeon"), 0xFFFFFF44u, 1);
                }
                /* The native fallback supplies controls when no capture is
                 * available. Reference views retain their original UI. */
                break;
            }

            case STATE_SPACE_FLIGHT:
                if (gs.game_type == GAME_CAPTIVE) {
                    if (captive_live_session_active && captive_dos_memory_active)
                        (void)captive_dos_runtime_render(
                            captive_dos_memory, DOS_VGA_MEMORY_SIZE,
                            captive_dos_ds_segment, captive_dos_source_bank_segment,
                            framebuffer, CAPTIVE_ORIGINAL_WIDTH,
                            CAPTIVE_ORIGINAL_HEIGHT);
                    else if (captive_native_flight_active) {
                        /* CFDE plots the live ship and the initial destination
                         * on the holomap while the route is in transit. */
                        holamap_render(&captive_holamap, framebuffer,
                                       CAPTIVE_ORIGINAL_WIDTH,
                                       CAPTIVE_ORIGINAL_HEIGHT);
                        holamap_render_flight_markers(&captive_holamap, &captive_flight_style,
                            &captive_native_flight, framebuffer,
                            CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
                        if (!captive_holamap_reference)
                            captive_draw_native_navigation_controls(framebuffer, false, false);
                        draw_simple_text(framebuffer, CAPTIVE_ORIGINAL_WIDTH,
                                         CAPTIVE_ORIGINAL_HEIGHT, 64, 179,
                                         "FLIGHT PATH SET", 0xFF00FF00, 1);
                    }
                } else {
                    space_flight_render(&gs, &starfield, framebuffer,
                                        CAPTIVE_ORIGINAL_WIDTH,
                                        CAPTIVE_ORIGINAL_HEIGHT);
                }
                break;

            case STATE_ORBIT:
                if (captive_live_session_active && captive_dos_memory_active)
                    (void)captive_dos_runtime_render(
                        captive_dos_memory, DOS_VGA_MEMORY_SIZE,
                        captive_dos_ds_segment, captive_dos_source_bank_segment,
                        framebuffer, CAPTIVE_ORIGINAL_WIDTH,
                        CAPTIVE_ORIGINAL_HEIGHT);
                else
                {
                    memset(framebuffer, 0, sizeof(framebuffer));
                    (void)captive_render_native_orbit(framebuffer,
                        CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
                    if (!captive_orbit_reference) {
                        captive_draw_native_navigation_controls(framebuffer, true, true);
                        draw_simple_text(framebuffer, CAPTIVE_ORIGINAL_WIDTH,
                            CAPTIVE_ORIGINAL_HEIGHT, 183, 161, _("L: find  Tab: browse"), 0xffccccccu, 1);
                        captive_draw_native_route_hint(framebuffer);
                    }
                    /* Use the same gate as the LAND input path. */
                    uint16_t landing_index;
                    CaptiveNavigationGmHandoff handoff;
                    CaptiveLandingStatus status = captive_native_landing_status(
                        &gs, &landing_index, &handoff);
                    const char *label = status == CAPTIVE_LAND_READY ? _("KP9: LAND") :
                        status == CAPTIVE_LAND_RESERVED_LOCKED ? _("Special destination locked") :
                        status == CAPTIVE_LAND_SELECT_POINT ? _("L: FIND LANDING POINT") :
                        status == CAPTIVE_LAND_OTHER_ROUTE ? _("L: FIND SELECTED ROUTE") :
                        _("Landing data unavailable");
                    if (status == CAPTIVE_LAND_READY &&
                        SDL_GetTicks() < captive_landing_failure_until_ms)
                        label = captive_landing_failure_label
                            ? captive_landing_failure_label : _("Landing failed");
                    char coordinates[10], detail[48];
                    if (captive_navigation_cursor_label(captive_holamap.navigation.x,
                            captive_holamap.navigation.y, captive_holamap.navigation.scale,
                            coordinates))
                        captive_draw_navigation_panel_line(framebuffer, 172, coordinates,
                                                           0xFFFFFF44u);
                    if (captive_selected_planet_detail(detail, sizeof(detail)))
                        captive_draw_navigation_panel_line(framebuffer, 180, detail, 0xFFFFFF44u);
                    captive_draw_navigation_panel_line(framebuffer, 190, label, 0xFFFFFF44u);
                }
                break;

            case STATE_LANDING:
                if (captive_live_session_active && captive_dos_memory_active) {
                    (void)captive_dos_runtime_render(
                        captive_dos_memory, DOS_VGA_MEMORY_SIZE,
                        captive_dos_ds_segment, captive_dos_source_bank_segment,
                        framebuffer, CAPTIVE_ORIGINAL_WIDTH,
                        CAPTIVE_ORIGINAL_HEIGHT);
                } else if (captive_landed_reference_active) {
                    holamap_render_reference_frame(
                        captive_landed_dungeon_reference,
                        captive_landed_dungeon_reference_width,
                        captive_landed_dungeon_reference_height, framebuffer,
                        CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
                } else {
                    holamap_render_reference_frame(
                        captive_landing_reference,
                        captive_landing_reference_width,
                        captive_landing_reference_height, framebuffer,
                        CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
                }
                break;

            case STATE_VICTORY:
                if (gs.game_type == GAME_CAPTIVE) {
                    /* Captive victory text is also synthetic until the
                     * original mission/result records are decoded. */
                    if (hud_bg) {
                        memcpy(framebuffer, hud_bg,
                               CAPTIVE_ORIGINAL_WIDTH * CAPTIVE_ORIGINAL_HEIGHT *
                               sizeof(uint32_t));
                    } else {
                        memset(framebuffer, 0, sizeof(framebuffer));
                    }
                    holamap_render(&captive_holamap, framebuffer,
                                   CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT);
                } else {
                    memset(framebuffer, 0, sizeof(framebuffer));
                    draw_centered(framebuffer, CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT,
                                  40, _("VICTORY!"), 0xFF44FF44, 3);
                    draw_centered(framebuffer, CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT,
                                  80, _("ALL MISSIONS COMPLETE"), 0xFFFFFF44, 2);
                    draw_centered(framebuffer, CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT,
                                  120, _("YOU HAVE ESCAPED!"), 0xFFAAAAFF, 1);
                    draw_centered(framebuffer, CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT,
                                  150, _("PRESS ESCAPE"), 0xFF888888, 1);
                }
                break;

            case STATE_HELP: {
                int pw = (gs.game_type == GAME_LIBERATION && !lib_in_dungeon)
                    ? LIBERATION_SCREEN_WIDTH : CAPTIVE_ORIGINAL_WIDTH;
                int ph = (gs.game_type == GAME_LIBERATION && !lib_in_dungeon)
                    ? LIBERATION_SCREEN_HEIGHT : CAPTIVE_ORIGINAL_HEIGHT;
                if (gs.game_type == GAME_CAPTIVE && hud_bg) {
                    memcpy(framebuffer, hud_bg, (size_t)pw * ph * sizeof(uint32_t));
                    for (int i = 0; i < pw * ph; i++)
                        framebuffer[i] = (framebuffer[i] & 0xFF000000)
                            | ((framebuffer[i] & 0xFEFEFE) >> 1);
                } else {
                    memset(framebuffer, 0, (size_t)pw * ph * sizeof(uint32_t));
                }
                if (gs.game_type == GAME_CAPTIVE && help_return_mode != STATE_GAME) {
                    const char *flight_help[] = {
                        _("Arrows / WASD: Pan"),
                        _("+ / - or KP3 / KP1: Zoom"),
                        _("Drag map: Pan"),
                        _("Mouse wheel: Zoom"),
                        _("F5: Save   F9: Load"),
                        _("Esc: Cancel flight"),
                        _("Flight pauses while help is open"),
                        _("Click or press any key to return")
                    };
                    const char *map_help[] = {
                        _("Arrows / WASD: Pan"),
                        _("KP5: Center map"),
                        _("+ / - or KP3 / KP1: Zoom"),
                        _("Click marker: Focus route"),
                        _("Click elsewhere: Center"),
                        _("Drag map: Pan"),
                        _("Mouse wheel: Zoom"),
                        _("Tab / Shift+Tab: Browse destinations"),
                        _("P: Probe   Space/click: Drop"),
                        _("O / KP7: Travel to selected point"),
                        _("F5: Save   F9: Load"),
                        _("Esc: Return to menu"),
                        _("Click or press any key to return")
                    };
                    const char *orbit_help[] = {
                        _("Arrows / WASD: Pan"),
                        _("KP5: Center map"),
                        _("+ / - or KP3 / KP1: Zoom"),
                        _("Click marker: Focus route"),
                        _("Tab / Shift+Tab: Browse destinations"),
                        _("Drag: Pan   Mouse wheel: Zoom"),
                        _("L: Focus landing point"),
                        _("O / KP7: Travel to selected point"),
                        _("Enter / KP9: Land"),
                        _("F5: Save   F9: Load"),
                        _("Esc: Return to map"),
                        _("Click or press any key to return")
                    };
                    bool orbit = help_return_mode == STATE_ORBIT;
                    bool flight = help_return_mode == STATE_SPACE_FLIGHT;
                    const char **lines = flight ? flight_help : orbit ? orbit_help : map_help;
                    size_t count = flight ? sizeof(flight_help) / sizeof(*flight_help) :
                        orbit ? sizeof(orbit_help) / sizeof(*orbit_help) : sizeof(map_help) / sizeof(*map_help);
                    draw_centered(framebuffer, pw, ph, 5,
                        flight ? _("FLIGHT CONTROLS") : orbit ? _("ORBIT CONTROLS") : _("HOLOMAP CONTROLS"),
                        0xFFFFFF44, 2);
                    for (size_t i = 0; i < count; ++i)
                        draw_simple_text(framebuffer, pw, ph, 8, captive_help_line_y(i, count, ph),
                                         lines[i], 0xFFCCCCCC, 1);
                    break;
                }
                draw_centered(framebuffer, pw, ph, 5, _("CONTROLS"), 0xFFFFFF44, 2);
                if (gs.game_type == GAME_CAPTIVE) {
                    const char *help[] = {
                        _("W/Up/KP8: Forward"),
                        _("S/Down/KP2: Backward"),
                        _("Q/Left/KP4: Step left"),
                        _("E/Right/KP6: Step right"),
                        _("A/D or KP7/KP9: Turn"),
                        _("F/Enter: Interact"),
                        _("1-4: Select droid"),
                        _("F1-F4: Open droid panel"),
                        _("I: Inventory"),
                        _("M: Toggle map overlay"),
                        _("F5: Save   F9: Load"),
                        _("F6: Select save slot"),
                        _("H: Help   Esc: Pause"),
                        _("Click or press any key to return")
                    };
                    for (size_t i = 0u; i < sizeof(help) / sizeof(*help); ++i)
                        draw_simple_text(framebuffer, pw, ph, 8, 30 + (int)i * 11,
                                         help[i], 0xFFCCCCCC, 1);
                    break;
                }
                const char *help[] = {
                    _("W/UP: Move forward"),
                    _("S/DOWN: Move backward"),
                    _("A/LEFT: Turn left"),
                    _("D/RIGHT: Turn right"),
                    _("F/ENTER: Interact"),
                    _("I: Inventory"),
                    _("1-4: Select droid"),
                    _("SPACE: Attack"),
                    _(".: Stairs down"),
                    _(",: Stairs up"),
                    _("F5: Save  F9: Load"),
                    _("H: This help"),
                    _("ESC: Pause menu"),
                    "",
                    _("Press any key"),
                };
                int nlines = (int)(sizeof(help) / sizeof(help[0]));
                for (int i = 0; i < nlines; i++)
                    draw_simple_text(framebuffer, pw, ph,
                                     8, 30 + i * 11, help[i], 0xFFCCCCCC, 1);
                break;
            }

            case STATE_PAUSE: {
                int pw = (gs.game_type == GAME_LIBERATION && !lib_in_dungeon)
                    ? LIBERATION_SCREEN_WIDTH : CAPTIVE_ORIGINAL_WIDTH;
                int ph = (gs.game_type == GAME_LIBERATION && !lib_in_dungeon)
                    ? LIBERATION_SCREEN_HEIGHT : CAPTIVE_ORIGINAL_HEIGHT;
                memcpy(framebuffer, pause_background,
                       (size_t)pw * ph * sizeof(uint32_t));
                for (int i = 0; i < pw * ph; i++)
                    framebuffer[i] = (framebuffer[i] & 0xFF000000)
                        | ((framebuffer[i] & 0xFEFEFE) >> 1);
                bool compact_pause = captive_pause_disk_first(&gs) >= 0;
                draw_centered(framebuffer, pw, ph, compact_pause ? 25 : 40, _("PAUSED"), 0xFFFFFFFF, 3);
                for (int i = 0; i < captive_pause_option_count(&gs); i++) {
                    uint32_t c = (i == pause_cursor) ? 0xFFFFFF44 : 0xFF888888;
                    char buf[32];
                    snprintf(buf, sizeof(buf), "%s %s",
                             (i == pause_cursor) ? ">" : " ", pause_option_label(&gs, i));
                    draw_centered(framebuffer, pw, ph, captive_pause_row_y(&gs, i), buf, c, 1);
                }
                if (captive_abandon_confirmation)
                    draw_centered(framebuffer, pw, ph, compact_pause ? 49 : 70,
                        _("Progress will be lost. Select again to confirm."), 0xFFFFFF44, 1);
                if (captive_native_dungeon_present(&gs)) {
                    if (captive_event_pause) {
                        char event_text[64];
                        if (captive_event_pause_position == CAPTIVE_PAUSE_RUNTIME_FAILURE)
                            snprintf(event_text, sizeof(event_text), "%s", _("Dungeon runtime stopped"));
                        else if (captive_event_pause_position == CAPTIVE_PAUSE_PLACEMENT)
                            snprintf(event_text, sizeof(event_text), _("Placement %u: %s"),
                                (unsigned)(captive_pause_placement_offset / 8u),
                                captive_cappo_placement_reason_name(captive_pause_placement_reason));
                        else snprintf(event_text, sizeof(event_text), _("Unsupported event at (%u,%u)"),
                            captive_event_pause_position & 255u, captive_event_pause_position >> 8u);
                        draw_centered(framebuffer, pw, ph, compact_pause ? 49 : 70, event_text, 0xFFFFFF44, 1);
                    }
                    draw_centered(framebuffer, pw, ph, ph - 30,
                                  captive_event_pause ? _("LOAD A SAVE OR ABANDON")
                                                      : _("ESC: RESUME  F6: SLOT"), 0xFFAAAAAA, 1);
                    draw_centered(framebuffer, pw, ph, ph - 15,
                                  _("F5: SAVE  F9: LOAD"), 0xFFAAAAAA, 1);
                } else draw_centered(framebuffer, pw, ph, ph - 20,
                                     _("ESC: RESUME"), 0xFF666666, 1);
                break;
            }

            case STATE_DROID_CONFIG: {
                int cw = CAPTIVE_ORIGINAL_WIDTH;
                int ch = CAPTIVE_ORIGINAL_HEIGHT;
                if (hud_bg) {
                    memcpy(framebuffer, hud_bg, cw * ch * sizeof(uint32_t));
                } else {
                    for (int i = 0; i < cw * ch; i++)
                        framebuffer[i] = 0xFF000000;
                }
                int panel_y = CAPTIVE_VIEWPORT_Y + CAPTIVE_VIEWPORT_HEIGHT + 4;
                int panel_w = 72;
                for (int d = 0; d < 4; d++) {
                    int px = 8 + d * (panel_w + 4);
                    int py = panel_y;
                    uint32_t col = (d == droid_config_cursor) ? 0xFFFFFF00 : 0xFFAAAAAA;
                    draw_simple_text(framebuffer, cw, ch, px + 2, py + 2,
                                     gs.droids[d].name, col, 1);
                    char hp_buf[16];
                    snprintf(hp_buf, sizeof(hp_buf), _("HP %d"), gs.droids[d].hp);
                    draw_simple_text(framebuffer, cw, ch, px + 2, py + 12,
                                     hp_buf, 0xFF00AA00, 1);
                    char en_buf[16];
                    snprintf(en_buf, sizeof(en_buf), _("EN %d"), gs.droids[d].energy);
                    draw_simple_text(framebuffer, cw, ch, px + 2, py + 22,
                                     en_buf, 0xFF4444FF, 1);
                }
                if (droid_config_renaming) {
                    char ren[48];
                    snprintf(ren, sizeof(ren), _("RENAME: %s_"), gs.droids[droid_config_cursor].name);
                    draw_centered(framebuffer, cw, ch, ch - 18, ren, 0xFFFFFF00, 1);
                } else {
                    draw_simple_text(framebuffer, cw, ch, 8, ch - 18,
                                     _("R:RENAME  S:SWAP  ENTER:START"), 0xFFAAAAAA, 1);
                }
                break;
            }

            case STATE_CITY_MAP: {
                int mw = LIBERATION_SCREEN_WIDTH;
                int mh = LIBERATION_SCREEN_HEIGHT;
                for (int i = 0; i < mw * mh; i++)
                    framebuffer[i] = 0xFF000000;
                draw_centered(framebuffer, mw, mh, 5, _("CITY MAP"), 0xFF00FF00, 2);
                int scale = 3;
                int ox = (mw - 64 * scale) / 2;
                int oy = 30;
                for (int gy = 0; gy < 64; gy++) {
                    for (int gx = 0; gx < 64; gx++) {
                        uint8_t cell = lib_grid.plane0[gy * 64 + gx];
                        uint8_t raw_bid = lib_grid.building_ids[gy * 64 + gx];
                        uint8_t bid = raw_bid & 0x7F;
                        uint32_t col;
                        if (gx == lib_nav.cell_x && gy == lib_nav.cell_y)
                            col = 0xFFFFFF00;
                        else if (raw_bid != 0 && raw_bid != 0xFF && bid != 0)
                            col = 0xFF4444AA;
                        else if (cell == 0x0A)
                            col = 0xFF333333;
                        else if (cell == 0x00)
                            col = 0xFF666666;
                        else
                            col = 0xFF222222;
                        for (int sy = 0; sy < scale; sy++)
                            for (int sx = 0; sx < scale; sx++) {
                                int px = ox + gx * scale + sx;
                                int py = oy + gy * scale + sy;
                                if (px >= 0 && px < mw && py >= 0 && py < mh)
                                    framebuffer[py * mw + px] = col;
                            }
                    }
                }
                draw_centered(framebuffer, mw, mh, mh - 15, _("ANY KEY: RETURN"), 0xFF666666, 1);
                break;
            }

            case STATE_DEMO:
                /* No attract-mode art is shipped.  The former branch
                 * generated a fake Captive dungeon, stars and status text.
                 * Authentic media must be used instead. */
                gs.mode = STATE_MENU;
                start_menu_reinit(&menu);
                sync_menu_from_config(&menu, &config, &custom, true, true);
                break;

            case STATE_STORY:
                /* No generated story fallback. Captive's opening is the
                 * verified ANM; stale story state returns to the verified
                 * navigation surface. Liberation has its own verified
                 * intro/menu path and must not inherit this state. */
                if (gs.game_type == GAME_CAPTIVE)
                    captive_holamap_reset(&gs);
                gs.mode = gs.game_type == GAME_CAPTIVE ? STATE_HOLAMAP : STATE_GAME;
                break;

            case STATE_LOADING:
                /* Captive's destination is prepared before loading. Preserve
                 * that presentation instead of resetting it a second time. */
                if (gs.game_type == GAME_CAPTIVE) {
                    gs.mode = fade_target;
                    break;
                }
                memset(framebuffer, 0, sizeof(framebuffer));
                loading_frames++;
                {
                    uint32_t ls = (uint32_t)loading_frames * 0x1337;
                    for (int si = 0; si < 60; si++) {
                        ls = ls * 1103515245 + 12345;
                        int sx = (int)(ls % CAPTIVE_ORIGINAL_WIDTH);
                        ls = ls * 1103515245 + 12345;
                        int sy = (int)(ls % CAPTIVE_ORIGINAL_HEIGHT);
                        if (sx >= 0 && sx < CAPTIVE_ORIGINAL_WIDTH &&
                            sy >= 0 && sy < CAPTIVE_ORIGINAL_HEIGHT)
                            framebuffer[sy * CAPTIVE_ORIGINAL_WIDTH + sx] = 0xFF888888;
                    }
                    if (fade_target == STATE_SPACE_FLIGHT) {
                        char probe_msg[48];
                        snprintf(probe_msg, sizeof(probe_msg), _("LAUNCHING PROBE - MISSION %d"), gs.mission);
                        draw_centered(framebuffer, CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT,
                                      80, probe_msg, 0xFF44AAFF, 1);
                        draw_centered(framebuffer, CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT,
                                      100, _("ENGAGING THRUSTERS..."), 0xFFAAAAFF, 1);
                    } else {
                        draw_centered(framebuffer, CAPTIVE_ORIGINAL_WIDTH, CAPTIVE_ORIGINAL_HEIGHT,
                                      90, _("LOADING..."), 0xFFFFFFFF, 2);
                    }
                }
                if (loading_frames > 30) gs.mode = fade_target;
                break;

            default: break;
        }

        if (gs.mode == STATE_GAME) {
            if (gs.current_level >= 0 && gs.current_level < gs.num_levels &&
                gs.num_levels <= MAX_LEVELS && gs.game_type != GAME_CAPTIVE)
                automap_mark(&automap_state, gs.current_level, gs.party_x, gs.party_y);

            if ((gs.map_overlay || custom.minimap) && gs.current_level >= 0 &&
                gs.current_level < gs.num_levels && gs.num_levels <= MAX_LEVELS) {
                const DungeonLevel *mlvl = &gs.levels[gs.current_level];
                if (gs.game_type == GAME_CAPTIVE)
                    automap_sync_captive_level(&automap_state, mlvl);
                if (gs.map_overlay) {
                    const bool *visited = custom.reveal_map ? NULL :
                        automap_state.visited + gs.current_level * MAP_WIDTH * MAP_HEIGHT;
                    dungeon_map_overlay_render(framebuffer, frame_width, frame_height,
                        mlvl, gs.party_x, gs.party_y, gs.party_dir, visited);
                } else {
                    minimap_render(framebuffer, frame_width, frame_height,
                                   mlvl, gs.party_x, gs.party_y, gs.party_dir,
                                   custom.reveal_map ? NULL :
                                   ((custom.automap || gs.game_type == GAME_CAPTIVE)
                                       ? automap_state.visited : NULL),
                                   &custom);
                }
            }

            if (custom.debug_hud)
                debug_hud_render(framebuffer, frame_width, frame_height, &gs, &custom);

            if (custom.replay_record)
                replay.seed = gs.mission_seed;
        }

        if (!captive_live_session_active && !runtime_popup.open &&
            SDL_GetTicks() >= captive_save_notice_until) {
            const char *hint = captive_movement_hint(&gs);
            if (hint)
                captive_draw_dungeon_message(framebuffer, frame_width, frame_height,
                                            hint, 0xFFFFFF44u);
        }

        if (gs.game_type == GAME_CAPTIVE && !captive_live_session_active &&
            (gs.mode == STATE_GAME || gs.mode == STATE_HOLAMAP ||
             gs.mode == STATE_SPACE_FLIGHT || gs.mode == STATE_ORBIT ||
             gs.mode == STATE_PAUSE) &&
            SDL_GetTicks() < captive_save_notice_until) {
            if (gs.mode == STATE_GAME || gs.mode == STATE_HOLAMAP)
                captive_draw_dungeon_message(framebuffer, frame_width, frame_height,
                                            captive_save_notice, captive_save_notice_color);
            else
                draw_centered(framebuffer, frame_width, frame_height, frame_height - 35,
                              captive_save_notice, captive_save_notice_color, 1);
        }

        if (runtime_popup.open && gs.mode == STATE_GAME)
            popup_render(&gs, &custom, framebuffer, frame_width, frame_height);

        captive_password_render(framebuffer, frame_width, frame_height);
        captive_disk_dialog_render(framebuffer, frame_width, frame_height);

        if (capture_frame_path) {
            if (!write_frame_ppm(capture_frame_path, framebuffer, frame_width, frame_height)) {
                fprintf(stderr, "Could not write frame capture: %s\n", capture_frame_path);
                exit_status = 1;
                running = false;
            } else {
                printf("Wrote native frame capture: %s\n", capture_frame_path);
                running = false;
            }
        }

        /* A capture is a headless one-frame operation.  Do not enter the
         * audio mixer or SDL presentation path after the file is complete:
         * dummy drivers and renderer backends are not required to support a
         * second frame, and the caller expects the process to exit now. */
        if (!running && capture_frame_path) break;

        /* The authentic DOS runtime owns its own audio device. Mixing the
         * native soundtrack on top produces the continuous whine reported by
         * users while CAPPO is active. */
        if (!captive_live_session_active) {
            music_update(&music_sys);
            sfx_update(&sfx);
            sound_mix(&sound_sys);
        }
        if (fade_direction != 0) {
            fade_alpha += fade_direction * 17;
            if (fade_alpha >= 255) { fade_alpha = 255; fade_direction = -1; gs.mode = fade_target; }
            if (fade_alpha <= 0) { fade_alpha = 0; fade_direction = 0; }
            uint32_t mask = ((uint32_t)(255 - fade_alpha) << 24);
            int pix_count = frame_width * frame_height;
            for (int pi = 0; pi < pix_count; pi++) {
                uint32_t c = framebuffer[pi];
                uint8_t r = (uint8_t)(((c >> 16) & 0xFF) * (255 - fade_alpha) / 255);
                uint8_t g2 = (uint8_t)(((c >> 8) & 0xFF) * (255 - fade_alpha) / 255);
                uint8_t b = (uint8_t)((c & 0xFF) * (255 - fade_alpha) / 255);
                framebuffer[pi] = (mask & 0xFF000000) | ((uint32_t)r << 16) | ((uint32_t)g2 << 8) | b;
            }
        }
        renderer_present(&renderer, framebuffer);
        if (config.fps_limit > 0 || custom.speed_control) {
            uint64_t elapsed = SDL_GetTicks() - frame_started;
            double speed = (custom.speed_control && isfinite(custom.game_speed) &&
                            custom.game_speed > 0.0f)
                ? (double)custom.game_speed : 1.0;
            /* Speed control needs a stable reference even when the normal
             * FPS limiter is disabled.  Use the game's standard 60 FPS
             * cadence in that case. */
            int reference_fps = config.fps_limit > 0 ? config.fps_limit : 60;
            uint64_t frame_budget = (uint64_t)(1000.0 /
                ((double)reference_fps * speed));
            if (frame_budget == 0) frame_budget = 1;
            if (elapsed < frame_budget) SDL_Delay((uint32_t)(frame_budget - elapsed));
        }
    }

    vfs_free(&vfs);
    if (custom.replay_record && !replay_save(&replay, replay_output_path)) {
        if (replay.overflowed)
            fprintf(stderr, "Replay input limit reached; previous recording preserved.\n");
        else
            fprintf(stderr, "Could not write replay: %s\n", replay_output_path);
        exit_status = 1;
    }
    liberation_data_close(&liberation_data);
    free(liberation_mission_menu_pixels);
    music_shutdown(&music_sys);
    cdda_shutdown(&cdda_player);
    speech_shutdown(&speech_sys);
    sound_shutdown(&sound_sys);
    if (intro_loaded) anm_free(&intro_anim);
    if (textures_loaded) texture_atlas_free(&atlas);
    free(captive_holamap_reference);
    free(captive_orbit_reference);
    free(captive_landing_reference);
    free(captive_landed_dungeon_reference);
    if (captive_live_session_active)
        captive_emulator_session_stop(&captive_live_session);
    free(captive_dos_memory);
    free(captive_runtime_module);
    free(captive_dungeon_bridge);
    free(captive_idle_bridge_checkpoint);
    renderer_shutdown(&renderer);
    i18n_free();
    SDL_Quit();
    return exit_status;
}
