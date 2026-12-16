/* Local map-only comparison helper. No original media is embedded here. */
#include "captive_gm_generator.h"
#include "sha256.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv) {
    uint16_t params[4];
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
    sha256_digest(work.b + 0x5a68, 2048, digest);
    for (unsigned i = 0; i < sizeof(digest); ++i) printf("%02x", digest[i]);
    printf(" %u %u\n", captive_gm_wget(&work, 0x306c),
           captive_gm_wget(&work, 0x306e));
    return 0;
}
