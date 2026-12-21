#ifndef CAPTIVE_COMPUTER_H
#define CAPTIVE_COMPUTER_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint8_t panel;
    uint8_t page;
    uint8_t selected_entry;
    uint8_t droid_entry;
    uint8_t selected_tab;
} CaptiveComputer;

/* A zero panel means the computer is closed. */
bool captive_computer_open(CaptiveComputer *computer, unsigned panel);
void captive_computer_close(CaptiveComputer *computer);
/* Handles the common back control and the first page's four tabs.
 * Page-specific commands are dispatched separately. */
bool captive_computer_pointer(CaptiveComputer *computer, int x, int y);
/* Select a tab on the initial page without opening it. */
bool captive_computer_select_tab(CaptiveComputer *computer, unsigned tab);
unsigned captive_computer_adjacent_tab(const CaptiveComputer *computer, int direction);
bool captive_computer_activate_tab(CaptiveComputer *computer);
/* Return the one-based numbered roster button under the pointer, or zero. */
unsigned captive_computer_entry_at_point(int x, int y);
/* Return the one-based entry selected by a left or right keyboard step. */
unsigned captive_computer_adjacent_entry(const CaptiveComputer *computer, int direction);
/* Select an entry without opening its detail page. */
bool captive_computer_select_entry(CaptiveComputer *computer, unsigned entry);
/* Apply CAPPO AF3C's selection when the fourth tab is redrawn. */
bool captive_computer_activate_entry(CaptiveComputer *computer);

#endif
