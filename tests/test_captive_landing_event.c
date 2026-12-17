#include "captive_landing_event.h"
#include <assert.h>
#include <stddef.h>

int main(void) {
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
