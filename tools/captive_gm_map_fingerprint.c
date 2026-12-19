/* Local map-only comparison helper. No original media is embedded here. */
#include "captive_gm_generator.h"
#include "sha256.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv) {
    uint16_t params[4];
    int landing_records = argc == 6 && !strcmp(argv[1], "--landing-digest");
    int panel_records = argc == 6 && !strcmp(argv[1], "--panel-digest");
    int target_only = argc == 6 && !strcmp(argv[1], "--return-target");
    int iris_only = argc == 6 && !strcmp(argv[1], "--iris-digest");
    int waypoint_only = argc == 6 && !strcmp(argv[1], "--waypoint");
    int masked_map = argc == 6 && !strcmp(argv[1], "--map-masks");
    int wall_rows = argc == 6 && !strcmp(argv[1], "--wall-rows");
    int links_only = argc == 6 && !strcmp(argv[1], "--links-digest");
    int iris_counts = argc == 6 && !strcmp(argv[1], "--iris-counts");
    if (landing_records || panel_records || target_only || iris_only || waypoint_only || masked_map || wall_rows || links_only || iris_counts) { ++argv; --argc; }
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
    if (landing_records || panel_records) {
        sha256_digest(work.b + (panel_records ? CAPTIVE_GM_PANEL_RECORDS : CAPTIVE_GM_LANDING_RECORDS),
                      panel_records ? 18u : 8u, digest);
        for (unsigned i = 0u; i < sizeof(digest); ++i) printf("%02x", digest[i]);
        putchar('\n');
        return 0;
    }
    if (iris_counts) {
        unsigned counts[2] = {0};
        uint16_t table = captive_gm_wget(&work, 0x3584u);
        for (unsigned i = 0; i < 8u; ++i) {
            uint16_t pos = captive_gm_wget(&work, (uint16_t)(table + i * 4u));
            uint16_t record = captive_gm_wget(&work, (uint16_t)(table + i * 4u + 2u));
            unsigned x = pos & 255u, y = pos >> 8u;
            if ((!pos && !record) || x >= 64u || y >= 32u) continue;
            unsigned index = y * 64u + x;
            uint16_t source = captive_gm_wget(&work, (uint16_t)(0x1048u + index * 2u));
            uint16_t selector = captive_gm_wget(&work, (uint16_t)(0x0038u + index * 2u));
            uint8_t code = work.b[CAPTIVE_GM_OUTPUT_MAP + index] & 0x7fu;
            if ((source & 255u) == 0x15u && selector == 1u) {
                if (code == 0x44u) ++counts[0];
                if (code == 0x4cu) ++counts[1];
            }
        }
        printf("%u %u\n", counts[0], counts[1]);
        return 0;
    }
    if (links_only) {
        sha256_digest(work.b + captive_gm_wget(&work, 0x3592u), 96u, digest);
        for (unsigned i = 0; i < sizeof(digest); ++i) printf("%02x", digest[i]);
        putchar('\n');
        return 0;
    }
    if (wall_rows) {
        uint8_t row[64];
        for (unsigned y = 0; y < 32u; ++y) {
            for (unsigned x = 0; x < 64u; ++x)
                row[x] = (work.b[0x5a68u + y * 64u + x] & 0x7Fu) > 0x1Au;
            sha256_digest(row, sizeof(row), digest);
            for (unsigned i = 0; i < sizeof(digest); ++i) printf("%02x", digest[i]);
            putchar(y == 31u ? '\n' : ' ');
        }
        return 0;
    }
    if (masked_map) {
        uint8_t values[2048];
        const uint8_t masks[] = {0x7Fu, 0x80u};
        for (unsigned m = 0; m < 3u; ++m) {
            for (unsigned i = 0; i < sizeof(values); ++i)
                values[i] = m < 2u ? work.b[0x5a68u + i] & masks[m]
                                   : (work.b[0x5a68u + i] & 0x7Fu) > 0x1Au;
            sha256_digest(values, sizeof(values), digest);
            for (unsigned i = 0; i < sizeof(digest); ++i) printf("%02x", digest[i]);
            putchar(m < 2u ? ' ' : '\n');
        }
        return 0;
    }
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
