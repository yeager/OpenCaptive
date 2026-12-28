#include "captive_landing_event.h"
#include <assert.h>
#include <stddef.h>
#include <string.h>

int main(void) {
    {
        CaptivePassageRecord records[4];
        captive_landing_passages_reset(records);
        records[2].position = 0x1234;
        uint8_t selected = 0;
        assert(captive_landing_passage_select(0x52, 0x28, true, 0, 0x1234, records, &selected));
        assert(selected == 0x1e);
        assert(!captive_landing_passage_select(0x51, 0x28, true, 0, 0x1234, records, &selected));
        assert(!captive_landing_passage_select(0x7d, 0x28, true, 0, 0x1234, records, &selected));
        assert(!captive_landing_passage_select(0x52, 0xc0, true, 0, 0x1234, records, &selected));
        assert(!captive_landing_passage_select(0x52, 0x28, true, 0, 0x1235, records, &selected));
        assert(!captive_landing_passage_select(0x52, 0x28, false, 0, 0x1235, records, &selected));
        assert(!captive_landing_passage_select(0x52, 0x28, true, 1, 0x1235, records, &selected));
    }
    uint8_t direction = 0xfeu;
    assert(captive_landing_passage_input(0x17u, 0u, 2u, false, 0x1eu, false,
                                        false, &direction) == CAPTIVE_PASSAGE_INPUT_REDRAW);
    assert(direction == 0xfeu);
    assert(captive_landing_passage_input(0x28u, 0x67u, 0u, true, 0x1eu, false,
                                        false, &direction) == CAPTIVE_PASSAGE_INPUT_LATCHED);
    assert(direction == 0xfeu);
    assert(captive_landing_passage_input(0x28u, 0x67u, 0u, false, 0x1eu, false,
                                        false, &direction) == CAPTIVE_PASSAGE_INPUT_ALLOCATE);
    assert(direction == 0xffu);
    assert(captive_landing_passage_input(0x28u, 0x68u, 2u, false, 0x1eu, false,
                                        true, &direction) == CAPTIVE_PASSAGE_INPUT_REDRAW);
    assert(direction == 2u);
    assert(captive_landing_passage_input(0x28u, 0x68u, 2u, false, 0x1eu, true,
                                        false, &direction) == CAPTIVE_PASSAGE_INPUT_REDRAW_DIRECTION);
    uint16_t discovery = 1u;
    assert(!captive_landing_discover(&discovery, false) && discovery == 1u);
    for (unsigned bit = 1u; bit < 11u; ++bit) {
        assert(captive_landing_discover(&discovery, true));
        assert(discovery == (uint16_t)((1u << (bit + 1u)) - 1u));
    }
    assert(!captive_landing_discover(&discovery, true) && discovery == 0x07ffu);
    assert(captive_landing_passage_ordinal(0u, 0u, 0u) == 62u);
    assert(captive_landing_passage_ordinal(1u, 0u, 0u) == 78u);
    assert(captive_landing_passage_ordinal(1u, 255u, 0u) == 93u);
    assert(captive_landing_passage_ordinal(15u, 0u, 0u) == 255u);
    assert(captive_landing_passage_ordinal(0u, 0u, 1u) == 255u);
    CaptivePassageRecord passage[4] = {
        {0x1234u, 1u, 2u, 1u}, {0x1234u, 3u, 4u, 1u},
        {0xffffu, 0xffu, 0xffu, 0u}, {0xffffu, 0xffu, 0xffu, 0u}
    };
    CaptivePassageRecord allocated[4];
    memset(allocated, 0, sizeof(allocated));
    captive_landing_passages_reset(allocated);
    uint8_t allocation_cell = 0x20u;
    for (unsigned i = 0u; i < 4u; ++i) {
        assert(allocated[i].position == 0xffffu && allocated[i].flags == 0xffu);
        assert(captive_landing_passage_allocate(allocated, (uint16_t)i, (uint8_t)i,
                                                i == 1u ? 0x20u : 0u, &allocation_cell));
        assert(allocated[i].active == 1u && allocated[i].direction == i);
    }
    assert(allocation_cell == 0x24u);
    allocation_cell = 0x20u;
    assert(!captive_landing_passage_allocate(allocated, 9u, 2u, 0x20u, &allocation_cell));
    assert(allocation_cell == 0x20u);
    allocated[2].active = 0u;
    allocated[2].flags = 42u;
    assert(captive_landing_passage_allocate(allocated, 0x1234u, 3u, 0u, &allocation_cell));
    assert(allocated[2].position == 0x1234u && allocated[2].flags == 42u);
    CaptivePassageContinuation continuation;
    uint8_t passage_cell = 0xa5u;
    assert(!captive_landing_passage_continue(0x1234u, false, 1u, 50u,
                                              passage, &passage_cell, &continuation));
    assert(!captive_landing_passage_continue(0x1234u, false, 0u, 15u,
                                              passage, &passage_cell, &continuation));
    assert(captive_landing_passage_continue(0x1234u, true, 1u, 0u,
                                             passage, &passage_cell, &continuation));
    assert(continuation.index == 0u && continuation.ordinal == 25u);
    assert(passage[0].position == 0xffffu && !passage[0].active);
    assert(passage_cell == 0xa1u);
    assert(captive_landing_passage_continue(0x1234u, false, 0u, 255u,
                                             passage, &passage_cell, &continuation));
    assert(continuation.index == 1u && continuation.ordinal == 255u);
    assert(!captive_landing_passage_continue(0x1234u, true, 0u, 0u,
                                              passage, &passage_cell, &continuation));
    assert(!captive_landing_discover(NULL, true));
    for (unsigned raw = 0u; raw < 256u; ++raw) {
        unsigned family = raw & 0x7eu;
        bool ordinary = (family >= 0x1eu && family <= 0x28u && family != 0x22u) ||
                        family == 0x34u || family == 0x36u || family == 0x60u;
        assert(captive_landing_redraw_cell((uint8_t)raw) ==
               (ordinary ? (raw & 0xfeu) : raw));
    }
    uint8_t links[96], map[2048];
    memset(links, 0xff, sizeof(links));
    memset(map, 0, sizeof(map));
    links[6] = 3; links[7] = 2; links[8] = 7; links[9] = 4;
    links[12] = 3; links[13] = 2;
    map[4 * 64 + 7] = 0xb6;
    uint16_t link_position = 0;
    assert(captive_landing_link_enter(0x0203, links, map, sizeof(map), &link_position));
    assert(link_position == 0x0407 && links[6] == 0xff && links[7] == 0x36);
    assert(map[4 * 64 + 7] == 0 && links[12] == 3);
    assert(!captive_landing_link_enter(0x1234, links, map, sizeof(map), &link_position));
    assert(link_position == 0x1234);
    links[14] = 255; links[15] = 255;
    assert(captive_landing_link_enter(0x0203, links, map, sizeof(map), &link_position));
    assert(link_position == 0xffff && links[12] == 0xff && links[13] == 0);
    assert(!captive_landing_link_enter(0, links, map, 1, &link_position));
    uint16_t panels[9] = {11u, 22u, 33u, 44u, 55u, 66u, 77u, 88u, 99u};
    unsigned panel = 0u;
    for (unsigned i = 0; i < 9u; ++i) {
        assert(captive_panel_selection(3u, panels[i], panels, &panel));
        assert(panel == i + 1u);
        assert(!captive_panel_selection(2u, panels[i], panels, &panel));
    }
    panels[1] = panels[0];
    assert(captive_panel_selection(3u, panels[0], panels, &panel) && panel == 1u);
    assert(!captive_panel_selection(3u, 0xffffu, panels, &panel));
    assert(!captive_panel_selection(3u, 11u, NULL, &panel));
    uint8_t dirty = 17u;
    captive_landing_check_return_edge(23u, 1u, 0u, 23u, 3u, &dirty);
    captive_landing_check_return_edge(23u, 0u, 1u, 23u, 3u, &dirty);
    captive_landing_check_return_edge(23u, 0u, 0u, 24u, 3u, &dirty);
    captive_landing_check_return_edge(23u, 0u, 0u, 23u, 2u, &dirty);
    assert(dirty == 17u);
    captive_landing_check_return_edge(23u, 0u, 0u, 23u, 3u, &dirty);
    assert(dirty == 255u);
    captive_landing_check_return_edge(0u, 0u, 0u, 0u, 3u, 0);
    uint16_t position = 0;
    assert(captive_landing_event_forward_position(10, 12, 0, &position) && position == 0x0B0A);
    assert(captive_landing_event_forward_position(10, 12, 1, &position) && position == 0x0C09);
    assert(captive_landing_event_forward_position(10, 12, 2, &position) && position == 0x0D0A);
    assert(captive_landing_event_forward_position(10, 12, 3, &position) && position == 0x0C0B);
    assert(captive_landing_event_forward_position(0, 0, 0, &position) && position == 0xFF00);
    assert(captive_landing_event_forward_position(0, 0, 1, &position) && position == 0x00FF);
    assert(captive_landing_event_forward_position(255, 255, 3, &position) && position == 0xFF00);
    assert(!captive_landing_event_forward_position(0, 0, 4, &position));
    assert(!captive_landing_event_forward_position(0, 0, 0, 0));

    CaptiveLandingEventState state = {1, 0x1234, {0x1234, 0x1234}, 2, 3};
    unsigned record = 9;
    assert(captive_landing_event_prepare(&state, &record) && record == 0);
    assert(!captive_landing_event_commit(&state, false) && state.records[0] == 0x1234);
    assert(captive_landing_event_commit(&state, true));
    assert(state.records[0] == 0xFFFF && state.records[1] == 0x1234);
    assert(state.event == 0x5B && state.event_aux == 0);
    state.interaction_count = 2;
    assert(!captive_landing_event_prepare(&state, &record));
    assert(!captive_landing_event_prepare(0, &record));
    assert(!captive_landing_event_prepare(&state, 0));
    return 0;
}
