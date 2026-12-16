#include "captive_landing_event.h"
#include <assert.h>

int main(void) {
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
