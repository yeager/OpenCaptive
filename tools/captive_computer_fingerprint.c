#include "captive_computer.h"
#include <stdio.h>

int main(void) {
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
