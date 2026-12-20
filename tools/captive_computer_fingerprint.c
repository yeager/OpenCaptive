#include "captive_computer.h"
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv) {
    if (argc == 2 && strcmp(argv[1], "--activate") == 0) {
        unsigned selected;
        while (scanf("%u", &selected) == 1) {
            if (selected > 4u) return 1;
            CaptiveComputer computer = {.panel = 1u, .page = 4u, .selected_entry = (uint8_t)selected};
            (void)captive_computer_activate_entry(&computer);
            printf("%u %u %u\n", (unsigned)computer.page, (unsigned)computer.droid_entry,
                   (unsigned)computer.selected_entry);
        }
        return ferror(stdin) ? 1 : 0;
    }
    if (argc == 2 && strcmp(argv[1], "--selection") == 0) {
        unsigned selected;
        int x, y;
        while (scanf("%u %d %d", &selected, &x, &y) == 3) {
            if (selected > 4u) return 1;
            CaptiveComputer computer = {.panel = 1u, .page = 4u, .selected_entry = (uint8_t)selected};
            (void)captive_computer_pointer(&computer, x, y);
            printf("%u %u %u\n", (unsigned)computer.panel, (unsigned)computer.page,
                   (unsigned)computer.selected_entry);
        }
        return ferror(stdin) ? 1 : 0;
    }
    if (argc != 1) return 1;
    unsigned page;
    int x, y;
    while (scanf("%u %d %d", &page, &x, &y) == 3) {
        if (page > 9u) return 1;
        CaptiveComputer computer = {1u, (uint8_t)page};
        (void)captive_computer_pointer(&computer, x, y);
        printf("%u %u\n", (unsigned)computer.panel, (unsigned)computer.page);
    }
    return ferror(stdin) ? 1 : 0;
}
