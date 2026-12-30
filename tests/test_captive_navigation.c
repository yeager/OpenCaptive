#include "captive_navigation.h"
#include "captive_landing_event.h"
#include "captive_navigation_points.h"

#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static void test_reveal_interpolation(void) {
    CaptiveNavigationReveal r;
    captive_navigation_reveal_start(&r, 40u, 60u, 70u, 100u);
    assert(r.active && r.remaining == 40u);
    assert(r.step_x == 0xffff4000u && r.step_y == 0xffff0000u);
    assert(!captive_navigation_reveal_tick(&r));
    assert(r.remaining == 10u && r.x == (62u << 16u) + 0x8000u && r.y == (90u << 16u));
    assert(captive_navigation_reveal_tick(&r) && !r.active && r.remaining == UINT16_MAX);
    assert(r.x == (70u << 16u) && r.y == (100u << 16u));
    assert(!captive_navigation_reveal_tick(&r));
    captive_navigation_reveal_start(&r, 10u, 20u, 10u, 20u);
    assert(r.remaining == 0u && captive_navigation_reveal_tick(&r));
    assert(r.x == (10u << 16u) && r.y == (20u << 16u));
    assert(!captive_navigation_reveal_tick(NULL));
    uint16_t x, y;
    r.x = 0xfffd1234u;
    r.y = 0x7fffabcdU;
    assert(captive_navigation_reveal_project(&r, 1u, 72u, 56u, 3u, 4u, &x, &y));
    assert(x == 73u && y == 16443u);
    assert(!captive_navigation_reveal_project(&r, 16u, 0u, 0u, 0u, 0u, &x, &y));
}

static void test_reveal_checkpoint_target(void) {
    uint32_t random = 0x12345678u;
    for (unsigned i = 0; i < 2048u; ++i) {
        uint16_t words[4];
        for (unsigned j = 0; j < 4u; ++j) {
            random = random * 1664525u + 1013904223u;
            words[j] = (uint16_t)(random >> 16u);
        }
        CaptiveNavigationReveal reveal;
        captive_navigation_reveal_start(&reveal, words[0], words[1], words[2], words[3]);
        assert(captive_navigation_reveal_matches_target(&reveal, words[2], words[3]));
        assert(captive_navigation_reveal_reachable(&reveal, words[2], words[3]));
        assert(captive_navigation_reveal_consistent(&reveal));
        for (unsigned tick = 0; tick < 3u && reveal.active; ++tick) {
            (void)captive_navigation_reveal_tick(&reveal);
            if (!reveal.active) break;
            assert(captive_navigation_reveal_matches_target(&reveal, words[2], words[3]));
            assert(captive_navigation_reveal_reachable(&reveal, words[2], words[3]));
            assert(captive_navigation_reveal_consistent(&reveal));
            CaptiveNavigationReveal damaged = reveal;
            damaged.x ^= 0x10000u;
            assert(!captive_navigation_reveal_matches_target(&damaged, words[2], words[3]));
            damaged = reveal;
            damaged.step_x = 0x20000u;
            assert(!captive_navigation_reveal_matches_target(&damaged, words[2], words[3]));
        }
    }
    /* Reconstruct launches from every edge of the visible map, including
     * wrapped DOS offsets and checkpoints after an entire update. */
    for (unsigned scale = 0u; scale <= 8u; ++scale) {
        const unsigned px[] = {0u, 143u, 0u, 143u, 72u};
        const unsigned py[] = {0u, 0u, 111u, 111u, 56u};
        for (unsigned i = 0u; i < 5u; ++i) {
            uint16_t vx = 65490u, vy = 60000u;
            uint16_t sx = (uint16_t)((px[i] - (unsigned)vx) * (1u << scale));
            uint16_t sy = (uint16_t)((py[i] - (unsigned)vy) * (1u << scale));
            CaptiveNavigationReveal r;
            captive_navigation_reveal_start(&r, sx, sy, 1000u, 2000u);
            assert(captive_navigation_reveal_from_view(&r, 1000u, 2000u,
                                                       scale, vx, vy));
            (void)captive_navigation_reveal_tick(&r);
            if (r.active)
                assert(captive_navigation_reveal_from_view(&r, 1000u, 2000u,
                                                           scale, vx, vy));
        }
    }
    CaptiveNavigationReveal impossible;
    captive_navigation_reveal_start(&impossible, 32768u, 1u, 0u, 1u);
    assert(captive_navigation_reveal_reachable(&impossible, 0u, 1u));
    assert(!captive_navigation_reveal_from_view(&impossible, 0u, 1u, 8u, 0u, 0u));
    assert(!captive_navigation_reveal_from_view(&impossible, 0u, 1u, 9u, 0u, 0u));
    CaptiveNavigationReveal zero;
    captive_navigation_reveal_start(&zero, 0u, 0u, 0u, 0u);
    assert(captive_navigation_reveal_matches_target(&zero, 0u, 0u));
    assert(!captive_navigation_reveal_matches_target(NULL, 0u, 0u));
    captive_navigation_reveal_start(&zero, 40u, 60u, 70u, 100u);
    CaptiveNavigationReveal partial = zero;
    partial.x -= partial.step_x;
    partial.y -= partial.step_y;
    --partial.remaining;
    assert(captive_navigation_reveal_matches_target(&partial, 70u, 100u));
    assert(!captive_navigation_reveal_reachable(&partial, 70u, 100u));
    assert(!captive_navigation_reveal_tick(&zero));
    assert(captive_navigation_reveal_reachable(&zero, 70u, 100u));
    ++zero.step_x;
    assert(!captive_navigation_reveal_consistent(&zero));
    assert(captive_navigation_reveal_matches_target(&zero, 70u, 100u));
    assert(!captive_navigation_reveal_reachable(&zero, 70u, 100u));
}

static int reveal_project_stream(void) {
    unsigned x, y, scale, ox, oy, sx, sy;
    while (scanf("%u %u %u %u %u %u %u", &x, &y, &scale, &ox, &oy, &sx, &sy) == 7) {
        if (x > 65535u || y > 65535u || scale > 15u || ox > 65535u ||
            oy > 65535u || sx > 65535u || sy > 65535u) return 1;
        CaptiveNavigationReveal r = {.x = x << 16u, .y = y << 16u};
        uint16_t px, py;
        if (!captive_navigation_reveal_project(&r, (uint8_t)scale, (uint16_t)ox,
                (uint16_t)oy, (uint16_t)sx, (uint16_t)sy, &px, &py)) return 1;
        printf("%u %u\n", (unsigned)px, (unsigned)py);
    }
    return ferror(stdin) ? 1 : 0;
}

static void test_reveal_target(void) {
    CaptiveNavigationPointSets p = {.reserved_valid = true};
    uint8_t type = 0;
    uint16_t index = 0, encoded = 0;
    p.metadata_b[24].type = 2u;
    assert(captive_navigation_reveal_target(&p, 1u, &type, &index, &encoded));
    assert(type == 2u && index == 75u && encoded == 75u);
    p.metadata_b[24].type = 0u;
    p.metadata_b[25].type = 2u;
    assert(captive_navigation_reveal_target(&p, 1u, &type, &index, &encoded));
    assert(index == 76u && encoded == 76u);
    assert(captive_navigation_reveal_target(&p, 0x3ffu, &type, &index, &encoded));
    assert(type == 11u && index == 0u && encoded == 0u);
    assert(captive_navigation_marker_discovered(0x0400u, 11u));
    assert(!captive_navigation_next_discovery(0x07FFu, &type));
    assert(!captive_navigation_reveal_target(&p, 0x7ffu, &type, &index, &encoded));
}

static void test_discovery_commit(void) {
    for (unsigned value = 0; value <= 0x7ffu; ++value) {
        uint16_t mask = (uint16_t)(value | 0x8000u);
        uint8_t next = 0;
        bool available = captive_navigation_next_discovery(mask, &next);
        uint16_t unchanged = mask;
        assert(!captive_navigation_commit_discovery(&mask, 0u) && mask == unchanged);
        assert(!captive_navigation_commit_discovery(&mask, 12u) && mask == unchanged);
        assert(!captive_navigation_commit_discovery(NULL, next));
        if (available) {
            assert(captive_navigation_commit_discovery(&mask, next));
            assert(mask == (uint16_t)(unchanged | (1u << (next - 1u))));
            assert(!captive_navigation_commit_discovery(&mask, next));
        } else {
            assert(!captive_navigation_commit_discovery(&mask, 11u) && mask == unchanged);
        }
    }
}

static int discovery_stream(void) {
    unsigned value;
    while (scanf("%u", &value) == 1) {
        if (value > 65535u) return 1;
        uint16_t mask = (uint16_t)value;
        uint8_t next = 0;
        bool ok = captive_navigation_next_discovery(mask, &next) &&
                  captive_navigation_commit_discovery(&mask, next);
        printf("%u %u %u\n", (unsigned)ok, (unsigned)next, (unsigned)mask);
    }
    return ferror(stdin) ? 1 : 0;
}

static int reveal_target_stream(void) {
    unsigned mask, position, marker;
    while (scanf("%u %u %u", &mask, &position, &marker) == 3) {
        if (mask > 65535u || position > 150u || marker > 255u) return 1;
        CaptiveNavigationPointSets p = {.reserved_valid = true};
        if (position && position <= 50u) p.metadata_a[position - 1u].type = (uint8_t)marker;
        else if (position) p.metadata_b[position - 51u].type = (uint8_t)marker;
        uint8_t type = 0;
        uint16_t index = 0, encoded = 0;
        bool ok = captive_navigation_reveal_target(&p, (uint16_t)mask, &type, &index, &encoded);
        printf("%u %u %u %u\n", (unsigned)ok, (unsigned)type, (unsigned)index, (unsigned)encoded);
    }
    return ferror(stdin) ? 1 : 0;
}

typedef struct { uint32_t hash, count; } RevealLineDigest;
static void reveal_line_digest(uint16_t x, uint16_t y, void *context) {
    RevealLineDigest *digest = context;
    digest->hash = (digest->hash ^ ((uint32_t)y * 160u + x)) * 16777619u;
    ++digest->count;
}

static int reveal_line_stream(void) {
    unsigned x0, y0, x1, y1;
    while (scanf("%u %u %u %u", &x0, &y0, &x1, &y1) == 4) {
        if (x0 > 65535u || y0 > 65535u || x1 > 65535u || y1 > 65535u) return 1;
        RevealLineDigest digest = {.hash = 2166136261u};
        captive_navigation_reveal_line((uint16_t)x0, (uint16_t)y0,
            (uint16_t)x1, (uint16_t)y1, reveal_line_digest, &digest);
        printf("%u %u\n", digest.hash, digest.count);
    }
    return ferror(stdin) ? 1 : 0;
}

/* Stream interface for comparison with the local CAPPO instruction oracle. */
static int reveal_stream(void) {
    unsigned x, y, tx, ty, ticks;
    while (scanf("%u %u %u %u %u", &x, &y, &tx, &ty, &ticks) == 5) {
        if (x > 65535u || y > 65535u || tx > 65535u || ty > 65535u || ticks > 1200u)
            return 1;
        CaptiveNavigationReveal r;
        captive_navigation_reveal_start(&r, (uint16_t)x, (uint16_t)y,
                                         (uint16_t)tx, (uint16_t)ty);
        while (ticks-- && r.active) (void)captive_navigation_reveal_tick(&r);
        printf("%u %u %u %u %u %u\n", r.x, r.y, r.step_x, r.step_y,
               (unsigned)r.remaining, (unsigned)r.active);
    }
    return ferror(stdin) ? 1 : 0;
}

static void test_landing_event_gate(void) {
    CaptiveLandingEventState state = {
        .position = 42u, .records = {17u, 42u}, .event = 7u, .event_aux = 9u
    };
    unsigned record = 99u;
    assert(!captive_landing_event_prepare(NULL, &record) && record == 99u);
    assert(!captive_landing_event_prepare(&state, NULL));
    assert(captive_landing_event_prepare(&state, &record) && record == 1u);
    CaptiveLandingEventState before = state;
    assert(!captive_landing_event_commit(&state, false));
    assert(memcmp(&state, &before, sizeof(state)) == 0);
    state.interaction_count = 2u;
    assert(!captive_landing_event_commit(&state, true));
    state.interaction_count = 1u;
    assert(captive_landing_event_commit(&state, true));
    assert(state.records[0] == 17u && state.records[1] == UINT16_MAX);
    assert(state.event == 0x005Bu && state.event_aux == 0u);
    state.position = 17u;
    state.records[1] = 17u;
    assert(captive_landing_event_prepare(&state, &record) && record == 0u);
    state.position = 18u;
    assert(!captive_landing_event_prepare(&state, &record));
}

static void test_reserved_world(void) {
    uint16_t world = 123u;
    CaptiveNavigationGmHandoff handoff = {0};
    assert(!captive_navigation_reserved_world(0u, 9u, &world) && world == 123u);
    assert(!captive_navigation_reserved_world(0u, 10u, NULL));
    assert(captive_navigation_reserved_world(0u, 10u, &world) && world == 10u);
    assert(captive_navigation_reserved_world(UINT16_MAX, UINT16_MAX, &world) && world == 65535u);
    assert(!captive_navigation_reserved_handoff(10u, 9u, 456u, &handoff));
    assert(captive_navigation_reserved_handoff(10u, 10u, 456u, &handoff));
    assert(handoff.ax == 120u && handoff.bx == 456u && handoff.cx == 1u && handoff.dx == 10u);
}

static void test_return_marker_and_seed(void) {
    CaptiveNavigationPointSets points = {0};
    uint16_t seed = UINT16_MAX, count = UINT16_MAX;
    points.metadata_a[0].type = 1u;
    points.metadata_b[99].type = 10u;
    points.metadata_b[99].flags = 0x80u;
    assert(!captive_navigation_apply_return(&points, 1u, 0u, 1u, &count, &seed));
    assert(points.metadata_a[0].flags == 2u && count == 0u && seed == UINT16_MAX);
    assert(captive_navigation_apply_return(&points, 150u, 2u, 1u, &count, &seed));
    assert(points.metadata_b[99].flags == 0x82u && count == 1u && seed == 0u);
    assert(!captive_navigation_apply_return(&points, 2u, 2u, 0u, &count, &seed));
    assert(count == 1u && points.metadata_a[1].flags == 0u);
    assert(!captive_navigation_apply_return(&points, 151u, 2u, 1u, &count, &seed));
    assert(count == 1u && seed == 0u);
}

static void test_return_dispatch_boundaries(void) {
    CaptiveNavigationPointSets points = {0};
    points.metadata_a[0].type = 1u;
    CaptiveNavigationReturnState state = {0};
    assert(captive_navigation_return_dispatch(&points, &state) == CAPTIVE_RETURN_SELECT);
    state.dirty = 1u;
    assert(captive_navigation_return_dispatch(&points, &state) == CAPTIVE_RETURN_REFRESH);
    assert(state.dirty == 0u);
    state.dirty = 1u;
    state.context = 1u;
    assert(captive_navigation_return_dispatch(&points, &state) == CAPTIVE_RETURN_CLEAR_CONTEXT);
    assert(state.context == 0u && state.result == 0xFFFEu);
    state = (CaptiveNavigationReturnState){
        .dirty = 1u, .phase = 1u, .special_counter = 40u,
        .selector = 2u, .point_index = 1u, .seed = UINT16_MAX
    };
    assert(captive_navigation_return_dispatch(&points, &state) == CAPTIVE_RETURN_RESET);
    assert(state.special_counter == 41u && state.seed == 0u);
    assert(state.context == UINT16_MAX && state.result == UINT16_MAX);
    assert(points.metadata_a[0].flags == 2u && state.marked_count == 0u);
    state = (CaptiveNavigationReturnState){
        .dirty = 1u, .phase = 3u, .return_phase = 2u, .selector = 2u
    };
    assert(captive_navigation_return_dispatch(&points, &state) == CAPTIVE_RETURN_WAIT);
    assert(state.result == 2u);
    state = (CaptiveNavigationReturnState){
        .dirty = 0xffu, .phase = 3u, .return_phase = 2u, .selector = 1u,
        .special_counter = UINT16_MAX, .point_index = 1u, .marked_count = 9u,
        .seed = 123u
    };
    assert(captive_navigation_return_dispatch(&points, &state) == CAPTIVE_RETURN_WAIT);
    assert(state.dirty == 0xffu && !state.special_counter && state.result == 2u);
    assert(state.seed == 123u && state.marked_count == 10u &&
           (points.metadata_a[0].flags & 2u));
    state = (CaptiveNavigationReturnState){
        .dirty = 1u, .phase = 3u, .return_phase = 2u
    };
    assert(captive_navigation_return_dispatch(&points, &state) == CAPTIVE_RETURN_REENTER);
    assert(state.phase == 1u);
    state = (CaptiveNavigationReturnState){
        .dirty = 1u, .phase = 3u, .return_phase = 3u,
        .point_index = 1u, .marked_count = 9u
    };
    assert(captive_navigation_return_dispatch(&points, &state) == CAPTIVE_RETURN_REENTER);
    assert(state.marked_count == 10u && (points.metadata_a[0].flags & 2u));
    state.dirty = 1u;
    state.selector = 2u;
    state.special_counter = 40u;
    assert(captive_navigation_return_dispatch(&points, &state) == CAPTIVE_RETURN_RESET);
    assert(state.marked_count == 0u);
    state.point_index = 151u;
    assert(captive_navigation_return_dispatch(&points, &state) == CAPTIVE_RETURN_INVALID);
}

static void test_special_counter_sequence(void) {
    CaptiveNavigationPointSets points = {0};
    points.metadata_a[0].type = 1u;
    CaptiveNavigationReturnState state = {
        .dirty = 0xffu, .phase = 1u, .special_counter = 1u,
        .selector = 2u, .point_index = 1u, .seed = UINT16_MAX
    };
    for (unsigned call = 0u; call < 39u; ++call) {
        assert(captive_navigation_return_dispatch(&points, &state) == CAPTIVE_RETURN_REFRESH);
        assert(state.dirty == 0xffu && state.special_counter == call + 2u);
        assert(state.seed == UINT16_MAX && !points.metadata_a[0].flags);
    }
    assert(captive_navigation_return_dispatch(&points, &state) == CAPTIVE_RETURN_RESET);
    assert(!state.dirty && state.special_counter == 41u && !state.seed);
    assert(points.metadata_a[0].flags == 2u && !state.marked_count);
}

static void test_setup_handoff(void) {
    CaptiveNavigationGmHandoff current = {11u, 150u, 2u, 1u}, next = {0};
    assert(!captive_navigation_setup_handoff(1, 0, 22, 21, 22, 22, 1, &current, &next));
    assert(!captive_navigation_setup_handoff(1, 4, 22, 22, 22, 22, 1, &current, &next));
    assert(!captive_navigation_setup_handoff(2, 0, 22, 22, 22, 22, 1, &current, &next));
    assert(!captive_navigation_setup_handoff(1, 0, 22, 22, 22, 22, 0, &current, &next));
    assert(captive_navigation_setup_handoff(1, 0, 22, 22, 22, 22, 1, &current, &next));
    assert(next.ax == 11u && next.bx == 150u && next.cx == 0u && next.dx == 1u);
    assert(!captive_navigation_setup_handoff(1, 0, 22, 22, 22, 22, 1, &next, &current));
}

static void test_arrow_centres(void) {
    assert(captive_navigation_direction_at(226, 74) == CAPTIVE_NAV_UP);
    assert(captive_navigation_direction_at(226, 114) == CAPTIVE_NAV_DOWN);
    assert(captive_navigation_direction_at(201, 94) == CAPTIVE_NAV_LEFT);
    assert(captive_navigation_direction_at(251, 94) == CAPTIVE_NAV_RIGHT);
}

static void test_original_action_centres(void) {
    assert(captive_navigation_action_at(201, 74) == CAPTIVE_NAV_ACTION_ORBIT);
    assert(captive_navigation_action_at(251, 74) == CAPTIVE_NAV_ACTION_LAND);
    assert(captive_navigation_action_at(201, 114) == CAPTIVE_NAV_ACTION_ZOOM_OUT);
    assert(captive_navigation_action_at(251, 114) == CAPTIVE_NAV_ACTION_ZOOM_IN);
    assert(captive_navigation_action_at(226, 94) == CAPTIVE_NAV_ACTION_PYRAMID);
}

static void test_edges_and_gaps(void) {
    assert(captive_navigation_direction_at(218, 65) == CAPTIVE_NAV_UP);
    assert(captive_navigation_direction_at(235, 82) == CAPTIVE_NAV_UP);
    assert(captive_navigation_direction_at(217, 74) == CAPTIVE_NAV_NONE);
    assert(captive_navigation_direction_at(236, 74) == CAPTIVE_NAV_NONE);
    assert(captive_navigation_direction_at(226, 84) == CAPTIVE_NAV_NONE);
    assert(captive_navigation_direction_at(0, 0) == CAPTIVE_NAV_NONE);
    assert(captive_navigation_direction_at(320, 200) == CAPTIVE_NAV_NONE);
}

static void test_control_bank_boundaries(void) {
    /* The live window click path uses these native rectangles before sending
     * CAPPO's original scan byte. Keep every button's exclusive edge covered
     * so adjacent controls cannot steal a click. */
    const struct {
        int x, y;
        CaptiveNavigationAction action;
    } buttons[] = {
        {193, 65, CAPTIVE_NAV_ACTION_ORBIT},
        {210, 82, CAPTIVE_NAV_ACTION_ORBIT},
        {242, 65, CAPTIVE_NAV_ACTION_LAND},
        {259, 82, CAPTIVE_NAV_ACTION_LAND},
        {193, 105, CAPTIVE_NAV_ACTION_ZOOM_OUT},
        {210, 122, CAPTIVE_NAV_ACTION_ZOOM_OUT},
        {242, 105, CAPTIVE_NAV_ACTION_ZOOM_IN},
        {259, 122, CAPTIVE_NAV_ACTION_ZOOM_IN},
        {218, 85, CAPTIVE_NAV_ACTION_PYRAMID},
        {235, 102, CAPTIVE_NAV_ACTION_PYRAMID},
    };
    for (size_t i = 0; i < sizeof(buttons) / sizeof(buttons[0]); ++i)
        assert(captive_navigation_action_at(buttons[i].x, buttons[i].y) ==
               buttons[i].action);
    assert(captive_navigation_action_at(192, 74) == CAPTIVE_NAV_ACTION_NONE);
    assert(captive_navigation_action_at(211, 74) == CAPTIVE_NAV_ACTION_NONE);
    assert(captive_navigation_action_at(241, 74) == CAPTIVE_NAV_ACTION_NONE);
    assert(captive_navigation_action_at(260, 74) == CAPTIVE_NAV_ACTION_NONE);
}

static void test_original_visual_scans(void) {
    /* CAPPO's original IRQ1 dispatcher: the screen arrows use the same
     * direction as their visual labels, while keypad 7/9 remain Orbit/Land. */
    assert(captive_navigation_scan_for_action(CAPTIVE_NAV_ACTION_UP) == 0x48);
    assert(captive_navigation_scan_for_action(CAPTIVE_NAV_ACTION_DOWN) == 0x50);
    assert(captive_navigation_scan_for_action(CAPTIVE_NAV_ACTION_LEFT) == 0x4B);
    assert(captive_navigation_scan_for_action(CAPTIVE_NAV_ACTION_RIGHT) == 0x4D);
    assert(captive_navigation_scan_for_action(CAPTIVE_NAV_ACTION_ORBIT) == 0x47);
    assert(captive_navigation_scan_for_action(CAPTIVE_NAV_ACTION_LAND) == 0x49);
    assert(captive_navigation_scan_for_action(CAPTIVE_NAV_ACTION_ZOOM_OUT) == 0x4F);
    assert(captive_navigation_scan_for_action(CAPTIVE_NAV_ACTION_ZOOM_IN) == 0x51);
    /* Pyramid is a control-bank button; no authentic keyboard scan is known. */
    assert(captive_navigation_scan_for_action(CAPTIVE_NAV_ACTION_PYRAMID) == 0);
    assert(captive_navigation_scan_for_action(CAPTIVE_NAV_ACTION_NONE) == 0);
}

static void test_mouse_motion_quantization(void) {
    CaptiveNavigationAction actions[4];
    float remainder = 0.0f;
    assert(captive_navigation_quantize_motion(
               &remainder, 5.0f, 12.0f, CAPTIVE_NAV_ACTION_LEFT,
               CAPTIVE_NAV_ACTION_RIGHT, actions, 4) == 0);
    assert(captive_navigation_quantize_motion(
               &remainder, 7.0f, 12.0f, CAPTIVE_NAV_ACTION_LEFT,
               CAPTIVE_NAV_ACTION_RIGHT, actions, 4) == 1);
    assert(actions[0] == CAPTIVE_NAV_ACTION_RIGHT);
    assert(remainder == 0.0f);
    assert(captive_navigation_quantize_motion(
               &remainder, -25.0f, 12.0f, CAPTIVE_NAV_ACTION_LEFT,
               CAPTIVE_NAV_ACTION_RIGHT, actions, 4) == 2);
    assert(actions[0] == CAPTIVE_NAV_ACTION_LEFT);
    assert(actions[1] == CAPTIVE_NAV_ACTION_LEFT);
    assert(remainder == -1.0f);
    assert(captive_navigation_quantize_motion(
               &remainder, 122.0f, 12.0f, CAPTIVE_NAV_ACTION_LEFT,
               CAPTIVE_NAV_ACTION_RIGHT, actions, 4) == 4);
    assert(remainder == 1.0f);
    for (int i = 0; i < 4; ++i) assert(actions[i] == CAPTIVE_NAV_ACTION_RIGHT);
    assert(captive_navigation_quantize_motion(
               &remainder, -122.0f, 12.0f, CAPTIVE_NAV_ACTION_LEFT,
               CAPTIVE_NAV_ACTION_RIGHT, actions, 4) == 4);
    assert(remainder == -1.0f);
    assert(captive_navigation_quantize_motion(
               &remainder, INFINITY, 12.0f, CAPTIVE_NAV_ACTION_LEFT,
               CAPTIVE_NAV_ACTION_RIGHT, actions, 4) == 0);
    assert(remainder == -1.0f);
    assert(captive_navigation_quantize_motion(
               &remainder, 1.0f, NAN, CAPTIVE_NAV_ACTION_LEFT,
               CAPTIVE_NAV_ACTION_RIGHT, actions, 4) == 0);
    assert(remainder == -1.0f);
    remainder = NAN;
    assert(captive_navigation_quantize_motion(
               &remainder, 12.0f, 12.0f, CAPTIVE_NAV_ACTION_LEFT,
               CAPTIVE_NAV_ACTION_RIGHT, actions, 4) == 0);
    assert(remainder == 0.0f);
    assert(captive_navigation_quantize_motion(
               &remainder, 12.0f, 12.0f, CAPTIVE_NAV_ACTION_LEFT,
               CAPTIVE_NAV_ACTION_RIGHT, actions, 4) == 1);
    assert(actions[0] == CAPTIVE_NAV_ACTION_RIGHT);
}

static void test_generated_navigation_labels(void) {
    CaptiveNavigationLabelTables tables = {0};
    for (size_t row = 0; row < 4; ++row)
        for (size_t i = 0; i < 16; ++i)
            tables.syllables[row][i * 2] = (uint8_t)('A' + i);
    strcpy(tables.fixed, "FIXED");
    char label[16];
    assert(captive_navigation_label_generate(&tables, 0, 0, label));
    assert(strcmp(label, "EBFJ") == 0);
    assert(captive_navigation_label_generate(&tables, 1234, 31, label));
    assert(strcmp(label, "LADF") == 0);
    tables.syllables[0][22 + 1] = 'Z';
    assert(captive_navigation_label_generate(&tables, 1234, 31, label));
    assert(strcmp(label, "LZADF") == 0);
    assert(captive_navigation_label_generate(&tables, 1234, 0x96, label));
    assert(strcmp(label, "FIXED") == 0);
    assert(!captive_navigation_label_generate(NULL, 0, 0, label));
    memset(tables.fixed, 'X', sizeof(tables.fixed));
    assert(!captive_navigation_label_generate(&tables, 0, 0x96, label));
}

static void test_cursor_coordinate_labels(void) {
    char label[10];
    assert(captive_navigation_cursor_label(72u, 56u, 0u, label));
    assert(strcmp(label, "000W-000N") == 0);
    assert(captive_navigation_cursor_label(596u, 4684u, 0u, label));
    assert(strcmp(label, "008W-072N") == 0);
    assert(captive_navigation_cursor_label(8u, (uint16_t)(56 - 128), 0u, label));
    assert(strcmp(label, "001E-002S") == 0);
    assert(captive_navigation_cursor_label(73u, 55u, 6u, label));
    assert(strcmp(label, "001W-001S") == 0);
    assert(captive_navigation_cursor_label(20072u, 56u, 0u, label));
    assert(strcmp(label, "160W-000N") == 0);
    assert(!captive_navigation_cursor_label(0u, 0u, 9u, label));
    assert(!captive_navigation_cursor_label(0u, 0u, 0u, NULL));
}

static void test_fixed_point_delta_uses_32_bit_wrap_and_borrow(void) {
    uint32_t coordinate = 0x00008000u;
    captive_navigation_subtract_fixed_delta(&coordinate, 0x00010000u);
    assert(coordinate == 0xFFFF8000u);
    captive_navigation_subtract_fixed_delta(&coordinate, 0xFFFF0000u);
    assert(coordinate == 0x00008000u);
    captive_navigation_subtract_fixed_delta(NULL, 1u);
}

static void test_authentic_transit_step_scheduler(void) {
    uint16_t thresholds[CAPTIVE_NAVIGATION_TRANSIT_STEP_THRESHOLD_COUNT];
    for (size_t i = 0; i < CAPTIVE_NAVIGATION_TRANSIT_STEP_THRESHOLD_COUNT; ++i)
        thresholds[i] = (uint16_t)((i + 1u) * 200u);

    CaptiveNavigationTransitSchedule schedule = {
        .remaining = 5001u,
        .step_count = 10u,
        .step_delay = 1u,
    };
    uint32_t x = 0x00008000u;
    uint32_t y = 0x00008000u;
    bool arrived = true;
    /* Above the original 5000 threshold, E05A raises the step count once
     * when its countdown reaches zero, then starts the ten-update delay. */
    assert(captive_navigation_transit_advance(
        &schedule, &x, &y, 0x00010000u, 0xFFFF0000u, thresholds,
        &arrived));
    assert(!arrived && schedule.remaining == 4990u);
    assert(schedule.step_count == 11u && schedule.step_delay == 10u);
    assert(x == 0xFFF58000u && y == 0x000B8000u);

    schedule.remaining = 6000u;
    schedule.step_count = 25u;
    schedule.step_delay = 1u;
    x = y = 0x00008000u;
    assert(captive_navigation_transit_advance(
        &schedule, &x, &y, 0x00010000u, 0u, thresholds, &arrived));
    assert(!arrived && schedule.remaining == 5974u &&
           schedule.step_count == 26u);
    assert(x == 0xFFE68000u && y == 0x00008000u);

    /* At/below 5000, the first matching authenticated-table bucket controls
     * the number of fixed-point subtractions; it can reduce the step count. */
    schedule.remaining = 200u;
    schedule.step_count = 11u;
    schedule.step_delay = 4u;
    x = y = 0x00008000u;
    assert(captive_navigation_transit_advance(
        &schedule, &x, &y, 0x00010000u, 0u, thresholds, &arrived));
    assert(!arrived && schedule.remaining == 199u);
    assert(schedule.step_count == 1u && schedule.step_delay == 4u);
    assert(x == 0xFFFF8000u && y == 0x00008000u);

    /* E036 checks underflow inside its substep loop and applies no position
     * delta for the substep that crosses the signed boundary. */
    schedule.remaining = 0u;
    x = 0x12345678u;
    y = 0x87654321u;
    assert(captive_navigation_transit_advance(
        &schedule, &x, &y, 0x00010000u, 0x00010000u, thresholds,
        &arrived));
    assert(arrived && schedule.remaining == 0xFFFFu);
    assert(x == 0x12345678u && y == 0x87654321u);

    uint16_t incomplete[CAPTIVE_NAVIGATION_TRANSIT_STEP_THRESHOLD_COUNT] = {0};
    schedule.remaining = 1u;
    schedule.step_count = 10u;
    assert(!captive_navigation_transit_advance(
        &schedule, &x, &y, 0u, 0u, incomplete, &arrived));
    assert(schedule.remaining == 1u);
    assert(!captive_navigation_transit_advance(
        NULL, &x, &y, 0u, 0u, thresholds, &arrived));
}

static void test_authentic_direction_quantizer_shape(void) {
    uint16_t thresholds[CAPTIVE_NAVIGATION_DIRECTION_THRESHOLD_COUNT];
    for (size_t i = 0; i < CAPTIVE_NAVIGATION_DIRECTION_THRESHOLD_COUNT; ++i)
        thresholds[i] = 0xFFFFu;
    assert(captive_navigation_direction_code(0, 0, 1, 0, thresholds) == 0x0080u);
    assert(captive_navigation_direction_code(0, 0, -1, 0, thresholds) == 0x0000u);
    assert(captive_navigation_direction_code(0, 0, 0, 1, thresholds) == 0x00C0u);
    assert(captive_navigation_direction_code(0, 0, 0, -1, thresholds) == 0x0040u);
    assert(captive_navigation_direction_code(0, 0, 1, 1, thresholds) == 0x00A0u);
    for (size_t i = 0; i < CAPTIVE_NAVIGATION_DIRECTION_THRESHOLD_COUNT; ++i)
        thresholds[i] = 0u;
    thresholds[1] = 0x2000u;
    /* DB A0 tests ratio <= threshold, so equality stays in this bucket. */
    assert(captive_navigation_direction_code(0, 0, 4, 2, thresholds) == 0x0080u);
    assert(captive_navigation_direction_code(0, 0, 0, 0, thresholds) == 0x0020u);
    assert(captive_navigation_direction_code(0, 0, 1, 0, NULL) == 0u);
}

static void test_authentic_angle_stepper(void) {
    uint16_t angle = 0u;
    bool aligned = true;
    assert(captive_navigation_angle_advance(&angle, 4u, &aligned));
    assert(!aligned && angle == 2u);
    assert(captive_navigation_angle_advance(&angle, 4u, &aligned));
    assert(!aligned && angle == 4u);
    assert(captive_navigation_angle_advance(&angle, 4u, &aligned));
    assert(aligned && angle == 4u);

    angle = 4u;
    assert(captive_navigation_angle_advance(&angle, 0u, &aligned));
    assert(!aligned && angle == 2u);
    assert(captive_navigation_angle_advance(&angle, 0u, &aligned));
    assert(!aligned && angle == 0u);
    assert(captive_navigation_angle_advance(&angle, 0u, &aligned));
    assert(aligned && angle == 0u);

    /* The original tests only AL for equality and updates the complete word.
     * Preserve both wrap cases instead of normalizing into a guessed circle. */
    angle = 0x00FEu;
    assert(captive_navigation_angle_advance(&angle, 0u, &aligned));
    assert(!aligned && angle == 0x0100u);
    assert(captive_navigation_angle_advance(&angle, 0u, &aligned));
    assert(aligned && angle == 0x0100u);
    angle = 0u;
    assert(captive_navigation_angle_advance(&angle, 0x00FEu, &aligned));
    assert(!aligned && angle == 0xFFFEu);
    assert(captive_navigation_angle_advance(&angle, 0x00FEu, &aligned));
    assert(aligned && angle == 0xFFFEu);

    assert(!captive_navigation_angle_advance(NULL, 0u, &aligned));
    assert(!captive_navigation_angle_advance(&angle, 0u, NULL));
    angle = 2u;
    aligned = false;
    assert(!captive_navigation_angle_advance(&angle, 3u, &aligned));
    assert(angle == 2u && !aligned);
}

static void test_authentic_fixed_vector_shape(void) {
    CaptiveNavigationFixedVector vector;
    captive_navigation_vector_16_16(0, 0, 4, 2, &vector);
    assert(vector.x == 0xFFFF0000u);
    assert(vector.y == 0xFFFF8000u);
    assert(vector.magnitude == 4u);

    captive_navigation_vector_16_16(0, 0, -4, 2, &vector);
    assert(vector.x == 0x00010000u);
    assert(vector.y == 0xFFFF8000u);
    assert(vector.magnitude == 4u);

    captive_navigation_vector_16_16(0, 0, 2, -4, &vector);
    assert(vector.x == 0xFFFF8000u);
    assert(vector.y == 0x00010000u);
    assert(vector.magnitude == 4u);

    captive_navigation_vector_16_16(10, -5, 10, -5, &vector);
    assert(vector.x == 0x00010000u);
    assert(vector.y == 0x00010000u);
    assert(vector.magnitude == 0u);
    captive_navigation_vector_16_16(0, 0, 0x8000, 0, &vector);
    assert(vector.x == 0xFFFF0000u);
    assert(vector.y == 0u);
    assert(vector.magnitude == 0x8000u);
    captive_navigation_vector_16_16(0, 0, 1, 1, NULL);
    /* Every generated signed component pair must retain a unit major axis. */
    const int16_t offsets[] = {INT16_MIN, -32767, -257, -1, 0, 1, 257, 32767};
    for (size_t x = 0u; x < sizeof(offsets) / sizeof(offsets[0]); ++x) {
        for (size_t y = 0u; y < sizeof(offsets) / sizeof(offsets[0]); ++y) {
            captive_navigation_vector_16_16(0, 0, offsets[x], offsets[y], &vector);
            assert(captive_navigation_vector_valid(&vector));
        }
    }
    assert(!captive_navigation_vector_valid(NULL));
    vector = (CaptiveNavigationFixedVector){0u, 0u, 1u};
    assert(!captive_navigation_vector_valid(&vector));
    vector = (CaptiveNavigationFixedVector){0x10001u, 0x10000u, 1u};
    assert(!captive_navigation_vector_valid(&vector));
    vector = (CaptiveNavigationFixedVector){0xffff0000u, 0u, 0x8001u};
    assert(!captive_navigation_vector_valid(&vector));
}

static void test_surface_selection(void) {
    CaptiveNavigationSurfaceSelection selection = {0};
    assert(captive_navigation_surface_selection(0, 1, 0, 1, 0, &selection));
    assert(selection.world_id == 0 && selection.route_word == 0);
    assert(selection.seed == 0 && selection.action == 1);
    assert(captive_navigation_surface_selection(513, 150, 7, 8, 2, &selection));
    assert(selection.world_id == 5650 && selection.route_word == 299);
    assert(selection.seed == 513 && selection.action == 2);
    assert(captive_navigation_surface_selection(65535, 2, 1, 2, 0, &selection));
    assert(selection.world_id == 65526 && selection.route_word == 11115);
    /* E29C reserves FFFF even when the 16-bit route calculation wraps. */
    assert(captive_navigation_surface_selection(436, 136, 0, 3, 2, &selection));
    assert(selection.route_word == 0xFFFE && selection.action == 2);
    CaptiveNavigationGmHandoff handoff;
    assert(captive_navigation_gm_handoff(&selection, &handoff));
    assert(handoff.ax == selection.world_id && handoff.bx == 0xFFFE &&
           handoff.cx == 6 && handoff.dx == 436);
    assert(captive_navigation_surface_selection(0, 1, 0, 1, 0, &selection));
    assert(captive_navigation_gm_handoff(&selection, &handoff));
    assert(handoff.ax == 0 && handoff.bx == 0 &&
           handoff.cx == 2 && handoff.dx == 0);
    selection.route_word = UINT16_MAX;
    assert(!captive_navigation_gm_handoff(&selection, &handoff));
    selection.route_word = 0;
    selection.action = 3;
    assert(!captive_navigation_gm_handoff(&selection, &handoff));
    assert(!captive_navigation_gm_handoff(NULL, &handoff));
    assert(!captive_navigation_surface_selection(0, 0, 0, 1, 0, &selection));
    assert(!captive_navigation_surface_selection(0, 151, 0, 1, 0, &selection));
    assert(!captive_navigation_surface_selection(0, 1, 0xFFFF, 1, 0, &selection));
    assert(!captive_navigation_surface_selection(0, 1, 0, 1, 0, NULL));
}

static void test_setup_arrival(void) {
    assert(captive_navigation_arrived(1u, 0u, 22u, 22u, 22u, 22u));
    assert(!captive_navigation_arrived(1u, 4u, 22u, 22u, 22u, 22u));
    assert(!captive_navigation_arrived(2u, 0u, 22u, 22u, 22u, 22u));
    assert(!captive_navigation_arrived(1u, 0u, 22u, 21u, 22u, 22u));
}

static void test_return_reentry(void) {
    CaptiveNavigationReentryState state = {3u, 2u, 99u, 12u, 13u};
    captive_navigation_finish_reentry(&state, 37u, 19u);
    assert(state.phase == 1u && state.return_phase == 4u && state.countdown == 0u);
    assert(state.player_x == 37u && state.player_y == 19u);
    captive_navigation_finish_reentry(NULL, 0u, 0u);
}

static void test_selection_dispatch(void) {
    const uint16_t phases[] = {1u, 2u, 0u, 3u, 3u};
    for (uint16_t action = 0u; action <= 4u; ++action) {
        CaptiveNavigationSelectionState state = {
            .phase = 99u, .return_phase = 7u, .pending_action = action,
            .context_word = 42u, .redraw = 255u
        };
        assert(captive_navigation_dispatch_selection(&state, 123u) == (action != 0u));
        if (!action) {
            assert(state.phase == 99u && state.pending_action == 0u &&
                   state.return_phase == 7u && state.context_word == 42u &&
                   state.redraw == 255u);
        } else {
            assert(state.phase == phases[action - 1u] && state.return_phase == 0u &&
                   state.pending_action == 0u && state.context_word == 123u &&
                   state.redraw == 0u);
        }
    }
    const uint16_t selectors[] = {14u, 2u, 6u, 0u, 2u};
    for (uint16_t phase = 0u; phase <= 4u; ++phase) {
        uint16_t effective, selector;
        assert(captive_navigation_gm_mode(phase, 1u, &effective, &selector));
        assert(effective == (phase == 0u ? 2u : phase) && selector == selectors[phase]);
        assert(captive_navigation_gm_mode(phase, 0u, &effective, &selector));
        assert(effective == 3u && selector == 1u);
    }
    assert(!captive_navigation_gm_mode(0u, 0u, NULL, NULL));
}

static void test_handoff_route(void) {
    CaptiveNavigationPointSets points = {0};
    for (unsigned i = 0; i < CAPTIVE_NAVIGATION_POINT_A_COUNT; ++i)
        points.metadata_a[i].type = (uint8_t)(1u + i % 10u);
    for (unsigned i = 0; i < CAPTIVE_NAVIGATION_POINT_B_COUNT; ++i)
        points.metadata_b[i].type = (uint8_t)(1u + i % 10u);
    const uint16_t seeds[] = {0u, 1u, 436u, 511u, 513u, UINT16_MAX};
    for (unsigned s = 0; s < sizeof(seeds) / sizeof(seeds[0]); ++s) {
        for (uint16_t i = 1u; i <= 150u; ++i) {
            uint8_t type = i <= 50u ? points.metadata_a[i - 1u].type
                : points.metadata_b[i - 51u].type;
            CaptiveNavigationSurfaceSelection selection;
            CaptiveNavigationGmHandoff handoff;
            uint16_t restored = 0u;
            assert(captive_navigation_surface_selection(seeds[s], i, 0u,
                type, 2u, &selection));
            assert(captive_navigation_gm_handoff(&selection, &handoff));
            assert(captive_navigation_handoff_route(&points, &handoff, &restored));
            assert(restored == i);
            if (handoff.cx == 2u) {
                handoff.cx = 0u;
                assert(captive_navigation_handoff_route(&points, &handoff, &restored));
                assert(restored == i);
            }
            handoff.cx = 7u;
            assert(!captive_navigation_handoff_route(&points, &handoff, &restored));
        }
    }
    /* E29C maps both FFFE and FFFF to FFFE. Equal marker types
     * make these two routes indistinguishable from the saved words. */
    points.metadata_b[135u - 51u].type = 1u;
    points.metadata_b[136u - 51u].type = 1u;
    CaptiveNavigationSurfaceSelection selection;
    CaptiveNavigationGmHandoff handoff;
    uint16_t restored = 99u;
    assert(captive_navigation_surface_selection(436u, 136u, 0u, 1u, 0u, &selection));
    assert(captive_navigation_gm_handoff(&selection, &handoff));
    assert(!captive_navigation_handoff_route(&points, &handoff, &restored));
    assert(captive_navigation_handoff_matches_route(&points, &handoff, 135u));
    assert(captive_navigation_handoff_matches_route(&points, &handoff, 136u));
    assert(!captive_navigation_handoff_matches_route(&points, &handoff, 134u));
    assert(restored == 99u);
    assert(!captive_navigation_handoff_route(NULL, &handoff, &restored));
}

static void test_generated_point_sets(void) {
    CaptiveNavigationPoint displacements[
        CAPTIVE_NAVIGATION_POINT_B_VARIANT_COUNT] = {{0}};
    CaptiveNavigationPointSets first, repeated, other_seed;
    assert(captive_navigation_points_generate(0, displacements, &first));
    assert(captive_navigation_points_generate(0, displacements, &repeated));
    assert(captive_navigation_points_generate(1, displacements, &other_seed));
    assert(memcmp(&first, &repeated, sizeof(first)) == 0);
    assert(memcmp(&first, &other_seed, sizeof(first)) != 0);
    assert(captive_navigation_points_same_layout(&first, &repeated));
    assert(!captive_navigation_points_same_layout(&first, &other_seed));
    repeated.metadata_a[0].flags ^= 2u;
    repeated.metadata_b[99].flags ^= 1u;
    assert(captive_navigation_points_same_layout(&first, &repeated));
    ++repeated.set_b[99].x;
    assert(!captive_navigation_points_same_layout(&first, &repeated));
    repeated = first;
    repeated.metadata_a[0].type ^= 1u;
    assert(!captive_navigation_points_same_layout(&first, &repeated));
    assert(!captive_navigation_points_same_layout(NULL, &first));
    repeated = first;
    assert(captive_navigation_points_same_state(&first, &repeated));
    repeated.metadata_a[0].flags ^= 1u;
    assert(captive_navigation_points_same_layout(&first, &repeated));
    assert(!captive_navigation_points_same_state(&first, &repeated));
    assert(!captive_navigation_points_same_state(NULL, &first));
    assert(first.set_a[0].x == -512 && first.set_a[0].y == -4608);
    assert(first.metadata_a[0].marker_x == 10);
    assert(first.metadata_a[0].marker_y == 4);
    assert(first.metadata_a[0].flags == 0);
    assert(first.metadata_a[0].type == 1);
    /* CAPPO D85E/D892, independently checked by executing the local
     * authenticated module. Seed 10 exercises a marker collision. */
    assert(captive_navigation_points_generate(10, displacements, &other_seed));
    const unsigned marker_indices[] = {29, 128, 13, 60, 41, 87, 33, 108, 17, 90};
    unsigned seen[11] = {0};
    for (unsigned i = 0; i < 150; ++i) {
        unsigned type = i < 50 ? other_seed.metadata_a[i].type
                               : other_seed.metadata_b[i - 50].type;
        assert(type <= 10);
        if (type) {
            ++seen[type];
            assert(marker_indices[type - 1] == i);
        }
    }
    for (unsigned type = 1; type <= 10; ++type) assert(seen[type] == 1);
    assert(other_seed.metadata_a[0].marker_x == 28);
    assert(other_seed.metadata_a[0].marker_y == 26);
    assert(!captive_navigation_points_generate(0, NULL, &repeated));
    assert(!captive_navigation_points_generate(0, displacements, NULL));
}

/* Exercise the complete 16-bit seed domain with synthetic displacements.
 * This checks inventory invariants and termination, not original-frame parity. */
static void test_navigation_seed_inventory(void) {
    const CaptiveNavigationPoint displacements[
        CAPTIVE_NAVIGATION_POINT_B_VARIANT_COUNT] = {{0}};
    CaptiveNavigationPointSets points;
    for (uint32_t seed = 0; seed <= UINT16_MAX; ++seed) {
        assert(captive_navigation_points_generate((uint16_t)seed,
                                                  displacements, &points));
        unsigned seen[11] = {0};
        for (size_t i = 0; i < CAPTIVE_NAVIGATION_POINT_A_COUNT +
                               CAPTIVE_NAVIGATION_POINT_B_COUNT; ++i) {
            CaptiveNavigationPointMetadata marker =
                i < CAPTIVE_NAVIGATION_POINT_A_COUNT ? points.metadata_a[i] :
                points.metadata_b[i - CAPTIVE_NAVIGATION_POINT_A_COUNT];
            assert(marker.type <= 10u && marker.flags == 0u);
            assert(marker.marker_x <= 31u && marker.marker_y <= 31u);
            if (marker.type) ++seen[marker.type];
        }
        for (unsigned type = 1; type <= 10; ++type) assert(seen[type] == 1u);
    }
}

static void test_flight_matches_restored_points(void) {
    CaptiveNavigationPointSets points = {0};
    CaptiveNavigationFlight flight = {.active = true, .phase = 3u};
    points.reserved = (CaptiveNavigationPoint){12, -34};
    flight.point_x = 12;
    flight.point_y = -34;
    assert(!captive_navigation_flight_matches_points(&flight, &points));
    points.reserved_valid = true;
    assert(captive_navigation_flight_matches_points(&flight, &points));
    points.set_a[49] = (CaptiveNavigationPoint){123, -456};
    points.set_b[0] = (CaptiveNavigationPoint){789, -101};
    points.set_b[99] = (CaptiveNavigationPoint){222, 333};
    const uint16_t routes[] = {50u, 51u, 150u};
    const CaptiveNavigationPoint expected[] = {
        points.set_a[49], points.set_b[0], points.set_b[99]
    };
    for (size_t i = 0; i < sizeof(routes) / sizeof(routes[0]); ++i) {
        flight.route_index = routes[i];
        flight.point_x = expected[i].x;
        flight.point_y = expected[i].y;
        assert(captive_navigation_flight_matches_points(&flight, &points));
        ++flight.point_y;
        assert(!captive_navigation_flight_matches_points(&flight, &points));
    }
    flight.route_index = 151u;
    assert(!captive_navigation_flight_matches_points(&flight, &points));
    flight.route_index = 150u;
    flight.point_y = 333;
    flight.phase = 7u;
    assert(!captive_navigation_flight_matches_points(&flight, &points));
    flight.phase = 6u;
    flight.active = false;
    assert(!captive_navigation_flight_matches_points(&flight, &points));
    assert(!captive_navigation_flight_matches_points(NULL, &points));
    assert(!captive_navigation_flight_matches_points(&flight, NULL));
}

static void test_flight_target_validation(void) {
    uint16_t orbit[CAPTIVE_NAVIGATION_ORBIT_TABLE_COUNT] = {0};
    orbit[32] = 0x4000u;
    CaptiveNavigationFlight flight = {.active = true, .phase = 1u, .route_index = 1u,
        .point_x = 100, .point_y = 200, .target_x = 100, .target_y = 200};
    assert(captive_navigation_flight_matches_target(&flight, orbit));
    flight.phase = 4u;
    flight.target_y = 120;
    assert(captive_navigation_flight_matches_target(&flight, orbit));
    flight.phase = 6u;
    assert(captive_navigation_flight_matches_target(&flight, orbit));
    flight.orbit_leg_active = true;
    flight.orbit_angle = 0x40u;
    flight.target_x = 20;
    flight.target_y = 200;
    assert(captive_navigation_flight_matches_target(&flight, orbit));
    ++flight.target_x;
    assert(!captive_navigation_flight_matches_target(&flight, orbit));
    --flight.target_x;
    flight.orbit_angle = 0x41u;
    assert(!captive_navigation_flight_matches_target(&flight, orbit));
    assert(!captive_navigation_flight_matches_target(NULL, orbit));
}

static void test_flight_word_boundaries(void) {
    uint16_t directions[CAPTIVE_NAVIGATION_DIRECTION_THRESHOLD_COUNT] = {0};
    uint16_t steps[CAPTIVE_NAVIGATION_TRANSIT_STEP_THRESHOLD_COUNT] = {0};
    uint16_t orbit[CAPTIVE_NAVIGATION_ORBIT_TABLE_COUNT] = {0};
    CaptiveNavigationFlight flight = {
        .active = true, .phase = 2u, .route_index = 1u,
        .point_x = INT16_MIN, .point_y = INT16_MIN + 10,
        .ship_x_16_16 = 0x80000000u, .ship_y_16_16 = 0xffff0000u,
        .schedule = {.remaining = 0u, .step_count = 1u}
    };
    assert(captive_navigation_flight_update(&flight, directions, steps, orbit));
    assert(flight.phase == 3u && flight.target_y == INT16_MAX - 69);
    assert(flight.target_heading == captive_navigation_direction_code(
        INT16_MIN, -1, INT16_MIN, INT16_MAX - 69, directions));
    assert(captive_navigation_flight_matches_target(&flight, orbit));
}

static void test_authentic_linked_flight_route(void) {
    uint16_t direction_thresholds[CAPTIVE_NAVIGATION_DIRECTION_THRESHOLD_COUNT];
    uint16_t step_thresholds[CAPTIVE_NAVIGATION_TRANSIT_STEP_THRESHOLD_COUNT];
    uint16_t orbit_table[CAPTIVE_NAVIGATION_ORBIT_TABLE_COUNT] = {0};
    /* A monotonic synthetic table exercises transition wiring only. Real
     * table parity is checked by the local EXE diagnostic, not this unit test. */
    for (size_t i = 0; i < CAPTIVE_NAVIGATION_DIRECTION_THRESHOLD_COUNT; ++i)
        direction_thresholds[i] = (uint16_t)((i + 1u) * 4096u);
    for (size_t i = 0; i < CAPTIVE_NAVIGATION_TRANSIT_STEP_THRESHOLD_COUNT; ++i)
        step_thresholds[i] = (uint16_t)((i + 1u) * 200u);

    CaptiveNavigationPointSets points = {0};
    points.set_a[0] = (CaptiveNavigationPoint){-512, -4608};
    CaptiveNavigationFlight flight;
    assert(captive_navigation_flight_start(&flight, 1u, &points,
                                          direction_thresholds));
    assert(flight.phase == 1u && flight.heading == 0x40u);
    assert(flight.target_x == -512 && flight.target_y == -4608);
    assert(!captive_navigation_flight_start(&flight, 0u, &points,
                                            direction_thresholds));
    points.reserved_valid = true;
    points.reserved = (CaptiveNavigationPoint){123, 456};
    assert(captive_navigation_flight_start(&flight, 0u, &points, direction_thresholds));
    assert(flight.route_index == 0u && flight.target_x == 123 && flight.target_y == 456);
    assert(captive_navigation_flight_matches_direction(&flight, direction_thresholds));
    CaptiveNavigationFlight damaged = flight;
    damaged.target_heading ^= 2u;
    assert(!captive_navigation_flight_matches_direction(&damaged, direction_thresholds));
    assert(!captive_navigation_flight_matches_direction(&flight, NULL));
    for (unsigned tick = 0u; tick < 10000u && flight.phase != 6u; ++tick) {
        assert(captive_navigation_flight_update(&flight, direction_thresholds,
                                               step_thresholds, orbit_table));
        assert(captive_navigation_flight_matches_direction(&flight, direction_thresholds));
        assert(captive_navigation_flight_matches_vector(&flight));
        if (flight.phase >= 3u && flight.phase <= 5u)
            assert(flight.target_x == 123 && flight.target_y == 456 - 0x20);
    }
    assert(flight.phase == 6u && flight.route_index == 0u);
    assert(captive_navigation_flight_start(&flight, 1u, &points, direction_thresholds));

    /* Reach the source-backed phase 2 checkpoint after aligning the initial
     * heading. Keep time advancement explicit and fail on unexpected phases. */
    for (unsigned tick = 0; tick < 2000u && flight.phase == 1u; ++tick)
        assert(captive_navigation_flight_update(&flight, direction_thresholds,
                                               step_thresholds, orbit_table));
    assert(flight.phase == 2u);
    assert(captive_navigation_flight_matches_direction(&flight, direction_thresholds));
    damaged = flight;
    damaged.heading ^= 2u;
    assert(!captive_navigation_flight_matches_direction(&damaged, direction_thresholds));
    assert(flight.schedule.remaining == 4608u);
    assert(flight.schedule.step_count == 10u);
    assert(flight.vector.magnitude == 4608u);
    damaged = flight;
    damaged.vector.x = 0u; /* A normalized vector for the wrong leg. */
    damaged.vector.y = 0x10000u;
    assert(captive_navigation_vector_valid(&damaged.vector));
    assert(!captive_navigation_flight_matches_vector(&damaged));
    damaged = flight;
    damaged.ship_x_16_16 += 0x10000000u;
    assert(!captive_navigation_flight_matches_vector(&damaged));
    assert(!captive_navigation_flight_matches_vector(NULL));
    assert(captive_navigation_flight_update(&flight, direction_thresholds,
                                            step_thresholds, orbit_table));
    assert(flight.schedule.remaining == 4597u);

    for (unsigned update = 0; update < 10000u && flight.phase != 6u;
         ++update)
        assert(captive_navigation_flight_update(&flight, direction_thresholds,
                                                step_thresholds, orbit_table));
    assert(flight.phase == 6u);
    assert(flight.target_x == -512 && flight.target_y == -4688);
    assert(flight.heading == 0x0040u);
    /* A zeroed sine table keeps this a state-machine test; the real EXE table
     * is authenticated by the standalone local parity checker. */
    assert(captive_navigation_flight_update(&flight, direction_thresholds,
                                           step_thresholds, orbit_table));
    assert(flight.orbit_leg_active && flight.orbit_angle == 2u);
    assert(captive_navigation_flight_matches_vector(&flight));
    assert(flight.heading == 0x0042u && flight.target_heading == 0x0042u);
    assert(flight.target_x == flight.point_x &&
           flight.target_y == flight.point_y);
    assert(captive_navigation_flight_update(&flight, direction_thresholds,
                                           step_thresholds, orbit_table));
    assert(flight.orbit_angle == 2u);
    /* A subsequent route starts at the current ship position and heading. */
    assert(captive_navigation_flight_start_from(&flight, 1u, &points,
        direction_thresholds, 0x01238000u, 0xFF218000u, 0x002Au));
    assert(flight.ship_x_16_16 == 0x01238000u);
    assert(flight.ship_y_16_16 == 0xFF218000u);
    assert(flight.heading == 0x002Au && flight.phase == 1u);
}

static void test_wheel_zoom_steps(void) {
    float remainder = 0.0f;
    assert(captive_navigation_wheel_steps(&remainder, 0.5f) == 0);
    assert(captive_navigation_wheel_steps(&remainder, 0.75f) == 1);
    assert(remainder == 0.25f);
    assert(captive_navigation_wheel_steps(&remainder, -0.75f) == 0);
    assert(captive_navigation_wheel_steps(&remainder, -0.5f) == -1);
    assert(remainder == 0.0f);
    assert(captive_navigation_wheel_steps(&remainder, 100.0f) == 8);
    assert(remainder == 0.0f);
    assert(captive_navigation_wheel_steps(NULL, 1.0f) == 0);
}

static void test_navigation_view_validation(void) {
    for (uint16_t scale = 0u; scale <= 8u; ++scale) {
        uint16_t limit = (uint16_t)(0x2800u >> scale);
        assert(captive_navigation_view_valid(scale, CAPPO_NAVIGATION_CURSOR_X,
                                            CAPPO_NAVIGATION_CURSOR_Y));
        assert(captive_navigation_view_valid(scale,
            (uint16_t)(CAPPO_NAVIGATION_CURSOR_X - limit),
            (uint16_t)(CAPPO_NAVIGATION_CURSOR_Y + limit)));
        assert(!captive_navigation_view_valid(scale,
            (uint16_t)(CAPPO_NAVIGATION_CURSOR_X + limit + 1u),
            CAPPO_NAVIGATION_CURSOR_Y));
        if (scale) {
            uint16_t alias = (uint16_t)(CAPPO_NAVIGATION_CURSOR_X + (65536u >> scale));
            assert(!captive_navigation_view_valid(scale, alias, CAPPO_NAVIGATION_CURSOR_Y));
        }
    }
    assert(!captive_navigation_view_valid(9u, 72u, 56u));
}

static void test_flight_tick_scheduling(void) {
    /* A saved phase resumes after the remaining time on a new host clock. */
    for (unsigned fraction = 0u; fraction < 74u; ++fraction) {
        uint8_t saved = captive_navigation_tick_fraction(1000u, 1000u + fraction);
        assert(saved == fraction);
        uint64_t resumed = captive_navigation_reanchor_ticks(9000u, saved);
        assert(captive_navigation_flight_ticks_due(&resumed, 9073u - fraction) == 0u);
        assert(captive_navigation_flight_ticks_due(&resumed, 9074u - fraction) == 1u);
    }
    assert(captive_navigation_tick_fraction(100u, 90u) == 0u);
    assert(captive_navigation_reanchor_ticks(9000u, 74u) == 9000u);
    uint64_t last = 1000u;
    assert(captive_navigation_flight_ticks_due(&last, 1073u) == 0u);
    assert(last == 1000u);
    assert(captive_navigation_flight_ticks_due(&last, 1150u) == 2u);
    assert(last == 1148u);
    assert(captive_navigation_flight_ticks_due(&last, 1148u + 74001u) == 8u);
    assert(last == 1148u + 74000u);
    assert(captive_navigation_flight_ticks_due(&last, last + 73u) == 0u);
    assert(captive_navigation_flight_ticks_due(&last, 10u) == 0u && last == 10u);
    assert(captive_navigation_flight_ticks_due(NULL, 10u) == 0u);
}

/* Synthetic tables test scheduler consistency, independently of DOS parity. */
static unsigned simulate_flight_at_frame_rate(unsigned fps, uint16_t route,
                                              CaptiveNavigationFlight *out) {
    uint16_t directions[CAPTIVE_NAVIGATION_DIRECTION_THRESHOLD_COUNT];
    uint16_t steps[CAPTIVE_NAVIGATION_TRANSIT_STEP_THRESHOLD_COUNT];
    uint16_t orbit[CAPTIVE_NAVIGATION_ORBIT_TABLE_COUNT] = {0};
    for (size_t i = 0; i < CAPTIVE_NAVIGATION_DIRECTION_THRESHOLD_COUNT; ++i)
        directions[i] = (uint16_t)((i + 1u) * 4096u);
    for (size_t i = 0; i < CAPTIVE_NAVIGATION_TRANSIT_STEP_THRESHOLD_COUNT; ++i)
        steps[i] = (uint16_t)((i + 1u) * 200u);
    CaptiveNavigationPointSets points = {0};
    points.set_a[0] = (CaptiveNavigationPoint){-512, -4608};
    points.set_b[0] = (CaptiveNavigationPoint){8192, -4096};
    points.set_b[99] = (CaptiveNavigationPoint){-12288, 6144};
    points.reserved = (CaptiveNavigationPoint){123, 456};
    points.reserved_valid = true;
    assert(captive_navigation_flight_start(out, route, &points, directions));
    uint64_t last = 0u;
    unsigned ticks = 0u;
    for (unsigned frame = 1u; frame <= fps * 740u; ++frame) {
        uint64_t now = (uint64_t)frame * 1000u / fps;
        unsigned due = captive_navigation_flight_ticks_due(&last, now);
        while (due-- && out->phase != 6u) {
            assert(captive_navigation_flight_update(out, directions, steps, orbit));
            ++ticks;
        }
        if (out->phase == 6u) return ticks;
    }
    assert(!"Flight did not reach orbit");
    return 0u;
}

static void test_flight_arrival_independent_of_frame_rate(void) {
    CaptiveNavigationFlight reference, other;
    const uint16_t routes[] = {0u, 1u, 51u, 150u};
    const unsigned rates[] = {60u, 75u, 144u};
    for (size_t r = 0u; r < sizeof(routes) / sizeof(routes[0]); ++r) {
        unsigned ticks = simulate_flight_at_frame_rate(30u, routes[r], &reference);
        for (size_t i = 0u; i < sizeof(rates) / sizeof(rates[0]); ++i) {
            assert(simulate_flight_at_frame_rate(rates[i], routes[r], &other) == ticks);
            assert(other.phase == reference.phase &&
                   other.ship_x_16_16 == reference.ship_x_16_16 &&
                   other.ship_y_16_16 == reference.ship_y_16_16 &&
                   other.heading == reference.heading &&
                   other.target_x == reference.target_x && other.target_y == reference.target_y);
        }
    }
}

static void test_failed_flight_update_preserves_checkpoint(void) {
    uint16_t directions[CAPTIVE_NAVIGATION_DIRECTION_THRESHOLD_COUNT] = {0};
    uint16_t steps[CAPTIVE_NAVIGATION_TRANSIT_STEP_THRESHOLD_COUNT] = {0};
    uint16_t orbit[CAPTIVE_NAVIGATION_ORBIT_TABLE_COUNT] = {0};
    CaptiveNavigationFlight flight = {
        .active = true, .phase = 6u, .route_index = 1u,
        .point_x = 100, .point_y = 100
    };
    /* A missing transit threshold fails after the orbit leg is prepared. */
    assert(!captive_navigation_flight_update(&flight, directions, steps, orbit));
    assert(flight.phase == 6u && !flight.orbit_leg_active &&
           flight.orbit_angle == 0u && flight.target_x == 0 &&
           flight.target_y == 0 && flight.schedule.step_count == 0u &&
           flight.vector.x == 0u && flight.vector.y == 0u);
    for (unsigned i = 0; i < CAPTIVE_NAVIGATION_TRANSIT_STEP_THRESHOLD_COUNT; ++i)
        steps[i] = (uint16_t)((i + 1u) * 200u);
    assert(captive_navigation_flight_update(&flight, directions, steps, orbit));
    assert(flight.orbit_leg_active && flight.orbit_angle == 2u);
}

static void test_return_target(void) {
    static const int dx[] = {0, 1, 0, -1}, dy[] = {-1, 0, 1, 0};
    uint16_t pos = 0x1234u;
    assert(!captive_navigation_return_target(0, 0, 4u, &pos));
    assert(!captive_navigation_return_target(-1, 0, 0u, &pos));
    assert(!captive_navigation_return_target(0, 32, 0u, &pos));
    assert(!captive_navigation_return_target(0, 0, 0u, NULL));
    assert(pos == 0x1234u);
    for (int y = 0; y < 32; ++y) for (int x = 0; x < 64; ++x)
        for (unsigned d = 0u; d < 4u; ++d) {
            int tx = x + dx[d], ty = y + dy[d];
            bool valid = tx >= 0 && tx < 64 && ty >= 0 && ty < 32;
            pos = 0xffffu;
            assert(captive_navigation_return_target(x, y, d, &pos) == valid);
            assert(pos == (valid ? (uint16_t)((ty << 8) | tx) : 0xffffu));
        }
}

static void test_return_clock(void) {
    CaptiveNavigationReturnClock clock = {1u, 1u};
    uint16_t frame = 99u;
    assert(!captive_navigation_return_start(&clock, 2u, 0x1bu, 82, 93, 0x28u));
    assert(!captive_navigation_return_start(&clock, 3u, 0u, 82, 93, 0x28u));
    assert(!captive_navigation_return_start(&clock, 3u, 0x1bu, 81, 93, 0x28u));
    assert(!captive_navigation_return_start(&clock, 3u, 0x1bu, 82, 119, 0x28u));
    assert(!captive_navigation_return_start(&clock, 3u, 0x1bu, 82, 93, 0x26u));
    assert(captive_navigation_return_start(&clock, 3u, 0x1bu, 124, 118, 0xa9u));
    assert(clock.phase == 1u && clock.countdown == 100u);
    clock = (CaptiveNavigationReturnClock){1u, 1u};
    assert(captive_navigation_return_tick(&clock, &frame) == CAPTIVE_RETURN_TICK_ENTRY);
    assert(clock.phase == 2u && clock.countdown == 0u && frame == 0u);
    clock.phase = 4u;
    clock.countdown = 195u;
    assert(captive_navigation_return_tick(&clock, &frame) == CAPTIVE_RETURN_TICK_FRAME);
    assert(clock.countdown == 196u && frame == 1u);
    clock.countdown = 451u;
    assert(captive_navigation_return_tick(&clock, &frame) == CAPTIVE_RETURN_TICK_FRAME);
    assert(frame == 17u);
    clock.phase = 2u;
    clock.countdown = 12u;
    assert(captive_navigation_return_tick(&clock, &frame) == CAPTIVE_RETURN_TICK_IDLE);
    assert(captive_navigation_return_tick(&clock, &frame) == CAPTIVE_RETURN_TICK_STEP);
    assert(clock.countdown == 0u);
    clock.phase = 1u;
    assert(captive_navigation_return_tick(&clock, &frame) == CAPTIVE_RETURN_TICK_IDLE);
    assert(clock.countdown == UINT16_MAX);
}

static void test_return_entry_map(void) {
    uint8_t map[2048] = {0};
    map[10u * 64u + 10u] = 0xa8u;
    map[12u * 64u + 12u] = 0x29u;
    map[0] = 0x9bu;
    map[1] = 0xc3u;
    map[2] = 0x28u;
    assert(!captive_navigation_return_entry_map(map, sizeof(map) - 1u, 0x0b0bu));
    assert(captive_navigation_return_entry_map(map, sizeof(map), 0x0b0bu));
    assert(map[10u * 64u + 10u] == 0xa6u && map[12u * 64u + 12u] == 0x27u);
    assert(map[0] == 0xa0u && map[1] == 0xd3u && map[2] == 0x28u);
}

static void test_return_view_open(void) {
    uint8_t map[2048] = {0};
    bool opened;
    for (unsigned code = 0u; code < 256u; ++code) {
        map[10u * 64u + 11u] = (uint8_t)code;
        assert(captive_navigation_return_view_open(map, sizeof(map), 0x0a0bu, &opened));
        bool expected = (code & 0x7eu) == 0x22u;
        assert(opened == expected);
        assert(map[10u * 64u + 11u] == (uint8_t)(expected ? code - 2u : code));
    }
    assert(!captive_navigation_return_view_open(map, sizeof(map), 0x2040u, &opened));
    assert(!captive_navigation_return_view_open(map, sizeof(map) - 1u, 0u, &opened));
}

static void test_camera_step(void) {
    uint16_t camera = 0xffffu;
    assert(!captive_navigation_camera_step(0x0a0bu, 0x0a0bu, &camera));
    assert(camera == 0xffffu);
    assert(captive_navigation_camera_step(0x140au, 0x0a0bu, &camera));
    assert(camera == 0x0a0au);
    assert(captive_navigation_camera_step(0x140cu, 0x0a0bu, &camera));
    assert(camera == 0x0a0cu);
    assert(captive_navigation_camera_step(0x090fu, 0x0a0bu, &camera));
    assert(camera == 0x090bu);
    assert(captive_navigation_camera_step(0x0b0fu, 0x0a0bu, &camera));
    assert(camera == 0x0b0bu);
    assert(!captive_navigation_camera_step(0x0d0fu, 0x0a0bu, &camera));
    assert(captive_navigation_camera_step(0x0000u, 0x00ffu, &camera));
    assert(camera == 0x0000u);
    assert(!captive_navigation_camera_step(0u, 0u, NULL));
}

static void test_return_map_step(void) {
    uint8_t map[2048] = {0}, aux[2080] = {0}, quadrant[16];
    uint16_t directions[12] = {1u}, special[8] = {0};
    memset(quadrant, 2, sizeof(quadrant));
    uint16_t position = (10u << 8u) | 10u;
    map[10u * 64u + 11u] = 0x80u;
    assert(captive_navigation_return_map_step(map, sizeof(map), aux, sizeof(aux),
        directions, quadrant, special, &position) == CAPTIVE_RETURN_STEP_MOVED);
    assert(position == ((10u << 8u) | 11u));
    assert(map[10u * 64u + 11u] == 0xa6u && map[9u * 64u + 11u] == 0x26u);
    aux[10u * 64u + 11u + 32u] = 4u;
    special[1] = 2u;
    assert(captive_navigation_return_map_step(map, sizeof(map), aux, sizeof(aux),
        directions, quadrant, special, &position) == CAPTIVE_RETURN_STEP_MOVED);
    assert(position == ((10u << 8u) | 13u));
    position = 1u;
    directions[4] = UINT16_MAX;
    assert(captive_navigation_return_map_step(map, sizeof(map), aux, sizeof(aux),
        directions, quadrant, special, &position) == CAPTIVE_RETURN_STEP_FINISHED);
    assert(position == 1u);
    assert(captive_navigation_return_map_step(map, sizeof(map), aux, 2048u,
        directions, quadrant, special, &position) == CAPTIVE_RETURN_STEP_INVALID);
}

static void test_return_path_validation(void) {
    uint8_t aux[2080] = {0}, quadrant[16] = {0}, map[2048] = {0};
    uint16_t directions[12] = {1u}, special[8] = {0};
    uint16_t position = (10u << 8u) | 10u;
    /* A stationary path and a two-cell cycle cannot finish. */
    assert(!captive_navigation_return_path_valid(position, aux, sizeof(aux),
        directions, quadrant, special));
    aux[10u * 64u + 10u + 32u] = 2u;
    aux[10u * 64u + 11u + 32u] = 3u;
    directions[2] = 1u;
    directions[3] = UINT16_MAX;
    assert(!captive_navigation_return_path_valid(position, aux, sizeof(aux),
        directions, quadrant, special));
    aux[10u * 64u + 11u + 32u] = 6u;
    /* A negative full Y word takes the finishing branch. */
    directions[10] = (uint16_t)-11;
    assert(captive_navigation_return_path_valid(position, aux, sizeof(aux),
        directions, quadrant, special));
    position = (10u << 8u) | 63u;
    aux[10u * 64u + 63u + 32u] = 0u;
    assert(captive_navigation_return_map_step(map, sizeof(map), aux, sizeof(aux),
        directions, quadrant, special, &position) == CAPTIVE_RETURN_STEP_INVALID);
    assert(position == ((10u << 8u) | 63u));
    for (size_t i = 0; i < sizeof(map); ++i) assert(map[i] == 0u);
}

static void test_projection_rows(void) {
    uint8_t shifts[10] = {0, 1, 2, 3, 4, 5, 15, 16, 31, 32};
    uint8_t offsets[10] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9};
    uint8_t limits[10] = {255, 255, 10, 255, 255, 255, 255, 255, 255, 255};
    uint8_t rows[10];
    captive_navigation_projection_rows(4, shifts, offsets, limits, rows);
    assert(rows[0] == 4 && rows[1] == 9 && rows[2] == 10);
    assert(rows[3] == 35 && rows[4] == 68 && rows[5] == 133);
    assert(rows[6] == 6 && rows[7] == 7 && rows[8] == 8 && rows[9] == 13);
    captive_navigation_projection_rows(65535, shifts, offsets, limits, rows);
    assert(rows[0] == 222 && rows[2] == 210 && rows[5] == 227);
}

static int landing_motion_stream(void) {
    unsigned state, x, y, tx, ty, ticks;
    while (scanf("%u %u %u %u %u %u", &state, &x, &y, &tx, &ty, &ticks) == 6) {
        CaptiveNavigationLandingMotion m;
        if (!captive_navigation_landing_motion_start(&m, (uint16_t)state,
            (uint16_t)x, (uint16_t)y, (uint16_t)tx, (uint16_t)ty)) return 1;
        for (unsigned i = 0; i < ticks; ++i)
            if (captive_navigation_landing_motion_tick(&m)) break;
        printf("%u %u %u %u %u %u\n", m.x, m.y, m.step_x, m.step_y,
               (unsigned)m.remaining, (unsigned)m.state);
    }
    return 0;
}

int main(int argc, char **argv) {
    if (argc == 2 && strcmp(argv[1], "--landing-motion") == 0) return landing_motion_stream();
    CaptiveNavigationLandingMotion motion;
    assert(!captive_navigation_landing_motion_start(&motion, 2u, 0, 0, 0, 0));
    assert(captive_navigation_landing_motion_start(&motion, 1u, 10, 20, 12, 21));
    assert(!captive_navigation_landing_motion_tick(&motion));
    assert(motion.x == 11u << 16u);
    assert(!captive_navigation_landing_motion_tick(&motion));
    assert(captive_navigation_landing_motion_tick(&motion) && motion.state == 2u);
    assert(!captive_navigation_landing_motion_tick(&motion));
    assert(captive_navigation_landing_motion_start(&motion, 4u, 0, 0, 0, 0));
    assert(captive_navigation_landing_motion_tick(&motion) && motion.state == 0u);
    if (argc == 2 && strcmp(argv[1], "--discovery") == 0) return discovery_stream();
    if (argc == 2 && strcmp(argv[1], "--reveal") == 0) return reveal_stream();
    if (argc == 2 && strcmp(argv[1], "--reveal-project") == 0) return reveal_project_stream();
    if (argc == 2 && strcmp(argv[1], "--reveal-target") == 0) return reveal_target_stream();
    if (argc == 2 && strcmp(argv[1], "--reveal-line") == 0) return reveal_line_stream();
    test_reveal_interpolation();
    test_reveal_checkpoint_target();
    test_reveal_target();
    test_discovery_commit();
    test_return_map_step();
    test_return_path_validation();
    test_return_entry_map();
    test_return_view_open();
    test_camera_step();
    test_return_target();
    test_return_clock();
    test_failed_flight_update_preserves_checkpoint();
    test_wheel_zoom_steps();
    test_navigation_view_validation();
    test_flight_tick_scheduling();
    test_flight_arrival_independent_of_frame_rate();
    test_landing_event_gate();
    test_reserved_world();
    test_return_marker_and_seed();
    test_return_dispatch_boundaries();
    test_special_counter_sequence();
    test_setup_handoff();
    test_arrow_centres();
    test_original_action_centres();
    test_edges_and_gaps();
    test_control_bank_boundaries();
    test_original_visual_scans();
    test_mouse_motion_quantization();
    test_generated_navigation_labels();
    test_cursor_coordinate_labels();
    test_fixed_point_delta_uses_32_bit_wrap_and_borrow();
    test_authentic_transit_step_scheduler();
    test_authentic_direction_quantizer_shape();
    test_authentic_angle_stepper();
    test_authentic_fixed_vector_shape();
    test_surface_selection();
    test_setup_arrival();
    test_return_reentry();
    test_selection_dispatch();
    test_handoff_route();
    test_generated_point_sets();
    test_navigation_seed_inventory();
    test_flight_matches_restored_points();
    test_flight_target_validation();
    test_flight_word_boundaries();
    test_authentic_linked_flight_route();
    puts("All Captive navigation tests passed.");
    return 0;
}
