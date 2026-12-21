#include "captive_computer.h"
#include <assert.h>

int main(void) {
    CaptiveComputer c = {0};
    assert(!captive_computer_activate_entry(&c));
    assert(!captive_computer_open(&c, 0));
    assert(!captive_computer_open(&c, 10));
    assert(!captive_computer_pointer(&c, 76, 20));
    for (unsigned panel = 1; panel <= 9; ++panel) {
        assert(captive_computer_open(&c, panel));
        assert(c.panel == panel && c.page == 0);
        assert(captive_computer_adjacent_tab(&c, 1) == 1u);
        assert(captive_computer_adjacent_tab(&c, -1) == 4u);
        assert(!captive_computer_activate_tab(&c));
        assert(!captive_computer_select_tab(&c, 0u));
        assert(!captive_computer_select_tab(&c, 5u));
        for (unsigned tab = 1u; tab <= 4u; ++tab) {
            assert(captive_computer_select_tab(&c, tab));
            assert(captive_computer_adjacent_tab(&c, 1) == tab % 4u + 1u);
            assert(captive_computer_activate_tab(&c) && c.page == tab && !c.selected_tab);
            assert(!captive_computer_select_tab(&c, 1u));
            assert(captive_computer_pointer(&c, 100, 70) && !c.page);
        }
        const int rows[] = {121, 131, 140, 149};
        for (unsigned i = 0; i < 4; ++i) {
            assert(captive_computer_pointer(&c, 100, rows[i]));
            assert(c.page == i + 1);
            if (c.page == 4u) {
                assert(captive_computer_adjacent_entry(&c, 1) == 1u);
                assert(captive_computer_adjacent_entry(&c, -1) == 4u);
                assert(!captive_computer_select_entry(&c, 0u));
                assert(!captive_computer_select_entry(&c, 5u));
                assert(captive_computer_select_entry(&c, 3u));
                assert(c.page == 4u && c.selected_entry == 3u && !c.droid_entry);
                assert(!captive_computer_pointer(&c, 67, 124));
                assert(!captive_computer_pointer(&c, 143, 124));
                for (unsigned droid = 1; droid <= 4; ++droid) {
                    int row = 56 + 15 * (int)(droid - 1);
                    for (int y = row; y < row + 15; ++y) {
                        assert(captive_computer_entry_at_point(160, y) == droid);
                        assert(captive_computer_entry_at_point(255, y) == droid);
                        assert(captive_computer_pointer(&c, 160, y));
                        assert(c.selected_entry == droid && c.page == 4u);
                    }
                    assert(!captive_computer_entry_at_point(159, row));
                    assert(!captive_computer_entry_at_point(256, row));
                    assert(captive_computer_pointer(&c, 68 + 19 * (int)(droid - 1), 124));
                    assert(c.selected_entry == droid && c.page == 4u);
                    assert(captive_computer_adjacent_entry(&c, 1) == droid % 4u + 1u);
                    assert(captive_computer_adjacent_entry(&c, -1) == (droid + 2u) % 4u + 1u);
                }
                assert(!captive_computer_entry_at_point(160, 55));
                assert(!captive_computer_entry_at_point(160, 116));
                assert(!captive_computer_adjacent_entry(&c, 0));
                assert(captive_computer_activate_entry(&c));
                assert(c.page == 3u && c.droid_entry == 4u && c.selected_entry == 1u);
                assert(!captive_computer_activate_entry(&c));
                assert(captive_computer_pointer(&c, 100, 149));
                assert(c.page == 0u && !c.selected_entry && !c.droid_entry);
                assert(captive_computer_pointer(&c, 100, 149));
                assert(c.page == 4u);
                c.page = 4u;
            }
            assert(!captive_computer_pointer(&c, 67, 131));
            assert(captive_computer_pointer(&c, 76, 0));
            assert(c.page == 0 && c.panel == panel);
            assert(!captive_computer_adjacent_entry(&c, 1));
        }
        c.page = 5;
        assert(!captive_computer_pointer(&c, 100, 148));
        assert(captive_computer_pointer(&c, 100, 149));
        assert(c.page == 1);
        for (unsigned page = 1; page <= 4; ++page) {
            c.page = (uint8_t)page;
            assert(captive_computer_pointer(&c, 100, 156));
            assert(c.page == 0 && c.panel == panel);
        }
        c.page = 6;
        assert(captive_computer_pointer(&c, 100, 156));
        assert(c.page == 1);
        c.page = 5;
        assert(captive_computer_pointer(&c, 130, 78));
        assert(c.page == 1);
        assert(captive_computer_pointer(&c, 130, 78));
        assert(c.page == 0);
        assert(!captive_computer_pointer(&c, 75, 20));
        assert(!captive_computer_pointer(&c, 131, 20));
        assert(captive_computer_pointer(&c, 100, 20));
        assert(!c.panel && !c.page);
        assert(captive_computer_open(&c, panel));
        assert(!captive_computer_pointer(&c, 100, 200));
        assert(captive_computer_pointer(&c, 10, 157));
        assert(!c.panel);
    }
    return 0;
}
