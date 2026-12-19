#ifndef CAPTIVE_COMPUTER_H
#define CAPTIVE_COMPUTER_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint8_t panel;
    uint8_t page;
    uint8_t selected_entry;
} CaptiveComputer;

/* A zero panel means the computer is closed. */
bool captive_computer_open(CaptiveComputer *computer, unsigned panel);
void captive_computer_close(CaptiveComputer *computer);
/* Handles the common back control and the first page's four tabs.
 * Page-specific commands are dispatched separately. */
bool captive_computer_pointer(CaptiveComputer *computer, int x, int y);

#endif
