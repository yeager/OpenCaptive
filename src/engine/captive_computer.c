#include "captive_computer.h"

bool captive_computer_open(CaptiveComputer *computer, unsigned panel) {
    if (!computer || panel < 1u || panel > 9u) return false;
    *computer = (CaptiveComputer){.panel = (uint8_t)panel};
    return true;
}

void captive_computer_close(CaptiveComputer *computer) {
    if (computer) *computer = (CaptiveComputer){0};
}

bool captive_computer_select_tab(CaptiveComputer *computer, unsigned tab) {
    if (!computer || !computer->panel || computer->panel > 9u || computer->page ||
        tab < 1u || tab > 4u) return false;
    computer->selected_tab = (uint8_t)tab;
    return true;
}

unsigned captive_computer_adjacent_tab(const CaptiveComputer *computer, int direction) {
    if (!computer || !computer->panel || computer->panel > 9u || computer->page ||
        computer->selected_tab > 4u || (direction != -1 && direction != 1)) return 0u;
    if (!computer->selected_tab) return direction < 0 ? 4u : 1u;
    return (unsigned)((int)computer->selected_tab + direction + 3) % 4u + 1u;
}

bool captive_computer_activate_tab(CaptiveComputer *computer) {
    if (!computer || !computer->panel || computer->panel > 9u || computer->page ||
        computer->selected_tab < 1u || computer->selected_tab > 4u) return false;
    computer->page = computer->selected_tab;
    computer->selected_tab = 0u;
    return true;
}

bool captive_computer_activate_entry(CaptiveComputer *computer) {
    if (!computer || !computer->panel || computer->panel > 9u || computer->page != 4u ||
        computer->selected_entry < 1u || computer->selected_entry > 4u) return false;
    computer->droid_entry = computer->selected_entry;
    computer->selected_entry = 1u;
    computer->page = 3u;
    return true;
}

unsigned captive_computer_adjacent_entry(const CaptiveComputer *computer, int direction) {
    if (!computer || !computer->panel || computer->panel > 9u || computer->page != 4u ||
        computer->selected_entry > 4u || (direction != -1 && direction != 1)) return 0u;
    if (!computer->selected_entry) return direction < 0 ? 4u : 1u;
    return (unsigned)((int)computer->selected_entry + direction + 3) % 4u + 1u;
}

bool captive_computer_select_entry(CaptiveComputer *computer, unsigned entry) {
    if (!computer || !computer->panel || computer->panel > 9u || computer->page != 4u ||
        entry < 1u || entry > 4u) return false;
    computer->selected_entry = (uint8_t)entry;
    return true;
}

static void captive_computer_return(CaptiveComputer *computer) {
    if (!computer->page) {
        captive_computer_close(computer);
        return;
    }
    computer->page = computer->page >= 5u ? 1u : 0u;
    computer->selected_entry = 0u;
    computer->droid_entry = 0u;
    computer->selected_tab = 0u;
}

unsigned captive_computer_entry_at_point(int x, int y) {
    if (x >= 68 && x <= 142 && y >= 124 && y <= 133)
        return (unsigned)(x - 68) / 19u + 1u;
    if (x >= 160 && x < 256 && y >= 56 && y < 116)
        return (unsigned)(y - 56) / 15u + 1u;
    return 0u;
}

bool captive_computer_pointer(CaptiveComputer *computer, int x, int y) {
    if (!computer || !computer->panel || computer->panel > 9u ||
        computer->page > 9u || x < 0 || x >= 320 || y < 0 || y >= 200)
        return false;
    /* A click below the computer area exits the panel (CAPPO A990). */
    if (y >= 157) {
        captive_computer_close(computer);
        return true;
    }
    /* CAPPO A9D3 is reached from the upper area and tests the back strip.
     * The initial page closes; deeper pages return to their parent. */
    if (y < 79 && x >= 76 && x <= 130) {
        captive_computer_return(computer);
        return true;
    }
    /* AA43 selects a numbered entry. The native roster rows also select it. */
    unsigned entry = captive_computer_entry_at_point(x, y);
    if (computer->page == 4u && entry) return captive_computer_select_entry(computer, entry);
    /* The first six subpages also return through the bottom strip. */
    if (computer->page >= 1u && computer->page <= 6u && y >= 149) {
        captive_computer_return(computer);
        return true;
    }
    /* AA1E is the initial page's handler. Other pages have their own
     * command dispatchers and must not inherit these tab actions. */
    if (!computer->page && y >= 121) {
        unsigned tab = y < 131 ? 1u : y < 140 ? 2u : y < 149 ? 3u : 4u;
        return captive_computer_select_tab(computer, tab) &&
               captive_computer_activate_tab(computer);
    }
    return false;
}
