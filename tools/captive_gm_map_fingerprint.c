/* Local map-only comparison helper. No original media is embedded here. */
#include "captive_gm_generator.h"
#include "sha256.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv) {
    uint16_t params[4];
    int target_only = argc == 6 && !strcmp(argv[1], "--return-target");
    int iris_only = argc == 6 && !strcmp(argv[1], "--iris-digest");
    int waypoint_only = argc == 6 && !strcmp(argv[1], "--waypoint");
    if (target_only || iris_only || waypoint_only) { ++argv; --argc; }
    if (argc != 5) return 2;
    for (unsigned i = 0; i < 4; ++i) {
        char *end = NULL;
        errno = 0;
        unsigned long value = strtoul(argv[i + 1], &end, 0);
        if (errno || !end || *end || value > 65535ul) return 2;
        params[i] = (uint16_t)value;
    }
    static CaptiveGmWork work;
    uint8_t digest[32];
    captive_gm_generate(&work, params[0], params[1], params[2], params[3]);
    if (waypoint_only) {
        printf("%u %u\n", captive_gm_wget(&work, 0x3068u),
               captive_gm_wget(&work, 0x306Au));
        return 0;
    }
    if (target_only) {
        printf("%u\n", captive_gm_wget(&work, 0x0020u));
        return 0;
    }
    if (iris_only) {
        sha256_digest(work.b + captive_gm_wget(&work, 0x3584u), 0x20u, digest);
        for (unsigned i = 0; i < sizeof(digest); ++i) printf("%02x", digest[i]);
        putchar('\n');
        return 0;
    }
    sha256_digest(work.b + 0x5a68, 2048, digest);
    for (unsigned i = 0; i < sizeof(digest); ++i) printf("%02x", digest[i]);
    printf(" %u %u\n", captive_gm_wget(&work, 0x306c),
           captive_gm_wget(&work, 0x306e));
    return 0;
}
