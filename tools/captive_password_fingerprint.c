#include "captive_password.h"
#include <stdio.h>
#include <string.h>

int main(void) {
    CaptivePasswordTables tables;
    if (fread(&tables, sizeof(tables), 1, stdin) != 1) return 2;
    unsigned seed, index, alternate;
    while (scanf("%u %u %u", &seed, &index, &alternate) == 3) {
        char result[CAPTIVE_PASSWORD_CAPACITY];
        if (seed > 65535u || index > 65535u || alternate > 1u ||
            !captive_password_generate(&tables, (uint16_t)seed, (uint16_t)index,
                                       alternate != 0u, result)) return 2;
        for (size_t i = 0; i < sizeof(result); ++i) printf("%02x", (unsigned char)result[i]);
        putchar('\n');
    }
    return ferror(stdin) ? 2 : 0;
}
