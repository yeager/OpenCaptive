#include "holamap.h"
#include "dos_vga_reference.h"
#include "pl5_decoder.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void test_flight_markers(void) {
    const size_t at = 0x0e3fu * 16u + 0xc532u;
    uint8_t *module = calloc(at + 36u, 1u);
    assert(module);
    module[at] = 2u;
    module[at + 2u] = 0xffu;
    module[at + 3u] = 0xffu;
    module[at + 4u] = 1u;
    module[at + 6u] = 2u;
    CaptiveCappoFlightStyle style;
    assert(!captive_cappo_flight_style_from_module(module, at + 35u, &style));
    assert(captive_cappo_flight_style_from_module(module, at + 36u, &style));
    assert(style.ship.x == 2 && style.ship.y == -1);
    assert(style.target[0].x == 1 && style.target[0].y == 2);
    free(module);
    static uint32_t frame[320 * 200];
    memset(frame, 0, sizeof(frame));
    style.palette_index = 2;
    for (size_t i = 1; i < 8; ++i) style.target[i] = (CaptiveNavigationPoint){1000, 1000};
    Holamap hm;
    holamap_init(&hm, 0);
    hm.navigation.scale = 2;
    hm.ship_world_x_16_16 = 0xfffc0000u;
    hm.ship_world_y_16_16 = 0;
    CaptiveNavigationFlight flight = {.active = true, .phase = 2, .target_x = 8, .target_y = 4};
    holamap_render_flight_markers(&hm, &style, &flight, frame, 320, 200);
    assert(frame[110 * 320 + 105] == pl5_default_palette[2]);
    assert(frame[114 * 320 + 107] == pl5_default_palette[2]);
    memset(frame, 0, sizeof(frame));
    flight.phase = 3;
    holamap_render_flight_markers(&hm, &style, &flight, frame, 320, 200);
    assert(frame[110 * 320 + 105] == pl5_default_palette[2]);
    assert(frame[114 * 320 + 107] == 0);
    memset(frame, 0, sizeof(frame));
    style.outline_valid = true;
    flight.phase = 2;
    holamap_render_flight_markers(&hm, &style, &flight, frame, 320, 200);
    assert(frame[110 * 320 + 105] == pl5_default_palette[10]);
    assert(frame[114 * 320 + 107] == pl5_default_palette[10]);
}

static void test_landing_outline(void) {
    size_t base = 0x0e3fu * 16u;
    size_t landing = base + 0xc760u;
    uint8_t *module = calloc(landing + 58u, 1u);
    assert(module);
    module[base + 0xc732u] = 9u;
    module[landing] = 12u;
    module[landing + 2u] = 3u;
    CaptiveCappoFlightStyle style;
    assert(captive_cappo_flight_style_from_module(module, landing + 57u, &style));
    assert(style.outline_valid && !style.landing_outline_valid);
    assert(captive_cappo_flight_style_from_module(module, landing + 58u, &style));
    assert(style.landing_outline_valid && style.landing_outline[0].x == 3);
    free(module);
    Holamap hm;
    holamap_init(&hm, 0u);
    hm.navigation.scale = 0u;
    hm.navigation.x = 72u;
    hm.navigation.y = 56u;
    style.rotation[32] = 0x4000u;
    CaptiveNavigationLandingMotion motion = {.state = 1u};
    uint32_t pixels[320 * 200] = {0};
    holamap_render_landing_motion(&hm, &style, &motion, 0u, pixels, 320, 200);
    assert(pixels[114 * 320 + 104] == pl5_default_palette[31]);
    memset(pixels, 0, sizeof(pixels));
    motion.state = 2u;
    holamap_render_landing_motion(&hm, &style, &motion, 0u, pixels, 320, 200);
    assert(pixels[111 * 320 + 104] == 0u);
}
static void test_probe_reveal_overlay(void) {
    Holamap hm;
    holamap_init(&hm, 0u);
    CaptiveNavigationReveal reveal = {.active = true};
    CaptiveCappoRevealStyle style = {.point_count = 2u, .points = {{0, 0}, {4, 0}}};
    uint32_t frame[320 * 200] = {0};
    holamap_render_probe_reveal(&hm, &reveal, &style, frame, 320, 200);
    for (int x = 104; x < 108; ++x) assert(frame[111 * 320 + x] == pl5_default_palette[31]);
    assert(frame[111 * 320 + 108] == 0u);
    memset(frame, 0, sizeof(frame));
    reveal.active = false;
    holamap_render_probe_reveal(&hm, &reveal, &style, frame, 320, 200);
    assert(frame[111 * 320 + 104] == 0u);
}

static void test_init(void) {
    Holamap hm;
    holamap_init(&hm, 12345);
    /* No planet/base data is invented until the original source table is
     * decoded from Captive media. */
    assert(hm.num_bases == 0);
    assert(hm.cursor_x == HOLAMAP_WIDTH / 2);
    assert(hm.cursor_y == HOLAMAP_HEIGHT / 2);
    assert(hm.navigation.scale == 8);
    assert(hm.navigation.x == 0x48 && hm.navigation.y == 0x38);
    assert(hm.navigation_symbol_mode == 0xFFu && hm.navigation_symbol_limit == 0x96u);
    holamap_zoom_in(&hm);
    assert(hm.navigation.scale == 7u && hm.navigation_symbol_mode == 0xFFu &&
           hm.navigation_symbol_limit == 0x96u);
    holamap_zoom_out(&hm);
    assert(hm.navigation.scale == 8u && hm.navigation_symbol_limit == 0x96u);
}

static void test_zoom_is_clamped(void) {
    Holamap hm;
    holamap_init(&hm, 1);
    holamap_zoom_out(&hm);
    assert(hm.navigation.scale == 8);
    for (int i = 0; i < 20; i++) holamap_zoom_in(&hm);
    assert(hm.navigation.scale == 0);
    for (int i = 0; i < 20; i++) holamap_zoom_out(&hm);
    assert(hm.navigation.scale == 8);
}

static void test_restore_view_symbol_gate(void) {
    Holamap hm;
    holamap_init(&hm, 1u);
    for (unsigned i = 0; i < 6u; ++i) holamap_zoom_in(&hm);
    assert(hm.navigation.scale == 2u && hm.navigation_symbol_limit == 0x1Fu);
    holamap_restore_view(&hm, 2u, 123u, 456u, true, 0xFFu, 0x97u);
    assert(hm.navigation.scale == 2u && hm.navigation.x == 123u &&
           hm.navigation.y == 456u && hm.navigation_symbol_limit == 0x97u);
    holamap_restore_view(&hm, 2u, 1u, 2u, false, 0u, 0u);
    assert(hm.navigation_symbol_mode == 0xFFu && hm.navigation_symbol_limit == 0x1Fu);
    holamap_restore_view(&hm, 8u, 72u, 56u, true, 0u, 0x95u);
    assert(hm.navigation_symbol_mode == 0u && hm.navigation_symbol_limit == 0x95u);
    holamap_restore_view(&hm, 7u, 72u, 56u, false, 0u, 0u);
    assert(hm.navigation_symbol_mode == 0xFFu && hm.navigation_symbol_limit == 0x96u);
    holamap_restore_view(&hm, 9u, 0u, 0u, true, 0xFFu, 0x97u);
    assert(hm.navigation.scale == 7u && hm.navigation.x == 72u);
    /* A saved view outside the map must remain navigable at every zoom. */
    holamap_restore_view(&hm, 0u, (uint16_t)(72 + 0x2801),
                         (uint16_t)(56 - 0x2801), false, 0u, 0u);
    assert(hm.navigation.x == 72u + 0x2800u &&
           hm.navigation.y == (uint16_t)(56 - 0x2800));
    holamap_apply_navigation_action(&hm, CAPTIVE_NAV_ACTION_RIGHT);
    assert(hm.navigation.x == 72u + 0x2800u - 4u);
    holamap_restore_view(&hm, 8u, 113u, 15u, false, 0u, 0u);
    assert(hm.navigation.x == 112u && hm.navigation.y == 16u);
    holamap_apply_navigation_action(&hm, CAPTIVE_NAV_ACTION_UP);
    assert(hm.navigation.y == 20u);
}

static void test_center_map_pixel(void) {
    Holamap hm;
    holamap_init(&hm, 1);
    hm.navigation.x = 73u;
    hm.navigation.y = 57u;
    hm.flight_target_index = 4u;
    assert(!holamap_center_map_pixel(&hm, 31, 111));
    assert(!holamap_center_map_pixel(&hm, 104, 167));
    assert(hm.navigation.x == 73u && hm.navigation.y == 57u);
    /* A point 12 pixels right and 8 pixels above the center. */
    assert(holamap_center_map_pixel(&hm, 116, 103));
    assert(hm.navigation.x == 61u && hm.navigation.y == 65u);
    assert(hm.flight_target_index == UINT16_MAX);
    assert(holamap_center_map_pixel(&hm, 106, 111));
    assert(hm.navigation.x == 59u && hm.navigation.y == 65u);
    hm.navigation.scale = 9u;
    assert(!holamap_center_map_pixel(&hm, 104, 111));
}

static void test_drag_pan_lattice(void) {
    Holamap hm;
    holamap_init(&hm, 1u);
    hm.navigation.scale = 0u; /* Exercise the drag lattice within map bounds. */
    hm.navigation.x = 2u;
    hm.navigation.y = 56u;
    hm.focused_discovery = 1u;
    hm.flight_target_index = 7u;
    assert(!holamap_drag_pan(&hm, 3, 0));
    assert(!holamap_drag_pan(&hm, 4097, 0));
    assert(hm.navigation.x == 2u && hm.focused_discovery == 1u);
    assert(holamap_drag_pan(&hm, 12, -8));
    assert(hm.navigation.x == (uint16_t)(2 - 12) && hm.navigation.y == 64u);
    assert(hm.focused_discovery == 0u && hm.flight_target_index == UINT16_MAX);
    assert(holamap_drag_pan(&hm, -12, 8));
    assert(hm.navigation.x == 2u && hm.navigation.y == 56u);
    hm.navigation.scale = 9u;
    assert(!holamap_drag_pan(&hm, 4, 0));
}

static void test_pan_stops_at_map_boundary(void) {
    Holamap hm;
    holamap_init(&hm, 1u);
    for (unsigned i = 0; i < 100u; ++i)
        holamap_apply_navigation_action(&hm, CAPTIVE_NAV_ACTION_LEFT);
    assert(hm.navigation.x == 112u); /* center + 0x2800 / 256 */
    holamap_apply_navigation_action(&hm, CAPTIVE_NAV_ACTION_RIGHT);
    assert(hm.navigation.x == 108u);
    for (unsigned i = 0; i < 100u; ++i)
        holamap_apply_navigation_action(&hm, CAPTIVE_NAV_ACTION_DOWN);
    assert(hm.navigation.y == 16u);
    holamap_apply_navigation_action(&hm, CAPTIVE_NAV_ACTION_UP);
    assert(hm.navigation.y == 20u);
    assert(holamap_drag_pan(&hm, -4096, 4096));
    assert(hm.navigation.x == 112u && hm.navigation.y == 16u);
}

static void test_map_pointer_gestures(void) {
    Holamap hm;
    HolamapDrag drag = {0};
    holamap_init(&hm, 1u);
    assert(!holamap_drag_begin(&drag, 31, 55));
    assert(holamap_drag_begin(&drag, 32, 55));
    assert(holamap_drag_end(&hm, &drag, true, 34, 57));
    assert(!holamap_drag_end(&hm, &drag, true, 34, 57));
    assert(holamap_drag_begin(&drag, 175, 166));
    assert(!holamap_drag_end(&hm, &drag, true, 176, 166));
    assert(holamap_drag_begin(&drag, 104, 111));
    assert(!holamap_drag_end(&hm, &drag, false, 104, 111));
    assert(hm.navigation.x == 72u && hm.navigation.y == 56u);
    assert(holamap_drag_begin(&drag, 104, 111));
    holamap_drag_update(&hm, &drag, 112, 107);
    assert(hm.navigation.x == 64u && hm.navigation.y == 60u);
    holamap_drag_update(&hm, &drag, 104, 111);
    assert(hm.navigation.x == 72u && hm.navigation.y == 56u);
    assert(!holamap_drag_end(&hm, &drag, true, 104, 111));
    assert(holamap_drag_begin(&drag, 104, 111));
    assert(!holamap_drag_end(&hm, &drag, true, 112, 111));
    assert(hm.navigation.x == 64u);
}

static void test_cappo_pan_and_zoom_transform(void) {
    Holamap hm;
    holamap_init(&hm, 1);
    holamap_apply_navigation_action(&hm, CAPTIVE_NAV_ACTION_LEFT);
    assert(hm.navigation.x == 0x4C && hm.navigation.y == 0x38);
    holamap_apply_navigation_action(&hm, CAPTIVE_NAV_ACTION_RIGHT);
    assert(hm.navigation.x == 0x48);
    holamap_apply_navigation_action(&hm, CAPTIVE_NAV_ACTION_UP);
    assert(hm.navigation.y == 0x3C);
    holamap_apply_navigation_action(&hm, CAPTIVE_NAV_ACTION_DOWN);
    assert(hm.navigation.y == 0x38);

    holamap_zoom_in(&hm);
    assert(hm.navigation.scale == 7);
    assert(hm.navigation.x == 0x48 && hm.navigation.y == 0x38);
    holamap_apply_navigation_action(&hm, CAPTIVE_NAV_ACTION_LEFT);
    holamap_apply_navigation_action(&hm, CAPTIVE_NAV_ACTION_UP);
    holamap_zoom_in(&hm);
    assert(hm.navigation.scale == 6);
    assert(hm.navigation.x == 0x50 && hm.navigation.y == 0x40);
    holamap_zoom_out(&hm);
    assert(hm.navigation.scale == 7);
    assert(hm.navigation.x == 0x4C && hm.navigation.y == 0x3C);
}

static void test_deterministic(void) {
    Holamap a, b;
    holamap_init(&a, 42);
    holamap_init(&b, 42);
    assert(a.num_bases == b.num_bases);
    assert(memcmp(a.surface, b.surface, sizeof(a.surface)) == 0);
    for (int i = 0; i < a.num_bases; i++) {
        assert(a.bases[i].x == b.bases[i].x);
        assert(a.bases[i].y == b.bases[i].y);
    }
}

static void test_invalid_base_count_does_not_escape_array(void) {
    Holamap hm = {0};
    uint32_t pixel = 0;
    hm.num_bases = 1000;
    holamap_render(&hm, &pixel, 1, 1);
    holamap_reveal_base(&hm, HOLAMAP_MAX_BASES);
    holamap_render(NULL, &pixel, 1, 1);
    holamap_render(&hm, NULL, 1, 1);
}

static void test_reveal(void) {
    Holamap hm;
    holamap_init(&hm, 99);
    assert(hm.num_bases == 0);
    holamap_reveal_base(&hm, 0);
    holamap_reveal_base(&hm, -1);
    holamap_reveal_base(&hm, 999);
}

static void test_cursor_movement_is_clamped(void) {
    Holamap hm;
    holamap_init(&hm, 99);
    holamap_move_cursor(&hm, -1000, -1000);
    assert(hm.cursor_x == 0);
    assert(hm.cursor_y == 0);
    holamap_move_cursor(&hm, 1000, 1000);
    assert(hm.cursor_x == HOLAMAP_WIDTH - 1);
    assert(hm.cursor_y == HOLAMAP_HEIGHT - 1);
}

static void test_absolute_frame_cursor_uses_real_map_panel(void) {
    Holamap hm;
    holamap_init(&hm, 1);
    assert(!holamap_set_cursor_from_frame(&hm, 27, 100));
    assert(holamap_set_cursor_from_frame(&hm, 28, 65));
    assert(hm.cursor_x == 0 && hm.cursor_y == 0);
    assert(holamap_set_cursor_from_frame(&hm, 179, 164));
    assert(hm.cursor_x == HOLAMAP_WIDTH - 2);
    assert(hm.cursor_y == HOLAMAP_HEIGHT - 2);
}

static void test_pyramid_centers_cursor(void) {
    assert(holamap_contains_map_pixel(32, 55));
    assert(holamap_contains_map_pixel(175, 166));
    assert(!holamap_contains_map_pixel(31, 55));
    assert(!holamap_contains_map_pixel(176, 166));
    assert(!holamap_contains_map_pixel(32, 167));
    Holamap hm;
    holamap_init(&hm, 99);
    hm.navigation.scale = 6;
    hm.navigation.x = 0x20;
    hm.navigation.y = 0x70;
    hm.ship_world_x_16_16 = (1024u << 16) | 0x8000u;
    hm.ship_world_y_16_16 = (uint32_t)(uint16_t)-512 << 16 | 0x8000u;
    hm.flight_target_index = 43;
    holamap_center_cursor(&hm);
    assert(hm.navigation.scale == 6);
    assert(hm.navigation.x == 56);
    assert(hm.navigation.y == 64);
    assert(hm.flight_target_index == UINT16_MAX);
    /* A ship outside the map must still produce a restorable view. */
    for (unsigned scale = 0u; scale <= 8u; scale += 8u) {
        hm.navigation.scale = (uint16_t)scale;
        hm.ship_world_x_16_16 = (uint32_t)(uint16_t)12000u << 16;
        hm.ship_world_y_16_16 = (uint32_t)(uint16_t)-12000 << 16;
        holamap_center_cursor(&hm);
        uint16_t x = hm.navigation.x, y = hm.navigation.y;
        assert(x == (uint16_t)(72u - (0x2800u >> scale)));
        assert(y == 56u + (0x2800u >> scale));
        holamap_restore_view(&hm, (uint16_t)scale, x, y, false, 0u, 0u);
        assert(hm.navigation.x == x && hm.navigation.y == y);
    }
}

static void test_authentic_navigation_route_point_resolution(void) {
    Holamap hm;
    CaptiveNavigationPointSets points = {0};
    uint16_t point_index = UINT16_MAX;
    holamap_init(&hm, 1);
    points.set_a[0] = (CaptiveNavigationPoint){-512, -4608};
    points.metadata_a[0].type = 1u;
    holamap_set_navigation_points(&hm, &points);
    hm.navigation.scale = 7;
    hm.navigation.x = 76;
    hm.navigation.y = 92;

    assert(holamap_route_point_under_cursor(&hm, &point_index));
    assert(point_index == 1);
    assert(holamap_set_flight_target(&hm));
    assert(hm.flight_target_index == 1);
}

static void test_navigation_route_point_uses_cappo_table_index(void) {
    Holamap hm;
    CaptiveNavigationPointSets points = {0};
    uint16_t point_index = UINT16_MAX;
    holamap_init(&hm, 1);
    points.set_b[0] = (CaptiveNavigationPoint){-512, -4608};
    points.metadata_b[0].type = 1u;
    holamap_set_navigation_points(&hm, &points);
    hm.navigation.scale = 7;
    hm.navigation.x = 76;
    hm.navigation.y = 92;

    assert(holamap_route_point_under_cursor(&hm, &point_index));
    assert(point_index == 51);
}

static void test_route_requires_exact_original_cursor_match(void) {
    Holamap hm;
    CaptiveNavigationPointSets points = {0};
    uint16_t point_index = UINT16_MAX;
    holamap_init(&hm, 1);
    points.set_a[0] = (CaptiveNavigationPoint){-512, -4608};
    holamap_set_navigation_points(&hm, &points);
    hm.navigation.scale = 7;
    hm.navigation.x = 80;
    hm.navigation.y = 92;

    assert(!holamap_route_point_under_cursor(&hm, &point_index));
    assert(!holamap_set_flight_target(&hm));
    assert(hm.flight_target_index == UINT16_MAX);
}

static void test_route_quantization_and_reserved_index(void) {
    Holamap hm;
    CaptiveNavigationPointSets points = {0};
    uint16_t index = UINT16_MAX;
    holamap_init(&hm, 1);
    points.set_a[0] = (CaptiveNavigationPoint){-512, -4608};
    points.metadata_a[0] = (CaptiveNavigationPointMetadata){.marker_x = 7, .marker_y = 7, .type = 1};
    hm.navigation.scale = 0;
    hm.navigation.x = 596;
    hm.navigation.y = 4684;
    holamap_set_navigation_points(&hm, &points);
    /* Several cursor positions resolve to the same CAPPO world cell. */
    assert(holamap_route_point_under_cursor(&hm, &index) && index == 1);
    assert(holamap_landing_target_under_cursor(&hm, &index) && index == 1);
    points.reserved = points.set_a[0];
    points.reserved_valid = true;
    holamap_set_navigation_points(&hm, &points);
    holamap_set_discovery_mask(&hm, 0x401u);
    index = UINT16_MAX;
    assert(holamap_route_point_under_cursor(&hm, &index) && index == 0u);
    assert(!holamap_landing_target_under_cursor(&hm, &index));
    assert(index == 0u);
    assert(holamap_set_flight_target(&hm) && hm.flight_target_index == 0u);
    hm.navigation.x = 72u;
    hm.navigation.y = 56u;
    assert(holamap_focus_landing_route(&hm, 0u));
    assert(holamap_route_point_under_cursor(&hm, &index) && index == 0u);
}

static void test_landing_gate_uses_cappo_ddef_projection(void) {
    Holamap hm;
    CaptiveNavigationPointSets points = {0};
    holamap_init(&hm, 1);
    points.set_a[0] = (CaptiveNavigationPoint){-512, -4608};
    points.metadata_a[0] = (CaptiveNavigationPointMetadata){
        .marker_x = 10, .marker_y = 4, .type = 1,
    };
    holamap_set_navigation_points(&hm, &points);
    hm.navigation.scale = 0;
    hm.navigation.x = 596;
    hm.navigation.y = 4684;

    assert(holamap_landing_point_under_cursor(&hm, 1));
    uint16_t resolved = UINT16_MAX;
    assert(holamap_landing_target_under_cursor(&hm, &resolved) && resolved == 1);
    hm.navigation.x = 592;
    assert(holamap_landing_point_under_cursor(&hm, 1));
    hm.navigation.x = 600;
    assert(!holamap_landing_point_under_cursor(&hm, 1));
    hm.navigation.x = 596;
    points.set_a[1] = points.set_a[0];
    points.metadata_a[1] = points.metadata_a[0];
    holamap_set_navigation_points(&hm, &points);
    assert(!holamap_landing_point_under_cursor(&hm, 2));
    points.metadata_a[0].type = 0;
    holamap_set_navigation_points(&hm, &points);
    assert(!holamap_landing_point_under_cursor(&hm, 1));
    assert(!holamap_landing_target_under_cursor(&hm, &resolved));
    assert(resolved == 1); /* Failed lookups leave the output unchanged. */
}

static void test_landing_target_resolves_set_b_and_duplicate_precedence(void) {
    Holamap hm;
    CaptiveNavigationPointSets points = {0};
    holamap_init(&hm, 1);
    points.set_b[0] = (CaptiveNavigationPoint){-512, -4608};
    points.metadata_b[0] = (CaptiveNavigationPointMetadata){
        .marker_x = 15, .marker_y = 15, .type = 2, .flags = 2,
    };
    holamap_set_navigation_points(&hm, &points);
    hm.navigation.scale = 0;
    hm.navigation.x = 580;
    hm.navigation.y = 4660;
    uint16_t resolved = UINT16_MAX;
    assert(!holamap_landing_target_under_cursor(&hm, &resolved));
    holamap_set_discovery_mask(&hm, 3u);
    assert(!holamap_focus_discovery(&hm, 3u));
    hm.navigation.x = 72;
    hm.navigation.y = 56;
    assert(holamap_focus_discovery(&hm, 2u));
    assert(holamap_landing_target_under_cursor(&hm, &resolved) && resolved == 51);
    /* A prior zoom can leave the pan offsets on a different four-pixel
     * lattice. Focusing must preserve it for subsequent keyboard input. */
    hm.navigation.x = 73;
    hm.navigation.y = 57;
    assert(holamap_focus_discovery(&hm, 2u));
    assert((hm.navigation.x & 3u) == 1u && (hm.navigation.y & 3u) == 1u);
    assert(holamap_landing_target_under_cursor(&hm, &resolved) && resolved == 51);
    hm.navigation.scale = 8;
    assert(holamap_focus_discovery(&hm, 2u) && hm.navigation.scale == 8);
    hm.navigation.scale = 0;
    hm.navigation.x = 580;
    hm.navigation.y = 4660;
    assert(holamap_landing_target_under_cursor(&hm, &resolved) && resolved == 51);
    assert(holamap_landing_point_under_cursor(&hm, 51));
    CaptiveNavigationSurfaceSelection selection;
    CaptiveNavigationGmHandoff handoff;
    assert(holamap_landing_handoff_under_cursor(&hm, &resolved, &selection, &handoff));
    assert(resolved == 51 && selection.action == 2);
    assert(handoff.ax == 12 && handoff.bx == 200 && handoff.cx == 6 && handoff.dx == 1);
    points.set_a[4] = points.set_b[0];
    holamap_set_navigation_points(&hm, &points);
    assert(!holamap_landing_target_under_cursor(&hm, &resolved));
    assert(!holamap_landing_handoff_under_cursor(&hm, &resolved, &selection, &handoff));
    points.metadata_a[4] = points.metadata_b[0];
    holamap_set_navigation_points(&hm, &points);
    assert(holamap_landing_target_under_cursor(&hm, &resolved) && resolved == 5);
    assert(!holamap_landing_point_under_cursor(&hm, 51));
}

static void test_focus_selected_landing_route(void) {
    Holamap hm;
    CaptiveNavigationPointSets points = {0};
    holamap_init(&hm, 1);
    points.set_b[0] = (CaptiveNavigationPoint){-512, -4608};
    points.metadata_b[0] = (CaptiveNavigationPointMetadata){
        .marker_x = 15, .marker_y = 15, .type = 2
    };
    holamap_set_navigation_points(&hm, &points);
    CaptiveDosNavigationState before = hm.navigation;
    assert(!holamap_focus_landing_route(&hm, 51));
    assert(hm.navigation.scale == before.scale && hm.navigation.x == before.x &&
           hm.navigation.y == before.y);
    holamap_set_discovery_mask(&hm, 3u);
    hm.flight_target_index = 51;
    assert(holamap_focus_landing_route(&hm, 51));
    assert(hm.navigation.scale == 0 && hm.flight_target_index == 51);
    assert(holamap_landing_point_under_cursor(&hm, 51));
    points.set_a[0] = points.set_b[0];
    points.metadata_a[0] = points.metadata_b[0];
    holamap_set_navigation_points(&hm, &points);
    before = hm.navigation;
    assert(!holamap_focus_landing_route(&hm, 51));
    assert(hm.navigation.scale == before.scale && hm.navigation.x == before.x &&
           hm.navigation.y == before.y);
    assert(!holamap_focus_landing_route(&hm, 0));
    assert(!holamap_focus_landing_route(&hm, 151));
}

static void test_pick_visible_landing_route(void) {
    Holamap hm;
    CaptiveNavigationPointSets points = {0};
    holamap_init(&hm, 1);
    points.set_b[0] = (CaptiveNavigationPoint){-512, -4608};
    points.metadata_b[0] = (CaptiveNavigationPointMetadata){
        .marker_x = 15, .marker_y = 15, .type = 2
    };
    holamap_set_navigation_points(&hm, &points);
    hm.navigation.scale = 0;
    hm.navigation.x = 580;
    hm.navigation.y = 4660;
    uint16_t index = UINT16_MAX;
    assert(!holamap_pick_landing_route(&hm, 100, 107, &index));
    holamap_set_discovery_mask(&hm, 3u);
    assert(holamap_pick_landing_route(&hm, 100, 107, &index) && index == 51u);
    assert(holamap_pick_landing_route(&hm, 104, 107, &index) && index == 51u);
    assert(!holamap_pick_landing_route(&hm, 106, 107, &index));
    assert(!holamap_pick_landing_route(&hm, 31, 107, &index));
    assert(hm.navigation.x == 580 && hm.navigation.y == 4660);
    assert(holamap_focus_landing_route(&hm, index));
    assert(holamap_landing_point_under_cursor(&hm, index));
    points = (CaptiveNavigationPointSets){0};
    points.reserved = (CaptiveNavigationPoint){-512, -4608};
    points.reserved_valid = true;
    holamap_set_navigation_points(&hm, &points);
    holamap_set_discovery_mask(&hm, 0x7ffu);
    hm.navigation.scale = 0;
    hm.navigation.x = 580;
    hm.navigation.y = 4660;
    assert(holamap_pick_landing_route(&hm, 100, 107, &index) && index == 0u);
    uint32_t discovered[320 * 200] = {0}, hidden[320 * 200] = {0};
    holamap_render(&hm, discovered, 320, 200);
    holamap_set_discovery_mask(&hm, 1u);
    assert(!holamap_pick_landing_route(&hm, 100, 107, &index));
    holamap_render(&hm, hidden, 320, 200);
    assert(memcmp(discovered, hidden, sizeof(hidden)) != 0);
}

static void test_focus_landing_at_pan_lattice_boundary(void) {
    Holamap hm;
    CaptiveNavigationPointSets points = {0};
    holamap_init(&hm, 1);
    hm.navigation.scale = 0u;
    points.set_a[0] = (CaptiveNavigationPoint){-4960, -4960};
    points.metadata_a[0] = (CaptiveNavigationPointMetadata){
        .marker_x = 6, .marker_y = 6, .type = 1
    };
    holamap_set_navigation_points(&hm, &points);
    Holamap manual = hm;
    /* The valid landing residuals lie between the current pan lattice
     * positions. Focusing must still reach a position accepted by CAPPO. */
    assert(holamap_focus_landing_route(&hm, 1u));
    assert(holamap_landing_point_under_cursor(&hm, 1u));
    /* The focused position must also be reachable with ordinary clicks. */
    for (unsigned i = 0u; i < 1024u; ++i) {
        int dx = (int16_t)(hm.navigation.x - manual.navigation.x);
        int dy = (int16_t)(hm.navigation.y - manual.navigation.y);
        if (!dx && !dy) break;
        if (dx > 20) dx = 20;
        if (dx < -20) dx = -20;
        if (dy > 20) dy = 20;
        if (dy < -20) dy = -20;
        assert(holamap_center_map_pixel(&manual, 104 - dx, 111 - dy));
    }
    assert(manual.navigation.x == hm.navigation.x && manual.navigation.y == hm.navigation.y);
    assert(holamap_landing_point_under_cursor(&manual, 1u));
}

static void test_reserved_focus_preserves_pan_lattice(void) {
    Holamap hm;
    CaptiveNavigationPointSets points = {0};
    holamap_init(&hm, 1u);
    hm.navigation.scale = 0u;
    hm.navigation.x = 73u;
    hm.navigation.y = 58u;
    points.reserved = (CaptiveNavigationPoint){-512, -4608};
    points.reserved_valid = true;
    holamap_set_navigation_points(&hm, &points);
    uint16_t old_x = hm.navigation.x, old_y = hm.navigation.y;
    assert(!holamap_focus_landing_route(&hm, 0u));
    assert(hm.navigation.x == old_x && hm.navigation.y == old_y);
    holamap_set_discovery_mask(&hm, 0x401u);
    assert(holamap_focus_landing_route(&hm, 0u));
    assert((hm.navigation.x & 3u) == 1u && (hm.navigation.y & 3u) == 2u);
    uint16_t index = UINT16_MAX;
    assert(holamap_route_point_under_cursor(&hm, &index) && index == 0u);
    holamap_set_discovery_mask(&hm, 1u);
    assert(!holamap_route_point_under_cursor(&hm, &index));
    assert(!holamap_set_flight_target(&hm) && hm.flight_target_index == UINT16_MAX);
    holamap_set_discovery_mask(&hm, 0x401u);
    holamap_apply_navigation_action(&hm, CAPTIVE_NAV_ACTION_RIGHT);
    holamap_apply_navigation_action(&hm, CAPTIVE_NAV_ACTION_LEFT);
    assert(holamap_route_point_under_cursor(&hm, &index) && index == 0u);
    points.reserved.x = INT16_MIN;
    holamap_set_navigation_points(&hm, &points);
    uint16_t x = hm.navigation.x, y = hm.navigation.y;
    assert(!holamap_focus_landing_route(&hm, 0u));
    assert(hm.navigation.x == x && hm.navigation.y == y);
}

static void test_discovery_mask_invalidates_target(void) {
    Holamap hm;
    CaptiveNavigationPointSets points = {0};
    holamap_init(&hm, 1u);
    points.metadata_a[0].type = 1u;
    points.metadata_b[0].type = 2u;
    points.reserved_valid = true;
    holamap_set_navigation_points(&hm, &points);
    holamap_set_discovery_mask(&hm, 0x403u);
    assert(!holamap_route_discovered(NULL, 1u));
    assert(holamap_route_discovered(&hm, 0u));
    assert(holamap_route_discovered(&hm, 1u));
    assert(holamap_route_discovered(&hm, 51u));
    assert(!holamap_route_discovered(&hm, 2u));
    assert(!holamap_route_discovered(&hm, 151u));
    hm.flight_target_index = 1u;
    holamap_set_discovery_mask(&hm, 1u);
    assert(!holamap_route_discovered(&hm, 0u));
    assert(!holamap_route_discovered(&hm, 51u));
    assert(hm.flight_target_index == 1u);
    holamap_set_discovery_mask(&hm, 2u);
    assert(hm.flight_target_index == UINT16_MAX);
    hm.flight_target_index = 51u;
    holamap_set_discovery_mask(&hm, 3u);
    assert(hm.flight_target_index == 51u);
    hm.flight_target_index = 0u;
    holamap_set_discovery_mask(&hm, 0x403u);
    assert(hm.flight_target_index == 0u);
    holamap_set_discovery_mask(&hm, 3u);
    assert(hm.flight_target_index == UINT16_MAX);
    hm.flight_target_index = 0u;
    hm.navigation_points.reserved_valid = false;
    holamap_set_discovery_mask(&hm, 0x7ffu);
    assert(hm.flight_target_index == UINT16_MAX);
    hm.flight_target_index = 151u;
    holamap_set_discovery_mask(&hm, 0x7ffu);
    assert(hm.flight_target_index == UINT16_MAX);
}

static void test_browse_discovered_routes(void) {
    Holamap hm;
    CaptiveNavigationPointSets points = {0};
    holamap_init(&hm, 1u);
    points.set_a[0] = (CaptiveNavigationPoint){-512, -4608};
    points.metadata_a[0] = (CaptiveNavigationPointMetadata){
        .marker_x = 15, .marker_y = 15, .type = 1};
    points.set_b[0] = (CaptiveNavigationPoint){-1024, -4608};
    points.metadata_b[0] = (CaptiveNavigationPointMetadata){
        .marker_x = 15, .marker_y = 15, .type = 2};
    holamap_set_navigation_points(&hm, &points);
    holamap_set_discovery_mask(&hm, 3u);
    hm.flight_target_index = 1u;
    assert(holamap_focus_landing_route(&hm, 1u) && hm.flight_target_index == 1u);
    assert(!holamap_focus_landing_route(&hm, 150u) && hm.flight_target_index == 1u);
    assert(holamap_focus_landing_route(&hm, 51u) && hm.flight_target_index == UINT16_MAX);
    holamap_zoom_out(&hm);
    assert(holamap_prepare_landing_view(&hm, 1u));
    assert(hm.navigation.scale == 0u && hm.flight_target_index == 1u);
    uint16_t resolved;
    assert(holamap_route_point_under_cursor(&hm, &resolved) && resolved == 1u);
    Holamap unchanged = hm;
    assert(!holamap_prepare_landing_view(&hm, 150u));
    assert(hm.navigation.x == unchanged.navigation.x &&
           hm.navigation.y == unchanged.navigation.y &&
           hm.flight_target_index == unchanged.flight_target_index);
    uint16_t index = 0u;
    assert(holamap_focus_next_route(&hm, 0u, false, &index) && index == 1u);
    assert(holamap_landing_point_under_cursor(&hm, index));
    assert(holamap_focus_next_route(&hm, index, false, &index) && index == 51u);
    assert(holamap_landing_point_under_cursor(&hm, index));
    assert(holamap_focus_next_route(&hm, index, false, &index) && index == 1u);
    assert(holamap_focus_next_route(&hm, index, true, &index) && index == 51u);
    points.reserved = (CaptiveNavigationPoint){-2048, 1024};
    points.reserved_valid = true;
    holamap_set_navigation_points(&hm, &points);
    holamap_set_discovery_mask(&hm, 0x403u);
    assert(holamap_prepare_landing_view(&hm, 0u) && hm.flight_target_index == 0u);
    assert(holamap_focus_next_route(&hm, 1u, true, &index) && index == 0u);
    assert(holamap_route_point_under_cursor(&hm, &index) && index == 0u);
    assert(holamap_focus_next_route(&hm, 0u, false, &index) && index == 1u);
    assert(holamap_focus_next_route(&hm, 51u, false, &index) && index == 0u);
    holamap_set_discovery_mask(&hm, 1u);
    assert(holamap_focus_next_route(&hm, 1u, false, &index) && index == 1u);
    holamap_set_discovery_mask(&hm, 0u);
    CaptiveDosNavigationState before = hm.navigation;
    assert(!holamap_focus_next_route(&hm, 1u, false, &index));
    assert(hm.navigation.x == before.x && hm.navigation.y == before.y &&
           hm.navigation.scale == before.scale);
    assert(!holamap_focus_next_route(&hm, 151u, false, &index));
}

static void test_landing_label_uses_discovery_and_point_index(void) {
    Holamap hm;
    CaptiveNavigationPointSets points = {0};
    CaptiveCappoNavigationLabels labels = {0};
    holamap_init(&hm, 1);
    labels.valid = true;
    for (size_t row = 0; row < 4; ++row)
        for (size_t i = 0; i < 16; ++i)
            labels.tables.syllables[row][2 * i] = (uint8_t)('A' + row);
    points.set_b[0] = (CaptiveNavigationPoint){-512, -4608};
    points.metadata_b[0] = (CaptiveNavigationPointMetadata){
        .marker_x = 15, .marker_y = 15, .type = 2
    };
    holamap_set_navigation_points(&hm, &points);
    holamap_set_navigation_labels(&hm, &labels);
    holamap_restore_view(&hm, 0, 580, 4660, false, 0, 0);
    char name[16];
    uint8_t level = 99;
    bool has_level = false;
    assert(!holamap_landing_label(&hm, name, &level, &has_level));
    holamap_set_discovery_mask(&hm, 3u);
    assert(holamap_landing_label(&hm, name, &level, &has_level));
    assert(strcmp(name, "ABCD") == 0 && level == 1 && has_level);
    HolamapTargetLabel target;
    assert(holamap_target_label(&hm, &target));
    assert(target.kind == HOLAMAP_TARGET_MOON && !strcmp(target.name, "ABCD") &&
           target.level == 1 && target.has_level);
    hm.flight_target_index = UINT16_MAX;
    assert(holamap_landing_label(&hm, name, &level, &has_level));
    assert(strcmp(name, "ABCD") == 0 && level == 1 && has_level);
    points.metadata_b[0].flags = 2;
    holamap_set_navigation_points(&hm, &points);
    assert(holamap_landing_label(&hm, name, &level, &has_level) && !has_level);
    points.set_a[0] = points.set_b[0];
    points.metadata_a[0] = points.metadata_b[0];
    holamap_set_navigation_points(&hm, &points);
    assert(holamap_target_label(&hm, &target) && target.kind == HOLAMAP_TARGET_PLANET);
    points.reserved = points.set_a[0];
    points.reserved_valid = true;
    holamap_set_navigation_points(&hm, &points);
    assert(!holamap_target_label(&hm, &target));
    holamap_set_discovery_mask(&hm, 1u << 10);
    assert(holamap_target_label(&hm, &target) && target.kind == HOLAMAP_TARGET_STATION &&
           !target.has_level);
}

static void test_probe_focus_follows_zoom_until_manual_pan(void) {
    Holamap hm;
    CaptiveNavigationPointSets points = {0};
    points.set_b[0] = (CaptiveNavigationPoint){-512, -4608};
    points.metadata_b[0] = (CaptiveNavigationPointMetadata){
        .marker_x = 15, .marker_y = 15, .type = 2,
    };
    holamap_init(&hm, 1);
    holamap_set_navigation_points(&hm, &points);
    holamap_set_discovery_mask(&hm, 3u);
    assert(holamap_focus_discovery(&hm, 2u));
    for (unsigned i = 0; i < 8u; ++i) holamap_zoom_in(&hm);
    uint16_t resolved = 0;
    assert(hm.focused_discovery == 2u);
    assert(holamap_landing_target_under_cursor(&hm, &resolved) && resolved == 51u);
    holamap_apply_navigation_action(&hm, CAPTIVE_NAV_ACTION_LEFT);
    assert(hm.focused_discovery == 0u);
    uint16_t x = hm.navigation.x;
    holamap_zoom_out(&hm);
    assert(hm.focused_discovery == 0u);
    assert(hm.navigation.x != x);
    assert(holamap_focus_discovery(&hm, 2u));
    holamap_center_cursor(&hm);
    assert(hm.focused_discovery == 0u);
    assert(holamap_focus_discovery(&hm, 2u));
    holamap_set_discovery_mask(&hm, 1u);
    assert(hm.focused_discovery == 0u);
    holamap_zoom_in(&hm);
    assert(hm.focused_discovery == 0u);
    holamap_set_discovery_mask(&hm, 3u);
    assert(hm.focused_discovery == 0u);
}

static void test_discovery_focus_stays_inside_map(void) {
    Holamap hm, restored;
    CaptiveNavigationPointSets points = {0};
    points.set_a[0] = (CaptiveNavigationPoint){-10240, -10240};
    points.metadata_a[0] = (CaptiveNavigationPointMetadata){
        .marker_x = 13, .marker_y = 13, .type = 2,
    };
    holamap_init(&hm, 1u);
    holamap_set_navigation_points(&hm, &points);
    holamap_set_discovery_mask(&hm, 3u);
    hm.navigation.scale = 1u;
    hm.navigation.x = 73u;
    hm.navigation.y = 57u;
    assert(holamap_focus_discovery(&hm, 2u));
    assert(hm.navigation.x <= 72u + 5120u && hm.navigation.y <= 56u + 5120u);
    restored = hm;
    holamap_restore_view(&restored, hm.navigation.scale, hm.navigation.x,
                         hm.navigation.y, false, 0u, 0u);
    assert(restored.navigation.x == hm.navigation.x &&
           restored.navigation.y == hm.navigation.y);
    holamap_zoom_in(&hm);
    assert(hm.focused_discovery == 2u);
}

static void test_reserved_discovery_focus_follows_zoom(void) {
    Holamap hm;
    CaptiveNavigationPointSets points = {0};
    points.reserved = (CaptiveNavigationPoint){-512, -4608};
    points.reserved_valid = true;
    holamap_init(&hm, 1u);
    holamap_set_navigation_points(&hm, &points);
    holamap_set_discovery_mask(&hm, 0x03ffu);
    assert(!holamap_focus_discovery(&hm, 11u));
    holamap_set_discovery_mask(&hm, 0x07ffu);
    assert(holamap_focus_discovery(&hm, 11u));
    uint16_t browsed = UINT16_MAX;
    assert(holamap_focus_next_route(&hm, 1u, true, &browsed) && browsed == 0u);
    assert(hm.focused_discovery == 11u);
    for (unsigned i = 0u; i < 8u; ++i) holamap_zoom_in(&hm);
    uint16_t resolved = UINT16_MAX;
    assert(hm.focused_discovery == 11u);
    assert(holamap_route_point_under_cursor(&hm, &resolved) && resolved == 0u);
    assert(holamap_set_flight_target(&hm) && hm.flight_target_index == 0u);
    assert(holamap_focus_discovery(&hm, 11u));
    holamap_zoom_out(&hm);
    assert(hm.focused_discovery == 11u);
    holamap_apply_navigation_action(&hm, CAPTIVE_NAV_ACTION_LEFT);
    assert(hm.focused_discovery == 0u);
    points.reserved_valid = false;
    holamap_set_navigation_points(&hm, &points);
    assert(!holamap_focus_discovery(&hm, 11u));
}

static void test_probe_focus_prefers_selectable_point(void) {
    Holamap hm;
    CaptiveNavigationPointSets points = {0};
    holamap_init(&hm, 1);
    points.set_a[0] = (CaptiveNavigationPoint){-512, -4608};
    points.set_a[1] = points.set_a[0];
    points.set_a[2] = (CaptiveNavigationPoint){-1024, -4608};
    points.metadata_a[0] = (CaptiveNavigationPointMetadata){
        .marker_x = 10, .marker_y = 4, .type = 1,
    };
    points.metadata_a[1] = points.metadata_a[0];
    points.metadata_a[1].type = 2;
    points.metadata_a[2] = points.metadata_a[1];
    holamap_set_navigation_points(&hm, &points);
    holamap_set_discovery_mask(&hm, 3u);
    hm.navigation.scale = 0;
    assert(holamap_focus_discovery(&hm, 2u));
    uint16_t resolved = 0u;
    assert(holamap_landing_target_under_cursor(&hm, &resolved) && resolved == 3u);
}

static void test_probe_focus_rejects_occluded_marker_at_maximum_zoom(void) {
    Holamap hm;
    CaptiveNavigationPointSets points = {0};
    holamap_init(&hm, 1u);
    points.set_a[0] = (CaptiveNavigationPoint){-512, -4608};
    points.set_a[1] = points.set_a[0];
    points.metadata_a[0] = (CaptiveNavigationPointMetadata){
        .marker_x = 10, .marker_y = 4, .type = 1,
    };
    points.metadata_a[1] = points.metadata_a[0];
    points.metadata_a[1].type = 2;
    holamap_set_navigation_points(&hm, &points);
    holamap_set_discovery_mask(&hm, 3u);
    hm.navigation.scale = 0u;
    uint16_t x = hm.navigation.x, y = hm.navigation.y;
    assert(!holamap_focus_discovery(&hm, 2u));
    assert(hm.navigation.x == x && hm.navigation.y == y && !hm.focused_discovery);
    assert(holamap_focus_discovery(&hm, 1u));
    uint16_t resolved = 0u;
    assert(holamap_landing_target_under_cursor(&hm, &resolved) && resolved == 1u);
}

static void test_pan_and_restore_clear_stale_target(void) {
    Holamap hm;
    holamap_init(&hm, 1u);
    const CaptiveNavigationAction pans[] = {
        CAPTIVE_NAV_ACTION_LEFT, CAPTIVE_NAV_ACTION_RIGHT,
        CAPTIVE_NAV_ACTION_UP, CAPTIVE_NAV_ACTION_DOWN
    };
    for (size_t i = 0; i < sizeof(pans) / sizeof(pans[0]); ++i) {
        hm.focused_discovery = 2u;
        hm.flight_target_index = 51u;
        holamap_apply_navigation_action(&hm, pans[i]);
        assert(hm.focused_discovery == 0u && hm.flight_target_index == UINT16_MAX);
    }
    hm.focused_discovery = 2u;
    hm.flight_target_index = 51u;
    holamap_restore_view(&hm, 3u, 90u, 60u, false, 0u, 0u);
    assert(hm.focused_discovery == 0u && hm.flight_target_index == UINT16_MAX);
    assert(hm.navigation.scale == 3u && hm.navigation.x == 90u && hm.navigation.y == 60u);
}

static void test_rejected_route_clears_previous_target(void) {
    Holamap hm;
    CaptiveNavigationPointSets points = {0};
    holamap_init(&hm, 1);
    points.set_a[0] = (CaptiveNavigationPoint){-512, -4608};
    points.metadata_a[0].type = 1u;
    holamap_set_navigation_points(&hm, &points);
    hm.navigation.scale = 7;
    hm.navigation.x = 76;
    hm.navigation.y = 92;

    assert(holamap_set_flight_target(&hm));
    assert(hm.flight_target_index == 1);
    holamap_apply_navigation_action(&hm, CAPTIVE_NAV_ACTION_LEFT);
    assert(!holamap_set_flight_target(&hm));
    assert(hm.flight_target_index == UINT16_MAX);
}

static void test_render(void) {
    Holamap hm;
    holamap_init(&hm, 55);
    holamap_reveal_base(&hm, 0);
    uint32_t fb[320 * 200];
    memset(fb, 0, sizeof(fb));
    holamap_render(&hm, fb, 320, 200);
    int nonzero = 0;
    for (int i = 0; i < 320 * 200; i++)
        if (fb[i] != 0) nonzero++;
    assert(nonzero == 0);
}

static void test_reference_frame(void) {
    Holamap hm = {0};
    uint8_t rgba[8] = { 0x12, 0x34, 0x56, 0xFF,
                        0xA0, 0xB0, 0xC0, 0xFF };
    uint32_t fb[2] = {0, 0};
    holamap_set_reference_frame(&hm, rgba, 2, 1);
    holamap_render(&hm, fb, 2, 1);
    assert(fb[0] == 0xFF123456U);
    assert(fb[1] == 0xFFA0B0C0U);
}

static void test_authentic_scale8_points_follow_pan(void) {
    Holamap hm;
    CaptiveNavigationPointSets points = {0};
    uint8_t *rgba = malloc(DOS_VGA_FRAME_SIZE * 4U);
    uint32_t *framebuffer = malloc(DOS_VGA_FRAME_SIZE * sizeof(*framebuffer));
    assert(rgba && framebuffer);
    for (size_t i = 0; i < DOS_VGA_FRAME_SIZE; ++i) {
        rgba[i * 4U + 0U] = 0;
        rgba[i * 4U + 1U] = 0;
        rgba[i * 4U + 2U] = 0;
        rgba[i * 4U + 3U] = 0xFF;
    }
    /* At CAPPO's opening transform, a point at world (0,0) is plotted at
     * work coordinate (72,56), VGA frame coordinate (75,91). */
    size_t opening_pixel = (111U * DOS_VGA_FRAME_WIDTH + 104U) * 4U;
    rgba[opening_pixel + 0U] = 0x44;
    rgba[opening_pixel + 1U] = 0x88;
    rgba[opening_pixel + 2U] = 0xCC;
    points.set_a[0] = (CaptiveNavigationPoint){0, 0};

    holamap_init(&hm, 1);
    holamap_set_reference_frame(&hm, rgba, DOS_VGA_FRAME_WIDTH,
                                DOS_VGA_FRAME_HEIGHT);
    holamap_set_navigation_points(&hm, &points);
    holamap_render(&hm, framebuffer, DOS_VGA_FRAME_WIDTH,
                   DOS_VGA_FRAME_HEIGHT);
    assert(framebuffer[111U * DOS_VGA_FRAME_WIDTH + 104U] == 0xFF4488CCU);

    holamap_apply_navigation_action(&hm, CAPTIVE_NAV_ACTION_LEFT);
    holamap_render(&hm, framebuffer, DOS_VGA_FRAME_WIDTH,
                   DOS_VGA_FRAME_HEIGHT);
    assert(framebuffer[111U * DOS_VGA_FRAME_WIDTH + 104U] == pl5_default_palette[20]);
    assert(framebuffer[111U * DOS_VGA_FRAME_WIDTH + 108U] == 0xFF4488CCU);

    free(framebuffer);
    free(rgba);
}

static void test_navigation_icons(void) {
    static uint32_t icons[320 * 200], frame[320 * 200];
    for (unsigned i = 0; i < 320u * 200u; ++i) icons[i] = 0xff000000u | i;
    for (unsigned i = 0; i < 320u * 200u; ++i) frame[i] = 0xffabcdefu;
    assert(!holamap_draw_navigation_icons(frame, 320, 200, NULL));
    assert(!holamap_draw_navigation_icons(frame, 319, 200, icons));
    assert(frame[65 * 320 + 193] == 0xffabcdefu);
    assert(holamap_draw_navigation_icons(frame, 320, 200, icons));
    static const int rects[][4] = {
        {193,65,161,19}, {218,65,90,0}, {242,65,154,102},
        {193,85,185,0}, {242,85,234,0},
        {193,105,137,0}, {218,105,210,0}, {242,105,258,0},
    };
    for (size_t i = 0; i < sizeof(rects) / sizeof(rects[0]); ++i)
        for (int y = 0; y < 18; ++y)
            for (int x = 0; x < 18; ++x)
                assert(frame[(rects[i][1] + y) * 320 + rects[i][0] + x] ==
                       icons[(rects[i][3] + y) * 320 + rects[i][2] + x]);
    assert(frame[85 * 320 + 218] == 0xffabcdefu);
    assert(frame[0] == 0xffabcdefu);
    for (unsigned i = 0; i < 320u * 200u; ++i) frame[i] = 0xffabcdefu;
    assert(!holamap_draw_dungeon_control_icons(frame, 320, 199, icons));
    assert(!holamap_draw_dungeon_control_icons(frame, 320, 200, NULL));
    assert(holamap_draw_dungeon_control_icons(frame, 320, 200, icons));
    static const int dungeon[][4] = {
        {193,65,65,0}, {218,65,90,0}, {242,65,114,0},
        {193,85,185,0}, {242,85,234,0}, {218,105,210,0},
        {218,85,170,156}, {265,105,161,0},
        {289,125,281,0}, {289,145,281,19}
    };
    for (size_t i = 0; i < sizeof(dungeon) / sizeof(dungeon[0]); ++i)
        for (int y = 0; y < 18; ++y)
            for (int x = 0; x < 18; ++x)
                assert(frame[(dungeon[i][1] + y) * 320 + dungeon[i][0] + x] ==
                       icons[(dungeon[i][3] + y) * 320 + dungeon[i][2] + x]);
    assert(frame[85 * 320 + 217] == 0xffabcdefu);
    assert(frame[105 * 320 + 193] == 0xffabcdefu);
    const uint8_t health[4] = {16, 8, 0, 3}, energy[4] = {4, 16, 0, 9};
    assert(!holamap_draw_dungeon_party_controls(frame, 320, 199, icons, health, energy, 0));
    assert(!holamap_draw_dungeon_party_controls(frame, 320, 200, NULL, health, energy, 0));
    assert(holamap_draw_dungeon_party_controls(frame, 320, 200, icons, health, energy, 1));
    assert(frame[65 * 320 + 289] == icons[62 * 320 + 257]);
    assert(frame[65 * 320 + 265] == icons[19 * 320 + 65]);
    assert(frame[74 * 320 + 266] == 0xffffffffu);
    assert(frame[79 * 320 + 269] == 0xffffffffu);
    assert(frame[79 * 320 + 270] == 0xff000000u);
    assert(frame[74 * 320 + 290] == 0xffffffffu);
    assert(frame[74 * 320 + 298] == 0xff000000u);
    assert(frame[94 * 320 + 266] == 0xff000000u);
}

static void test_navigation_shell(void) {
    static uint32_t shell[DOS_VGA_FRAME_SIZE], frame[DOS_VGA_FRAME_SIZE];
    for (size_t i = 0; i < DOS_VGA_FRAME_SIZE; ++i) shell[i] = 0xff123456u;
    Holamap hm;
    CaptiveNavigationPointSets points = {0};
    for (size_t i = 0; i < CAPTIVE_NAVIGATION_POINT_A_COUNT; ++i)
        points.set_a[i] = (CaptiveNavigationPoint){30000, 30000};
    for (size_t i = 0; i < CAPTIVE_NAVIGATION_POINT_B_COUNT; ++i)
        points.set_b[i] = (CaptiveNavigationPoint){30000, 30000};
    points.set_a[0] = (CaptiveNavigationPoint){0, 0};
    holamap_init(&hm, 0u);
    holamap_set_navigation_points(&hm, &points);
    holamap_set_shell(&hm, shell);
    holamap_render(&hm, frame, 320, 200);
    assert(frame[0] == shell[0]);
    assert(frame[190 * 320 + 300] == shell[190 * 320 + 300]);
    assert(frame[30 * 320 + 40] == shell[30 * 320 + 40]);
    assert(frame[54 * 320 + 120] == shell[54 * 320 + 120]);
    assert(frame[55 * 320 + 40] == 0xff000000u);
    assert(frame[111 * 320 + 104] == 0xffaaaaaau);
    for (int y = 0; y < 200; ++y)
        for (int x = 0; x < 320; ++x)
            if (x < 32 || x >= 176 || y < 55 || y >= 167)
                assert(frame[y * 320 + x] == shell[y * 320 + x]);
    assert(shell[30 * 320 + 40] == 0xff123456u);
    holamap_set_shell(&hm, NULL);
    holamap_render(&hm, frame, 320, 200);
    assert(frame[0] == 0xff000000u);
}

static void test_navigation_without_reference_frame(void) {
    Holamap hm;
    CaptiveNavigationPointSets points = {0};
    uint32_t *framebuffer = malloc(DOS_VGA_FRAME_SIZE * sizeof(*framebuffer));
    assert(framebuffer);
    for (size_t i = 0; i < CAPTIVE_NAVIGATION_POINT_A_COUNT; ++i)
        points.set_a[i] = (CaptiveNavigationPoint){30000, 30000};
    for (size_t i = 0; i < CAPTIVE_NAVIGATION_POINT_B_COUNT; ++i)
        points.set_b[i] = (CaptiveNavigationPoint){30000, 30000};
    points.set_a[0] = (CaptiveNavigationPoint){0, 0};
    holamap_init(&hm, 1u);
    holamap_set_navigation_points(&hm, &points);
    holamap_render(&hm, framebuffer, DOS_VGA_FRAME_WIDTH, DOS_VGA_FRAME_HEIGHT);
    assert(framebuffer[111u * DOS_VGA_FRAME_WIDTH + 104u] == 0xffaaaaaau);
    assert(framebuffer[111u * DOS_VGA_FRAME_WIDTH + 102u] == pl5_default_palette[14]);
    assert(framebuffer[109u * DOS_VGA_FRAME_WIDTH + 104u] == pl5_default_palette[14]);
    assert(framebuffer[54u * DOS_VGA_FRAME_WIDTH + 31u] == 0xff405060u);
    holamap_apply_navigation_action(&hm, CAPTIVE_NAV_ACTION_LEFT);
    holamap_render(&hm, framebuffer, DOS_VGA_FRAME_WIDTH, DOS_VGA_FRAME_HEIGHT);
    assert(framebuffer[111u * DOS_VGA_FRAME_WIDTH + 108u] == 0xffaaaaaau);
    assert(framebuffer[111u * DOS_VGA_FRAME_WIDTH + 102u] == pl5_default_palette[14]);
    assert(framebuffer[111u * DOS_VGA_FRAME_WIDTH + 104u] == pl5_default_palette[20]);
    /* A missing zoom symbol pattern still leaves the projected points usable. */
    hm.navigation.scale = 0u;
    hm.navigation.x = 72u;
    hm.navigation.y = 56u;
    points.metadata_a[0].type = 1u;
    holamap_set_navigation_points(&hm, &points);
    holamap_render(&hm, framebuffer, DOS_VGA_FRAME_WIDTH, DOS_VGA_FRAME_HEIGHT);
    assert(framebuffer[111u * DOS_VGA_FRAME_WIDTH + 104u] == pl5_default_palette[31]);
    assert(framebuffer[111u * DOS_VGA_FRAME_WIDTH + 102u] == pl5_default_palette[14]);
    /* CAPPO gates marker overlays independently from discovery. */
    hm.reference_width = 320;
    hm.reference_height = 200;
    hm.navigation.scale = 7u;
    hm.navigation.marker_enabled = true;
    assert(holamap_render_navigation_points(&hm, framebuffer, 320, 200));
    assert(framebuffer[111U * DOS_VGA_FRAME_WIDTH + 104u] == pl5_default_palette[31]);
    hm.navigation.marker_enabled = false;
    assert(holamap_render_navigation_points(&hm, framebuffer, 320, 200));
    assert(framebuffer[111U * DOS_VGA_FRAME_WIDTH + 104u] != pl5_default_palette[31]);
    hm.navigation.marker_enabled = true;
    holamap_set_discovery_mask(&hm, 0u);
    assert(holamap_render_navigation_points(&hm, framebuffer, 320, 200));
    assert(framebuffer[111U * DOS_VGA_FRAME_WIDTH + 104u] != pl5_default_palette[31]);
    points.set_a[0] = (CaptiveNavigationPoint){30000, 30000};
    points.set_b[0] = (CaptiveNavigationPoint){0, 0};
    points.metadata_b[0].type = 1u;
    holamap_set_navigation_points(&hm, &points);
    holamap_set_discovery_mask(&hm, 1u);
    hm.navigation.scale = 6u;
    assert(holamap_render_navigation_points(&hm, framebuffer, 320, 200));
    assert(framebuffer[111U * DOS_VGA_FRAME_WIDTH + 104u] == pl5_default_palette[31]);
    hm.navigation.marker_enabled = false;
    assert(holamap_render_navigation_points(&hm, framebuffer, 320, 200));
    assert(framebuffer[111U * DOS_VGA_FRAME_WIDTH + 104u] != pl5_default_palette[31]);
    free(framebuffer);
}

static void test_black_opening_points_do_not_disable_pan(void) {
    Holamap hm;
    CaptiveNavigationPointSets points = {0};
    uint8_t *rgba = calloc(DOS_VGA_FRAME_SIZE, 4U);
    uint32_t *framebuffer = malloc(DOS_VGA_FRAME_SIZE * sizeof(*framebuffer));
    assert(rgba && framebuffer);
    for (size_t i = 0; i < DOS_VGA_FRAME_SIZE; ++i) rgba[i * 4U + 3U] = 0xFF;
    for (size_t i = 0; i < CAPTIVE_NAVIGATION_POINT_A_COUNT; ++i)
        points.set_a[i] = (CaptiveNavigationPoint){30000, 30000};
    points.set_a[0] = (CaptiveNavigationPoint){0, 0};
    points.metadata_a[0].type = 2;
    holamap_init(&hm, 1);
    holamap_set_reference_frame(&hm, rgba, DOS_VGA_FRAME_WIDTH, DOS_VGA_FRAME_HEIGHT);
    holamap_set_navigation_points(&hm, &points);
    holamap_set_discovery_mask(&hm, 3u);
    holamap_apply_navigation_action(&hm, CAPTIVE_NAV_ACTION_LEFT);
    holamap_render(&hm, framebuffer, DOS_VGA_FRAME_WIDTH, DOS_VGA_FRAME_HEIGHT);
    assert(framebuffer[111U * DOS_VGA_FRAME_WIDTH + 108U] == pl5_default_palette[31]);
    /* A black reference pixel must not supply the color of a moved point. */
    static CaptiveCappoNavigationLabels labels;
    memset(&labels, 0, sizeof(labels));
    labels.valid = true;
    labels.point_palette[0] = 17;
    labels.point_palette[1] = 20;
    holamap_set_navigation_labels(&hm, &labels);
    holamap_set_discovery_mask(&hm, 1u);
    holamap_render(&hm, framebuffer, DOS_VGA_FRAME_WIDTH, DOS_VGA_FRAME_HEIGHT);
    assert(framebuffer[111U * DOS_VGA_FRAME_WIDTH + 108U] == pl5_default_palette[17]);
    free(framebuffer);
    free(rgba);
}

static void test_discovered_markers_follow_simple_point_callbacks(void) {
    Holamap hm;
    CaptiveNavigationPointSets points = {0};
    uint8_t *rgba = calloc(DOS_VGA_FRAME_SIZE, 4U);
    uint32_t *framebuffer = malloc(DOS_VGA_FRAME_SIZE * sizeof(*framebuffer));
    assert(rgba && framebuffer);
    for (size_t i = 0; i < CAPTIVE_NAVIGATION_POINT_A_COUNT; ++i)
        points.set_a[i] = (CaptiveNavigationPoint){30000, 30000};
    for (size_t i = 0; i < CAPTIVE_NAVIGATION_POINT_B_COUNT; ++i)
        points.set_b[i] = (CaptiveNavigationPoint){30000, 30000};
    points.set_a[0] = (CaptiveNavigationPoint){0, 0};
    points.metadata_a[0].type = 2;
    points.set_b[0] = (CaptiveNavigationPoint){512, 0};
    points.metadata_b[0].type = 3;
    size_t pixel = (111U * DOS_VGA_FRAME_WIDTH + 104U) * 4U;
    rgba[pixel] = 0x44; rgba[pixel + 1U] = 0x88;
    rgba[pixel + 2U] = 0xCC; rgba[pixel + 3U] = 0xFF;
    holamap_init(&hm, 1);
    holamap_set_reference_frame(&hm, rgba, DOS_VGA_FRAME_WIDTH, DOS_VGA_FRAME_HEIGHT);
    holamap_set_navigation_points(&hm, &points);
    holamap_set_discovery_mask(&hm, 3u);
    holamap_render(&hm, framebuffer, DOS_VGA_FRAME_WIDTH, DOS_VGA_FRAME_HEIGHT);
    assert(framebuffer[111U * DOS_VGA_FRAME_WIDTH + 104U] == pl5_default_palette[31]);
    holamap_set_discovery_mask(&hm, 1u);
    holamap_apply_navigation_action(&hm, CAPTIVE_NAV_ACTION_LEFT);
    holamap_render(&hm, framebuffer, DOS_VGA_FRAME_WIDTH, DOS_VGA_FRAME_HEIGHT);
    assert(framebuffer[111U * DOS_VGA_FRAME_WIDTH + 108U] == 0xFF4488CCu);
    hm.navigation.scale = 6;
    hm.navigation.x = 0x48;
    holamap_set_discovery_mask(&hm, 6u);
    holamap_render(&hm, framebuffer, DOS_VGA_FRAME_WIDTH, DOS_VGA_FRAME_HEIGHT);
    assert(framebuffer[111U * DOS_VGA_FRAME_WIDTH + 104U] == pl5_default_palette[31]);
    assert(framebuffer[111U * DOS_VGA_FRAME_WIDTH + 112U] == pl5_default_palette[31]);
    free(framebuffer);
    free(rgba);
}

static void test_coordinate_label_follows_pan_and_seed(void) {
    static uint8_t reference[DOS_VGA_FRAME_SIZE * 4U];
    static uint32_t framebuffer[DOS_VGA_FRAME_SIZE];
    static CaptiveCappoNavigationLabels labels;
    CaptiveNavigationPointSets points = {0};
    Holamap hm;
    memset(reference, 0, sizeof(reference));
    memset(&labels, 0, sizeof(labels));
    for (size_t i = 0; i < DOS_VGA_FRAME_SIZE; ++i) reference[4u * i + 3u] = 255u;
    for (size_t i = 0; i < CAPTIVE_NAVIGATION_POINT_A_COUNT; ++i)
        points.set_a[i] = (CaptiveNavigationPoint){32767, 32767};
    for (size_t i = 0; i < CAPTIVE_NAVIGATION_POINT_B_COUNT; ++i)
        points.set_b[i] = (CaptiveNavigationPoint){32767, 32767};
    labels.valid = labels.coordinate_valid = true;
    strcpy(labels.mission_title, "00000000000000000000");
    labels.point_palette[0] = 17u;
    labels.coordinate_advance[2] = 2u << 16u;
    labels.glyphs[26].glyph = '0';
    labels.glyphs[26].valid = true;
    labels.glyphs[26].point_count = 1u;
    labels.glyphs[28].glyph = '2';
    labels.glyphs[28].valid = true;
    labels.glyphs[28].point_count = 1u;
    holamap_init(&hm, 1u);
    holamap_set_reference_frame(&hm, reference, DOS_VGA_FRAME_WIDTH, DOS_VGA_FRAME_HEIGHT);
    holamap_set_navigation_points(&hm, &points);
    holamap_set_navigation_labels(&hm, &labels);
    hm.navigation.x = 76u;
    holamap_render(&hm, framebuffer, DOS_VGA_FRAME_WIDTH, DOS_VGA_FRAME_HEIGHT);
    for (unsigned x = 62u; x <= 68u; x += 2u)
        assert(framebuffer[65u * DOS_VGA_FRAME_WIDTH + x] == pl5_default_palette[17]);
    hm.navigation.x = 80u;
    holamap_render(&hm, framebuffer, DOS_VGA_FRAME_WIDTH, DOS_VGA_FRAME_HEIGHT);
    assert(framebuffer[65u * DOS_VGA_FRAME_WIDTH + 72u] == pl5_default_palette[17]);
}

static void test_opening_coordinate_label_is_removed_on_zoom(void) {
    static uint8_t reference[DOS_VGA_FRAME_SIZE * 4U];
    static uint32_t framebuffer[DOS_VGA_FRAME_SIZE];
    Holamap hm;
    CaptiveNavigationPointSets points = {0};
    for (size_t i = 0; i < CAPTIVE_NAVIGATION_POINT_A_COUNT; ++i)
        points.set_a[i] = (CaptiveNavigationPoint){32767, 32767};
    for (size_t i = 0; i < CAPTIVE_NAVIGATION_POINT_B_COUNT; ++i)
        points.set_b[i] = (CaptiveNavigationPoint){32767, 32767};
    memset(reference, 0, sizeof(reference));
    for (size_t i = 0; i < DOS_VGA_FRAME_SIZE; ++i) reference[4u * i + 3u] = 255u;
    size_t label = 64u * DOS_VGA_FRAME_WIDTH + 80u;
    size_t outside = 61u * DOS_VGA_FRAME_WIDTH + 80u;
    for (unsigned c = 0; c < 3u; ++c) {
        reference[4u * label + c] = 255u;
        reference[4u * outside + c] = 255u;
    }
    holamap_init(&hm, 1u);
    holamap_set_reference_frame(&hm, reference, DOS_VGA_FRAME_WIDTH, DOS_VGA_FRAME_HEIGHT);
    holamap_set_navigation_points(&hm, &points);
    hm.navigation.scale = 5u;
    holamap_render(&hm, framebuffer, DOS_VGA_FRAME_WIDTH, DOS_VGA_FRAME_HEIGHT);
    assert(framebuffer[label] == 0xff000000u);
    /* At scale 5 the map window is replaced, even without symbol tables. */
    assert(framebuffer[outside] == pl5_default_palette[16]);
    hm.navigation.scale = 6u;
    holamap_render(&hm, framebuffer, DOS_VGA_FRAME_WIDTH, DOS_VGA_FRAME_HEIGHT);
    assert(framebuffer[label] == 0xff000000u);
    assert(framebuffer[outside] == 0xffffffffu);
}

static void test_map_clears_old_pixels_on_pan(void) {
    Holamap hm;
    CaptiveNavigationPointSets points = {0};
    uint8_t *rgba = calloc(DOS_VGA_FRAME_SIZE, 4U);
    uint32_t *framebuffer = malloc(DOS_VGA_FRAME_SIZE * sizeof(*framebuffer));
    assert(rgba && framebuffer);
    for (size_t i = 0; i < CAPTIVE_NAVIGATION_POINT_A_COUNT; ++i)
        points.set_a[i] = (CaptiveNavigationPoint){30000, 30000};
    points.set_a[0] = (CaptiveNavigationPoint){0, 0};
    points.set_a[1] = (CaptiveNavigationPoint){256, 0};
    for (int x = 104; x <= 105; ++x) {
        size_t at = (111U * DOS_VGA_FRAME_WIDTH + (unsigned)x) * 4U;
        rgba[at] = 0x44; rgba[at + 1U] = 0x88;
        rgba[at + 2U] = 0xCC; rgba[at + 3U] = 0xFF;
    }
    size_t stale = (120U * DOS_VGA_FRAME_WIDTH + 129U) * 4U;
    size_t ui = (20U * DOS_VGA_FRAME_WIDTH + 100U) * 4U;
    rgba[stale] = 0x99; rgba[stale + 3U] = 0xFF;
    rgba[ui] = 0x77; rgba[ui + 3U] = 0xFF;
    holamap_init(&hm, 1);
    holamap_set_reference_frame(&hm, rgba, DOS_VGA_FRAME_WIDTH, DOS_VGA_FRAME_HEIGHT);
    holamap_set_navigation_points(&hm, &points);
    holamap_apply_navigation_action(&hm, CAPTIVE_NAV_ACTION_LEFT);
    holamap_render(&hm, framebuffer, DOS_VGA_FRAME_WIDTH, DOS_VGA_FRAME_HEIGHT);
    assert(framebuffer[111U * DOS_VGA_FRAME_WIDTH + 104U] == pl5_default_palette[20]);
    assert(framebuffer[111U * DOS_VGA_FRAME_WIDTH + 105U] == pl5_default_palette[14]);
    assert(framebuffer[111U * DOS_VGA_FRAME_WIDTH + 108U] == 0xFF4488CCU);
    assert(framebuffer[111U * DOS_VGA_FRAME_WIDTH + 109U] == 0xFF4488CCU);
    /* The work window is cleared on redraw, including old colored pixels. */
    assert(framebuffer[120U * DOS_VGA_FRAME_WIDTH + 129U] == pl5_default_palette[16]);
    assert(framebuffer[20U * DOS_VGA_FRAME_WIDTH + 100U] == 0xFF770000U);
    free(framebuffer);
    free(rgba);
}

static void test_reference_points_are_independent_of_current_seed(void) {
    Holamap hm;
    CaptiveNavigationPointSets reference = {0}, current = {0};
    uint8_t *rgba = calloc(DOS_VGA_FRAME_SIZE, 4U);
    uint32_t *framebuffer = malloc(DOS_VGA_FRAME_SIZE * sizeof(*framebuffer));
    assert(rgba && framebuffer);
    for (size_t i = 0; i < CAPTIVE_NAVIGATION_POINT_A_COUNT; ++i) {
        reference.set_a[i] = (CaptiveNavigationPoint){30000, 30000};
        current.set_a[i] = reference.set_a[i];
    }
    reference.set_a[0] = (CaptiveNavigationPoint){0, 0};
    current.set_a[0] = (CaptiveNavigationPoint){256, 0};
    size_t pixel = (111U * DOS_VGA_FRAME_WIDTH + 104U) * 4U;
    rgba[pixel] = 0x44;
    rgba[pixel + 1U] = 0x88;
    rgba[pixel + 2U] = 0xCC;
    rgba[pixel + 3U] = 0xFF;
    holamap_init(&hm, 10);
    holamap_set_reference_frame(&hm, rgba, DOS_VGA_FRAME_WIDTH,
                                DOS_VGA_FRAME_HEIGHT);
    holamap_set_reference_navigation_points(&hm, &reference);
    holamap_set_navigation_points(&hm, &current);
    holamap_render(&hm, framebuffer, DOS_VGA_FRAME_WIDTH, DOS_VGA_FRAME_HEIGHT);
    assert(framebuffer[111U * DOS_VGA_FRAME_WIDTH + 104U] == pl5_default_palette[20]);
    assert(framebuffer[111U * DOS_VGA_FRAME_WIDTH + 105U] == pl5_default_palette[14]);
    free(framebuffer);
    free(rgba);
}

static void test_authentic_scale7_points_follow_zoom(void) {
    Holamap hm;
    CaptiveNavigationPointSets points = {0};
    uint8_t *rgba = malloc(DOS_VGA_FRAME_SIZE * 4U);
    uint32_t *framebuffer = malloc(DOS_VGA_FRAME_SIZE * sizeof(*framebuffer));
    assert(rgba && framebuffer);
    for (size_t i = 0; i < DOS_VGA_FRAME_SIZE; ++i) {
        rgba[i * 4U + 0U] = 0;
        rgba[i * 4U + 1U] = 0;
        rgba[i * 4U + 2U] = 0;
        rgba[i * 4U + 3U] = 0xFF;
    }
    /* At scale 8, world x=512 is two work pixels from the fixed cursor. The
     * authentic scale-7 callback keeps a single pixel and doubles that
     * displacement, while the reference frame supplies the source color. */
    size_t source_pixel = (111U * DOS_VGA_FRAME_WIDTH + 106U) * 4U;
    rgba[source_pixel + 0U] = 0x44;
    rgba[source_pixel + 1U] = 0x88;
    rgba[source_pixel + 2U] = 0xCC;
    points.set_a[0] = (CaptiveNavigationPoint){512, 0};

    holamap_init(&hm, 1);
    holamap_set_reference_frame(&hm, rgba, DOS_VGA_FRAME_WIDTH,
                                DOS_VGA_FRAME_HEIGHT);
    holamap_set_navigation_points(&hm, &points);
    holamap_zoom_in(&hm);
    assert(hm.navigation.scale == 7);
    holamap_render(&hm, framebuffer, DOS_VGA_FRAME_WIDTH,
                   DOS_VGA_FRAME_HEIGHT);
    assert(framebuffer[111U * DOS_VGA_FRAME_WIDTH + 106U] != 0xFF4488CCU);
    assert(framebuffer[111U * DOS_VGA_FRAME_WIDTH + 108U] == 0xFF4488CCU);

    free(framebuffer);
    free(rgba);
}

static void test_authentic_scale6_point_callbacks(void) {
    Holamap hm;
    CaptiveNavigationPointSets points = {0};
    uint8_t *rgba = malloc(DOS_VGA_FRAME_SIZE * 4U);
    uint32_t *framebuffer = malloc(DOS_VGA_FRAME_SIZE * sizeof(*framebuffer));
    assert(rgba && framebuffer);
    for (size_t i = 0; i < DOS_VGA_FRAME_SIZE; ++i) {
        rgba[i * 4U + 0U] = 0;
        rgba[i * 4U + 1U] = 0;
        rgba[i * 4U + 2U] = 0;
        rgba[i * 4U + 3U] = 0xFF;
    }
    size_t source_pixel = (111U * DOS_VGA_FRAME_WIDTH + 105U) * 4U;
    rgba[source_pixel + 0U] = 0x44;
    rgba[source_pixel + 1U] = 0x88;
    rgba[source_pixel + 2U] = 0xCC;
    size_t edge_source = (111U * DOS_VGA_FRAME_WIDTH + 122U) * 4U;
    rgba[edge_source] = 0x44;
    rgba[edge_source + 1U] = 0x88;
    rgba[edge_source + 2U] = 0xCC;
    points.set_a[0] = (CaptiveNavigationPoint){256, 0};
    points.set_a[1] = (CaptiveNavigationPoint){4608, 0};
    points.set_b[0] = (CaptiveNavigationPoint){512, 0};

    holamap_init(&hm, 1);
    holamap_set_reference_frame(&hm, rgba, DOS_VGA_FRAME_WIDTH,
                                DOS_VGA_FRAME_HEIGHT);
    holamap_set_navigation_points(&hm, &points);
    holamap_zoom_in(&hm);
    holamap_zoom_in(&hm);
    assert(hm.navigation.scale == 6);
    holamap_render(&hm, framebuffer, DOS_VGA_FRAME_WIDTH,
                   DOS_VGA_FRAME_HEIGHT);
    assert(framebuffer[111U * DOS_VGA_FRAME_WIDTH + 105U] != 0xFF4488CCU);
    /* D338 draws all four pixels, including the final fall-through. */
    assert(framebuffer[111U * DOS_VGA_FRAME_WIDTH + 108U] == 0xFF4488CCU);
    assert(framebuffer[111U * DOS_VGA_FRAME_WIDTH + 107U] == 0xFF4488CCU);
    assert(framebuffer[110U * DOS_VGA_FRAME_WIDTH + 107U] == 0xFF4488CCU);
    assert(framebuffer[110U * DOS_VGA_FRAME_WIDTH + 108U] == 0xFF4488CCU);
    /* An origin just outside the right edge still contributes its left column. */
    assert(framebuffer[111U * DOS_VGA_FRAME_WIDTH + 175U] == 0xFF4488CCU);
    assert(framebuffer[110U * DOS_VGA_FRAME_WIDTH + 175U] == 0xFF4488CCU);
    /* Set B uses the one-pixel D34C callback at the same scale. */
    assert(framebuffer[111U * DOS_VGA_FRAME_WIDTH + 112U] == 0xFF4488CCU);

    free(framebuffer);
    free(rgba);
}

static void test_scale5_callback_gate(void) {
    Holamap hm;
    CaptiveNavigationPointSets points = {0};
    CaptiveDosNavigationRelativePoint pattern[8] = {{0}};
    uint8_t *rgba = malloc(DOS_VGA_FRAME_SIZE * 4U);
    uint32_t *framebuffer = malloc(DOS_VGA_FRAME_SIZE * sizeof(*framebuffer));
    assert(rgba && framebuffer);
    for (size_t i = 0; i < DOS_VGA_FRAME_SIZE; ++i) {
        rgba[i * 4U + 0U] = 0;
        rgba[i * 4U + 1U] = 0;
        rgba[i * 4U + 2U] = 0;
        rgba[i * 4U + 3U] = 0xFF;
    }
    size_t source_pixel = (111U * DOS_VGA_FRAME_WIDTH + 105U) * 4U;
    rgba[source_pixel + 0U] = 0x44;
    rgba[source_pixel + 1U] = 0x88;
    rgba[source_pixel + 2U] = 0xCC;
    points.set_a[0] = (CaptiveNavigationPoint){256, 0};
    points.set_b[0] = (CaptiveNavigationPoint){512, 0};
    pattern[0] = (CaptiveDosNavigationRelativePoint){2, 1};

    holamap_init(&hm, 1);
    holamap_set_reference_frame(&hm, rgba, DOS_VGA_FRAME_WIDTH,
                                DOS_VGA_FRAME_HEIGHT);
    holamap_set_navigation_points(&hm, &points);
    holamap_set_eight_point_pattern(&hm, pattern);
    for (int i = 0; i < 3; ++i) holamap_zoom_in(&hm);
    assert(hm.navigation.scale == 5);
    assert(hm.navigation_symbol_mode == 0xFF);
    assert(hm.navigation_symbol_limit == 0x96);
    holamap_render(&hm, framebuffer, DOS_VGA_FRAME_WIDTH,
                   DOS_VGA_FRAME_HEIGHT);
    /* The A pass uses C442=0 and BX=10, so D710 skips label drawing. */
    assert(framebuffer[111U * DOS_VGA_FRAME_WIDTH + 105U] != 0xFF4488CCU);
    assert(framebuffer[112U * DOS_VGA_FRAME_WIDTH + 114U] == 0xFF4488CCU);
    assert(framebuffer[113U * DOS_VGA_FRAME_WIDTH + 109U] != pl5_default_palette[8]);
    /* Set B uses D34C's single-pixel callback. The nonzero offset in
     * the set-A pattern must not be applied to the set-B point. */
    assert(framebuffer[111U * DOS_VGA_FRAME_WIDTH + 120U] == 0xFF4488CCU);
    assert(framebuffer[112U * DOS_VGA_FRAME_WIDTH + 122U] != 0xFF4488CCU);

    hm.navigation_symbol_mode = 1u;
    holamap_render(&hm, framebuffer, DOS_VGA_FRAME_WIDTH,
                   DOS_VGA_FRAME_HEIGHT);
    assert(framebuffer[112U * DOS_VGA_FRAME_WIDTH + 114U] != 0xFF4488CCU);
    free(framebuffer);
    free(rgba);
}

static void test_authentic_scale3_symbol_and_eight_point_callbacks(void) {
    Holamap hm;
    CaptiveNavigationPointSets points = {0};
    CaptiveDosNavigationRelativePoint eight_pattern[8] = {{0}};
    uint16_t six_pattern[CAPTIVE_DOS_NAV_SIX_POINT_PATTERN_COUNT] = {0};
    uint8_t *rgba = malloc(DOS_VGA_FRAME_SIZE * 4U);
    uint32_t *framebuffer = malloc(DOS_VGA_FRAME_SIZE * sizeof(*framebuffer));
    assert(rgba && framebuffer);
    for (size_t i = 0; i < DOS_VGA_FRAME_SIZE; ++i) {
        rgba[i * 4U + 0U] = 0;
        rgba[i * 4U + 1U] = 0;
        rgba[i * 4U + 2U] = 0;
        rgba[i * 4U + 3U] = 0xFF;
    }
    /* A[0] is centered in the opening view. Its captured color seeds both
     * original scale-3 callback layers. */
    size_t source_pixel = (111U * DOS_VGA_FRAME_WIDTH + 104U) * 4U;
    rgba[source_pixel + 0U] = 0x44;
    rgba[source_pixel + 1U] = 0x88;
    rgba[source_pixel + 2U] = 0xCC;
    points.set_a[0] = (CaptiveNavigationPoint){48, 0};
    points.set_b[0] = (CaptiveNavigationPoint){48, 0};
    eight_pattern[0] = (CaptiveDosNavigationRelativePoint){1, 2};
    six_pattern[0] = 2;

    holamap_init(&hm, 1);
    holamap_set_reference_frame(&hm, rgba, DOS_VGA_FRAME_WIDTH,
                                DOS_VGA_FRAME_HEIGHT);
    holamap_set_navigation_points(&hm, &points);
    holamap_set_eight_point_pattern(&hm, eight_pattern);
    holamap_set_six_point_pattern(&hm, six_pattern);
    for (int i = 0; i < 5; ++i) holamap_zoom_in(&hm);
    assert(hm.navigation.scale == 3);
    assert(hm.navigation_symbol_mode == 0xFF);
    assert(hm.navigation_symbol_limit == 0x97);
    holamap_render(&hm, framebuffer, DOS_VGA_FRAME_WIDTH,
                   DOS_VGA_FRAME_HEIGHT);
    /* D46E's first C5C6 value=2 plots symmetric A points; D3C7's first
     * C556 vector=(1,2) plots the corresponding B point. */
    assert(framebuffer[113U * DOS_VGA_FRAME_WIDTH + 110U] == 0xFF4488CCU);
    assert(framebuffer[111U * DOS_VGA_FRAME_WIDTH + 111U] == 0xFF4488CCU);
    assert(framebuffer[113U * DOS_VGA_FRAME_WIDTH + 111U] == 0xFF4488CCU);

    /* Each set retains its decoded callback when the other table is absent. */
    hm.eight_point_pattern_valid = false;
    holamap_render(&hm, framebuffer, DOS_VGA_FRAME_WIDTH, DOS_VGA_FRAME_HEIGHT);
    assert(framebuffer[113U * DOS_VGA_FRAME_WIDTH + 110U] == 0xFF4488CCU);
    assert(framebuffer[113U * DOS_VGA_FRAME_WIDTH + 111U] != 0xFF4488CCU);
    hm.eight_point_pattern_valid = true;
    hm.six_point_pattern_valid = false;
    holamap_render(&hm, framebuffer, DOS_VGA_FRAME_WIDTH, DOS_VGA_FRAME_HEIGHT);
    assert(framebuffer[113U * DOS_VGA_FRAME_WIDTH + 110U] != 0xFF4488CCU);
    assert(framebuffer[113U * DOS_VGA_FRAME_WIDTH + 111U] == 0xFF4488CCU);

    free(framebuffer);
    free(rgba);
}

static void test_authentic_scale0124_symmetric_callbacks(void) {
    Holamap hm;
    CaptiveNavigationPointSets points = {0};
    CaptiveDosNavigationRelativePoint eight_pattern[8] = {{0}};
    uint16_t six_pattern[CAPTIVE_DOS_NAV_SIX_POINT_PATTERN_COUNT] = {0};
    uint16_t symmetric_patterns[CAPTIVE_DOS_NAV_SYMMETRIC_PATTERN_SET_COUNT]
                               [CAPTIVE_DOS_NAV_SYMMETRIC_PATTERN_MAX_COUNT] = {{0}};
    uint8_t *rgba = malloc(DOS_VGA_FRAME_SIZE * 4U);
    uint32_t *framebuffer = malloc(DOS_VGA_FRAME_SIZE * sizeof(*framebuffer));
    assert(rgba && framebuffer);
    for (size_t i = 0; i < DOS_VGA_FRAME_SIZE; ++i) {
        rgba[i * 4U + 0U] = 0;
        rgba[i * 4U + 1U] = 0;
        rgba[i * 4U + 2U] = 0;
        rgba[i * 4U + 3U] = 0xFF;
    }
    size_t source_pixel = (111U * DOS_VGA_FRAME_WIDTH + 104U) * 4U;
    rgba[source_pixel + 0U] = 0x44;
    rgba[source_pixel + 1U] = 0x88;
    rgba[source_pixel + 2U] = 0xCC;
    points.set_a[0] = (CaptiveNavigationPoint){64, 0};
    points.set_b[0] = (CaptiveNavigationPoint){64, 0};
    symmetric_patterns[0][0] = 2;
    symmetric_patterns[1][0] = 2;
    symmetric_patterns[3][0] = 2;
    symmetric_patterns[3][1] = 3;

    holamap_init(&hm, 1);
    holamap_set_reference_frame(&hm, rgba, DOS_VGA_FRAME_WIDTH,
                                DOS_VGA_FRAME_HEIGHT);
    holamap_set_navigation_points(&hm, &points);
    holamap_set_eight_point_pattern(&hm, eight_pattern);
    holamap_set_six_point_pattern(&hm, six_pattern);
    holamap_set_symmetric_patterns(&hm, symmetric_patterns);
    CaptiveCappoFixedLabel scale4_label = {
        .text = "A", .advance_16_16 = 0x10000u,
        .offset_x = 4, .offset_y = 4, .palette_index = 8, .square = true, .valid = true
    };
    holamap_set_scale4_label(&hm, &scale4_label);
    for (int i = 0; i < 8; ++i) holamap_zoom_in(&hm);
    assert(hm.navigation.scale == 0);
    assert(hm.navigation_symbol_mode == 0xFF &&
           hm.navigation_symbol_limit == 0x97);
    holamap_render(&hm, framebuffer, DOS_VGA_FRAME_WIDTH,
                   DOS_VGA_FRAME_HEIGHT);
    assert(framebuffer[113U * DOS_VGA_FRAME_WIDTH + 168U] == 0xFF4488CCU);

    holamap_zoom_out(&hm);
    assert(hm.navigation.scale == 1);
    assert(hm.navigation_symbol_mode == 0xFF &&
           hm.navigation_symbol_limit == 0x97);
    holamap_render(&hm, framebuffer, DOS_VGA_FRAME_WIDTH,
                   DOS_VGA_FRAME_HEIGHT);
    assert(framebuffer[113U * DOS_VGA_FRAME_WIDTH + 136U] == 0xFF4488CCU);

    holamap_zoom_out(&hm);
    assert(hm.navigation.scale == 2);
    assert(hm.navigation_symbol_limit == 0x1F);
    holamap_render(&hm, framebuffer, DOS_VGA_FRAME_WIDTH,
                   DOS_VGA_FRAME_HEIGHT);
    /* The symbol remains available without the optional label table. */
    assert(framebuffer[113U * DOS_VGA_FRAME_WIDTH + 120U] == 0xFF4488CCU);
    assert(framebuffer[111U * DOS_VGA_FRAME_WIDTH + 120U] == 0xFF4488CCU);

    holamap_zoom_out(&hm);
    holamap_zoom_out(&hm);
    assert(hm.navigation.scale == 4);
    assert(hm.navigation_symbol_mode == 0xFF &&
           hm.navigation_symbol_limit == 0x96);
    holamap_render(&hm, framebuffer, DOS_VGA_FRAME_WIDTH,
                   DOS_VGA_FRAME_HEIGHT);
    /* Scale 4 uses (dx,dy) pairs, and set B remains a three-pixel callback. */
    assert(framebuffer[114U * DOS_VGA_FRAME_WIDTH + 110U] == 0xFF4488CCU);
    assert(framebuffer[113U * DOS_VGA_FRAME_WIDTH + 108U] != 0xFF4488CCU);
    assert(framebuffer[111U * DOS_VGA_FRAME_WIDTH + 108U] == 0xFF4488CCU);
    assert(framebuffer[115U * DOS_VGA_FRAME_WIDTH + 112U] == pl5_default_palette[8]);
    assert(framebuffer[115U * DOS_VGA_FRAME_WIDTH + 111U] == pl5_default_palette[8]);
    assert(framebuffer[114U * DOS_VGA_FRAME_WIDTH + 112U] == pl5_default_palette[8]);
    assert(framebuffer[114U * DOS_VGA_FRAME_WIDTH + 111U] == pl5_default_palette[8]);

    free(framebuffer);
    free(rgba);
}

static void test_zoom_does_not_substitute_sparse_reference_frames(void) {
    Holamap hm;
    uint8_t normal[4] = {0x10, 0x20, 0x30, 0xFF};
    uint32_t pixel = 0;
    holamap_init(&hm, 1);
    holamap_set_reference_frame(&hm, normal, 1, 1);
    holamap_render(&hm, &pixel, 1, 1);
    assert(pixel == 0xFF102030U);
    holamap_zoom_in(&hm);
    holamap_render(&hm, &pixel, 1, 1);
    assert(pixel == 0xFF102030U);
    holamap_zoom_out(&hm);
    assert(hm.navigation.scale == 8);
    holamap_render(&hm, &pixel, 1, 1);
    assert(pixel == 0xFF102030U);
}

static void test_reference_fallback_tracks_navigation(void) {
    static uint8_t reference[320 * 200 * 4];
    static uint32_t frame[320 * 200];
    for (size_t i = 0; i < sizeof(reference); i += 4u) {
        reference[i] = 0x10; reference[i + 1u] = 0x20;
        reference[i + 2u] = 0x30; reference[i + 3u] = 0xff;
    }
    Holamap hm;
    CaptiveNavigationPointSets points = {0};
    for (size_t i = 0; i < CAPTIVE_NAVIGATION_POINT_A_COUNT; ++i)
        points.set_a[i] = (CaptiveNavigationPoint){96, 0};
    for (size_t i = 0; i < CAPTIVE_NAVIGATION_POINT_B_COUNT; ++i)
        points.set_b[i] = (CaptiveNavigationPoint){96, 0};
    points.metadata_a[0].type = 1u;
    holamap_init(&hm, 1u);
    holamap_set_navigation_points(&hm, &points);
    holamap_set_reference_frame(&hm, reference, 320, 200);
    hm.navigation.scale = 3u; /* No symbol patterns supplied. */
    holamap_render(&hm, frame, 320, 200);
    assert(frame[111 * 320 + 116] != 0xff000000u);
    /* Unsupported symbol styles still replace the old map window. */
    assert(frame[100 * 320 + 129] == pl5_default_palette[16]);
    assert(frame[50 * 320 + 200] == 0xff102030u);
    hm.navigation.x += 12u;
    holamap_render(&hm, frame, 320, 200);
    assert(frame[111 * 320 + 116] != pl5_default_palette[31]);
    assert(frame[111 * 320 + 128] != 0xff000000u);
    assert(frame[100 * 320 + 129] == pl5_default_palette[16]);
    assert(frame[50 * 320 + 200] == 0xff102030u);

    for (size_t i = 0; i < CAPTIVE_NAVIGATION_POINT_A_COUNT; ++i)
        points.metadata_a[i].type = 1u;
    for (size_t i = 0; i < CAPTIVE_NAVIGATION_POINT_B_COUNT; ++i) {
        points.set_b[i] = (CaptiveNavigationPoint){160, 0};
        points.metadata_b[i].type = 2u;
    }
    points.set_b[0] = points.set_a[0]; /* An undiscovered point overlaps A. */
    CaptiveCappoNavigationLabels labels = {.valid = true, .point_palette = {8u, 9u}};
    holamap_set_navigation_points(&hm, &points);
    holamap_set_navigation_labels(&hm, &labels);
    hm.navigation.x = 72u;
    holamap_render(&hm, frame, 320, 200);
    assert(frame[111 * 320 + 116] == pl5_default_palette[31]);
    assert(frame[111 * 320 + 124] == pl5_default_palette[9]);
}

static void test_cursor_does_not_select_an_unrelated_checkpoint(void) {
    Holamap hm;
    uint8_t opening[4] = {0x10, 0x20, 0x30, 0xFF};
    uint32_t pixel = 0;
    holamap_init(&hm, 1);
    holamap_set_reference_frame(&hm, opening, 1, 1);
    holamap_move_cursor(&hm, -70, 44);
    holamap_render(&hm, &pixel, 1, 1);
    assert(pixel == 0xFF102030U);
}

static void test_standalone_reference_frame(void) {
    uint8_t rgba[4] = { 0x12, 0x34, 0x56, 0xFF };
    uint32_t fb = 0;
    holamap_render_reference_frame(rgba, 1, 1, &fb, 1, 1);
    assert(fb == 0xFF123456U);
}

static void test_surface_variety(void) {
    Holamap hm;
    holamap_init(&hm, 777);
    int nonzero = 0;
    for (int y = 0; y < HOLAMAP_HEIGHT; y++)
        for (int x = 0; x < HOLAMAP_WIDTH; x++)
            nonzero += hm.surface[y][x] != 0;
    assert(nonzero == 0);
}

static void test_base_coordinates_seed_sweep(void) {
    for (uint32_t seed = 0; seed < 512; seed++) {
        Holamap hm;
        holamap_init(&hm, seed);
        assert(hm.num_bases == 0);
    }
}

static void put_word(uint8_t *memory, size_t offset, uint16_t value) {
    memory[offset] = (uint8_t)value;
    memory[offset + 1U] = (uint8_t)(value >> 8);
}

static void test_cappo_point_layer_render(void) {
    const uint16_t ds = 0x1663, cs = 0x0824;
    const size_t ds_base = (size_t)ds * 16U;
    const size_t cs_base = (size_t)cs * 16U;
    uint8_t *memory = calloc(1, DOS_VGA_MEMORY_SIZE);
    uint32_t framebuffer[DOS_VGA_FRAME_SIZE];
    assert(memory);
    for (size_t i = 0; i < DOS_VGA_FRAME_SIZE; ++i)
        framebuffer[i] = 0x12345678U;

    memory[ds_base + CAPTIVE_DOS_NAV_SCALE_OFFSET] = 8;
    memory[ds_base + CAPTIVE_DOS_NAV_X_OFFSET] = 0x48;
    memory[ds_base + CAPTIVE_DOS_NAV_Y_OFFSET] = 0x38;
    memory[ds_base + CAPTIVE_DOS_NAV_POINT_COLOR_OFFSET] = 0x18;
    memory[cs_base + 0x000A] = 0; /* chunky draw mode */
    memory[cs_base + 0x10AD + 0x18] = 0x40; /* VGA index 0x10 */
    for (size_t i = 0; i < CAPTIVE_DOS_NAV_CALLBACK_SCALE_COUNT; ++i) {
        put_word(memory, ds_base + CAPTIVE_DOS_NAV_POINT_SET_A_CALLBACKS_OFFSET +
                 i * 2U, CAPTIVE_DOS_NAV_CHUNKY_POINT_CALLBACK);
        put_word(memory, ds_base + CAPTIVE_DOS_NAV_POINT_SET_B_CALLBACKS_OFFSET +
                 i * 2U, CAPTIVE_DOS_NAV_NOOP_POINT_CALLBACK);
    }

    assert(holamap_render_cappo_points(
        memory, DOS_VGA_MEMORY_SIZE, ds, cs, framebuffer,
        DOS_VGA_FRAME_WIDTH, DOS_VGA_FRAME_HEIGHT));
    assert(framebuffer[0] == pl5_default_palette[0]);
    assert(framebuffer[(35 + 56) * DOS_VGA_FRAME_WIDTH + 3 + 72] ==
           pl5_default_palette[0x10]);

    /* Planar callback mode stores four bitplanes, while the copied VGA frame
     * is indexed. Coverage keeps an explicitly drawn palette zero distinct
     * from an untouched map pixel. */
    memory[cs_base + 0x000AU] = 1U;
    memory[cs_base + 0x10ADU + 0x18U] = 0x20U;
    memory[ds_base + 0x144EU + 7U] = 0x80U;
    size_t point_pixel = (111U * DOS_VGA_FRAME_WIDTH + 104U);
    memory[DOS_VGA_FRAME_OFFSET + point_pixel] = 2U;
    assert(holamap_render_cappo_points(
        memory, DOS_VGA_MEMORY_SIZE, ds, cs, framebuffer,
        DOS_VGA_FRAME_WIDTH, DOS_VGA_FRAME_HEIGHT));
    assert(framebuffer[point_pixel] == pl5_default_palette[2]);
    memory[cs_base + 0x10ADU + 0x18U] = 0U;
    assert(holamap_render_cappo_points(
        memory, DOS_VGA_MEMORY_SIZE, ds, cs, framebuffer,
        DOS_VGA_FRAME_WIDTH, DOS_VGA_FRAME_HEIGHT));
    assert(framebuffer[point_pixel] == pl5_default_palette[0]);
    memory[cs_base + 0x000AU] = 0U;

    /* Scale 3's authentic pair is D46E (six symmetric offsets) plus D3C7
     * (eight relative vectors). D710 returns for the observed 0xFF/0x97
     * continuation state, so the diagnostic frame contains both layers. */
    memory[ds_base + CAPTIVE_DOS_NAV_SCALE_OFFSET] = 3;
    memory[ds_base + CAPTIVE_DOS_NAV_X_OFFSET] = 0x48;
    memory[ds_base + CAPTIVE_DOS_NAV_Y_OFFSET] = 0x38;
    memory[ds_base + 0xC442U] = 0xFF;
    put_word(memory, ds_base + 0xC444U, 0x97);
    put_word(memory, ds_base + CAPTIVE_DOS_NAV_POINT_SET_A_CALLBACKS_OFFSET +
             3U * 2U, CAPTIVE_DOS_NAV_SYMMETRIC_POINT_CALLBACK);
    put_word(memory, ds_base + CAPTIVE_DOS_NAV_POINT_SET_B_CALLBACKS_OFFSET +
             3U * 2U, CAPTIVE_DOS_NAV_EIGHT_POINT_CALLBACK);
    put_word(memory, ds_base + CAPTIVE_DOS_NAV_SIX_POINT_PATTERN_OFFSET, 2);
    put_word(memory, ds_base + CAPTIVE_DOS_NAV_EIGHT_POINT_PATTERN_OFFSET, 1);
    put_word(memory, ds_base + CAPTIVE_DOS_NAV_EIGHT_POINT_PATTERN_OFFSET + 2U,
             2);
    memset(framebuffer, 0, sizeof(framebuffer));
    assert(holamap_render_cappo_points(
        memory, DOS_VGA_MEMORY_SIZE, ds, cs, framebuffer,
        DOS_VGA_FRAME_WIDTH, DOS_VGA_FRAME_HEIGHT));
    assert(framebuffer[(35 + 58) * DOS_VGA_FRAME_WIDTH + 3 + 72] ==
           pl5_default_palette[0x10]);
    assert(framebuffer[(35 + 58) * DOS_VGA_FRAME_WIDTH + 3 + 73] ==
           pl5_default_palette[0x10]);

    /* Scales 0, 1, 2 and 4 compose their exact paired symmetric callbacks
     * when D710 takes its authenticated C444 > 0x95 early return. */
    static const uint16_t scale_a_callbacks[] = {
        CAPTIVE_DOS_NAV_SYMMETRIC_SCALE0_CALLBACK,
        CAPTIVE_DOS_NAV_SYMMETRIC_SCALE1_CALLBACK,
        CAPTIVE_DOS_NAV_SYMMETRIC_SCALE2_CALLBACK,
        0,
        CAPTIVE_DOS_NAV_SYMMETRIC_SCALE4_CALLBACK,
    };
    static const uint16_t scale_b_callbacks[] = {
        CAPTIVE_DOS_NAV_SYMMETRIC_SCALE2_CALLBACK,
        CAPTIVE_DOS_NAV_SYMMETRIC_POINT_CALLBACK,
        CAPTIVE_DOS_NAV_SYMMETRIC_SCALE4_CALLBACK,
        0,
        CAPTIVE_DOS_NAV_THREE_PIXEL_CALLBACK,
    };
    static const uint16_t pattern_offsets[] = {
        CAPTIVE_DOS_NAV_SYMMETRIC_SCALE0_PATTERN_OFFSET,
        CAPTIVE_DOS_NAV_SYMMETRIC_SCALE1_PATTERN_OFFSET,
        CAPTIVE_DOS_NAV_SYMMETRIC_SCALE2_PATTERN_OFFSET,
        0,
        CAPTIVE_DOS_NAV_SYMMETRIC_SCALE4_PATTERN_OFFSET,
    };
    for (uint16_t scale = 0; scale <= 4; ++scale) {
        if (scale == 3) continue;
        memory[ds_base + CAPTIVE_DOS_NAV_SCALE_OFFSET] = (uint8_t)scale;
        put_word(memory, ds_base + CAPTIVE_DOS_NAV_POINT_SET_A_CALLBACKS_OFFSET +
                 scale * 2U, scale_a_callbacks[scale]);
        put_word(memory, ds_base + CAPTIVE_DOS_NAV_POINT_SET_B_CALLBACKS_OFFSET +
                 scale * 2U, scale_b_callbacks[scale]);
        put_word(memory, ds_base + 0xC444U, scale == 2u || scale == 4u ? 0x97 : 0x96);
        if (scale == 2u || scale == 4u) memory[ds_base + 0xC442U] = 0xFF;
        put_word(memory, ds_base + pattern_offsets[scale], 2);
        memset(framebuffer, 0, sizeof(framebuffer));
        assert(holamap_render_cappo_points(
            memory, DOS_VGA_MEMORY_SIZE, ds, cs, framebuffer,
            DOS_VGA_FRAME_WIDTH, DOS_VGA_FRAME_HEIGHT));
        assert(framebuffer[(35 + (scale == 4u ? 56 : 58)) * DOS_VGA_FRAME_WIDTH +
                           3 + (scale == 4u ? 74 : 72)] ==
               pl5_default_palette[0x10]);
    }
    put_word(memory, ds_base + 0xC444U, 0x95);
    memset(framebuffer, 0, sizeof(framebuffer));
    assert(!holamap_render_cappo_points(
        memory, DOS_VGA_MEMORY_SIZE, ds, cs, framebuffer,
        DOS_VGA_FRAME_WIDTH, DOS_VGA_FRAME_HEIGHT));
    assert(!holamap_render_cappo_points(
        memory, DOS_VGA_MEMORY_SIZE - 1U, ds, cs, framebuffer,
        DOS_VGA_FRAME_WIDTH, DOS_VGA_FRAME_HEIGHT));
    free(memory);
}

static void test_scale2_procedural_labels(void) {
    static CaptiveCappoNavigationLabels labels;
    static uint8_t reference[320 * 200 * 4];
    static uint32_t framebuffer[320 * 200];
    CaptiveNavigationPointSets points = {0};
    uint16_t patterns[CAPTIVE_DOS_NAV_SYMMETRIC_PATTERN_SET_COUNT]
                     [CAPTIVE_DOS_NAV_SYMMETRIC_PATTERN_MAX_COUNT] = {{0}};
    memset(&labels, 0, sizeof(labels));
    for (size_t row = 0; row < 4; ++row)
        for (size_t i = 0; i < 16; ++i)
            labels.tables.syllables[row][2 * i] = 'A';
    labels.glyphs[0].glyph = 'A';
    labels.glyphs[0].valid = true;
    labels.glyphs[0].point_count = 1;
    labels.advance[0] = 2u << 16;
    labels.offset_y[0] = 5;
    labels.advance[1] = 4u << 16;
    labels.offset_y[1] = 9;
    labels.palette_index = 2;
    labels.point_palette[0] = 1;
    labels.valid = true;
    memset(reference, 0, sizeof(reference));
    for (size_t i = 0; i < 320 * 200; ++i) reference[i * 4 + 3] = 255;
    for (size_t i = 0; i < CAPTIVE_NAVIGATION_POINT_A_COUNT; ++i)
        points.set_a[i] = (CaptiveNavigationPoint){32767, 32767};
    for (size_t i = 0; i < CAPTIVE_NAVIGATION_POINT_B_COUNT; ++i)
        points.set_b[i] = (CaptiveNavigationPoint){32767, 32767};
    points.set_a[0] = (CaptiveNavigationPoint){0, 0};
    points.set_b[0] = (CaptiveNavigationPoint){0, 0};
    Holamap hm;
    holamap_init(&hm, 0);
    holamap_set_reference_frame(&hm, reference, 320, 200);
    holamap_set_navigation_points(&hm, &points);
    holamap_set_symmetric_patterns(&hm, patterns);
    holamap_set_navigation_labels(&hm, &labels);
    for (int i = 0; i < 6; ++i) holamap_zoom_in(&hm);
    assert(hm.navigation.scale == 2);
    holamap_render(&hm, framebuffer, 320, 200);
    for (int i = 0; i < 4; ++i)
        assert(framebuffer[116 * 320 + 104 + i * 2] == pl5_default_palette[2]);
    /* D338 falls through to D348 and draws a 2-by-2 square. */
    assert(framebuffer[120 * 320 + 104] == pl5_default_palette[2]);
    assert(framebuffer[120 * 320 + 103] == pl5_default_palette[2]);
    assert(framebuffer[119 * 320 + 103] == pl5_default_palette[2]);
    assert(framebuffer[119 * 320 + 104] == pl5_default_palette[2]);
    hm.navigation_symbol_limit = 0x97;
    holamap_render(&hm, framebuffer, 320, 200);
    /* The final frame's C444 is overwritten by later drawing passes.
     * The per-set D710 arguments determine whether these labels appear. */
    assert(framebuffer[116 * 320 + 104] == pl5_default_palette[2]);
}

static void test_invalid_navigation_label_palettes(void) {
    Holamap hm;
    CaptiveCappoNavigationLabels labels = {0};
    holamap_init(&hm, 0);
    labels.valid = true;
    holamap_set_navigation_labels(&hm, &labels);
    assert(hm.navigation_labels == &labels);
    labels.palette_index = PL5_COLORS;
    holamap_set_navigation_labels(&hm, &labels);
    assert(!hm.navigation_labels);
    labels.palette_index = 0;
    for (size_t i = 0; i < 2; ++i) {
        labels.point_palette[i] = PL5_COLORS;
        holamap_set_navigation_labels(&hm, &labels);
        assert(!hm.navigation_labels);
        labels.point_palette[i] = 0;
    }
}

/* Local oracle adapter. Each row describes one occupied CAPPO table index. */
static int lookup_rows(void) {
    unsigned scale, x, y, index;
    int px, py;
    while (scanf("%u %u %u %u %d %d", &scale, &x, &y, &index, &px, &py) == 6) {
        if (scale > 8 || x > 65535 || y > 65535 || index > 150 ||
            px < -32768 || px > 32767 || py < -32768 || py > 32767) return 1;
        CaptiveNavigationPointSets points = {0};
        for (size_t i = 0; i < CAPTIVE_NAVIGATION_POINT_A_COUNT; ++i)
            points.set_a[i] = (CaptiveNavigationPoint){32767, 32767};
        for (size_t i = 0; i < CAPTIVE_NAVIGATION_POINT_B_COUNT; ++i)
            points.set_b[i] = (CaptiveNavigationPoint){32767, 32767};
        points.reserved = (CaptiveNavigationPoint){32767, 32767};
        points.reserved_valid = true;
        CaptiveNavigationPoint point = {(int16_t)px, (int16_t)py};
        if (index == 0) points.reserved = point;
        else if (index <= 50) points.set_a[index - 1] = point;
        else points.set_b[index - 51] = point;
        Holamap hm;
        holamap_init(&hm, 0);
        holamap_set_navigation_points(&hm, &points);
        hm.navigation.scale = (uint16_t)scale;
        hm.navigation.x = (uint16_t)x;
        hm.navigation.y = (uint16_t)y;
        uint16_t resolved = 0;
        printf("%u\n", holamap_route_point_under_cursor(&hm, &resolved) ? resolved : UINT16_MAX);
    }
    return ferror(stdin) ? 1 : 0;
}

int main(int argc, char **argv) {
    test_flight_markers();
    test_landing_outline();
    test_probe_reveal_overlay();
    if (argc == 2 && strcmp(argv[1], "--lookup") == 0) return lookup_rows();
    if (argc != 1) return 2;
    test_navigation_icons();
    test_navigation_shell();
    test_navigation_without_reference_frame();
    test_black_opening_points_do_not_disable_pan();
    test_discovered_markers_follow_simple_point_callbacks();
    test_coordinate_label_follows_pan_and_seed();
    test_opening_coordinate_label_is_removed_on_zoom();
    test_map_clears_old_pixels_on_pan();
    test_center_map_pixel();
    test_drag_pan_lattice();
    test_pan_stops_at_map_boundary();
    test_map_pointer_gestures();
    test_init();
    test_deterministic();
    test_invalid_base_count_does_not_escape_array();
    test_reveal();
    test_cursor_movement_is_clamped();
    test_absolute_frame_cursor_uses_real_map_panel();
    test_pyramid_centers_cursor();
    test_authentic_navigation_route_point_resolution();
    test_navigation_route_point_uses_cappo_table_index();
    test_route_requires_exact_original_cursor_match();
    test_route_quantization_and_reserved_index();
    test_landing_gate_uses_cappo_ddef_projection();
    test_landing_target_resolves_set_b_and_duplicate_precedence();
    test_focus_selected_landing_route();
    test_pick_visible_landing_route();
    test_focus_landing_at_pan_lattice_boundary();
    test_reserved_focus_preserves_pan_lattice();
    test_discovery_mask_invalidates_target();
    test_browse_discovered_routes();
    test_landing_label_uses_discovery_and_point_index();
    test_probe_focus_follows_zoom_until_manual_pan();
    test_discovery_focus_stays_inside_map();
    test_reserved_discovery_focus_follows_zoom();
    test_probe_focus_prefers_selectable_point();
    test_probe_focus_rejects_occluded_marker_at_maximum_zoom();
    test_pan_and_restore_clear_stale_target();
    test_rejected_route_clears_previous_target();
    test_zoom_is_clamped();
    test_restore_view_symbol_gate();
    test_cappo_pan_and_zoom_transform();
    test_render();
    test_reference_frame();
    test_authentic_scale8_points_follow_pan();
    test_reference_points_are_independent_of_current_seed();
    test_authentic_scale7_points_follow_zoom();
    test_authentic_scale6_point_callbacks();
    test_scale5_callback_gate();
    test_authentic_scale3_symbol_and_eight_point_callbacks();
    test_authentic_scale0124_symmetric_callbacks();
    test_scale2_procedural_labels();
    test_invalid_navigation_label_palettes();
    test_zoom_does_not_substitute_sparse_reference_frames();
    test_reference_fallback_tracks_navigation();
    test_cursor_does_not_select_an_unrelated_checkpoint();
    test_standalone_reference_frame();
    test_surface_variety();
    test_base_coordinates_seed_sweep();
    test_cappo_point_layer_render();
    printf("All holamap tests passed.\n");
    return 0;
}
