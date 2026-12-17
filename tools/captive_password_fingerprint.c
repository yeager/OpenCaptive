#include "captive_password.h"
#include "captive_landing_event.h"
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv) {
    CaptivePasswordTables tables;
    if (fread(&tables, sizeof(tables), 1, stdin) != 1) return 2;
    unsigned seed, index, alternate;
    bool landing = argc == 2 && strcmp(argv[1], "--landing") == 0;
    if (landing || (argc == 2 && strcmp(argv[1], "--compare") == 0)) {
        char hex[65];
        while (scanf("%u %u %u %64s", &seed, &index, &alternate, hex) == 4) {
            char entered[33] = {0};
            if (seed > 65535u || index > 65535u || alternate > 1u) return 2;
            if (strcmp(hex, "-") != 0) {
                size_t length = strlen(hex);
                if (length % 2u) return 2;
                for (size_t i = 0; i < length / 2u; ++i) {
                    unsigned byte;
                    if (sscanf(hex + i * 2u, "%2x", &byte) != 1) return 2;
                    entered[i] = (char)byte;
                }
            }
            if (landing && (seed > 1u || alternate != 1u)) return 2;
            CaptiveLandingEventState event = {.position = landing && seed ? 99u : 42u,
                                              .records = {42u, 99u}};
            bool accepted = landing
                ? captive_landing_event_confirm(&event, &tables, (uint16_t)index, entered)
                : captive_landing_event_password(&event, &tables,
                    (uint16_t)seed, (uint16_t)index, alternate != 0u, entered);
            printf("%d %u %u\n", accepted, event.records[landing ? seed : 0u], event.event);
        }
        return ferror(stdin) ? 2 : 0;
    }
    if (argc != 1) return 2;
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
